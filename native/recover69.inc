/* Called in profile_batch's IMMEDIATE transaction. Save the source for exact retries. */
static int recover69(struct stream *s,Value root,struct changes *out) {
    Value batch=field(root,"batch"),inc=field(batch,"inc_consumable"),updates=field(batch,"update_data");
    int64_t slot,amount,mask,balance;
    if(root.tag!=0x60 || root.count!=3 || batch.tag!=0x60 || batch.count!=8 ||
       inc.tag!=0x50 || inc.count!=2 || updates.tag!=0x50 || updates.count!=1 ||
       !integer(field(root,"target_slot_index"),&slot) || slot<0 || slot>1) return 422;
    const char *empty[]={"add_game_item","create_instance","game_unlockables","lock_item","unlock_item"};
    for(unsigned i=0;i<5;i++){
        Value v=field(batch,empty[i]);
        if(v.tag!=0x50 || v.count) return 422;
    }
    Value cost,aug,update,item;
    Cursor a={inc.body,inc.end},b={updates.body,updates.end};
    if(!next_value(&a,&cost) || !next_value(&a,&aug) || !next_value(&b,&update) ||
       !same(field(cost,"item_slug"),"Exp_Koins") || !integer(field(cost,"inc_amount"),&amount) || amount!=-1000 ||
       !integer(field(aug,"inc_amount"),&amount) || amount!=1 ||
       !copy_text(field(field(batch,"user_data"),"transaction_id"),out->tx,sizeof out->tx) ||
       strlen(out->tx)!=32 || strspn(out->tx,"0123456789ABCDEFabcdef")!=32) return 422;
    Value data=field(update,"item_data"),items=field(data,"Items"),ids[2];
    Cursor list={items.body,items.end};
    if(!integer(field(data,"SocketOverrides"),&mask) || items.tag!=0x50 || items.count!=2 ||
       !next_value(&list,&ids[0]) || !next_value(&list,&ids[1]) || !same(ids[slot],"")) return 422;
    if(load59() || balance63("Exp_Koins",&balance)) return 503;
    const struct level61 *l=NULL;
    for(unsigned i=0;i<COUNT61;i++)
        if(unlocked61[i] && same(field(root,"target_hydra_id"),levels61[i].id)){l=levels61+i;break;}
    if(!l || !same(field(update,"hydra_id"),l->id) ||
       !same(field(data,"ItemDefinitionHandle"),l->third) || !find61(l,&item)) return 422;
    struct sockets63 v;
    if(read63(l->id,&v)) return 503;
    sqlite3_stmt *q=NULL;
    int status=503;
    if(prepare(&q,"SELECT kind,raw,source FROM requests63 LEFT JOIN recovered69 USING(tx) WHERE tx=?") ||
       sqlite3_bind_text(q,1,out->tx,-1,SQLITE_STATIC)) goto done;
    int rc=sqlite3_step(q);
    const char *id=v.ids[slot];
    if(rc==SQLITE_ROW){
        if(sqlite3_column_int(q,0)!=2 || sqlite3_column_bytes(q,1)!=root.end-root.raw ||
           memcmp(sqlite3_column_blob(q,1),root.raw,root.end-root.raw)){status=422;goto done;}
        id=(const char *)sqlite3_column_text(q,2);
        if(!id) goto done;
    } else if(rc==SQLITE_DONE){
        if(!id[0] || balance<1000 || mask!=v.types || !same(ids[1-slot],v.ids[1-slot])){status=422;goto done;}
    } else goto done;
    struct source63 src={0};
    int err=source63(id,root,aug,(mask>>(4*slot))&15,&src);
    if(err){status=err;goto done;}
    sqlite3_finalize(q);q=NULL;
    if(rc==SQLITE_DONE){
        if(prepare(&q,"UPDATE sockets63 SET source=NULL WHERE id=? AND slot=? AND source=?") ||
           sqlite3_bind_text(q,1,l->id,-1,SQLITE_STATIC) || sqlite3_bind_int(q,2,(int)slot) ||
           sqlite3_bind_text(q,3,src.id,-1,SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE ||
           sqlite3_changes(db)!=1) goto done;
        sqlite3_finalize(q);q=NULL;
        if(prepare(&q,"INSERT INTO krypt_deltas(tx,slug,amount) VALUES('recover69:'||?,'Exp_Koins',-1000)") ||
           sqlite3_bind_text(q,1,out->tx,-1,SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE) goto done;
        balance-=1000;
        sqlite3_finalize(q);q=NULL;
        if(prepare(&q,"INSERT INTO requests63(tx,kind,raw) VALUES(?,2,?)") ||
           sqlite3_bind_text(q,1,out->tx,-1,SQLITE_STATIC) ||
           sqlite3_bind_blob(q,2,root.raw,(int)(root.end-root.raw),SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE) goto done;
        sqlite3_finalize(q);q=NULL;
        if(prepare(&q,"INSERT INTO recovered69(tx,source) VALUES(?,?)") ||
           sqlite3_bind_text(q,1,out->tx,-1,SQLITE_STATIC) || sqlite3_bind_text(q,2,src.id,-1,SQLITE_STATIC) ||
           sqlite3_step(q)!=SQLITE_DONE) goto done;
        sqlite3_finalize(q);q=NULL;
    }
    if(header(s,0x60,2) || string(s,"body") || header(s,0x60,2) || string(s,"response") ||
       header(s,0x60,1) || string(s,"rewards") || payload63(s,item,l,&src,"Exp_Koins",balance) ||
       prefix41(s,out,1) || payload63(s,item,l,&src,"Exp_Koins",balance) || put(s,kore_end,sizeof kore_end)) goto done;
    status=0;
done:
    sqlite3_finalize(q);
    return status;
}
