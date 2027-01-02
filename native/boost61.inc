static int preset24(const char *,Value *);
static int find61(const struct level61 *l,Value *item) {
    Value base;
    if(preset24(l->ch,&base)){
        Value items=field(base,"items"),v;
        EACH(v,items) if(same(field(v,"id"),l->id) && level61(v,0)==l){*item=v;return 1;}
    }
    Cursor cur={starter_rows,starter_rows+sizeof starter_rows};
    while(next_value(&cur,item))
        if(same(field(*item,"id"),l->id) && level61(*item,0)==l) return 1;
    return 0;
}
static int payload61(struct stream *s,Value item,const struct level61 *l,int64_t balance) {
    return header(s,0x60,1) || string(s,"items") || header(s,0x50,2) ||
        currency(s,"GearXPBoost",balance) || promoted61(s,item,l);
}
/* Caller keeps the profile transaction open until the entire response is sealed. */
static int apply61(struct stream *s,Value root,struct changes *out) {
    Value batch=field(root,"batch"),inc=field(batch,"inc_consumable"),updates=field(batch,"update_data");
    const char *empty[]={"add_game_item","create_instance","game_unlockables","lock_item","unlock_item"};
    if(root.count!=2 || batch.tag!=0x60 || batch.count!=8 || inc.tag!=0x50 || inc.count!=1 ||
       updates.tag!=0x50 || updates.count!=1) return 422;
    for(unsigned i=0;i<5;i++){
        Value a=field(batch,empty[i]);
        if(a.tag!=0x50 || a.count) return 422;
    }
    Value cost,update,item;
    Cursor a={inc.body,inc.end},b={updates.body,updates.end};
    int64_t amount;
    if(!next_value(&a,&cost) || !next_value(&b,&update) ||
       !same(field(cost,"item_slug"),"GearXPBoost") || !integer(field(cost,"inc_amount"),&amount) || amount!=-1 ||
       !copy_text(field(field(batch,"user_data"),"transaction_id"),out->tx,sizeof out->tx) ||
       strlen(out->tx)!=32 || strspn(out->tx,"0123456789ABCDEFabcdef")!=32) return 422;
    const struct level61 *l=NULL;
    for(unsigned i=0;i<COUNT61;i++) if(same(field(root,"target_hydra_id"),levels61[i].id)){l=levels61+i;break;}
    if(!l || !same(field(update,"hydra_id"),l->id) ||
       !same(field(field(update,"item_data"),"ItemDefinitionHandle"),l->third) || !find61(l,&item)) return 422;
    sqlite3_stmt *q=NULL;
    int status=503;
    if(prepare(&q,"SELECT id,handle FROM boosts61 WHERE id=?1 OR tx=?2 COLLATE NOCASE")) return 503;
    if(sqlite3_bind_text(q,1,l->id,-1,SQLITE_STATIC) || sqlite3_bind_text(q,2,out->tx,-1,SQLITE_STATIC)) goto done;
    int rc=sqlite3_step(q),fresh=rc==SQLITE_DONE;
    if(!fresh){
        if(rc!=SQLITE_ROW) goto done;
        if(strcmp((const char *)sqlite3_column_text(q,0),l->id) ||
           strcmp((const char *)sqlite3_column_text(q,1),l->third) || sqlite3_step(q)!=SQLITE_DONE){status=422;goto done;}
    }
    sqlite3_finalize(q);q=NULL;
    if(prepare(&q,"SELECT coalesce(sum(amount),0) FROM (SELECT amount FROM increments WHERE slug='GearXPBoost' "
       "UNION ALL SELECT amount FROM krypt_credits WHERE slug='GearXPBoost' "
       "UNION ALL SELECT amount FROM krypt_deltas WHERE slug='GearXPBoost')")) goto done;
    if(sqlite3_step(q)!=SQLITE_ROW) goto done;
    int64_t balance=sqlite3_column_int64(q,0);
    sqlite3_finalize(q);q=NULL;
    if(fresh){
        if(balance<1) return 422;
        if(prepare(&q,"INSERT INTO boosts61(id,handle,tx) VALUES(?,?,?)") ||
           sqlite3_bind_text(q,1,l->id,-1,SQLITE_STATIC) || sqlite3_bind_text(q,2,l->third,-1,SQLITE_STATIC) ||
           sqlite3_bind_text(q,3,out->tx,-1,SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE) goto done;
        sqlite3_finalize(q);q=NULL;
        if(prepare(&q,"INSERT INTO krypt_deltas(tx,slug,amount) VALUES('boost61:'||?,'GearXPBoost',-1)") ||
           sqlite3_bind_text(q,1,out->tx,-1,SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE) goto done;
        balance--;
    }
    if(load59()) goto done;
    if(header(s,0x60,2) || string(s,"body") || header(s,0x60,2) || string(s,"response") ||
       header(s,0x60,1) || string(s,"rewards") || payload61(s,item,l,balance) ||
       prefix41(s,out,1) || payload61(s,item,l,balance) || put(s,kore_end,sizeof kore_end)) goto done;
    status=0;
done:
    sqlite3_finalize(q);
    return status;
}
