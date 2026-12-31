#include "gear.h"
#include "definitions.h"
#include <stdio.h>
#include <string.h>
#include "blake2s-ref.c"

const struct definition *definition(const char *slug) {
    size_t lo=0,hi=sizeof definitions/sizeof *definitions;
    while(lo<hi) {
        size_t m=lo+(hi-lo)/2;
        int cmp=strcmp(slug,definitions[m].slug);
        if(!cmp) return definitions+m;
        if(cmp<0) hi=m;
        else lo=m+1;
    }
    return NULL;
}
static int digest(const char *key,const char *person,unsigned size,char *out) {
    blake2s_state st;
    blake2s_param params={0};
    params.digest_length=(uint8_t)size;
    params.fanout=params.depth=1;
    memcpy(params.personal,person,8);
    unsigned char raw[16];
    if(blake2s_init_param(&st,&params) || blake2s_update(&st,(const uint8_t*)key,strlen(key)) ||
       blake2s_final(&st,raw,size)) return -1;
    const char *hex="0123456789ABCDEF";
    for(unsigned i=0;i<size;i++) {
        *out++=hex[raw[i]>>4];
        *out++=hex[raw[i]&15];
    }
    *out=0;
    return 0;
}
int gear_ids(const char *tx,int pos,const struct definition *def,char id[192],char instance[33]) {
    char key[192];
    int n=snprintf(key,sizeof key,"gear_%s_%d",tx,pos);
    if(n<0 || n>=(int)sizeof key) return -1;
    if(def && def->shortened) {
        if(digest(key,"MK11loot",12,id)) return -1;
    } else memcpy(id,key,(size_t)n+1);
    return def?digest(id,"MK11gear",16,instance):0;
}

int instance59(const char *id,char *out) {return digest(id,"MK11gear",16,out);}
