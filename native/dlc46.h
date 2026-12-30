#include "catalog46.h"
static int known46(const char *slug,const char *lic) {
    size_t lo=0,hi=sizeof skins46/sizeof skins46[0];
    while(lo<hi) {
        size_t i=(lo+hi)/2;
        int cmp=strcmp(slug,skins46[i].slug);
        if(!cmp) return !strcmp(lic,skins46[i].license);
        if(cmp<0) hi=i; else lo=i+1;
    }
    return 0;
}
#define SQL_DLC46 "SELECT slug,license FROM dlc46 WHERE slug NOT IN (" \
        "SELECT slug FROM krypt_gear UNION SELECT slug FROM match_gear WHERE slug IS NOT NULL " \
        "UNION SELECT granted FROM store_sales) ORDER BY slug"
static int cosmetics46(struct stream *s,unsigned *count){
    sqlite3_stmt *q=NULL;
    if(prepare(&q,SQL_DLC46)) return -1;
    int rc;
    while((rc=sqlite3_step(q))==SQLITE_ROW){
        const char *slug=(const char *)sqlite3_column_text(q,0);
        const char *lic=(const char *)sqlite3_column_text(q,1);
        if(!slug || !lic || !known46(slug,lic)) continue;
        if(licensed46(s,slug,0,slug,lic)) { sqlite3_finalize(q); return -1; }
        (*count)++;
    }
    sqlite3_finalize(q);
    return rc==SQLITE_DONE?0:-1;
}
static int record46(Value root){
    Value items=field(root,"add_game_item"),row;
    if(!items.count) return 0;
    sqlite3_stmt *q=NULL;
    EACH(row,items){
        char slug[33],lic[17];
        if(!copy_text(field(row,"item_slug"),slug,sizeof slug) ||
           !copy_text(field(field(row,"user_data"),"LicenseId"),lic,sizeof lic) ||
           !known46(slug,lic)) continue;
        if(!q){
            if(sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)!=SQLITE_OK) return -1;
            if(prepare(&q,"INSERT OR IGNORE INTO dlc46(slug,license) VALUES(?1,?2)")) goto fail;
        }
        if(sqlite3_bind_text(q,1,slug,-1,SQLITE_TRANSIENT)!=SQLITE_OK ||
           sqlite3_bind_text(q,2,lic,-1,SQLITE_TRANSIENT)!=SQLITE_OK ||
           sqlite3_step(q)!=SQLITE_DONE || sqlite3_reset(q)!=SQLITE_OK) goto fail;
    }
    if(!q) return 0;
    sqlite3_finalize(q); q=NULL;
    if(sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)==SQLITE_OK) return 0;
fail:
    sqlite3_finalize(q);
    sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    return -1;
}
