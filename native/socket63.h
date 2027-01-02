/* Two open sockets on confirmed Level3 items. Each override occupies a nibble. */
struct sockets63 {int types; char ids[2][64];};
static int read63(const char *id,struct sockets63 *v) {
    *v=(struct sockets63){.types=17};
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT slot,type,source FROM sockets63 WHERE id=?")) return -1;
    int rc=sqlite3_bind_text(q,1,id,-1,SQLITE_STATIC);
    if(!rc) while((rc=sqlite3_step(q))==SQLITE_ROW){
        int slot=sqlite3_column_int(q,0),type=sqlite3_column_int(q,1);
        if(slot<0 || slot>1 || type<1 || type>5 || sqlite3_column_bytes(q,2)>=64) break;
        v->types+=(type-1)<<(4*slot);
        const char *src=(const char *)sqlite3_column_text(q,2);
        if(src) snprintf(v->ids[slot],64,"%s",src);
    }
    sqlite3_finalize(q);
    return rc!=SQLITE_DONE;
}
static const struct legacy67 {const char *id,*slug;int type;} legacy67[]={
#include "legacy67.inc"
};
#define LEGACY67 (sizeof legacy67/sizeof legacy67[0])
static int refs63(const char *id) {
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT count(*) FROM sockets63 WHERE source=?")) return -1;
    int n=-1;
    if(!sqlite3_bind_text(q,1,id,-1,SQLITE_STATIC) && sqlite3_step(q)==SQLITE_ROW) n=sqlite3_column_int(q,0);
    sqlite3_finalize(q);
    return n;
}

static int owned113(const char *id) {
    int refs=refs63(id);
    if(refs) return refs;
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT EXISTS(SELECT 1 FROM recovered69 WHERE source=?)")) return -1;
    int found=-1;
    if(!sqlite3_bind_text(q,1,id,-1,SQLITE_STATIC) && sqlite3_step(q)==SQLITE_ROW)
        found=sqlite3_column_int(q,0);
    sqlite3_finalize(q);
    return found;
}
