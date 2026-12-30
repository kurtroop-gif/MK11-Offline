/* Only the Hydra worker reads SQLite. The premium menu sees one atomic
   snapshot of the spendable IDs for its last successful catalogue. */
static unsigned sold34;
int bought34(uint32_t id) {
    static const unsigned ids[]={1200,1213,1202,1204,1211,1212,1210,302,0,702};
    for(unsigned i=0;i<10;i++)
        if(ids[i]==id) return (__atomic_load_n(&sold34,__ATOMIC_ACQUIRE)>>i)&1;
    return 0;
}
void commit34(unsigned mask) {
    __atomic_fetch_or(&sold34,mask,__ATOMIC_RELEASE);
}
int receipt34(sqlite3 *db,uint32_t day,int slot,const char *slug) {
    sqlite3_stmt *q=NULL;
    if(sqlite3_prepare_v2(db,"INSERT INTO shop34(day,slot,slug) VALUES(?,?,?)",-1,&q,NULL)!=SQLITE_OK)
        return 0;
    int ok=sqlite3_bind_int(q,1,day)==SQLITE_OK && sqlite3_bind_int(q,2,slot)==SQLITE_OK &&
        sqlite3_bind_text(q,3,slug,-1,SQLITE_STATIC)==SQLITE_OK && sqlite3_step(q)==SQLITE_DONE;
    sqlite3_finalize(q);
    return ok;
}
static int receipts34(sqlite3 *db,uint32_t day,struct selection items[10]) {
    static const char schema34[]="CREATE TABLE IF NOT EXISTS shop34(day INTEGER,slot INTEGER,"
        "slug TEXT NOT NULL,PRIMARY KEY(day,slot),UNIQUE(day,slug))";
    sqlite3_stmt *q=NULL;
    if(sqlite3_exec(db,schema34,NULL,NULL,NULL)!=SQLITE_OK ||
       sqlite3_prepare_v2(db,"SELECT slot,slug FROM shop34 WHERE day=?",-1,&q,NULL)!=SQLITE_OK) return -1;
    int rc=sqlite3_bind_int(q,1,day);
    if(rc==SQLITE_OK) while((rc=sqlite3_step(q))==SQLITE_ROW) {
        unsigned i=(unsigned)sqlite3_column_int(q,0);
        const char *slug=(const char *)sqlite3_column_text(q,1);
        if(i>=10 || !slug) break;
        if(strlen(slug)==32) {
            if(i>=8) break;
            unsigned g=((day*8+i)%CHARACTERS)*4+((i&1)?1+(day+i/2)%3:0);
            unsigned j=offsets[g];
            while(j<offsets[g+1] && strcmp(equipment[j].slug,slug)) ++j;
            if(j==offsets[g+1]) break;
            items[i]=(struct selection){10,equipment+j,1};
        } else {
            if(items[i].item || strcmp(extra_names[items[i].form],slug)) break;
            items[i].sold=1;
        }
    }
    sqlite3_finalize(q);
    return rc==SQLITE_DONE?0:-1;
}
