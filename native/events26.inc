/* Persistent score index is private to Test24. */
static int scores24(void) {
    return sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS scores24(key TEXT PRIMARY KEY,score INTEGER,rank INTEGER)",NULL,NULL,NULL);
}
static int score_object24(struct stream *s,const char *key,int64_t score,int64_t rank) {
    char id[600];
    snprintf(id,sizeof id,"offline-%s",key);
    return header(s,0x60,3) || string(s,"id") || string(s,id) ||
        string(s,"unique_key") || string(s,key) || string(s,"data") ||
        header(s,0x60,2) || string(s,"score") || number(s,score) ||
        string(s,"completionRank") || number(s,rank);
}
static int persistent24(struct stream *s,Value keys) {
    sqlite3_stmt *q=NULL;
    struct count26 count;
    if(scores24() || prepare(&q,"SELECT key,score,rank FROM scores24 ORDER BY key") ||
       header(s,0x60,1) || string(s,"persistentData") || start26(s,&count,0x50)) {
        sqlite3_finalize(q); return -1;
    }

    int rc;
    while((rc=sqlite3_step(q))==SQLITE_ROW) {
        const char *key=(const char *)sqlite3_column_text(q,0);
        if(!key) break;
        if(keys.count) {
            int found=0;
            Value v;
            EACH(v,keys) if(same(v,key)) { found=1; break; }
            if(!found) continue;
        }
        if(score_object24(s,key,sqlite3_column_int64(q,1),sqlite3_column_int64(q,2))) break;
        if(bump26(s,&count)) break;
    }
    sqlite3_finalize(q);
    return rc!=SQLITE_DONE;
}
static int best24(const char *key,int64_t *score,int64_t *rank) {
    sqlite3_stmt *q=NULL;
    if(scores24() || prepare(&q,"INSERT INTO scores24 VALUES(?,?,?) ON CONFLICT(key) DO UPDATE SET "
        "score=excluded.score,rank=excluded.rank WHERE excluded.score>scores24.score")) return -1;
    int failed=sqlite3_bind_text(q,1,key,-1,SQLITE_STATIC) || sqlite3_bind_int64(q,2,*score) ||
        sqlite3_bind_int64(q,3,*rank) || sqlite3_step(q)!=SQLITE_DONE;
    sqlite3_finalize(q);
    if(failed || prepare(&q,"SELECT score,rank FROM scores24 WHERE key=?")) return -1;
    failed=sqlite3_bind_text(q,1,key,-1,SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_ROW;
    if(!failed) {
        *score=sqlite3_column_int64(q,0);
        *rank=sqlite3_column_int64(q,1);
    }
    sqlite3_finalize(q);
    return failed;
}
static int event24(struct stream *s,Value req,time_t now) {
    char name[256],event[256],key[560];
    Value extra=field(req,"extraData"),batch=field(extra,"unlocks");
    int64_t score,rank=0,index=0,stage=-1;
    if(!copy_text(field(req,"portalName"),name,sizeof name) ||
       !copy_text(field(req,"eventName"),event,sizeof event) ||
       !integer(field(extra,"score"),&score) ||
       (field(extra,"completionRank").tag && !integer(field(extra,"completionRank"),&rank)) ||
       (field(req,"eventIndex").tag && !integer(field(req,"eventIndex"),&index)) ||
       (field(req,"stage").tag && !integer(field(req,"stage"),&stage))) return 400;
    if(field(req,"commands").count) return 422;
    struct stream old={0},record={0},packet={0};
    Value obj={0},target={0},st,ev,root;
    int rc=503;
    sqlite3_stmt *q=NULL;
    if(fetch24(name,&old,&obj)) goto done;
    int64_t expiry=0;
    rc=422;
    if(!obj.tag || (integer(field(obj,"expire_time"),&expiry) && expiry && expiry<=now)) goto done;
    Value stages=field(field(obj,"data"),"stages");
    int i=0,hit=-1;
    rc=400;
    EACH(st,stages) {
        int j=0;
        Value events=field(st,"events");
        EACH(ev,events) {
            if((stage==-1 || stage==i) && index==j && same(field(ev,"name"),event)) {
                if(hit!=-1) goto done;
                hit=i;
                target=field(ev,"data");
            }
            j++;
        }
        i++;
    }
    if(hit<0 || target.tag!=0x60) goto done;
    snprintf(key,sizeof key,"P%s_%d_%s",name,hit,event);
    struct changes changes={.purchase=2,.portal70=1};
    if(batch.count) {
        rc=503;
        if(header(&packet,0x60,1) || string(&packet,"rewards") ||
           put(&packet,batch.raw,batch.end-batch.raw) || !decode(packet.p,packet.size,&root)) goto done;
        rc=match_apply24(root,&changes,1);
        if(rc) goto done;
        rc=503;
        if(prepare(&q,"INSERT INTO portal_updates VALUES(?,?) ON CONFLICT(tx) DO UPDATE "
            "SET request=excluded.request WHERE request=excluded.request") ||
           sqlite3_bind_text(q,1,changes.tx,-1,SQLITE_STATIC) ||
           sqlite3_bind_blob(q,2,req.raw,(int)(req.end-req.raw),SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE) goto done;
        sqlite3_finalize(q); q=NULL;
        if(!sqlite3_changes(db)) { rc=422; goto done; }
    }
    rc=503;
    if(best24(key,&score,&rank)) goto done;
    unsigned other=target.count-!!field(target,"score").tag-!!field(target,"completionRank").tag;
    if(put(&record,obj.raw,target.raw-obj.raw) || header(&record,0x60,other+2)) goto done;
    Cursor cur={target.body,target.end};
    Value k,v;
    while(next_value(&cur,&k) && next_value(&cur,&v))
        if(!same(k,"score") && !same(k,"completionRank") && put(&record,k.raw,v.end-k.raw)) goto done;
    if(string(&record,"score") || number(&record,score) || string(&record,"completionRank") ||
       number(&record,rank) || put(&record,target.end,obj.end-target.end) || complete59(&record) || save24(name,&record)) goto done;
    /* Keep the persisted score record in DB format. Encode paid flags for the response. */
    Value saved33;
    if(!decode(record.p,record.size,&saved33)) goto done;
    Value data33=field(saved33,"data");
    if(keyname37(name) || paid32(field(data33,"stages"))){
        struct stream wire33={0};
        if(record24(&wire33,name,keyname37(name)?expiry:0,1,data33,0)){ profile_free(wire33.p); goto done; }
        profile_free(record.p);
        record=wire33;
    }
    Value wire70;
    if(!decode(record.p,record.size,&wire70) || wire70.tag!=0x60) goto done;
    if(batch.count) {
        struct completion26 ev={wire70,key,score,rank};
        if(result(s,&changes,&ev)) goto done;
    } else if(put(s,kore_start,sizeof kore_start) || header(s,0x60,fields70(wire70)+1) ||
              portal_fields70(s,wire70) || string(s,"persistentData") ||
              score_object24(s,key,score,rank) || put(s,kore_end,sizeof kore_end)) goto done;
    rc=200;
done:
    sqlite3_finalize(q);
    profile_free(old.p); profile_free(record.p); profile_free(packet.p);
    return rc;
}
