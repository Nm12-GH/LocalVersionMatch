#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <assert.h>
#define fseeko _fseeki64
#define ftello _ftelli64
#include "../source/index.h"
static bool archive_hash(Byte *out,Byte *data,size_t len){
    BCRYPT_ALG_HANDLE alg;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,NULL,0)) return false;
    BCRYPT_HASH_HANDLE hash;
    NTSTATUS rc=BCryptCreateHash(alg,&hash,NULL,0,NULL,0,0);
    if(!rc){
        rc=BCryptHashData(hash,data,len,0);
        if(!rc) rc=BCryptFinishHash(hash,out,32,0);
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(alg,0);
    return rc==0;
}
#include "../source/archive.h"
static Package actual,expected;
int main(int argc,char **argv){
    assert(argc==3 || argc==2);
    if(argc==2){
        FILE *input=fopen(argv[1],"rb");
        if(!input) return 2;
        PatchHint hint;
        bool ok=scan_archive(input,&actual,&hint);
        fclose(input);
        if(ok) printf("NSP only: %016llX v%u, %u NCAs, %u tickets\n",
                      (unsigned long long)hint.app,hint.version,actual.h.count,actual.h.tickets);
        return ok?0:1;
    }
    FILE *f=fopen(argv[1],"rb"),*idx=fopen(argv[2],"rb");
    assert(f && idx && load_index(idx,&expected));
    PatchHint hint;
    assert(scan_archive(f,&actual,&hint));
    assert(hint.app && hint.version);
    assert(actual.h.total==expected.h.total && actual.h.size==expected.h.size);
    assert(actual.h.tickets==expected.h.tickets);
    assert(!memcmp(actual.t,expected.t,sizeof actual.t));
    assert(!memcmp(actual.c,expected.c,sizeof actual.c));
    assert(import_profile(&actual,&expected,&hint));
    Byte a[784],b[784];
    announcement(a,&actual.h,actual.system,0);
    announcement(b,&expected.h,expected.system,0);
    assert(!memcmp(a,b,sizeof a));
    hint.version++;
    assert(!import_profile(&actual,&expected,&hint));
    hint.version--;
    actual.c[0].size++;
    assert(!import_profile(&actual,&expected,&hint));
    fclose(f); fclose(idx);
    puts("PASS: XML, contents, tickets, SHA-256, 784-byte announcement, mismatch rejection");
}
