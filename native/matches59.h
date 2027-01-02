/* Called inside an IMMEDIATE transaction, including response serialization. */
static int match_items24(struct stream *s,unsigned *count,const char *tx) {
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT tx,slug,data,position FROM match_gear WHERE ?1 IS NULL OR tx=?1 ORDER BY rowid")) return -1;
    if(tx && sqlite3_bind_text(q,1,tx,-1,SQLITE_STATIC)){sqlite3_finalize(q);return -1;}
    int rc;
    while((rc=sqlite3_step(q))==SQLITE_ROW) {
        char id[192];
        const char *slug=(const char *)sqlite3_column_text(q,1);
        int n=sqlite3_column_bytes(q,2);
        const struct definition *def=slug && !n?definition(slug):NULL;
        char instance[33];
        if(!slug || match_id79((const char *)sqlite3_column_text(q,0),sqlite3_column_int(q,3),def,id) ||
           header(s,0x60,5+!!n+!!def) || string(s,"id") || string(s,id) ||
           string(s,"item_slug") || string(s,slug) || string(s,"count") || number(s,1) ||
           string(s,"server_data") || header(s,0x60,2) || string(s,"name") || string(s,slug) ||
           string(s,"type_class") || string(s,"unlockable") || string(s,"user_data") ||
           header(s,0x60,1) || string(s,"LicenseId") || string(s,"") ||
           (n && (string(s,"data") || put(s,sqlite3_column_blob(q,2),n)))) break;
        if(def && (instance59(id,instance) || data59(s,def,id,instance,""))) break;
        ++*count;
    }
    sqlite3_finalize(q);
    return rc!=SQLITE_DONE;
}
static int match_rows24(const char *tx,int op,Value rows) {
    const char *sql[]={
        "INSERT INTO increments VALUES(?,?,?) ON CONFLICT(tx,slug) DO UPDATE SET amount=amount+excluded.amount",
        "INSERT OR IGNORE INTO match_unlocks VALUES(?,?,?)",
        "INSERT INTO match_gear VALUES(?,?,?,?)"};
    sqlite3_stmt *q=NULL;
    if(prepare(&q,sql[op])) return 503;
    int pos=0,rc=0;
    Value row;
    EACH(row,rows) {
        rc=503;
        if(sqlite3_reset(q) || sqlite3_bind_text(q,1,tx,-1,SQLITE_STATIC)) break;
        int64_t a,b;
        if(op==1) {
            rc=400;
            if(!integer(field(row,"page_num"),&a) || !integer(field(row,"unlock_bit"),&b) ||
               a<0 || a>INT32_MAX || b<0 || b>UINT32_MAX) break;
            rc=503;
            if(sqlite3_bind_int64(q,2,a) || sqlite3_bind_int64(q,3,b)) break;
        } else {
            char slug[256];
            rc=422;
            if(!copy_text(field(row,"item_slug"),slug,sizeof slug)) break;
            int visible=0;
            for(char *p=slug;*p;p++) {
                unsigned c=(unsigned char)*p;
                if(c<32 || c==127) { visible=0; break; }
                if(c!=32) visible=1;
            }
            if(!visible) break;
            rc=503;
            if(sqlite3_bind_text(q,op?3:2,slug,-1,SQLITE_TRANSIENT)) break;
            if(!op) {
                rc=400;
                if(!integer(field(row,"inc_amount"),&a) || a<0 || a>INT32_MAX) break;
                rc=503;
                if(sqlite3_bind_int64(q,3,a)) break;
            } else {
                Value item=field(row,"item_data");
                if(item.tag && item.tag!=1 && item.tag!=0x60) { rc=400; break; }
                if(sqlite3_bind_int(q,2,pos++) || (item.tag==0x60?
                   sqlite3_bind_blob(q,4,item.raw,(int)(item.end-item.raw),SQLITE_STATIC):sqlite3_bind_null(q,4))) break;
            }
        }
        if(sqlite3_step(q)!=SQLITE_DONE) break;
        rc=0;
    }
    sqlite3_finalize(q);
    return rc;
}
static int match_apply24(Value root,struct changes *out,int portal) {
    Value rewards=field(root,"rewards");
    out->user=field(rewards,"user_data");
    if(rewards.tag!=0x60) return 422;
    if(!copy_text(field(out->user,"transaction_id"),out->tx,sizeof out->tx) || strlen(out->tx)!=32) return 400;
    for(char *p=out->tx;*p;p++) {
        if(*p>='a' && *p<='f') *p-=32;
        if(!(*p>='A' && *p<='F') && !(*p>='0' && *p<='9')) return 400;
    }
    const char *keys[]={"inc_consumable","game_unlockables","add_game_item","create_instance","lock_item","unlock_item","update_data"};
    Cursor c={rewards.body,rewards.end};
    Value key,rows,row;
    int any=0;
    while(next_value(&c,&key) && next_value(&c,&rows)) {
        if(same(key,"user_data")) continue;
        int op=0;
        while(op<7 && !same(key,keys[op])) op++;
        if(op==7) return 422;
        if(rows.tag!=0x50) return 400;
        EACH(row,rows) if(row.tag!=0x60) return 400;
        if(op<3 && rows.count) any=1;
    }
    if(!any) return 422;
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT raw FROM matches WHERE tx=?")) return 503;
    int rc=sqlite3_bind_text(q,1,out->tx,-1,SQLITE_STATIC);
    if(!rc) rc=sqlite3_step(q);
    if(rc==SQLITE_ROW) {
        Value prior;
        int ok=decode(sqlite3_column_blob(q,0),sqlite3_column_bytes(q,0),&prior);
        Value saved=ok?field(prior,"rewards"):(Value){0};
        int equal=saved.tag && saved.end-saved.raw==rewards.end-rewards.raw &&
            !memcmp(saved.raw,rewards.raw,rewards.end-rewards.raw);
        sqlite3_finalize(q);
        return equal?0:422;
    }
    sqlite3_finalize(q);
    if(rc!=SQLITE_DONE || prepare(&q,"INSERT INTO matches(tx,raw,source) VALUES(?,?,?)")) return 503;
    int failed=sqlite3_bind_text(q,3,portal?"portal":"http",-1,SQLITE_STATIC) || sqlite3_bind_text(q,1,out->tx,-1,SQLITE_STATIC) ||
        sqlite3_bind_blob(q,2,root.raw,(int)(root.end-root.raw),SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE;
    sqlite3_finalize(q);
    if(failed) return 503;
    for(int i=0;i<3;i++) {
        rows=field(rewards,keys[i]);
        if(rows.count && (rc=match_rows24(out->tx,i,rows))) return rc;
    }
    out->reward=1;
    return 0;
}
