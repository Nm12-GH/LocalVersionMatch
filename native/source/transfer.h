#pragma once
#ifndef _WIN32
#include <sys/socket.h>
#include <arpa/inet.h>
#include <poll.h>
#include <unistd.h>
#include <fcntl.h>
#endif
#include <errno.h>
#include <time.h>

static FILE *trace_file;
static time_t session_start;
#define TRACE(...) do { \
    printf("\n"); printf(__VA_ARGS__); printf("\n"); consoleUpdate(NULL); \
    if(trace_file){ fprintf(trace_file,"[+%lds] ",(long)(time(NULL)-session_start)); fprintf(trace_file,__VA_ARGS__); fputc('\n',trace_file); fflush(trace_file); } \
} while(0)
static bool failed_io(const char *op){
    int code=errno;
    TRACE("%s failed: errno %d",op,code);
    return false;
}
// Both sockets are bound only to this station's LDN interface.
static bool wait_io(int fd, short events,int seconds) {
    struct pollfd p={fd,events,0};
    time_t end=time(NULL)+seconds;
    while(!cancelled()){
        int n=poll(&p,1,150);
        if(n>0){
            if(p.revents & events) return true;
            if(p.revents & POLLHUP){ TRACE("peer closed (hangup)"); }
            else { TRACE("poll events 0x%X",p.revents); }
            return false;
        }
        if(n<0 && errno!=EINTR) return failed_io("poll");
        if(time(NULL)>=end) { TRACE("Timeout after %d s",seconds); return false; }
    }
    return false;
}
static bool io(int fd,void *data,size_t size,bool output) {
    Byte *ptr=data;
    while(size){
        if(!wait_io(fd,output?POLLOUT:POLLIN,120)) return false;
        ssize_t n=output?send(fd,ptr,size,0):recv(fd,ptr,size,0);
        if(n<0 && (errno==EAGAIN || errno==EINTR)) continue;
        if(n<0) return failed_io(output?"send":"recv");
        if(!n){ TRACE("peer closed (%zu bytes pending)",size); return false; }
        ptr+=n; size-=n;
    }
    return true;
}
static bool reply(int fd,Byte id,U64 length) {
    Byte hdr[16]={'L','D','R','s',id};
    memcpy(hdr+8,&length,8);
    return io(fd,hdr,16,true);
}
static bool stream_part(int fd,FILE *f,U64 off,U64 length) {
    if(fseeko(f,off,SEEK_SET)) return false;
    U64 left=length;
    while(left){
        size_t n=left>sizeof buffer?sizeof buffer:left;
        if(fread(buffer,1,n,f)!=n || !io(fd,buffer,n,true)) return false;
        left-=n;
        progress("Sending content",length-left,length);
    }
    return true;
}
static bool serve(int fd,FILE *f) {
    Byte h[16],arg[24];
    const int sizes[]={0,16,24,16,8};
    bool sent=false;
    while(io(fd,h,16,false)){
        Byte id=h[4];
        TRACE("NIM RX %02X (%llu bytes)",id,(unsigned long long)read64(h+8));
        if(memcmp(h,"LDRq",4) || h[6] || h[7] || id>4 ||
           read64(h+8)!=sizes[id] || !io(fd,arg,sizes[id],false)) return false;
        if(!id) return sent;
        if(id==1){
            if(memcmp(arg,pkg.h.key,13) || !reply(fd,id,56) || !io(fd,pkg.h.meta,56,true)) return false;
        } else if(id==2){
            unsigned i=0;
            while(i<pkg.h.count && memcmp(pkg.c[i].id,arg,16)) i++;
            if(i==pkg.h.count) return false;
            Content c=pkg.c[i];
            if(!reply(fd,id,c.size) || !stream_part(fd,f,c.off,c.size)) return false;
            sent=true;
        } else if(id==3){
            unsigned i=0;
            while(i<pkg.h.tickets && memcmp(pkg.t[i].id,arg,16)) i++;
            if(i==pkg.h.tickets) return false;
            Ticket t=pkg.t[i];
            uint32_t lens[]={t.a,t.b};
            if(!reply(fd,id,8+t.a+t.b) || !io(fd,lens,8,true) ||
               !stream_part(fd,f,t.tik,t.a) || !stream_part(fd,f,t.cert,t.b)) return false;
        } else if(!reply(fd,id,0)) return false;
    }
    return false;
}
static bool frame(int fd,Byte type,Byte *data,uint32_t size) {
    Byte h[8]={0x10,type};
    uint32_t len=htonl(size);
    memcpy(h+4,&len,4);
    TRACE("LCS TX %02X (%u bytes)",type,(unsigned)size);
    return io(fd,h,8,true) && io(fd,data,size,true);
}
static bool control(int fd,int server,uint32_t host,FILE *f) {
    Byte msg[784],step=0;
    announcement(msg,&pkg.h,pkg.system,step);
    if(!frame(fd,5,msg,sizeof msg)) return false;
    for(;;){
        Byte h[8],out[260]={2};
        if(!io(fd,h,8,false)) return false;
        uint32_t n;
        memcpy(&n,h+4,4); n=ntohl(n);
        TRACE("LCS RX %02X (%u bytes, flags %02X)",h[1],(unsigned)n,h[0]);
        if(n>sizeof buffer || !io(fd,buffer,n,false)) return false;
        switch(h[1]){
        case 7: puts("Joined. Start the session on the receiving console."); consoleUpdate(NULL); break;
        case 8: printf("Rejected (%d)\n",n?buffer[0]:-1); return false;
        case 0x0a:
            announcement(msg,&pkg.h,pkg.system,step);
            if(!frame(fd,0x18,msg,sizeof msg)) return false;
            break;
        case 0x0b: {
            struct pollfd pending={server,POLLIN,0};
            TRACE("Session details received. Waiting for transfer instructions.");
            int ready=poll(&pending,1,0);
            if(ready>0 && (pending.revents&POLLIN)) TRACE("Early connection on TCP 55556");
            break;
        }
        case 0x0c: case 0x0e: case 0x10:
            if(h[1]==0x0e) memcpy(out+4,pkg.system,256);
            if(!frame(fd,h[1]+1,out,260)) return false;
            break;
        case 0x12: if(!frame(fd,0x13,out,8)) return false; break;
        case 0x14: {
            if(n<24 || buffer[0]!=1 || step) { puts("No sender role."); return false; }
            out[1]=1;
            memcpy(out+8,pkg.h.key,16);
            if(!frame(fd,0x15,out,24)) return false;
            TRACE("Waiting for NIM on TCP 55556");
            if(!wait_io(server,POLLIN,60)) return false;
            struct sockaddr_in peer={0};
            socklen_t len=sizeof peer;
            int client=accept(server,(struct sockaddr*)&peer,&len);
            if(client<0) return failed_io("accept");
            TRACE("NIM connection: %s",peer.sin_addr.s_addr==host?"receiver":"unexpected peer");
            bool ok=peer.sin_addr.s_addr==host;
            if(ok && fcntl(client,F_SETFL,O_NONBLOCK)<0) ok=failed_io("NIM nonblocking");
            if(ok) ok=serve(client,f);
            close(client);
            if(!ok) return false;
            announcement(msg,&pkg.h,pkg.system,++step);
            if(!frame(fd,0x18,msg,sizeof msg)) return false;
            break;
        }
        case 0x1c: return step==1;
        }
    }
}
static bool transfer(uint32_t local,uint32_t host,FILE *f) {
    if(!local || !host) return false;
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_addr.s_addr=local,.sin_port=htons(55556)};
    int server=socket(AF_INET,SOCK_STREAM,0), fd=socket(AF_INET,SOCK_STREAM,0), one=1;
    bool ok=false;
    if(server<0 || fd<0) goto cleanup;
    setsockopt(server,SOL_SOCKET,SO_REUSEADDR,(void*)&one,sizeof one);
    if(bind(server,(void*)&addr,sizeof addr) || listen(server,1)) goto cleanup;
    addr.sin_port=0;
    if(bind(fd,(void*)&addr,sizeof addr) || fcntl(fd,F_SETFL,O_NONBLOCK)<0) goto cleanup;
    addr.sin_addr.s_addr=host;
    addr.sin_port=htons(55555);
    if(connect(fd,(void*)&addr,sizeof addr)<0){
        int err=0;
        socklen_t len=sizeof err;
        if(errno!=EINPROGRESS || !wait_io(fd,POLLOUT,15) ||
           getsockopt(fd,SOL_SOCKET,SO_ERROR,(void*)&err,&len) || err) goto cleanup;
    }
    errno=0;
    ok=control(fd,server,host,f);
cleanup:
    if(fd>=0) close(fd);
    if(server>=0) close(server);
    return ok;
}
