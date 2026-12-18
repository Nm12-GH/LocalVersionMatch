#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>

typedef uint8_t Byte;
typedef uint64_t U64;
#pragma pack(push,1)
typedef struct {
    char magic[4];
    uint32_t count, tickets;
    U64 size;
    Byte sha[32];
    uint32_t flags;
    U64 total;
    Byte display[16], key[16], meta[56], info[256];
} Header;
typedef struct { Byte id[16]; U64 off, size; } Content;
typedef struct { Byte id[16]; U64 tik, cert; uint32_t a,b; } Ticket;
#pragma pack(pop)
_Static_assert(sizeof(Header)==408,"index layout");
typedef struct { Header h; Byte system[256]; Content c[4096]; Ticket t[32]; } Package;

static inline U64 read64(const Byte *p) {
    U64 v;
    memcpy(&v,p,8);
    return v;
}
static inline bool valid_range(U64 off,U64 len,U64 size) {
    return off>=16 && off<size && len && len<=size-off;
}
// Content requests seek directly to indexed offsets. Only read the magic here.
static inline bool matches_nsp(FILE *f,U64 expected){
    char magic[4];
    if(fread(magic,1,sizeof magic,f)!=sizeof magic || memcmp(magic,"PFS0",4)) return false;
    if(fseeko(f,0,SEEK_END)!=0) return false;
    int64_t size=ftello(f);
    return size>=0 && (U64)size==expected;
}
static bool load_index(FILE *f,Package *p) {
    Header *h=&p->h;
    if(fread(h,1,sizeof *h,f)!=sizeof *h || memcmp(h->magic,"LVM4",4) ||
       !h->count || h->count>4096 || h->tickets>32 || h->key[12]!=0x81 ||
       !read64(h->info+8) || read64(h->key)!=read64(h->info+8)+0x800 ||
       memcmp(h->key+8,h->info+16,4) || !h->total || h->total>h->size ||
       fread(p->system,1,256,f)!=256 || p->system[24]!=255 || p->system[25]!=255 ||
       fread(p->c,sizeof(Content),h->count,f)!=h->count ||
       fread(p->t,sizeof(Ticket),h->tickets,f)!=h->tickets || fgetc(f)!=EOF || ferror(f)) return false;
    bool found=false;
    for(unsigned i=0;i<h->count;i++){
        Content c=p->c[i];
        if(!valid_range(c.off,c.size,h->size)) return false;
        if(!memcmp(c.id,h->meta+32,16) && !memcmp(c.id,h->meta,16) &&
           c.size==read64(h->meta+48)) found=true;
    }
    for(unsigned i=0;i<h->tickets;i++){
        Ticket t=p->t[i];
        if(t.a>65536 || t.b>65536 || !valid_range(t.tik,t.a,h->size) ||
           !valid_range(t.cert,t.b,h->size)) return false;
    }
    return found;
}
static void announcement(Byte *buf,const Header *h,const void *sys,Byte step) {
    memset(buf,0,784);
    buf[0]=0x13; buf[1]=1; buf[2]=step;
    memcpy(buf+3,"Updater",7);
    memcpy(buf+136,sys,256);
    buf[392]=1;
    memcpy(buf+400,h->info+8,8);
    memcpy(buf+408,&h->flags,4);
    memcpy(buf+416,&h->total,8);
    memcpy(buf+424,h->display,16);
    memcpy(buf+528,h->info,256);
}
