/* Test-only comparison against FreeBSD releng/9.0 sys/sys/fcntl.h. */
#include <stdarg.h>
#include <stddef.h>
struct bsd17 {
    off_t start, len;
    pid_t pid;
    short type, whence;
    int sysid;
};
enum { READ17=1, UNLOCK17=2, WRITE17=3 };
_Static_assert(sizeof(struct bsd17)==32 && offsetof(struct bsd17,type)==20,"BSD lock ABI");
static int convert17(struct bsd17 *b,const struct flock *l) {
    memset(b,0,sizeof *b);
    b->start=l->l_start; b->len=l->l_len; b->whence=l->l_whence;
    if(l->l_type==F_RDLCK) b->type=READ17;
    else if(l->l_type==F_WRLCK) b->type=WRITE17;
    else if(l->l_type==F_UNLCK) b->type=UNLOCK17;
    else {errno=EINVAL; return -1;}
    return 0;
}
static int lock17(int fd,int cmd,struct flock *l,int translated,const char *source) {
    struct bsd17 b;
    if(convert17(&b,l)<0) return -1;
    errno=0;
#ifdef __ORBIS__
    int rc=translated?fcntl(fd,cmd,&b):fcntl(fd,cmd,l);
    if(translated && !rc && cmd==F_GETLK) {
        if(b.type!=READ17 && b.type!=WRITE17 && b.type!=UNLOCK17) {errno=EINVAL;return -1;}
        l->l_type=b.type==READ17?F_RDLCK:b.type==WRITE17?F_WRLCK:F_UNLCK;
        l->l_start=b.start; l->l_len=b.len; l->l_pid=b.pid; l->l_whence=b.whence;
    }
#else
    (void)translated;
    int rc=fcntl(fd,cmd,l);
#endif
    int err=errno;
    (void)source;
    errno=err;
    return rc;
}
static int sqlite_fcntl17(int fd,int cmd,...) {
    va_list ap;
    va_start(ap,cmd);
    int rc;
    if(cmd==F_SETLK || cmd==F_GETLK)
        rc=lock17(fd,cmd,va_arg(ap,struct flock *),1,"sqlite");
    else if(cmd==F_GETFD || cmd==F_SETFD)
        rc=fcntl(fd,cmd,va_arg(ap,int));
    else {errno=EINVAL; rc=-1;}
    va_end(ap);
    return rc;
}
#ifndef LOCK17_ADAPTER_ONLY
static int cycle17(int translated) {
    const char *name=translated?"bsd":"sdk";
    const char *path=translated?SCRATCH17 "/bsd.lock":SCRATCH17 "/sdk.lock";
    int fd=open(path,O_CREAT|O_EXCL|O_RDWR|O_NOFOLLOW,0600);
    if(fd<0) {sql17_log("lock-file",-1,NULL); return -1;}
    int ok=1;
    const short types[]={F_RDLCK,F_UNLCK,F_WRLCK,F_UNLCK};
    for(int i=0;i<4;i++) {
        struct flock l;
        memset(&l,0,sizeof l);
        l.l_type=types[i]; l.l_whence=SEEK_SET; l.l_start=1073741824; l.l_len=1;
        if(lock17(fd,F_SETLK,&l,translated,name)<0) {ok=0;break;}
    }
    if(close(fd)) ok=0;
    return ok?0:-1;
}
#endif
