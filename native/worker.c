#include <stddef.h>
#include <orbis/libkernel.h>
#include "login.h"

#define RELEASE42 10104
#include "client43.h"
static OrbisPthread worker;
static int started;

static void *serve(void *unused) {
    (void)unused;
    int status=mk_serve(8081); probe_status(status);
    return NULL;
}
int native_start(void) {
    extern int server_imports_ready(void); if(!server_imports_ready()) return -1;
    OrbisPthreadAttr attr;
    if (scePthreadAttrInit(&attr)) return -1;
    int result=scePthreadAttrSetstacksize(&attr,256*1024);
    if (!result) result=scePthreadCreate(&worker,&attr,serve,NULL,"mk11_login");
    if(!result) start42(&attr);
    scePthreadAttrDestroy(&attr);
    started=!result;
    return result;
}
int native_stop(void) {
    __atomic_store_n(&stop42,1,__ATOMIC_RELEASE);
    mk_stop();
    if(active42 && scePthreadJoin(updater42,NULL)) return -1;
    active42=0;
    if (started && scePthreadJoin(worker,NULL)) return -1;
    started=0;
    return 0;
}
