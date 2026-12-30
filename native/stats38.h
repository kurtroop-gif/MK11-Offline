/* Only complete, committed match snapshots. stats_packets also contains
   partial PUTs and deduplicates identical packets across sessions. */
static int snapshot38(Value root, unsigned values[7]) {
    static const char *const names[]={
        "data.game.sp.TOTAL_MATCHES",
        "data.game.sp.TOTAL_FATALITIES",
        "data.game.sp.TOTAL_MERCY_PERFORMED",
        "data.game.any.TOTAL_BRUTALITIES",
        "data.game.any.TOTAL_BRUTALITIES_NO_COUCH",
        "data.game.any.TOTAL_FATALITIES_NO_COUCH",
        "data.game.any.TOTAL_MERCY_PERFORMED_NO_COUCH"
    };
    Value ops=field(field(field(root,"userData"),"profileStats"),"operations"),op;
    if(ops.tag!=0x50) return 0;
    unsigned seen=0;
    EACH(op,ops) {
        if(op.tag!=0x50 || op.count!=3) continue;
        Cursor cur={op.body,op.end};
        Value set,key,val;
        if(!next_value(&cur,&set) || !same(set,"set") || !next_value(&cur,&key)) continue;
        for(unsigned i=0;i<7;i++) if(same(key,names[i])) {
            int64_t n;
            if((seen&(1u<<i)) || !next_value(&cur,&val) || !integer(val,&n) ||
               n<0 || n>2147483647) return 0;
            values[i]=(unsigned)n;
            seen|=1u<<i;
            break;
        }
    }
    return seen==127 && values[0]>0;
}
int totals38(uint32_t uid,unsigned total[7]) {
    sqlite3_stmt *q=NULL;
    if(!active19(uid) || prepare(&q,"SELECT raw FROM matches ORDER BY rowid")) return 0;
    unsigned last[7]={0},now[7];
    int rc;
    while((rc=sqlite3_step(q))==SQLITE_ROW) {
        Value root;
        if(!decode(sqlite3_column_blob(q,0),sqlite3_column_bytes(q,0),&root) ||
           !snapshot38(root,now)) continue;
        /* T37 restarted SP at one. A restored client instead continues from
           the accumulated count, even when the last T37 session was short. */
        int reset=now[0]==1 && last[0]>0;
        int resumed=total[0]>last[0] && now[0]>=total[0];
        for(int i=0;i<7;i++) {
            unsigned base=resumed?total[i]:reset?0:last[i];
            unsigned delta=now[i]>base?now[i]-base:0;
            if(delta>2147483647u-total[i]) { sqlite3_finalize(q); return 0; }
            total[i]+=delta;
            last[i]=now[i];
        }
    }
    sqlite3_finalize(q);
    return rc==SQLITE_DONE && total[0];
}
