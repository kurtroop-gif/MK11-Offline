/* PS4 character stage zero. Called inside the existing BEGIN IMMEDIATE.
   Only accept the observed first-tier trade. No arbitrary inventory updates. */
static int cost31(Value cost,struct changes *changes){
    Value inc=field(cost,"inc_consumable"),row=first31(inc);
    changes->user=field(cost,"user_data");
    Value items=field(field(field(changes->user,"data"),"Summon"),"items");
    Value item=first31(items);
    int64_t delta,amount;
    if(cost.tag!=0x60 || inc.count!=1 || items.count!=1 ||
       !same(field(row,"item_slug"),"Exp_Koins") ||
       !same(field(item,"slug"),"Exp_Koins") ||
       !same(field(item,"source"),"UNLOCK_CHARACTER_PORTAL_STAGE") ||
       !same(field(item,"itemType"),"Currency") ||
       !integer(field(row,"inc_amount"),&delta) || delta!=-25000 ||
       !integer(field(item,"amount"),&amount) || amount!=delta ||
       !copy_text(field(changes->user,"transaction_id"),changes->tx,sizeof changes->tx) ||
       strlen(changes->tx)!=32 || strspn(changes->tx,"0123456789ABCDEFabcdef")!=32) return 0;
    Cursor c={cost.body,cost.end};
    Value k,v;
    while(next_value(&c,&k) && next_value(&c,&v))
        if(!same(k,"user_data") && !same(k,"inc_consumable") && (v.tag!=0x50 || v.count)) return 0;
    return 1;
}
/* Stage ownership is the idempotency key even after a new client transaction. */
static int debit31(const char *name,const char *tx,int paid){
    sqlite3_stmt *q=NULL;
    int result=503;
    if(sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS tower_payments31("
        "tx TEXT PRIMARY KEY COLLATE NOCASE,portal TEXT NOT NULL,stage INTEGER NOT NULL,"
        "UNIQUE(portal,stage))",NULL,NULL,NULL)!=SQLITE_OK) return 503;
    if(prepare(&q,"SELECT portal,stage FROM tower_payments31 WHERE tx=?") ||
       sqlite3_bind_text(q,1,tx,-1,SQLITE_STATIC)) goto done;
    int rc=sqlite3_step(q);
    if(rc==SQLITE_ROW){
        const char *saved=(const char *)sqlite3_column_text(q,0);
        result=paid && saved && !strcmp(name,saved) && !sqlite3_column_int(q,1)?200:409;
        goto done;
    }
    if(rc!=SQLITE_DONE) goto done;
    if(paid){ result=200; goto done; }
    sqlite3_finalize(q); q=NULL;
    if(prepare(&q,"SELECT coalesce(sum(n),0) FROM (SELECT amount n FROM increments WHERE slug='Exp_Koins' "
        "UNION ALL SELECT amount FROM krypt_credits WHERE slug='Exp_Koins' "
        "UNION ALL SELECT amount FROM krypt_deltas WHERE slug='Exp_Koins' "
        "UNION ALL SELECT -cost FROM krypt_purchases)") || sqlite3_step(q)!=SQLITE_ROW) goto done;
    if(sqlite3_column_int64(q,0)<25000){ result=422; goto done; }
    sqlite3_finalize(q); q=NULL;
    if(prepare(&q,"INSERT INTO tower_payments31(tx,portal,stage) VALUES(?,?,0)") ||
       sqlite3_bind_text(q,1,tx,-1,SQLITE_STATIC) || sqlite3_bind_text(q,2,name,-1,SQLITE_STATIC) ||
       sqlite3_step(q)!=SQLITE_DONE) goto done;
    sqlite3_finalize(q); q=NULL;
    if(prepare(&q,"INSERT INTO krypt_deltas(tx,slug,amount) VALUES('tower31:'||?,'Exp_Koins',-25000)") ||
       sqlite3_bind_text(q,1,tx,-1,SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE) goto done;
    result=200;
done:
    sqlite3_finalize(q);
    return result;
}
static int unlock31(struct stream *s,Value req){
    char id[264];
    int64_t index;
    struct changes changes={0};
    if(!copy_text(field(req,"portalId"),id,sizeof id) || strncmp(id,"offline-",8) ||
       !integer(field(req,"stageIndex"),&index)) return 400;
    const char *name=id+8;
    if(index!=0 || !lookup24(name) || !cost31(field(req,"cost"),&changes)) return 422;
    struct stream copy={0},updated={0};
    Value obj={0};
    int rc=503;
    if(fetch24(name,&copy,&obj)) goto done;
    Value stages=field(field(obj,"data"),"stages"),stage=first31(stages);
    Value event=first31(field(stage,"events")),paid=field(stage,"paid");
    char label[256];
    int64_t expiry;
    rc=422;
    if(stages.count!=6 || stage.tag!=0x60 || !same(field(obj,"id"),id) ||
       !integer(field(obj,"expire_time"),&expiry) || expiry ||
       !copy_text(field(event,"name"),label,sizeof label) || !strstr(label,"_Stage1_Tower1") ||
       (paid.tag && paid.tag!=2 && paid.tag!=3)) goto done;
    rc=debit31(name,changes.tx,paid.tag==3);
    if(rc!=200) goto done;
    rc=503;
    if(paid.tag!=3){
        if(select32(name,1)) goto done;
        if(put(&updated,obj.raw,stage.raw-obj.raw) || header(&updated,0x60,stage.count+!paid.tag) ||
           put(&updated,stage.body,(paid.tag?paid.raw:stage.end)-stage.body) ||
           (!paid.tag && string(&updated,"paid")) || put(&updated,"\3",1) ||
           put(&updated,paid.tag?paid.end:stage.end,obj.end-(paid.tag?paid.end:stage.end)) ||
           save24(name,&updated) || !decode(updated.p,updated.size,&obj)) goto done;
    }
    /* IncrementPortalVar_CALLBACK reads the record directly on success. */
    if(header(s,0x60,2) || string(s,"body") || header(s,0x60,2) || string(s,"response") ||
       purchase32(s,name,field(obj,"data"),changes.user) || event_prefix(s,&changes) ||
       inventory26(s,0,&changes,0) || put(s,kore_end,sizeof kore_end)) goto done;
    rc=200;
done:
    profile_free(copy.p);
    profile_free(updated.p);
    return rc;
}
