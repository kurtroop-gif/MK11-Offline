/* Test20. Mirror server.stats and the non-purchase acknowledgement in handlers.py. */
#include "excluded20.h"
static int entitlement20(Value root) {
    if(root.tag!=0x60) return 0;
    Value inc=field(root,"inc_consumable"),items=field(root,"add_game_item");
    Value unlocks=field(root,"game_unlockables"),row;
    if((inc.raw && (inc.tag!=0x50 || inc.count)) ||
       (items.raw && items.tag!=0x50) || (unlocks.raw && unlocks.tag!=0x50) ||
       (!items.count && !unlocks.count)) return 0;
    if(items.count) EACH(row,items) {
        Value slug=field(row,"item_slug");
        if(slug.tag!=0x30) return 0;
        for(size_t i=0;i<sizeof excluded20/sizeof excluded20[0];++i)
            if(same(slug,excluded20[i])) return 0;
    }
    return 1;
}
static int valid_stats20(Value root) {
    Value ops=field(root,"operations"),op;
    if(root.tag!=0x60 || root.count!=2 || field(root,"_model_update").tag!=2 ||
       ops.tag!=0x50 || !ops.count) return 0;
    EACH(op,ops) {
        if(op.tag!=0x50 || op.count!=3) return 0;
        Cursor cursor={op.body,op.end};
        Value method,key;
        if(!next_value(&cursor,&method) || !same(method,"set") ||
           !next_value(&cursor,&key) || key.tag!=0x30 || key.count<10 ||
           memcmp(key.body,"data.game.",10)) return 0;
    }
    return 1;
}
static int fail20(const char *stage) {
    report("write",stage,errno,db?sqlite3_errcode(db):-1);
    return 503;
}
static int ack20(unsigned char **data,size_t *len) {
    const unsigned char empty[]={0x60,0};
    size_t n=sizeof kore_start+sizeof empty+sizeof kore_end;
    unsigned char *buf=profile_alloc((int)n);
    if(!buf) return fail20("ack_alloc");
    memcpy(buf,kore_start,sizeof kore_start);
    memcpy(buf+sizeof kore_start,empty,sizeof empty);
    memcpy(buf+sizeof kore_start+sizeof empty,kore_end,sizeof kore_end);
    *data=buf; *len=n;
    return 200;
}
int stats20(uint32_t uid,const void *body,size_t length,unsigned char **data,size_t *len) {
    if(!active19(uid)) return fail20("stats_owner");
    Value root;
    if(!decode(body,length,&root)) return 400;
    if(!valid_stats20(root)) return 422;
    if(sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS stats_packets(raw BLOB NOT NULL UNIQUE)",
                    NULL,NULL,NULL)!=SQLITE_OK) return fail20("stats_table");
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"INSERT OR IGNORE INTO stats_packets(raw) VALUES(?)")) return fail20("stats_prepare");
    int rc=sqlite3_bind_blob(q,1,body,(int)length,SQLITE_STATIC);
    if(rc==SQLITE_OK) rc=sqlite3_step(q);
    int end=sqlite3_finalize(q);
    if(rc!=SQLITE_DONE || end!=SQLITE_OK) return fail20("stats_store");
    return ack20(data,len);
}
