#pragma once
#include "index.h"
#include <stdlib.h>
#include <errno.h>

// Read the PFS0 directory and small metadata only. Offsets never come from XML.
typedef struct { U64 off,len; uint32_t name,pad; } PfsEntry;
_Static_assert(sizeof(PfsEntry)==24,"PFS0 layout");
typedef struct { U64 app; uint32_t version; } PatchHint;
typedef struct { U64 offset; uint32_t size; const char *name; } Part;

static bool read_at(FILE *f,U64 pos,void *out,size_t n){
    return !fseeko(f,pos,SEEK_SET) && fread(out,1,n,f)==n;
}
static bool ends(const char *s,const char *suffix){
    size_t n=strlen(s), k=strlen(suffix);
    return n>=k && !strcmp(s+n-k,suffix);
}
static bool parse_id(const char *name,Byte id[16]){
    for(int i=0;i<32;i++){
        char c=name[i];
        int v=c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:c>='A' && c<='F'?c-'A'+10:-1;
        if(v<0) return false;
        if(i%2) id[i/2]|=v;
        else id[i/2]=v<<4;
    }
    return true;
}
static bool number(const char *xml,const char *tag,U64 *v){
    const char *s=strstr(xml,tag);
    if(!s) return false;
    s+=strlen(tag);
    if(*s<'0'||*s>'9') return false;
    errno=0;
    char *end;
    *v=strtoull(s,&end,0);
    return !errno && end>s && end[0]=='<' && end[1]=='/' &&
           !strncmp(end+2,tag+1,strlen(tag)-1);
}
static bool patch_hint(const char *xml,PatchHint *hint){
    U64 patch,app,ver;
    if(!strstr(xml,"<Type>Patch</Type>") || !number(xml,"<Id>",&patch) ||
       !number(xml,"<OriginalId>",&app) || !number(xml,"<Version>",&ver) ||
       !app || app>UINT64_MAX-0x800 || patch!=app+0x800 || !ver || ver>UINT32_MAX) return false;
    hint->app=app; hint->version=ver;
    return true;
}
static bool scan_entries(FILE *f,Package *p,PatchHint *hint,PfsEntry *rows,
                         unsigned count,char *names,size_t strings,U64 base){
    Header *h=&p->h;
    Part cert[32],tik[32];
    unsigned nc=0,nt=0;
    bool meta=false;
    U64 last=base;
    for(unsigned i=0;i<count;i++){
        PfsEntry e=rows[i];
        if(e.name>=strings || !memchr(names+e.name,0,strings-e.name) ||
           e.off>h->size-base || base+e.off<last || e.len>h->size-base-e.off) return false;
        U64 off=base+e.off;
        last=off+e.len;
        const char *s=names+e.name;
        if(ends(s,".nca")){
            bool ismeta=ends(s,".cnmt.nca");
            if(h->count>=4096 || strlen(s)!=(ismeta?41:36) || !e.len) return false;
            Content *c=&p->c[h->count];
            if(!parse_id(s,c->id)) return false;
            for(unsigned k=0;k<h->count;k++) if(!memcmp(c->id,p->c[k].id,16)) return false;
            c->off=off; c->size=e.len;
            h->count++; h->total+=e.len;
            if(ismeta){
                if(meta || e.len>8*1024*1024) return false;
                Byte *raw=malloc(e.len);
                if(!raw) return false;
                bool ok=read_at(f,off,raw,e.len) && archive_hash(h->meta,raw,e.len);
                free(raw);
                if(!ok || memcmp(h->meta,c->id,16)) return false;
                memcpy(h->meta+32,c->id,16);
                memcpy(h->meta+48,&e.len,6);
                meta=true;
            }
        }else if(ends(s,".tik") || ends(s,".cert")){
            if(!e.len || e.len>65536) return false;
            Part part={off,(uint32_t)e.len,s};
            if(ends(s,".tik")){
                if(nt==32 || e.len<0x2b0) return false;
                tik[nt++]=part;
            }else{
                if(nc==32) return false;
                cert[nc++]=part;
            }
        }else if(ends(s,".cnmt.xml") && e.len<=1024*1024){
            char *xml=malloc(e.len+1);
            if(!xml) return false;
            if(read_at(f,off,xml,e.len)){
                xml[e.len]=0;
                patch_hint(xml,hint);
            }
            free(xml);
        }
    }
    for(unsigned i=0;i<nt;i++){
        Ticket *t=&p->t[i];
        unsigned j=0;
        if(nc!=1){
            size_t len=strlen(tik[i].name)-4;
            while(j<nc && (strlen(cert[j].name)!=len+5 || memcmp(cert[j].name,tik[i].name,len))) j++;
        }
        if(j==nc || !read_at(f,tik[i].offset+0x2a0,t->id,16)) return false;
        t->tik=tik[i].offset; t->a=tik[i].size; t->cert=cert[j].offset; t->b=cert[j].size;
    }
    h->tickets=nt;
    return meta && h->count>1;
}
static bool scan_archive(FILE *f,Package *p,PatchHint *hint){
    memset(p,0,sizeof *p);
    *hint=(PatchHint){0};
    uint32_t head[4];
    if(!read_at(f,0,head,16) || memcmp(head,"PFS0",4) || !head[1] || head[1]>8192 ||
       !head[2] || head[2]>1048576 || fseeko(f,0,SEEK_END)) return false;
    int64_t size=ftello(f);
    size_t rows=head[1]*sizeof(PfsEntry), bytes=rows+head[2];
    if(size<16+(int64_t)bytes) return false;
    p->h.size=size;
    PfsEntry *dir=malloc(bytes);
    if(!dir) return false;
    bool ok=read_at(f,16,dir,bytes) && scan_entries(f,p,hint,dir,head[1],(char*)dir+rows,head[2],16+bytes);
    free(dir);
    return ok;
}
// Import only delivery metadata for the same content set, even after repacking.
static bool import_profile(Package *p,const Package *src,const PatchHint *hint){
    if(memcmp(p->h.meta,src->h.meta,56) || p->h.count!=src->h.count ||
       (hint->app && (hint->app!=read64(src->h.info+8) || memcmp(&hint->version,src->h.key+8,4)))) return false;
    for(unsigned i=0;i<p->h.count;i++){
        unsigned j=0;
        while(j<src->h.count && memcmp(p->c[i].id,src->c[j].id,16)) j++;
        if(j==src->h.count || p->c[i].size!=src->c[j].size) return false;
    }
    p->h.flags=src->h.flags;
    p->h.total=src->h.total;
    memcpy(p->h.key,src->h.key,16);
    memcpy(p->h.display,src->h.display,16);
    memcpy(p->h.info,src->h.info,256);
    memcpy(p->system,src->system,256);
    return true;
}
