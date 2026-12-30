/* Only the presentation list changes. Keep the original transaction and
   cumulative inventory masks for both the response and Kore event. */
static unsigned fragment39(Value item) {
    Value slug=field(item,"slug");
    if(!same(field(item,"itemType"),"GameUnlockableItem")) return 0;
    if(same(slug,"KeyElderGod1Unlock")) return 1;
    if(same(slug,"KeyElderGod2Unlock")) return 2;
    if(same(slug,"KeyElderGod3Unlock")) return 4;
    return 0;
}
static Value list39(Value user) {
    return field(field(field(user,"data"),"EndOfMatchKryptReward"),"items");
}
static unsigned prior39(const char *tx,unsigned wanted) {
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT m.raw FROM matches m WHERE m.tx<>? AND EXISTS "
        "(SELECT 1 FROM match_unlocks u WHERE u.tx=m.tx AND u.page=60) ORDER BY m.rowid")) return 0;
    unsigned seen=0;
    if(!sqlite3_bind_text(q,1,tx,-1,SQLITE_STATIC)) {
        while((seen&wanted)!=wanted && sqlite3_step(q)==SQLITE_ROW) {
            Value root,item;
            if(!decode(sqlite3_column_blob(q,0),sqlite3_column_bytes(q,0),&root)) continue;
            Value items=list39(field(field(root,"rewards"),"user_data"));
            if(items.tag==0x50) EACH(item,items) seen|=fragment39(item);
        }
    }
    sqlite3_finalize(q);
    return seen;
}
static int reward39(struct stream *s,const struct changes *changes) {
    Value user=changes->user,items=list39(user),item;
    unsigned wanted=0;
    if(changes->purchase==2 && items.tag==0x50)
        EACH(item,items) wanted|=fragment39(item);
    unsigned seen=wanted?prior39(changes->tx,wanted):0;
    if(!(seen&wanted)) return put(s,user.raw,user.end-user.raw);
    unsigned keep=0;
    EACH(item,items) if(!(seen&fragment39(item))) keep++;
    if(keep) {
        if(put(s,user.raw,items.raw-user.raw) || header(s,0x50,keep)) return -1;
        EACH(item,items) if(!(seen&fragment39(item)) && put(s,item.raw,item.end-item.raw)) return -1;
        return put(s,items.end,user.end-items.end);
    }
    /* Omit an empty category, just as in a normal match without a key. */
    Value data=field(user,"data"),key,value;
    if(put(s,user.raw,data.raw-user.raw) || header(s,0x60,data.count-1)) return -1;
    Cursor cur={data.body,data.end};
    while(next_value(&cur,&key) && next_value(&cur,&value))
        if(!same(key,"EndOfMatchKryptReward") && put(s,key.raw,value.end-key.raw)) return -1;
    return put(s,data.end,user.end-data.end);
}
