/* The PS4 unlock callback parses decimal page names and ORs 32-bit masks.
 * Only send pages backed by persisted grants, within the client's 0..112 range. */
enum { PAGES41=113 };
static int pages41(uint32_t *masks,const char *tx) {
    sqlite3_stmt *q=NULL;
    if(prepare(&q, "SELECT page,bit FROM (SELECT page,bit FROM krypt_unlocks UNION ALL SELECT page,bit FROM match_unlocks) "
                    "WHERE ?1 IS NULL OR page IN (SELECT page FROM match_unlocks WHERE tx=?1)")) return -1;
    if(tx && sqlite3_bind_text(q,1,tx,-1,SQLITE_STATIC)){sqlite3_finalize(q);return -1;}
    int rc,count=0;
    while((rc=sqlite3_step(q))==SQLITE_ROW) {
        sqlite3_int64 page=sqlite3_column_int64(q,0);
        uint32_t bit=(uint32_t)sqlite3_column_int64(q,1);
        if(page<0 || page>=PAGES41 || !bit) continue;
        if(!masks[page]) count++;
        masks[page]|=bit;
    }
    sqlite3_finalize(q);
    return rc==SQLITE_DONE?count:-1;
}
static int event41(struct stream *s,const uint32_t *masks,int count) {
    char account[12],key[12];
    snprintf(account,sizeof account,"%u",(unsigned)owner);
    if(header(s,0x60,3) || string(s,"account_id") || string(s,account) ||
       string(s,"event_template") || string(s,"game_unlockables_update_event") ||
       string(s,"payload") || header(s,0x60,1) || string(s,"PROGRESSION_DATA_MAP") ||
       header(s,0x60,(unsigned)count)) return -1;
    for(unsigned i=0;i<PAGES41;i++) if(masks[i]) {
        snprintf(key,sizeof key,"%u",i);
        if(string(s,key) || number(s,masks[i])) return -1;
    }
    return 0;
}
