#include "shop.h"
#include <string.h>
#include "shuffle.h"

struct product { const unsigned char *bytes; unsigned size,start,end,slug; };
#include "offers.h"
#include "stock.h"
#include "shop34.h"

static void shuffle(unsigned *order,unsigned n,uint32_t seed) {
    RandomObject r;
    init_by_array(&r,&seed,1);
    for(unsigned i=0;i<n;i++) order[i]=i;
    while(n>1) {
        unsigned bits=32-__builtin_clz(n),x;
        do x=genrand_uint32(&r)>>(32-bits); while(x>=n);
        unsigned tmp=order[--n];
        order[n]=order[x]; order[x]=tmp;
    }
}
static int available(sqlite3_stmt *q,const struct candidate *item) {
    if(item->starter) return 0;
    if(sqlite3_reset(q)!=SQLITE_OK ||
       sqlite3_bind_text(q,1,item->slug,32,SQLITE_STATIC)!=SQLITE_OK ||
       sqlite3_bind_text(q,2,item->first,32,SQLITE_STATIC)!=SQLITE_OK) return -1;
    int step=sqlite3_step(q);
    return step==SQLITE_DONE?1:step==SQLITE_ROW?0:-1;
}
int shop_daily(sqlite3 *db,uint32_t day,struct selection items[10]) {
    if(day>=UINT32_MAX/86400) return -1;
    sqlite3_stmt *q=NULL;
    static const char sql[]=
        "SELECT 1 FROM match_gear WHERE slug IN (?1,?2) UNION ALL "
        "SELECT 1 FROM krypt_purchases WHERE slug IN (?1,?2) UNION ALL "
        "SELECT 1 FROM krypt_gear WHERE slug IN (?1,?2) UNION ALL "
        "SELECT 1 FROM store_sales WHERE slug IN (?1,?2) OR granted IN (?1,?2) LIMIT 1";
    if(sqlite3_prepare_v2(db,sql,-1,&q,NULL)!=SQLITE_OK) return -1;
    unsigned extras[10],order[MAX_GROUP];
    shuffle(extras,10,day);
    for(unsigned i=0;i<10;i++) {
        items[i]=(struct selection){(int)extras[i],NULL,0};
        if(i>=8) continue;
        unsigned group=((day*8+i)%CHARACTERS)*4+((i&1)?1+(day+i/2)%3:0);
        unsigned start=offsets[group],n=offsets[group+1]-start;
        shuffle(order,n,day*8+i);
        for(unsigned j=0;j<n;j++) {
            const struct candidate *item=equipment+start+order[j];
            int ok=available(q,item);
            if(ok<0) { sqlite3_finalize(q); return -1; }
            for(unsigned k=0;k<i;k++)
                if(items[k].item && !strcmp(items[k].item->first,item->first)) ok=0;
            if(ok) { items[i]=(struct selection){10,item,0}; break; }
        }
    }
    sqlite3_finalize(q);
    return receipts34(db,day,items);
}
static void date(unsigned char *out,uint32_t day) {
    uint32_t sec=day*86400;
    for(int i=3;i>=0;i--) { out[i]=(unsigned char)sec; sec>>=8; }
}
int shop_body(sqlite3 *db,uint32_t day,unsigned char *out,size_t capacity) {
    struct selection items[10];
    if(shop_daily(db,day,items) || capacity<sizeof top) return -1;
    memcpy(out,top,sizeof top);
    unsigned mask=0;
    size_t used=sizeof top;
    for(int i=0;i<10;i++) {
        if(i==9) {
            if(capacity-used<sizeof bottom) return -1;
            memcpy(out+used,bottom,sizeof bottom); used+=sizeof bottom;
        }
        const struct product *p=&forms[items[i].form];
        if(capacity-used<p->size) return -1;
        unsigned char *dst=out+used;
        memcpy(dst,p->bytes,p->size);
        date(dst+p->start,day); date(dst+p->end,day+1);
        if(items[i].item) memcpy(dst+p->slug,items[i].item->slug,32);
        if(items[i].item) {
            /* Fixed AG template, verified at build time. */
            dst[199]=2;
            if(items[i].sold) dst[226]=0;
        } else if(items[i].sold) mask|=1u<<items[i].form;
        used+=p->size;
    }
    __atomic_store_n(&sold34,mask,__ATOMIC_RELEASE);
    return (int)used;
}
