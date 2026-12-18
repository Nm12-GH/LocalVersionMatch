// Windows loopback runner for the same control and streaming functions.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#define fseeko _fseeki64
#define ftello _ftelli64
#include "../source/index.h"
static Package pkg;
static Byte buffer[262144];
static bool cancelled(void){return false;}
static void progress(const char *s,U64 a,U64 b){(void)s;(void)a;(void)b;}
static void consoleUpdate(void *p){(void)p;}
static int nonblock(SOCKET fd){
    u_long enabled=1;
    return ioctlsocket(fd,FIONBIO,&enabled);
}
static int winconnect(SOCKET fd,const struct sockaddr *addr,int len){
    int rc=connect(fd,addr,len);
    if(rc<0 && WSAGetLastError()==WSAEWOULDBLOCK) errno=EINPROGRESS;
    return rc;
}
#define fcntl(fd,cmd,opt) nonblock(fd)
#define connect winconnect
#define close closesocket
#define poll WSAPoll
#include "../source/transfer.h"
int main(int argc,char **argv){
    if(argc!=3) return 1;
    FILE *idx=fopen(argv[1],"rb"),*f=fopen(argv[2],"rb");
    if(!idx || !f || !load_index(idx,&pkg) || !matches_nsp(f,pkg.h.size)) return 2;
    WSADATA w;
    if(WSAStartup(MAKEWORD(2,2),&w)) return 3;
    return transfer(inet_addr("127.0.0.1"),inet_addr("127.0.0.1"),f)?0:4;
}
