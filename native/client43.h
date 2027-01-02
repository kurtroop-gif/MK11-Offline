#include <orbis/Net.h>
#if RELEASE42 >= 48
#include <orbis/Sysmodule.h>
#endif
#include "module_name.h"
#include "ota/public.h"
#define CONFIG42 "/data/mk11_offline/ota.url"
#define TARGET42 "/data/GoldHEN/plugins/mk11-offline.prx"
static int (*replace42)(const char *,const char *);
static int (*poolCreate43)(const char *,int,int);
static void (*poolDestroy43)(int);
#if RELEASE42 >= 44
#include <orbis/libkernel.h>
#include <stdio.h>
#define DISABLED44 "/data/mk11_offline/ota.disabled"
static __typeof__(&sceKernelSendNotificationRequest) notify44;
static void installed44(unsigned version) {
    if(!notify44) return;
    OrbisNotificationRequest req={0};
    req.targetId=-1;
    snprintf(req.message,sizeof req.message,
             "MK11 Offline: обновление %u.%u.%u установлено. Перезапустите игру.",version/10000,version/100%100,version%100);
    notify44(0,&req,sizeof req,0);
}
#define OTA_INSTALLED installed44
#endif
#include "ota/install.h"

static OrbisPthread updater42;
static int active42,stop42;
static char urlbuf42[384];
static int http42,ssl42;
static int (*sslInit42)(size_t),(*sslTerm42)(int),(*init42)(int,int,size_t),(*term42)(int);
static int (*tmpl42)(int,const char*,int,int),(*conn42)(int,const char*,_Bool);
static int (*request42)(int,int,const char*,uint64_t),(*send42)(int,const void*,size_t);
static int (*status42)(int,int*),(*delReq42)(int),(*delConn42)(int),(*delTmpl42)(int);
static int (*resolve42)(int,unsigned),(*connect42)(int,unsigned),(*recv42)(int,unsigned);
static int (*redirect42)(int,int);
static reader42 data42;
static int bind42(void) {
    int kernel=-1,net=-1;
    OrbisKernelModule mods[256];
    size_t n=0;
    if(sceKernelGetModuleList(mods,256,&n) || n>256) return 0;
    for(size_t i=0;i<n;i++) {
        OrbisKernelModuleInfo info={0};
        info.size=sizeof info;
        if(sceKernelGetModuleInfo(mods[i],&info)) continue;
        const char *name=module_leaf(info.name,sizeof info.name);
        if(module_matches(name,"libkernel")) kernel=mods[i];
        if(module_matches(name,"libSceNet")) net=mods[i];
        if(module_matches(name,"libSceHttp")) http42=mods[i];
        if(module_matches(name,"libSceSsl")) ssl42=mods[i];
    }
#if RELEASE42 >= 48
    // The PS4 module list can omit libraries available through the loader.
    if(kernel<0) kernel=sceKernelLoadStartModule("libkernel.sprx",0,NULL,0,NULL,NULL);
    if(net<0) net=sceKernelLoadStartModule("libSceNet.sprx",0,NULL,0,NULL,NULL);
    if(!ssl42 || !http42){
        int sys=sceKernelLoadStartModule("libSceSysmodule.sprx",0,NULL,0,NULL,NULL);
        __typeof__(&sceSysmoduleLoadModuleInternal) load=NULL;
        if(sys>=0 && !sceKernelDlsym(sys,"sceSysmoduleLoadModuleInternal",(void **)&load) && load){
            if(!ssl42) load(ORBIS_SYSMODULE_INTERNAL_SSL);
            if(!http42) load(ORBIS_SYSMODULE_INTERNAL_HTTP);
        }
    }
    if(!ssl42) ssl42=sceKernelLoadStartModule("libSceSsl.sprx",0,NULL,0,NULL,NULL);
    if(ssl42<0) ssl42=sceKernelLoadStartModule("libSceSsl2.sprx",0,NULL,0,NULL,NULL);
    if(!http42) http42=sceKernelLoadStartModule("libSceHttp.sprx",0,NULL,0,NULL,NULL);
    if(http42<=0 || ssl42<=0) return 0;
#else
    if(!http42 || !ssl42) return 0;
#endif
#define LOAD42(m,f,s) if(sceKernelDlsym(m,#s,(void **)&f) || !f) return 0
    if(kernel<0 || net<0) return 0;
    LOAD42(kernel,replace42,sceKernelRename);
    LOAD42(net,poolCreate43,sceNetPoolCreate);
    LOAD42(net,poolDestroy43,sceNetPoolDestroy);
    LOAD42(ssl42,sslInit42,sceSslInit);
#if RELEASE42 >= 44
    if(sceKernelDlsym(kernel,"sceKernelSendNotificationRequest",(void **)&notify44))
        notify44=NULL;
#endif
    LOAD42(ssl42,sslTerm42,sceSslTerm);
    LOAD42(http42,init42,sceHttpInit);
    LOAD42(http42,term42,sceHttpTerm);
    LOAD42(http42,tmpl42,sceHttpCreateTemplate);
    LOAD42(http42,conn42,sceHttpCreateConnectionWithURL);
    LOAD42(http42,request42,sceHttpCreateRequestWithURL);
    LOAD42(http42,send42,sceHttpSendRequest);
    LOAD42(http42,status42,sceHttpGetStatusCode);
    LOAD42(http42,data42,sceHttpReadData);
    LOAD42(http42,delReq42,sceHttpDeleteRequest);
    LOAD42(http42,delConn42,sceHttpDeleteConnection);
    LOAD42(http42,delTmpl42,sceHttpDeleteTemplate);
    LOAD42(http42,resolve42,sceHttpSetResolveTimeOut);
    LOAD42(http42,connect42,sceHttpSetConnectTimeOut);
    LOAD42(http42,recv42,sceHttpSetRecvTimeOut);
    LOAD42(http42,redirect42,sceHttpSetAutoRedirect);
#undef LOAD42
    return 1;
}
static time_t deadline42;
static int read42(int req,void *p,unsigned n) {
    if(__atomic_load_n(&stop42,__ATOMIC_ACQUIRE) || time(NULL)>deadline42) return -1;
    return data42(req,p,n);
}
static void *check42(void *unused) {
    (void)unused;
    for(int i=0;i<100;i++) {
        if(__atomic_load_n(&stop42,__ATOMIC_ACQUIRE)) return NULL;
        nanosleep(&(struct timespec){0,100000000},NULL);
    }
    if(!bind42()) return NULL;
    int pool=poolCreate43("mk11_ota",256*1024,0);
    if(pool<0) return NULL;
    int ssl=sslInit42(512*1024);
    if(ssl<0) goto pool_end;
    int http=init42(pool,ssl,256*1024);
    if(http<0) goto ssl_end;
    int tmpl=tmpl42(http,IDENT42,2,0);
    if(tmpl<0) goto http_end;
    if(resolve42(tmpl,3000000) || connect42(tmpl,3000000) ||
       recv42(tmpl,5000000) || redirect42(tmpl,0)) goto tmpl_end;
    int conn=conn42(tmpl,urlbuf42,0);
    if(conn<0) goto tmpl_end;
    int req=request42(conn,0,urlbuf42,0);
    if(req>=0) {
        int status=0;
        deadline42=time(NULL)+90;
        if(!send42(req,NULL,0) && !status42(req,&status) && status==200) {
            unlink(PART42);
            install42(read42,req,release_key,time(NULL));
        }
        delReq42(req);
    }
    delConn42(conn);
tmpl_end: delTmpl42(tmpl);
http_end: term42(http);
ssl_end: sslTerm42(ssl);
pool_end: poolDestroy43(pool);
    return NULL;
}
static void start42(OrbisPthreadAttr *attr) {
    __atomic_store_n(&stop42,0,__ATOMIC_RELEASE);
    if(url42(urlbuf42,sizeof urlbuf42))
        active42=!scePthreadCreate(&updater42,attr,check42,NULL,"mk11_ota");
}
