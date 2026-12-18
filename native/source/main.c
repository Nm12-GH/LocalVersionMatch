#include <switch.h>
#include <stdlib.h>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include "index.h"

#define DIRNAME "sdmc:/updates"
static Package pkg;
static Byte buffer[262144];
static PadState pad;
static bool exiting;
static u64 keys(void){
    if(exiting || !appletMainLoop()){ exiting=true; return 0; }
    padUpdate(&pad);
    u64 k=padGetButtonsDown(&pad);
    if(k&HidNpadButton_Plus) exiting=true;
    return k;
}
static bool cancelled(void){
    return (keys() & HidNpadButton_B) || exiting;
}
static void progress(const char *label,U64 done,U64 total){
    static u64 last;
    u64 now=armGetSystemTick();
    if(now-last<3840000 && done!=total) return;
    last=now;
    printf("\r%-18s %5.1f%%   %8.1f MiB  ",label,100.0*done/total,done/1048576.0);
    consoleUpdate(NULL);
}
#include "transfer.h"

static bool check(const char *stage,Result r){
    if(R_SUCCEEDED(r)) return true;
    printf("\n%s: 0x%08X\n",stage,r);
    return false;
}
static bool verify(FILE *f){
    Sha256Context ctx;
    Byte hash[32];
    sha256ContextCreate(&ctx);
    U64 done=0;
    while(done<pkg.h.size){
        size_t n=pkg.h.size-done>sizeof buffer?sizeof buffer:pkg.h.size-done;
        if(cancelled() || fread(buffer,1,n,f)!=n || (!done && memcmp(buffer,"PFS0",4))) return false;
        sha256ContextUpdate(&ctx,buffer,n);
        done+=n;
        progress("Checking NSP",done,pkg.h.size);
    }
    sha256ContextGetHash(&ctx,hash);
    return fgetc(f)==EOF && !ferror(f) && !memcmp(hash,pkg.h.sha,32);
}
static void title(const char *page){
    consoleClear();
    printf("\x1b[36m  LOCAL VERSION MATCH    /    %s\x1b[0m\n\n",page);
}
static int choose(const char *page,char **names,int count){
    int pos=0;
    for(;;){
        title(page);
        if(page[0]=='R') printf("  Title %016llX    Update %.16s\n\n",(unsigned long long)read64(pkg.h.info+8),pkg.h.display);
        printf("  Up/Down  Select     A  Confirm     Y  Refresh     B  Back     +  Exit\n\n");
        if(!count) puts("  No matches. Check sdmc:/updates or create a group on the receiver.");
        for(int i=pos/14*14;i<count && i<pos/14*14+14;i++){
            printf("%s  %3d  %.64s\x1b[0m\n",i==pos?"\x1b[32m >":"  ",i+1,names[i]);
        }
        consoleUpdate(NULL);
        u64 k=keys();
        if(exiting || k&HidNpadButton_B) return -1;
        if(k&HidNpadButton_Y) return -2;
        if(!count) continue;
        if(k&HidNpadButton_A) return pos;
        if(k&HidNpadButton_AnyDown) pos=(pos+1)%count;
        if(k&HidNpadButton_AnyUp) pos=(pos+count-1)%count;
    }
}
static bool matches(const LdnNetworkInfo *net){
    const Byte *data=net->advertise_data;
    return net->network_id.intent_id.local_communication_id==0x0100000000001000LL &&
           net->network_id.intent_id.scene_id==1 && net->advertise_data_size>=0xe8 &&
           data[4]==1 && __builtin_bswap64(read64(data+0xe0))==read64(pkg.h.info+8);
}
static void session(FILE *f){
    static LdnNetworkInfo nets[24];
    for(int i=0;;i++){
        LdnState state;
        if(cancelled() || !check("ldnGetState",ldnGetState(&state))) return;
        if(state==LdnState_Station) break;
        if(i>=50){ puts("Station not ready."); return; }
        svcSleepThread(100000000);
    }
    char labels[24][64],*names[24];
    int indices[24],pos;
    do {
        puts("\nScanning for matching titles..."); consoleUpdate(NULL);
        LdnScanFilter filter={0};
        s32 total=0;
        if(!check("ldnScan",ldnScan(0,&filter,nets,24,&total))) return;
        int n=0;
        for(int i=0;i<total;i++) if(matches(&nets[i])){
            snprintf(labels[n],64,"%.32s   /   channel %d",nets[i].nodes[0].user_name,nets[i].common.channel);
            for(char *s=labels[n];*s;s++) if((unsigned char)*s<32) *s=' ';
            names[n]=labels[n]; indices[n++]=i;
        }
        pos=choose("RECEIVER   /   A TO JOIN AND SEND",names,n);
    } while(pos==-2);
    if(pos<0) return;
    LdnSecurityConfig sec={.security_mode=LdnSecurityMode_Product,.passphrase_size=16,
        .passphrase={0x2d,0x30,0x88,0x5a,0x65,0x8a,0xb4,0xe4,0xd8,0x50,0x92,0xed,0x52,0x5a,0x99,0x4c}};
    LdnUserConfig user={.user_name="LcsClient"};
    const LdnNetworkInfo *selected=&nets[indices[pos]];
    Result rc=ldnConnect(&sec,&user,1,0,selected);
    if(!check("ldnConnect",rc)){
        if(R_MODULE(rc)==203 && R_DESCRIPTION(rc)==97){
            puts("2203-0097: Local communication ID missing from host NACP.");
            printf("Required ID: %016llX\n",
                   (unsigned long long)selected->network_id.intent_id.local_communication_id);
            u64 program=0;
            if(R_SUCCEEDED(svcGetInfo(&program,InfoType_ProgramId,CUR_PROCESS_HANDLE,0)))
                printf("Host program: %016llX\n",(unsigned long long)program);
            printf("Applet type: %d\n",(int)appletGetAppletType());
            puts("Group not joined. No update sent. Keep your NSP and index.");
        }
        return;
    }
    for(int i=0;i<100;i++){
        LdnState state;
        if(cancelled() || !check("ldnGetState",ldnGetState(&state))) return;
        if(state==LdnState_StationConnected) break;
        svcSleepThread(100000000);
    }
    LdnNetworkInfo net;
    LdnIpv4Address addr;
    LdnSubnetMask mask;
    if(check("ldnGetNetworkInfo",ldnGetNetworkInfo(&net)) && matches(&net) &&
       !memcmp(&net.network_id.session_id,&nets[indices[pos]].network_id.session_id,sizeof(LdnSessionId)) &&
       check("ldnGetIpv4Address",ldnGetIpv4Address(&addr,&mask))){
        title("TRANSFER   /   B TO CANCEL");
        puts("Connecting to receiver..."); consoleUpdate(NULL);
        session_start=time(NULL);
        trace_file=fopen("sdmc:/updates/LocalVersionMatch.log","a");
        TRACE("Session start / build 4 / game update only");
        if(addr.addr!=net.nodes[0].ip_addr.addr && transfer(htonl(addr.addr),htonl(net.nodes[0].ip_addr.addr),f))
            puts("\nSession complete. Verify the version on the receiver.");
        else TRACE("Transfer incomplete or cancelled.");
        if(trace_file){ fclose(trace_file); trace_file=NULL; }
    } else puts("Could not confirm the selected group.");
    ldnDisconnect();
}
static void run(const char *name){
    char path[512];
    title("VERIFY   /   B TO CANCEL");
    snprintf(path,sizeof path,DIRNAME "/%s.lvm4",name);
    FILE *idx=fopen(path,"rb");
    if(!idx){ puts("Missing .nsp.lvm4. Run prepare.py first."); return; }
    bool valid=load_index(idx,&pkg);
    fclose(idx);
    if(!valid){ puts("Invalid patch index."); return; }
    snprintf(path,sizeof path,DIRNAME "/%s",name);
    FILE *f=fopen(path,"rb");
    if(!f){ puts("NSP open failed."); return; }
    if(!verify(f)) puts("\nNSP verification cancelled or failed.");
    else if(check("ldnInitialize",ldnInitialize(LdnServiceType_System))){
        if(check("ldnOpenStation",ldnOpenStation())){
            session(f);
            ldnCloseStation();
        }
        ldnExit();
    }
    fclose(f);
}
static void pause_screen(void){
    puts("\n  B  Back     +  Exit");
    while(!cancelled()) consoleUpdate(NULL);
}
int main(void){
    consoleInit(NULL);
    padConfigureInput(1,HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    if(!check("socketInitialize",socketInitializeDefault())) { pause_screen(); goto end; }
    mkdir(DIRNAME,0755);
    while(!exiting){
        char *names[256];
        int n=0;
        DIR *dir=opendir(DIRNAME);
        if(!dir){ puts("Cannot open " DIRNAME); pause_screen(); break; }
        struct dirent *e;
        while(n<256 && (e=readdir(dir))){
            size_t len=strlen(e->d_name);
            if(len>4 && len<256 && !strcasecmp(e->d_name+len-4,".nsp") &&
               !strpbrk(e->d_name,"\033\r\n") && (names[n]=strdup(e->d_name))) n++;
        }
        closedir(dir);
        int pos=choose("SD   /   updates",names,n);
        if(pos>=0){ run(names[pos]); pause_screen(); }
        for(int i=0;i<n;i++) free(names[i]);
        if(pos==-1) break;
    }
    socketExit();
end:
    consoleExit(NULL);
    return 0;
}
