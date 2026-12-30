/* One SQLite connection, one poll thread. Concurrent downloads share a
 * snapshot. The HTTP dispatcher queues other profile operations until the
 * last cursor closes, including on disconnect or shutdown. */
#include "krypt_stream.h"

struct krypt_part { const unsigned char *p; size_t n; };
struct krypt_reader {
    sqlite3_stmt *rows;
    struct krypt_part part[3];
    unsigned char header[5];
    unsigned index, count;
    size_t remaining;
    int kore, done;
};
static unsigned readers;
int krypt_busy(void) { return readers!=0; }

static struct krypt_part krypt_header(unsigned char *b,unsigned tag,unsigned n) {
    unsigned width=n<256?1:n<65536?2:4;
    b[0]=(unsigned char)(tag+(width==4?2:width-1));
    for(unsigned i=width;i;i--) { b[i]=(unsigned char)n; n>>=8; }
    return (struct krypt_part){b,1+width};
}

void krypt_end(struct krypt_reader **reader) {
    struct krypt_reader *r=*reader;
    if(!r) return;
    *reader=NULL;
    sqlite3_finalize(r->rows);
    sqlite3_free(r);
    if(!--readers) {
        /* Read-only transaction. Never leave a lock on a parked profile. */
        if(sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL)!=SQLITE_OK) profile_close();
        reap23();
    }
}

#define KRYPT_CONST(x) ((struct krypt_part){(x),sizeof(x)})
struct krypt_reader *krypt_begin(uint32_t uid,int kore,size_t *length) {
    if(!active19(uid)) return NULL;
    struct krypt_reader *r=sqlite3_malloc(sizeof *r);
    if(!r) return NULL;
    memset(r,0,sizeof *r);
    if(!readers && sqlite3_exec(db,"BEGIN",NULL,NULL,NULL)!=SQLITE_OK) {
        sqlite3_free(r);
        return NULL;
    }
    readers++;
    r->kore=kore;
    sqlite3_stmt *q=NULL;
    /* Count encoded bytes, not UTF-8 characters. length(blob) needs no
     * materialization of the entire raw column. */
    if(prepare(&q,"SELECT count(*),coalesce(sum(n+m+CASE WHEN n<256 THEN 2 "
                  "WHEN n<65536 THEN 3 ELSE 5 END),0),coalesce(min(n>0 AND m>0),1) "
                  "FROM (SELECT length(CAST(name AS BLOB)) n,length(raw) m FROM records)") ||
       sqlite3_step(q)!=SQLITE_ROW) goto fail;
    sqlite3_int64 count=sqlite3_column_int64(q,0), bytes=sqlite3_column_int64(q,1);
    if(count<0 || count>UINT32_MAX || bytes<0 || bytes>UINT32_MAX ||
       !sqlite3_column_int(q,2)) goto fail;
    sqlite3_finalize(q); q=NULL;
    if(kore) r->part[r->count++]=KRYPT_CONST(kore_start);
    if(count) {
        r->part[r->count++]=KRYPT_CONST(island_prefix);
        r->part[r->count++]=krypt_header(r->header,0x60,(unsigned)count);
        if(prepare(&r->rows,"SELECT name,raw FROM records ORDER BY name")) goto fail;
    } else r->part[r->count++]=KRYPT_CONST(empty_island);
    for(unsigned i=0;i<r->count;i++) bytes+=(sqlite3_int64)r->part[i].n;
    if(kore) bytes+=sizeof kore_end;
    if(bytes>UINT32_MAX) goto fail;
    r->remaining=*length=(size_t)bytes;
    return r;
fail:
    sqlite3_finalize(q);
    krypt_end(&r);
    return NULL;
}

/* Column pointers stay valid until the next sqlite3_step. Drain all
 * three parts of a row before advancing, even across short socket sends. */
static int krypt_next(struct krypt_reader *r) {
    r->index=r->count=0;
    if(r->rows) {
        int rc=sqlite3_step(r->rows);
        if(rc==SQLITE_ROW) {
            const unsigned char *key=sqlite3_column_text(r->rows,0);
            int n=sqlite3_column_bytes(r->rows,0);
            const void *raw=sqlite3_column_blob(r->rows,1);
            int m=sqlite3_column_bytes(r->rows,1);
            if(!key || !raw || n<=0 || m<=0) return -1;
            r->part[0]=krypt_header(r->header,0x30,(unsigned)n);
            r->part[1]=(struct krypt_part){key,(size_t)n};
            r->part[2]=(struct krypt_part){raw,(size_t)m};
            r->count=3;
            return 0;
        }
        if(rc!=SQLITE_DONE) return -1;
        sqlite3_finalize(r->rows); r->rows=NULL;
    }
    r->done=1;
    if(r->kore) r->part[r->count++]=KRYPT_CONST(kore_end);
    return 0;
}
#undef KRYPT_CONST

int krypt_read(struct krypt_reader *r,void *dst,size_t capacity,size_t *used) {
    unsigned char *out=dst;
    *used=0;
    while(*used<capacity) {
        if(r->index==r->count) {
            if(r->done) break;
            if(krypt_next(r)) return -1;
            if(!r->count) break;
        }
        struct krypt_part *p=&r->part[r->index];
        size_t n=capacity-*used;
        if(n>p->n) n=p->n;
        if(n>r->remaining) return -1;
        memcpy(out+*used,p->p,n);
        *used+=n;
        r->remaining-=n;
        p->p+=n;
        p->n-=n;
        if(!p->n) r->index++;
    }
    if(r->done && r->index==r->count && r->remaining) return -1;
    if(!r->remaining) pending40=owner;
    return r->remaining?0:1;
}
