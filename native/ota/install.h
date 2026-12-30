#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include "monocypher-ed25519.h"
#ifndef RELEASE42
#define RELEASE42 42
#endif
#define STR42_(v) #v
#define STR42(v) STR42_(v)
#define PRODUCT42 "MK11-CUSA11379-131-OTA1"
#define IDENT42 PRODUCT42 "/" STR42(RELEASE42)
#define PART42 TARGET42 ".part"

static uint32_t be42(const uint8_t *p) {
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}
typedef int (*reader42)(int,void *,uint32_t);
static int exact42(reader42 readfn,int req,uint8_t *buf,unsigned size) {
    while(size) {
        int n=readfn(req,buf,size);
        if(n<=0 || (unsigned)n>size) return -1;
        buf+=n; size-=(unsigned)n;
    }
    return 0;
}
/* Network order: product[24], version, length, expiry, SHA-512, Ed25519, PRX. */
static int install42(reader42 readfn,int req,const uint8_t key[32],time_t now) {
    uint8_t hdr[164],buf[16384],hash[64];
    if(exact42(readfn,req,hdr,sizeof hdr) ||
       memcmp(hdr,PRODUCT42,24) || crypto_ed25519_check(hdr+100,key,hdr,100)) return -1;
    unsigned version=be42(hdr+24),size=be42(hdr+28);
    if(version<=RELEASE42) return 0;
    if(now<=0 || be42(hdr+32)<=now || size<4096 || size>16*1024*1024) return -1;
    int fd=open(PART42,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0644);
    if(fd<0) return -1;
    crypto_sha512_ctx ctx;
    crypto_sha512_init(&ctx);
    int ok=0;
    for(unsigned left=size;left;) {
        unsigned n=left>sizeof buf?sizeof buf:left;
        if(exact42(readfn,req,buf,n)) goto done;
        if(left==size && memcmp(buf,"\x4f\x15\x3d\x1d",4)) goto done;
        crypto_sha512_update(&ctx,buf,n);
        for(unsigned pos=0;pos<n;) {
            ssize_t written=write(fd,buf+pos,n-pos);
            if(written<=0) goto done;
            pos+=(unsigned)written;
        }
        left-=n;
    }
    crypto_sha512_final(&ctx,hash);
    ok=!memcmp(hash,hdr+36,64) && !fsync(fd);
done:
    if(close(fd)) ok=0;
    if(ok && !replace42(PART42,TARGET42)) {
#ifdef OTA_INSTALLED
        OTA_INSTALLED(version);
#endif
        return 1;
    }
    unlink(PART42);
    return -1;
}
#if RELEASE42 >= 44
#include <sys/stat.h>
#include <errno.h>
#define STABLE44 "https://158.178.155.174.sslip.io/mk11-ota/stable/mk11.ota"
#endif
static int url42(char *url,size_t cap) {
#if RELEASE42 >= 48
    // lstat returns EPERM in the game sandbox, including for absent files.
    int disabled=open(DISABLED44,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(disabled>=0){close(disabled);return 0;}
    if(errno!=ENOENT) return 0;
    int fd=open(CONFIG42,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0){
        if(errno!=ENOENT || cap<sizeof STABLE44) return 0;
        memcpy(url,STABLE44,sizeof STABLE44);
        return 1;
    }
    struct stat info;
    if(fstat(fd,&info) || !S_ISREG(info.st_mode)){close(fd);return 0;}
#else
#if RELEASE42 >= 44
    struct stat st;
    if(!lstat(DISABLED44,&st) || errno!=ENOENT) return 0;
    if(lstat(CONFIG42,&st)) {
        if(errno!=ENOENT || cap<sizeof STABLE44) return 0;
        memcpy(url,STABLE44,sizeof STABLE44);
        return 1;
    }
    if(!S_ISREG(st.st_mode)) return 0;
#endif
    int fd=open(CONFIG42,O_RDONLY|O_NOFOLLOW);
    if(fd<0) return 0;
#endif
    ssize_t n=read(fd,url,cap);
    close(fd);
    if(n<10 || (size_t)n>=cap || memcmp(url,"https://",8)) return 0;
    while(n>8 && (url[n-1]=='\n'||url[n-1]=='\r')) --n;
    url[n]=0;
    if(url[8]=='/' || !strchr(url+8,'/')) return 0;
    for(int i=8;i<n;i++) {
        char ch=url[i];
        if(!(ch>='a' && ch<='z') && !(ch>='A' && ch<='Z') &&
           !(ch>='0' && ch<='9') && (!ch || !strchr(".-/_:",ch))) return 0;
    }
    return 1;
}
