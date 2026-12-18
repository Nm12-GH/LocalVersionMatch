#pragma once
static bool archive_hash(Byte *out,Byte *data,size_t len){
    sha256CalculateHash(out,data,len);
    return true;
}
#include "archive.h"

static bool read_profile(const char *path,const PatchHint *hint){
    static Package src;
    FILE *idx=fopen(path,"rb");
    if(!idx) return false;
    bool ok=load_index(idx,&src) && import_profile(&pkg,&src,hint);
    fclose(idx);
    return ok;
}

// The XML is a hint only. Require the installed patch's actual content IDs and sizes.
static bool same_content(NcmContentMetaDatabase *db,const NcmContentMetaKey *key){
    NcmContentId meta;
    if(R_FAILED(ncmContentMetaDatabaseGetContentIdByType(db,&meta,key,NcmContentType_Meta)) ||
       memcmp(&meta,pkg.h.meta+32,16)) return false;
    NcmContentInfo entries[32];
    bool matched[4096]={0};
    s32 start=0,count=0;
    unsigned found=0;
    do {
        if(R_FAILED(ncmContentMetaDatabaseListContentInfo(db,&count,entries,32,key,start)) ||
           count<0 || count>32 || start+count>8192) return false;
        for(s32 i=0;i<count;i++){
            NcmContentInfo *c=entries+i;
            unsigned j=0;
            while(j<pkg.h.count && memcmp(&c->content_id,pkg.c[j].id,16)) j++;
            if(j==pkg.h.count){
                if(c->content_type==NcmContentType_DeltaFragment) continue;
                return false;
            }
            if(matched[j] || pkg.c[j].size!=(c->size_low|((U64)c->size_high<<32))) return false;
            matched[j]=true;
            found++;
        }
        start+=count;
    } while(count==32);
    return found==pkg.h.count;
}

static bool find_patch(NcmContentMetaDatabase *db,const PatchHint *hint,NcmContentMetaKey *out){
    if(hint->app){
        *out=(NcmContentMetaKey){.id=hint->app+0x800,.version=hint->version,
            .type=NcmContentMetaType_Patch,.install_type=NcmContentInstallType_Full};
        return same_content(db,out);
    }
    // Without XML, search local patch metadata by the meta NCA's content ID.
    static NcmContentMetaKey patches[4096];
    s32 total=0,written=0;
    if(R_FAILED(ncmContentMetaDatabaseList(db,&total,&written,patches,4096,NcmContentMetaType_Patch,
                                          0,0,UINT64_MAX,NcmContentInstallType_Full))) return false;
    for(int i=0;i<written && i<4096;i++){
        if(same_content(db,&patches[i])){ *out=patches[i]; return true; }
    }
    return false;
}

static bool installed_profile(const PatchHint *hint){
    if(!check("ncmInitialize",ncmInitialize())) return false;
    NcmContentMetaKey key={0};
    NcmStorageId stores[]={NcmStorageId_SdCard,NcmStorageId_BuiltInUser};
    bool found=false;
    for(unsigned i=0;i<2 && !found;i++){
        NcmContentMetaDatabase db;
        if(!check("Open metadata",ncmOpenContentMetaDatabase(&db,stores[i]))) continue;
        found=find_patch(&db,hint,&key);
        ncmContentMetaDatabaseClose(&db);
    }
    ncmExit();
    if(!found || key.id<=0x800 || key.type!=NcmContentMetaType_Patch){
        puts("No identical installed patch found.");
        return false;
    }
    if(!check("nsInitialize",nsInitialize())) return false;
    u64 app=key.id-0x800;
    NsApplicationDeliveryInfo infos[8]={0};
    NsSystemDeliveryInfo sys={0};
    s32 count=0;
    bool ok=false;
    if(check("System delivery info",nsGetSystemDeliveryInfo(&sys)) &&
       check("Application delivery info",nsGetApplicationDeliveryInfo(infos,8,app,2,&count))){
        for(int i=0;i<count && i<8;i++){
            if(infos[i].data.application_id!=app || infos[i].data.application_version!=key.version ||
               !(infos[i].data.attributes & (1u<<28))) continue;
            memcpy(pkg.h.key,&key,sizeof pkg.h.key);
            memcpy(pkg.h.info,&infos[i],sizeof pkg.h.info);
            memcpy(pkg.system,&sys,sizeof pkg.system);
            static NsApplicationControlData ctrl;
            u64 size=0;
            if(R_SUCCEEDED(nsGetApplicationControlData(NsApplicationControlSource_Storage,
                              app,&ctrl,sizeof ctrl,&size)) && size>=sizeof ctrl.nacp){
                memcpy(pkg.h.display,(Byte*)&ctrl.nacp+0x3060,16);
                memcpy(&pkg.h.flags,(Byte*)&ctrl.nacp+0x3028,4);
            }
            ok=true;
            break;
        }
    }
    nsExit();
    if(!ok) puts("No matching delivery info from NS.");
    return ok;
}
static bool prepare_device(FILE *f,const char *name){
    PatchHint hint;
    char path[512];
    if(!scan_archive(f,&pkg,&hint)){
        puts("Unsupported or damaged NSP. Expected one patch with a CNMT NCA.");
        return false;
    }
    if(hint.app) printf("Title %016llX  v%u\n",(unsigned long long)hint.app,(unsigned)hint.version);
    snprintf(path,sizeof path,DIRNAME "/%s.lvm4",name);
    if(read_profile(path,&hint)){ profile_source="Matching .lvm4"; return true; }
    // A renamed or repacked NSP can reuse a profile with identical metadata.
    DIR *dir=opendir(DIRNAME);
    if(dir){
        struct dirent *e;
        while((e=readdir(dir))){
            if(!ends(e->d_name,".lvm4") || strlen(e->d_name)>255) continue;
            if(cancelled()){ closedir(dir); return false; }
            snprintf(path,sizeof path,DIRNAME "/%s",e->d_name);
            if(read_profile(path,&hint)){
                closedir(dir);
                profile_source="Reused .lvm4";
                return true;
            }
        }
        closedir(dir);
    }
    puts("Checking installed update metadata..."); consoleUpdate(NULL);
    if(installed_profile(&hint)){ profile_source="Installed patch (NS)"; return true; }
    puts("For an uninstalled update, add its matching .nsp.lvm4 to /updates.");
    return false;
}
