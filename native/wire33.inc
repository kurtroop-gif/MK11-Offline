/* Selected character tower is private to each profile. Derive the initial
 * selection from the last confirmed purchase, never from the GET payload. */
static int select32(const char *name,int force){
    sqlite3_stmt *q=NULL;
    if(sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS active32(slot INTEGER PRIMARY KEY CHECK(slot=1),"
        "portal TEXT NOT NULL,revision INTEGER NOT NULL)",NULL,NULL,NULL)!=SQLITE_OK) return -1;
    const char *sql=force?
        "INSERT INTO active32 VALUES(1,?,1) ON CONFLICT(slot) DO UPDATE SET portal=excluded.portal,"
        "revision=revision+1 WHERE portal!=excluded.portal":
        "INSERT OR IGNORE INTO active32 SELECT 1,portal,1 FROM tower_payments31 WHERE stage=0 ORDER BY rowid DESC LIMIT 1";
    int failed=prepare(&q,sql) || (force && sqlite3_bind_text(q,1,name,-1,SQLITE_STATIC)) ||
        sqlite3_step(q)!=SQLITE_DONE;
    sqlite3_finalize(q);
    return failed?-1:0;
}
static int selection32(char *name,size_t n,int64_t *revision){
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT portal,revision FROM active32 WHERE slot=1")) return -1;
    int rc=sqlite3_step(q);
    if(rc==SQLITE_ROW){
        const char *value=(const char *)sqlite3_column_text(q,0);
        if(!value || strlen(value)>=n) rc=SQLITE_ERROR;
        else {
            memcpy(name,value,strlen(value)+1);
            *revision=sqlite3_column_int64(q,1);
        }
    }
    sqlite3_finalize(q);
    return rc==SQLITE_ROW?0:-1;
}
static int paid32(Value stages){
    return stages.count==6 && field(first31(stages),"paid").tag==3;
}
/* Wire-only metadata. Keep all original stages, event scores and rewards. */
static int stages32(struct stream *s,const char *name,Value stages){
    char active[256];
    int64_t revision;
    if(select32(NULL,0) || selection32(active,sizeof active,&revision)) return -1;
    Value first=first31(stages);
    Value paid=field(first,"paid");
    int counter=!!field(first,"updateCounter").tag;
    int selected=!strcmp(active,name);
    if(paid.tag!=3 || header(s,0x50,stages.count) || header(s,0x60,first.count+!counter) ||
       put(s,first.body,paid.raw-first.body) || put(s,"\x02",1) ||
       (paid.end<first.end && put(s,paid.end,first.end-paid.end)) ||
       (!counter && (string(s,"updateCounter") || number(s,1))) ||
       put(s,first.end,stages.end-first.end) || string(s,"version") || number(s,revision) ||
       string(s,"isActive") || put(s,selected?"\x02":"\x03",1)) return -1;

    return 0;
}
