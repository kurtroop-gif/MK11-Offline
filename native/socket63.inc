static int balance63(const char *slug,int64_t *n) {
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT coalesce(sum(amount),0) FROM (SELECT amount FROM increments WHERE slug=?1 "
       "UNION ALL SELECT amount FROM krypt_credits WHERE slug=?1 UNION ALL SELECT amount FROM krypt_deltas WHERE slug=?1 "
       "UNION ALL SELECT -cost FROM krypt_purchases WHERE ?1='Exp_Koins' "
       "UNION ALL SELECT hearts FROM krypt_purchases WHERE ?1='Exp_BrutalityHearts')")) return -1;
    int ok=!sqlite3_bind_text(q,1,slug,-1,SQLITE_STATIC) && sqlite3_step(q)==SQLITE_ROW;
    if(ok) *n=sqlite3_column_int64(q,0);
    sqlite3_finalize(q);
    return !ok;
}
struct source63 {char tx[192],slug[64],id[64];int pos,match;};
static int source63(const char *bound,Value root,Value cost,int type,struct source63 *src) {
    char id[192],instance[33];
    if(bound) snprintf(src->id,sizeof src->id,"%s",bound);
    if((!bound && !copy_text(field(root,"source_hydra_id"),src->id,sizeof src->id)) ||
       !copy_text(field(cost,"item_slug"),src->slug,sizeof src->slug)) return 422;
    const struct definition *def=definition(src->slug);
    if(!def || !same(field(field(cost,"item_data"),"ItemDefinitionHandle"),def->handle)) return 422;
    for(unsigned i=0;i<LEGACY67;i++){
        const struct legacy67 *c=legacy67+i;
        if(strcmp(c->id,src->id)) continue;
        if(strcmp(c->slug,src->slug) || c->type!=type || (!bound && owned113(src->id)!=1)) return 422;
        src->match=1;
        return 0;
    }
    static const struct {const char *slug;int type;} catalog[]={
#include "socket_types63.inc"
    };
    unsigned i=0;
    while(i<sizeof catalog/sizeof *catalog && strcmp(catalog[i].slug,src->slug)) i++;
    if(i==sizeof catalog/sizeof *catalog || catalog[i].type!=type) return 422;
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT tx,position,0 FROM krypt_gear WHERE slug=?1 UNION ALL "
        "SELECT tx,position,1 FROM match_gear WHERE slug=?1 AND data IS NULL")) return 503;
    int rc=sqlite3_bind_text(q,1,src->slug,-1,SQLITE_STATIC),status=503;
    if(!rc) while((rc=sqlite3_step(q))==SQLITE_ROW){
        const char *tx=(const char *)sqlite3_column_text(q,0);
        if(!tx || strlen(tx)>128) break;
        src->pos=sqlite3_column_int(q,1);
        src->match=sqlite3_column_int(q,2);
        if(src->match) snprintf(id,sizeof id,"match_%s_%d",tx,src->pos);
        else if(gear_ids(tx,src->pos,def,id,instance)) break;
        if(!strcmp(src->id,id)){
            snprintf(src->tx,sizeof src->tx,"%s",tx);
            status=0;break;
        }
    }
    sqlite3_finalize(q);
    return rc==SQLITE_DONE?422:status;
}
static int payload63(struct stream *s,Value item,const struct level61 *l,struct source63 *src,const char *money,int64_t balance) {
    if(header(s,0x60,1) || string(s,"items") || header(s,0x50,money && src->id[0]?3:2)) return -1;
    if(money && src->id[0]){
        if(currency(s,money,balance)) return -1;
        money=NULL;
    }
    if(money) return promoted61(s,item,l) || currency(s,money,balance);
    if(!src->match) return gear_row(s,src->tx,src->pos,src->slug) || promoted61(s,item,l);
    char instance[33];
    return instance59(src->id,instance) || header(s,0x60,6) || string(s,"id") || string(s,src->id) ||
        string(s,"item_slug") || string(s,src->slug) || string(s,"count") || number(s,1) ||
        string(s,"server_data") || header(s,0x60,2) || string(s,"name") || string(s,src->slug) ||
        string(s,"type_class") || string(s,"unlockable") || string(s,"user_data") ||
        header(s,0x60,1) || string(s,"LicenseId") || string(s,"") ||
        data59(s,definition(src->slug),src->id,instance,"") || promoted61(s,item,l);
}
/* The surrounding profile_batch transaction rolls back both the payment and the slot on failure. */
static int apply63(struct stream *s,Value root,struct changes *out,int install) {
    Value batch=field(root,"batch"),inc=field(batch,"inc_consumable"),updates=field(batch,"update_data");
    int64_t slot,amount,mask,balance=0;
    if(root.count!=(unsigned)(3+install) || batch.tag!=0x60 || batch.count!=8 ||
       inc.tag!=0x50 || inc.count!=1 || updates.tag!=0x50 || updates.count!=1 ||
       !integer(field(root,"target_slot_index"),&slot) || slot<0 || slot>1) return 422;
    const char *empty[]={"add_game_item","create_instance","game_unlockables","lock_item","unlock_item"};
    for(unsigned i=0;i<5;i++){
        Value v=field(batch,empty[i]);if(v.tag!=0x50 || v.count) return 422;
    }
    Value cost,update,item;
    Cursor a={inc.body,inc.end},b={updates.body,updates.end};
    if(!next_value(&a,&cost) || !next_value(&b,&update) || !integer(field(cost,"inc_amount"),&amount) ||
       !copy_text(field(field(batch,"user_data"),"transaction_id"),out->tx,sizeof out->tx) ||
       strlen(out->tx)!=32 || strspn(out->tx,"0123456789ABCDEFabcdef")!=32) return 422;
    Value data=field(update,"item_data"),items=field(data,"Items"),ids[2];
    Cursor list={items.body,items.end};
    if(!integer(field(data,"SocketOverrides"),&mask) || mask<0 || mask>255 ||
       items.tag!=0x50 || items.count!=2 || !next_value(&list,&ids[0]) || !next_value(&list,&ids[1])) return 422;
    if(load59()) return 503;
    const struct level61 *l=NULL;
    for(unsigned i=0;i<COUNT61;i++) if(unlocked61[i] && same(field(root,"target_hydra_id"),levels61[i].id)){l=levels61+i;break;}
    if(!l || !same(field(update,"hydra_id"),l->id) || !same(field(data,"ItemDefinitionHandle"),l->third) || !find61(l,&item)) return 422;
    struct sockets63 v;
    if(read63(l->id,&v)) return 503;
    int shift=4*(int)slot,type=(mask>>shift)&15;
    if(type<1 || type>5) return 422;
    const char *money=NULL;
    struct source63 src={0};
    if(install) {
        if(amount!=-1) return 422;
        int err=source63(NULL,root,cost,type,&src);
        if(err) return err;
        if(!same(ids[slot],src.id)) return 422;
    } else {
        money=type==5?"Exp_BrutalityHearts":"Exp_SoulFragments";
        if(amount!=(type==5?-50:-250) || !same(field(cost,"item_slug"),money) || !same(ids[slot],"")) return 422;
        if(balance63(money,&balance)) return 503;
    }
    sqlite3_stmt *q=NULL;
    int status=503;
    if(prepare(&q,"SELECT kind,raw FROM requests63 WHERE tx=?") || sqlite3_bind_text(q,1,out->tx,-1,SQLITE_STATIC)) goto done;
    int rc=sqlite3_step(q);
    if(rc==SQLITE_ROW){
        if(sqlite3_column_int(q,0)!=install || sqlite3_column_bytes(q,1)!=root.end-root.raw ||
           memcmp(sqlite3_column_blob(q,1),root.raw,root.end-root.raw)){status=422;goto done;}
    } else if(rc==SQLITE_DONE){
        sqlite3_finalize(q);q=NULL;
        if(((mask^v.types)&~(15<<shift)) || !same(ids[1-slot],v.ids[1-slot])) return 422;
        if(install && mask!=v.types) return 422;
        int changed=install?strcmp(v.ids[slot],src.id)!=0:mask!=v.types;
        if(changed){
            if(v.ids[slot][0]) return 422;
            if(install && refs63(src.id)!=0) return 422;
            if(!install){
                if(balance < -amount) return 422;
                if(prepare(&q,"INSERT INTO krypt_deltas(tx,slug,amount) VALUES('socket63:'||?,?,?)") ||
                  sqlite3_bind_text(q,1,out->tx,-1,SQLITE_STATIC) || sqlite3_bind_text(q,2,money,-1,SQLITE_STATIC) ||
                  sqlite3_bind_int64(q,3,amount) || sqlite3_step(q)!=SQLITE_DONE) goto done;
                balance+=amount;
                sqlite3_finalize(q);q=NULL;
            }
            if(prepare(&q,"INSERT INTO sockets63(id,slot,type,source) VALUES(?,?,?,?) "
                       "ON CONFLICT(id,slot) DO UPDATE SET type=excluded.type,source=excluded.source") ||
               sqlite3_bind_text(q,1,l->id,-1,SQLITE_STATIC) || sqlite3_bind_int(q,2,(int)slot) ||
               sqlite3_bind_int(q,3,type) || (install && sqlite3_bind_text(q,4,src.id,-1,SQLITE_STATIC)) ||
               sqlite3_step(q)!=SQLITE_DONE) goto done;
            sqlite3_finalize(q);q=NULL;
        }
        if(prepare(&q,"INSERT INTO requests63(tx,kind,raw) VALUES(?,?,?)") ||
           sqlite3_bind_text(q,1,out->tx,-1,SQLITE_STATIC) || sqlite3_bind_int(q,2,install) ||
           sqlite3_bind_blob(q,3,root.raw,(int)(root.end-root.raw),SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE) goto done;
    } else goto done;
    if(header(s,0x60,2) || string(s,"body") || header(s,0x60,2) || string(s,"response") ||
       header(s,0x60,1) || string(s,"rewards") || payload63(s,item,l,&src,money,balance) ||
       prefix41(s,out,1) || payload63(s,item,l,&src,money,balance) || put(s,kore_end,sizeof kore_end)) goto done;
    status=0;
done:
    sqlite3_finalize(q);
    return status;
}
