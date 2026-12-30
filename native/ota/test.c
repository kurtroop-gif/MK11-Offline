#include <stdio.h>
#define CONFIG42 "ota.url"
#define TARGET42 "game.prx"
#define replace42 rename
#define DISABLED44 "ota.disabled"
static unsigned installed;
#define OTA_INSTALLED(v) (installed=(v))
#include "install.h"
static int piece(int fd,void *dst,unsigned n) {
    return read(fd,dst,n>311?311:n);
}
int main(void) {
    unsigned char key[32];
    char url[384];
    if(!url42(url,sizeof url)) return 3;
    if(read(0,key,32)!=32) return 4;
    puts(url);
    int rc=install42(piece,0,key,2000000000);
    if(installed!=(rc==1?RELEASE42+1:0)) return 5;
    return rc+1;
}
