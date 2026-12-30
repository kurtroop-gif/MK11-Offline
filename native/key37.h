/* Called only inside the portal transaction. Each receipt survives expiry so
   an old client retry can never purchase another 24 hours. */
static int keyname37(const char *name) {
    static const char *names[]={"Koins1Key","Koins2Key","Souls1Key","Souls2Key","Hearts1Key",
        "XP1Key","FireKey","ForgeMatsKey","KollectorKey","PremiumKey","ScorpionKey","SyedKey"};
    for(unsigned i=0;i<sizeof names/sizeof *names;i++) if(!strcmp(names[i],name)) return 1;
    return 0;
}
struct active37 { char name[64],id[96],removed[96]; uint32_t end; };
static int current37(struct active37 *a,time_t now) {
    sqlite3_stmt *q=NULL;
    if(sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS summoned37(tx TEXT PRIMARY KEY COLLATE NOCASE,"
        "name TEXT NOT NULL,ends INTEGER NOT NULL,removed TEXT NOT NULL)",NULL,NULL,NULL)!=SQLITE_OK ||
        prepare(&q,"SELECT name,ends,removed FROM summoned37 ORDER BY rowid DESC LIMIT 1")) return -1;
    int rc=sqlite3_step(q);
    if(rc==SQLITE_ROW){
        int64_t end=sqlite3_column_int64(q,1);
        const char *name=(const char*)sqlite3_column_text(q,0),*removed=(const char*)sqlite3_column_text(q,2);
        if(name && removed && keyname37(name) && end>0 && end<=UINT32_MAX && strlen(removed)<sizeof a->removed){
            if(end>now){
                memcpy(a->name,name,strlen(name)+1); memcpy(a->removed,removed,strlen(removed)+1);
                a->end=(uint32_t)end;
                snprintf(a->id,sizeof a->id,"offline-%s-%u",name,a->end);
            }
            rc=SQLITE_DONE;
        }
    }
    sqlite3_finalize(q);
    return rc==SQLITE_DONE?0:-1;
}
static int emit37(struct stream *s,const struct active37 *a) {
    struct stream copy={0};
    Value obj={0};
    int rc=fetch24(a->name,&copy,&obj) || !same(field(obj,"id"),a->id) ||
        record24(s,a->name,a->end,1,field(obj,"data"),0);
    profile_free(copy.p);
    return rc;
}
static int pay37(const char *name,const char *slug,const char *tx,uint32_t end,const char *removed){
    sqlite3_stmt *q=NULL;
    int rc=503;
    if(prepare(&q,"SELECT coalesce(sum(amount),0) FROM (SELECT amount FROM increments WHERE slug=?1 "
        "UNION ALL SELECT amount FROM krypt_credits WHERE slug=?1 UNION ALL SELECT amount FROM krypt_deltas WHERE slug=?1)") ||
       sqlite3_bind_text(q,1,slug,-1,SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_ROW) goto done;
    if(sqlite3_column_int64(q,0)<1){rc=422;goto done;}
    sqlite3_finalize(q); q=NULL;
    if(prepare(&q,"INSERT INTO summoned37 VALUES(?,?,?,?)") ||
       sqlite3_bind_text(q,1,tx,-1,SQLITE_STATIC) || sqlite3_bind_text(q,2,name,-1,SQLITE_STATIC) ||
       sqlite3_bind_int64(q,3,end) || sqlite3_bind_text(q,4,removed,-1,SQLITE_STATIC) ||
       sqlite3_step(q)!=SQLITE_DONE) goto done;
    sqlite3_finalize(q); q=NULL;
    if(prepare(&q,"INSERT INTO krypt_deltas(tx,slug,amount) VALUES('key37:'||?,?,-1)") ||
       sqlite3_bind_text(q,1,tx,-1,SQLITE_STATIC) || sqlite3_bind_text(q,2,slug,-1,SQLITE_STATIC) ||
       sqlite3_step(q)!=SQLITE_DONE) goto done;
    rc=200;
done:
    sqlite3_finalize(q);
    return rc;
}
static int summon37(struct stream *s,Value req,time_t now) {
    char name[64],slug[72];
    struct changes ch={0};
    Value cost=field(req,"cost"),inc=field(cost,"inc_consumable"),row=first31(inc);
    ch.user=field(cost,"user_data");
    Value list=field(field(field(ch.user,"data"),"unlockTracker"),"items"),item=first31(list);
    int64_t n;
    if(!copy_text(field(req,"activatePortalName"),name,sizeof name) || !keyname37(name) ||
       !lookup24(name) || now>UINT32_MAX-86400) return 422;
    snprintf(slug,sizeof slug,"Portal%s",name);
    if(inc.count!=1 || list.count!=1 || !same(field(row,"item_slug"),slug) ||
       !same(field(item,"slug"),slug) || !same(field(item,"source_detail"),name) ||
       !same(field(item,"source"),"SUMMON_KEY_PORTAL") || !same(field(item,"itemType"),"SpendableItem") ||
       !integer(field(row,"inc_amount"),&n) || n!=-1 || !integer(field(item,"amount"),&n) || n!=-1 ||
       !copy_text(field(ch.user,"transaction_id"),ch.tx,sizeof ch.tx) ||
       strlen(ch.tx)!=32 || strspn(ch.tx,"0123456789ABCDEFabcdef")!=32) return 422;
    Cursor cur={cost.body,cost.end}; Value k,v;
    while(next_value(&cur,&k) && next_value(&cur,&v))
        if(!same(k,"user_data") && !same(k,"inc_consumable") && (v.tag!=0x50 || v.count)) return 422;
    struct active37 a={0};
    if(current37(&a,now)) return 503;
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT name,ends FROM summoned37 WHERE tx=?")) return 503;
    int rc=sqlite3_bind_text(q,1,ch.tx,-1,SQLITE_STATIC);
    if(rc==SQLITE_OK) rc=sqlite3_step(q);
    int replay=rc==SQLITE_ROW;
    if(replay && (!sqlite3_column_text(q,0) || strcmp(name,(const char*)sqlite3_column_text(q,0)) ||
       strcmp(a.name,name) || sqlite3_column_int64(q,1)!=a.end)) rc=SQLITE_CONSTRAINT;
    sqlite3_finalize(q);
    if(rc==SQLITE_CONSTRAINT) return 409;
    if(rc!=SQLITE_DONE && !replay) return 503;
    Value prev=field(req,"deactivatePortalId");
    int supplied=prev.tag && prev.tag!=1 && !same(prev,"");
    if(!replay && strcmp(a.name,name)) {
        if((a.end && !supplied) || (supplied && !same(prev,a.id))) return 409;
        uint32_t end=(uint32_t)now+86400;
        rc=pay37(name,slug,ch.tx,end,a.id);
        if(rc!=200) return rc;
        if(a.end){
            q=NULL;
            if(prepare(&q,"DELETE FROM portals WHERE name=?")) return 503;
            int failed=sqlite3_bind_text(q,1,a.name,-1,SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE;
            sqlite3_finalize(q);
            if(failed) return 503;
        }
        struct stream record={0};
        int failed=record24(&record,name,end,1,(Value){0},1) || save24(name,&record);
        profile_free(record.p);
        if(failed || current37(&a,now)) return 503;
    }
    if(header(s,0x60,2) || string(s,"body") || header(s,0x60,2) || string(s,"response") ||
       header(s,0x60,1+!!a.removed[0]) || string(s,"portalData") || emit37(s,&a) ||
       (a.removed[0] && (string(s,"deletedId") || string(s,a.removed))) ||
       event_prefix(s,&ch) || inventory26(s,0,&ch,1) || put(s,kore_end,sizeof kore_end)) return 503;
    return 200;
}
