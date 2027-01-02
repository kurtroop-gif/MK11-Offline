static const struct {char slug[33],ch[4],slot[6];} owners47[]={
#include "owners47.inc"
};
static int fits47(const char *slug,const char *ch,const char *slot){
    size_t lo=0,hi=sizeof owners47/sizeof owners47[0];
    while(lo<hi){
        size_t mid=(lo+hi)/2;
        int cmp=strcmp(slug,owners47[mid].slug);
        if(!cmp) return !strcmp(ch,owners47[mid].ch) && !strcmp(slot,owners47[mid].slot);
        if(cmp<0) hi=mid; else lo=mid+1;
    }
    return 0;
}
static int reference47(const char *ch,const char *slot,Value value,char id[192]){
    if(!copy_text(value,id,192)) return 0;
    char candidate[192],instance[33];
    sqlite3_stmt *q=NULL;
    // Restrict DLC references to the same profile rows used for inventory.
    if(prepare(&q,SQL_DLC46)) return -1;
    int step;
    while((step=sqlite3_step(q))==SQLITE_ROW){
        const char *slug=(const char *)sqlite3_column_text(q,0);
        const char *lic=(const char *)sqlite3_column_text(q,1);
        if(!slug || !lic || !fits47(slug,ch,slot) || !known46(slug,lic)) continue;
        if(gear_ids(slug,0,definition(slug),candidate,instance)){ sqlite3_finalize(q); return -1; }
        if(!strcmp(id,candidate)){ sqlite3_finalize(q); return 1; }
    }
    sqlite3_finalize(q); q=NULL;
    if(step!=SQLITE_DONE) return -1;
    if(prepare(&q,"SELECT tx,position,slug,0 FROM krypt_gear WHERE position!=0 OR tx NOT IN (SELECT 'store:'||tx FROM store_sales) "
                  "UNION ALL SELECT 'store:'||tx,0,slug,0 FROM store_sales "
                  "UNION ALL SELECT tx,position,slug,CASE WHEN data IS NULL THEN 1 ELSE 2 END FROM match_gear")) return -1;
    int rc,found=0;
    while((rc=sqlite3_step(q))==SQLITE_ROW){
        const char *slug=(const char *)sqlite3_column_text(q,2);
        const char *tx=(const char *)sqlite3_column_text(q,0);
        if(!slug || !tx || !fits47(slug,ch,slot)) continue;
        if(sqlite3_column_int(q,3)) {
            const struct definition *def=sqlite3_column_int(q,3)==1?definition(slug):NULL;
            if(match_id79(tx,sqlite3_column_int(q,1),def,candidate)){found=-1;break;}
            found=!strcmp(id,candidate);
        }
        else{
            const struct definition *d=definition(slug);
            if(d && d->starter) continue;
            if(gear_ids(tx,sqlite3_column_int(q,1),d,candidate,instance)){found=-1;break;}
            found=!strcmp(id,candidate);
        }
        if(found) break;
    }
    sqlite3_finalize(q);
    return found?found:rc==SQLITE_DONE?0:-1;
}
