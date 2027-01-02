#include "profile.h"
#include "transactions.h"
#include "gear.h"
#include <time.h>
#include "schema.h"
#include <sqlite3.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>

#ifdef __ORBIS__
#define ROOT "/data/mk11_offline/stable"
#else
#define ROOT "native-test-store"
#endif
#define PROFILES ROOT "/profiles"
#define LOCK17_ADAPTER_ONLY
#include "lock_stable.h"
static sqlite3 *db;
static int match_id79(const char *tx,int pos,const struct definition *def,char id[192]) {
    if(!tx || pos<0) return -1;
    if(def && def->shortened) {
        char instance[33];
        return gear_ids(tx,pos,def,id,instance);
    }
    int n=snprintf(id,192,"match_%s_%d",tx,pos);
    return n<0 || n>=192;
}
static uint32_t owner, pending40;
static uint32_t parked;
int active19(uint32_t uid) { return uid && db && owner==uid; }
void logout19(uint32_t uid) {
    if (!active19(uid)) return;
    if (!sqlite3_get_autocommit(db)) { profile_close(); return; }
    pending40=0; parked=owner;
    owner=0;
    probe_log("PROFILE logged out\n");
}
enum { LIMIT=2097152 };
/* Private copy of SQLite. No fallback to game malloc on exhaustion. */
static _Alignas(16) unsigned char arena[3*LIMIT];
int profile_init(void) {
    if(mkdir(ROOT,0700)!=0 && errno!=EEXIST) return -1;
    int dirfd=open(ROOT,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(dirfd<0) return -1;
    struct stat dirinfo;
    int valid=fstat(dirfd,&dirinfo)==0 && S_ISDIR(dirinfo.st_mode);
    if(close(dirfd) || !valid) return -1;
    if(sqlite3_config(SQLITE_CONFIG_HEAP,arena,(int)sizeof arena,32)!=SQLITE_OK) return -1;
    return sqlite3_initialize()==SQLITE_OK?0:-1;
}
void profile_shutdown(void) {
    profile_close();
    sqlite3_shutdown();
}

/* The console rejected lstat in Test07. Fail on links and keep errors. */
static int checked_stat(const char *name,struct stat *st) {
    int fd=open(name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if (fd<0) return -1;
    int rc=fstat(fd,st),err=errno;
    close(fd);
    errno=err;
    return rc;
}
static int report(const char *stage,const char *op,int err,int rc) {
    (void)stage; (void)op; (void)err; (void)rc;
    return -1;
}
#include "identity113.h"
static int folder(const char *path,const char *stage) {
    if(mkdir(path,0700)<0 && errno!=EEXIST) return report(stage,"mkdir",errno,-1);
    struct stat st;
    if(checked_stat(path,&st)) return report(stage,"checked_stat",errno,-1);
    return S_ISDIR(st.st_mode)?0:report(stage,"not_directory",0,-1);
}
void profile_close(void) {
    if(db && sqlite3_close(db)!=SQLITE_OK) {
        owner=parked=0;
        probe_log("FD23 close busy\n");
        return;
    }
    db=NULL;
    reap23();
    parked=0;
    pending40=0; owner=0;
}
static int prepare(sqlite3_stmt **s,const char *sql) {
    return sqlite3_prepare_v2(db,sql,-1,s,NULL)==SQLITE_OK?0:-1;
}
#include "access76.h"
int profile_open(uint32_t uid) {
    if (!uid) return -1;
    if (uid==owner && db) return 0;
    if (db && parked==uid && !owner) {
        owner=uid;
        parked=0;
        probe_log("PROFILE resumed\n");
        return 0;
    }
    profile_close();
    if(db) return -1;
    if (folder(ROOT,"root") || folder(PROFILES,"profiles")) return -1;
    char dir[160],path[192];
    snprintf(dir,sizeof dir,PROFILES "/%08x",(unsigned)uid);
    if(folder(dir,"user")) return -1;
    snprintf(path,sizeof path,"%s/profile.db",dir);
    struct stat st;
    if(checked_stat(path,&st)==0) {
        if(!S_ISREG(st.st_mode)) return report("file","not_regular",0,-1);
#ifdef __ORBIS__
        /* Test15/21: this ABI reports zero links even on a live file.
           Keep O_NOFOLLOW and SQLite VFS identity checks on every reopen. */
        if(st.st_nlink>1 || !st.st_ino || !st.st_dev) return -1;
#else
        if(st.st_nlink!=1) return report("file","links",0,(int)st.st_nlink);
#endif
     } else {
        if(errno!=ENOENT) return report("file","checked_stat",errno,-1);
        int fd=open(path,O_CREAT|O_EXCL|O_RDWR|O_NOFOLLOW,0600);
        if(fd<0) return report("file","exclusive_create",errno,-1);
        if(close(fd)!=0) return report("file","close",errno,-1);
    }
    readable76(ROOT,1); readable76(PROFILES,1); readable76(dir,1); readable76(path,0);
    sqlite3_vfs *v=sqlite3_vfs_find(NULL);
    if(!v || v->iVersion<3 || !v->xSetSystemCall) return report("vfs","unsupported",0,-1);
    int rc=v->xSetSystemCall(v,"stat",(sqlite3_syscall_ptr)stat23);
    if(rc!=SQLITE_OK) return report("vfs","stat",errno,rc);
    rc=v->xSetSystemCall(v,"lstat",(sqlite3_syscall_ptr)lstat23);
    if(rc!=SQLITE_OK) return report("vfs","lstat",errno,rc);
    rc=v->xSetSystemCall(v,"fcntl",(sqlite3_syscall_ptr)sqlite_fcntl17);
    if(rc!=SQLITE_OK) return report("vfs","fcntl",errno,rc);
    const char *stage="open";
    rc=sqlite3_open_v2(path,&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOFOLLOW,NULL);
    if(rc!=SQLITE_OK) goto fail;
    sqlite3_limit(db,SQLITE_LIMIT_LENGTH,1048576);
    stage="pragma";
    if(sqlite3_exec(db,"PRAGMA trusted_schema=OFF; PRAGMA cache_size=-128;",NULL,NULL,NULL)!=SQLITE_OK) goto fail;
    sqlite3_stmt *q=NULL;
    stage="master";
    if(prepare(&q,"SELECT count(*) FROM sqlite_master")) goto fail;
    int row=sqlite3_step(q);
    if(row!=SQLITE_ROW) report("master","step",errno,row);
    int empty=row==SQLITE_ROW && sqlite3_column_int(q,0)==0;
    sqlite3_finalize(q);
    stage="schema";
    if(empty && sqlite3_exec(db,schema,NULL,NULL,NULL)!=SQLITE_OK) goto fail;
    stage="records";
    if(sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS sockets63(id TEXT NOT NULL,slot INTEGER NOT NULL,type INTEGER NOT NULL,"
        "source TEXT UNIQUE,PRIMARY KEY(id,slot));"
        "CREATE TABLE IF NOT EXISTS requests63(tx TEXT PRIMARY KEY COLLATE NOCASE,kind INTEGER NOT NULL,raw BLOB NOT NULL);"
        "CREATE TABLE IF NOT EXISTS recovered69(tx TEXT PRIMARY KEY COLLATE NOCASE,source TEXT NOT NULL)",
        NULL,NULL,NULL)!=SQLITE_OK) goto fail;
    if(sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS boosts61(id TEXT NOT NULL PRIMARY KEY,handle TEXT NOT NULL,tx TEXT NOT NULL UNIQUE COLLATE NOCASE)",NULL,NULL,NULL)!=SQLITE_OK) goto fail;
    if(sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS dlc46(slug TEXT PRIMARY KEY,license TEXT NOT NULL)",NULL,NULL,NULL)!=SQLITE_OK) goto fail;
    if(prepare(&q,"SELECT name,raw FROM records LIMIT 0")) goto fail;
    sqlite3_finalize(q);
    owner=uid;
    probe_log("PROFILE ready\n");
    return 0;
fail:
    report(stage,"SQLite",errno,rc==SQLITE_OK && db?sqlite3_errcode(db):rc);
    profile_close();
    return -1;
}
struct stream { unsigned char *p; size_t size,capacity; struct response26 *out; };
#include "response26.inc"
static int put(struct stream *s,const void *bytes,size_t n) {
    if(s->out) {
        if(append26(s->out,bytes,n)) return -1;
        s->size+=n;
        return 0;
    }
    if (!bytes || n>LIMIT-s->size) return -1;
    if(s->size+n>s->capacity) {
        size_t cap=s->capacity?s->capacity:256;
        while(cap<s->size+n) cap*=2;
        unsigned char *p=sqlite3_realloc(s->p,(int)cap);
        if(!p) return -1;
        s->p=p;
        s->capacity=cap;
    }
    memcpy(s->p+s->size,bytes,n);
    s->size+=n;
    return 0;
}
static int header(struct stream *s,int tag,unsigned n) {
    unsigned char b[5];
    int width=n<256?1:n<65536?2:4;
    b[0]=(unsigned char)(tag+(width==4?2:width-1));
    for(int i=width;i;i--){ b[i]=(unsigned char)n; n>>=8; }
    return put(s,b,(size_t)width+1);
}
void profile_free(void *data) { sqlite3_free(data); }
#include "krypt_stream.inc"
#include "shop.h"
int profile_shop(uint32_t uid,uint32_t day,int kore,unsigned char **data,size_t *len,struct response26 *output) {
    if (!db || !uid || uid!=owner) return -1;
    /* Ten fixed catalogue entries fit into a single network block. */
    unsigned char block[8192];
    int n=shop_body(db,day,block,sizeof block);
    struct stream s={.out=output};
    if(n<0 || (kore && put(&s,kore_start,sizeof kore_start)) || put(&s,block,(size_t)n) ||
       (kore && put(&s,kore_end,sizeof kore_end)) || seal26(&s)) return -1;
    *data=NULL; *len=s.size; return 0;
}

struct fixed { const char *path; const unsigned char *data; size_t length; };
#include "defaults.h"
int profile_route(const char *path) {
    for(size_t i=0;i<sizeof defaults/sizeof defaults[0];i++)
        if(!strcmp(path,defaults[i].path)) return (int)i;
    return -1;
}
extern int custom24(uint32_t,int,int,const void *,size_t,unsigned char **,size_t *,struct response26 *);
int profile_default(uint32_t uid,int index,int kore,unsigned char **data,size_t *len,struct response26 *output) {
    if(!db || !uid || uid!=owner || index<0 || (size_t)index>=sizeof defaults/sizeof defaults[0]) return -1;
    if(!strncmp(defaults[index].path,"/ssc/invoke/inventory_create_initial_inventory?character_key=",61) &&
       strlen(defaults[index].path)==64) {
        unsigned char req[]={96,1,48,13,99,104,97,114,97,99,116,101,114,95,107,101,121,48,3,88,88,88};
        memcpy(req+sizeof req-3,defaults[index].path+61,3);
        return custom24(uid,0,kore,req,sizeof req,data,len,output)==200?0:-1;
    }
    struct stream s={.out=output};
    if((kore && put(&s,kore_start,sizeof kore_start)) ||
       static26(output,defaults[index].data,defaults[index].length) ||
       (kore && put(&s,kore_end,sizeof kore_end)) || seal26(&s)) return -1;
    *data=NULL; *len=s.size; return 0;
}
static int string(struct stream *s,const char *text) {
    size_t n=strlen(text);
    return n>LIMIT || header(s,0x30,(unsigned)n) || put(s,text,n);
}
/* Temporary single-record maps still use their in-memory count byte.
 * Output maps carry a deferred AG header independent of file offsets. */
struct count26 { struct fragment26 *part; size_t offset; unsigned tag,n; };
static int start26(struct stream *s,struct count26 *m,unsigned tag) {
    *m=(struct count26){.tag=tag,.offset=s->size+1};
    if(!s->out) return header(s,tag,0);
    m->part=reserve26(s->out);
    return tag26(m->part,tag,0);
}
static int bump26(struct stream *s,struct count26 *m) {
    if(m->part) return tag26(m->part,m->tag,++m->n);
    if(m->n==255) return -1;
    s->p[m->offset]=(unsigned char)++m->n;
    return 0;
}
static int number(struct stream *s,sqlite3_int64 num) {
    unsigned char b[9];
    int n=num<0 || num>UINT32_MAX?8:num>65535?4:num>255?2:1;
    b[0]=(unsigned char)(n==8?0x16:n==4?0x15:n==2?0x13:0x11);
    for(int i=n;i>0;i--) { b[i]=(unsigned char)num; num>>=8; }
    return put(s,b,(size_t)n+1);
}
static int currency(struct stream *s,const char *slug,sqlite3_int64 count) {
    char id[264];
    if(!slug || strlen(slug)>256 || count<0 || count>INT32_MAX) return -1;
    snprintf(id,sizeof id,"local_%s",slug);
    return header(s,0x60,5) || string(s,"id") || string(s,id) ||
        string(s,"item_slug") || string(s,slug) || string(s,"count") || number(s,count) ||
        string(s,"server_data") || header(s,0x60,2) || string(s,"name") || string(s,slug) ||
        string(s,"type_class") || string(s,"consumable") || string(s,"user_data") || header(s,0x60,0);
}
static int append_page(struct stream *s,int page,sqlite3_int64 bits) {
    return header(s,0x60,2) || string(s,"page_num") || number(s,page) ||
        string(s,"unlock_bit") || number(s,bits);
}
#include "socket63.h"
#include "boost61.h"
#include "tower59.h"
static int data59(struct stream *,const struct definition *,const char *,const char *,const char *);
static int identified67(struct stream *s,const struct definition *def,const char *id,
                        const char *instance,const char *slug,const char *license) {
    if(header(s,0x60,def?6:5) || string(s,"id") || string(s,id) ||
       string(s,"item_slug") || string(s,slug) || string(s,"count") || number(s,1) ||
       string(s,"server_data") || header(s,0x60,2) || string(s,"name") || string(s,slug) ||
       string(s,"type_class") || string(s,"unlockable") || string(s,"user_data") ||
       header(s,0x60,1) || string(s,"LicenseId") || string(s,license)) return -1;
    if(!def) return 0;
    return data59(s,def,id,instance,license);
}
static int licensed46(struct stream *s,const char *tx,int pos,const char *slug,const char *license) {
    if(!slug || !tx) return -1;
    const struct definition *def=definition(slug);
    char id[192],instance[33];
    if(gear_ids(tx,pos,def,id,instance)) return -1;
    return identified67(s,def,id,instance,slug,license);
}
static int data59(struct stream *s,const struct definition *def,const char *id,const char *instance,const char *license) {
    int refs=refs63(id);
    if(refs<0) return -1;
    int64_t amount=points59(id,def->handle);
    return string(s,"data") || header(s,0x60,13+!!amount) || (amount && challenge59(s,amount)) ||
        string(s,"InventoryVersion") || number(s,6) || string(s,"ItemVersion") || number(s,0) ||
        string(s,"ItemDefinitionHandle") || string(s,def->handle) || string(s,"ItemLevel") || number(s,1) ||
        string(s,"RandomSeed") || number(s,0) || string(s,"Power") || number(s,0) ||
        string(s,"InstanceID") || string(s,instance) || string(s,"Transmogrify") || string(s,"") ||
        string(s,"LicenseId") || string(s,license) || string(s,"Items") || header(s,0x50,0) ||
        string(s,"ReferencerCount") || number(s,refs) || string(s,"Flags") || number(s,17) ||
        string(s,"SocketOverrides") || number(s,17);
}

static int gear_row(struct stream *s,const char *tx,int pos,const char *slug) {
    return licensed46(s,tx,pos,slug,"");
}
#include "dlc46.h"
static int current_gear(struct stream *s,const struct changes *out) {
    for(int i=0;i<out->gears;i++) if(gear_row(s,out->tx,i,out->gear[i])) return -1;
    return 0;
}
static int stored_gear(struct stream *s,int store_only,unsigned *count) {
    const char *sql[]={
        "SELECT tx,position,slug FROM krypt_gear WHERE position!=0 OR tx NOT IN "
        "(SELECT 'store:'||tx FROM store_sales) ORDER BY rowid",
        "SELECT 'store:'||tx,0,slug FROM store_sales ORDER BY rowid"};
    for(int i=store_only;i<2;i++) {
        sqlite3_stmt *q=NULL;
        if(prepare(&q,sql[i])) return -1;
        int rc;
        while((rc=sqlite3_step(q))==SQLITE_ROW) {
            const char *tx=(const char *)sqlite3_column_text(q,0);
            const char *slug=(const char *)sqlite3_column_text(q,2);
            const struct definition *d=slug?definition(slug):NULL;
            if(!store_only && d && d->starter) continue;
            if(gear_row(s,tx,sqlite3_column_int(q,1),slug)) { sqlite3_finalize(q); return -1; }
            ++*count;
        }
        sqlite3_finalize(q);
        if(rc!=SQLITE_DONE) return -1;
    }
    return 0;
}
#include "matches59.h"
#include "inventory26.inc"
void *profile_alloc(int size) {return sqlite3_malloc(size);}
/* Reuse touched() and inventory26() for identical masks in rewards and
 * the inventory event. Never invent an unlock, a cost or a door actor. */
static int refresh40(struct changes *out) {
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT page FROM krypt_unlocks UNION SELECT page FROM match_unlocks")) return 0;
    int rc,n=0,pages[MAX_PAGES];
    while((rc=sqlite3_step(q))==SQLITE_ROW && n<MAX_PAGES)
        pages[n++]=sqlite3_column_int(q,0);
    sqlite3_finalize(q);
    if(rc==SQLITE_ROW) return 0; /* More than MAX_PAGES: retain original response. */
    if(rc!=SQLITE_DONE) return -1;
    if(!n) return 0;
    memcpy(out->page,pages,sizeof(int)*n);
    out->pages=n;
    out->reward=1;
    return 0;
}
static int touched(struct stream *s,struct changes *out) {
    if(!out->pages) return 0;
    if(string(s,"game_unlockables") || header(s,0x50,(unsigned)out->pages)) return -1;
    for(int i=0;i<out->pages;i++) {
        for(int j=i+1;j<out->pages;j++) if(out->page[j]<out->page[i]) {
            int tmp=out->page[i]; out->page[i]=out->page[j]; out->page[j]=tmp;
        }
        int page=out->page[i];
        sqlite3_stmt *q=NULL;
        if(prepare(&q,"SELECT bit FROM krypt_unlocks WHERE page=?1 UNION ALL SELECT bit FROM match_unlocks WHERE page=?1")) return -1;
        int rc=sqlite3_bind_int(q,1,page);
        sqlite3_int64 mask=0;
        if(rc==SQLITE_OK) while((rc=sqlite3_step(q))==SQLITE_ROW) mask|=sqlite3_column_int64(q,0);
        sqlite3_finalize(q);
        if(rc!=SQLITE_DONE || append_page(s,page,mask)) return -1;
    }
    return 0;
}
#include "progress41.h"
static int prefix41(struct stream *s,const struct changes *out,unsigned count) {
    char account[12];
    snprintf(account,sizeof account,"%u",(unsigned)owner);
    return string(s,"transaction") || header(s,0x60,3) ||
        string(s,"transaction_id") || string(s,out->tx) || string(s,"call_trace") ||
        header(s,0x50,0) || string(s,"kore_events") || header(s,0x50,count) ||
        header(s,0x60,3) || string(s,"account_id") || string(s,account) ||
        string(s,"event_template") || string(s,"inventory_update_event") || string(s,"payload");
}
static int event_prefix(struct stream *s,const struct changes *out) {
    return prefix41(s,out,1);
}
static int score_object24(struct stream *,const char *,int64_t,int64_t);
static unsigned fields70(Value portal) {
    return portal.count-!!field(portal,"persistentData").tag;
}
static int portal_fields70(struct stream *s,Value portal) {
    Cursor cur={portal.body,portal.end};
    Value key,value;
    while(next_value(&cur,&key)){
        if(!next_value(&cur,&value)) return -1;
        if(!same(key,"persistentData") && put(s,key.raw,value.end-key.raw)) return -1;
    }
    return cur.pos!=cur.end;
}
struct completion26 { Value record; const char *key; int64_t score,rank; };
static int result(struct stream *s,struct changes *out,const struct completion26 *event) {
    if(!out->purchase && !out->reward)
        return put(s,kore_start,sizeof kore_start) || header(s,0x60,0) || put(s,kore_end,sizeof kore_end);
    if(header(s,0x60,2) || string(s,"body") || header(s,0x60,out->reward?2:1) || string(s,"response") ||
       header(s,0x60,event?fields70(event->record)+3:1) || string(s,"rewards")) return -1;
    if(out->purchase) {
        if(inventory26(s,0,out,out->purchase)) return -1;
        if(event && (string(s,"unlockedItems") || inventory26(s,0,out,out->purchase) ||
           portal_fields70(s,event->record) ||
           string(s,"persistentData") || score_object24(s,event->key,event->score,event->rank))) return -1;
        if(!out->reward) return put(s,kore_end,sizeof kore_end);
    } else {
        if(header(s,0x60,out->pages?3:2) || string(s,"items") || header(s,0x50,(unsigned)out->gears) ||
           current_gear(s,out) || string(s,"user_data")) return -1;
        if(out->corrected) {
            if(put(s,grant_start,sizeof grant_start) || string(s,out->tx) || put(s,grant_end,sizeof grant_end)) return -1;
        } else if(put(s,out->user.raw,(size_t)(out->user.end-out->user.raw))) return -1;
        if(touched(s,out)) return -1;
    }
    uint32_t masks[PAGES41]={0};
    int count=(out->pages || out->purchase==2)?pages41(masks,event?out->tx:NULL):0;
    if(count<0 || prefix41(s,out,1+!!count) || inventory26(s,0,out,0)) return -1;
    return (count && event41(s,masks,count)) || put(s,kore_end,sizeof kore_end);
}
#include "diagnostics/stats20.h"
#include "boost61.inc"
#include "socket63.inc"
#include "recover69.inc"
int profile_batch(uint32_t uid,int purchase,const void *body,size_t length,unsigned char **data,size_t *len,struct response26 *output) {
    if(!active19(uid)) return fail20("batch_owner");
    Value root;
    if(!decode(body,length,&root)) return 400;

    if(purchase==6) {
        Value batch=field(root,"batch"),list=field(root,"clear_new_item_indicators");
        Value user=field(batch,"user_data"),meta=field(user,"data");
        char tx[33],id[25];
        const char *hex="0123456789ABCDEFabcdef";
        if(root.tag!=0x60 || root.count!=2 || batch.tag!=0x60 || batch.count!=8 ||
           list.tag!=0x50 || !list.count || list.count>256 ||
           user.tag!=0x60 || user.count!=2 || meta.tag!=0x60 || meta.count ||
           !copy_text(field(user,"transaction_id"),tx,sizeof tx) ||
           strlen(tx)!=32 || strspn(tx,hex)!=32) return 422;
        const char *keys[]={"add_game_item","create_instance","game_unlockables",
                            "inc_consumable","lock_item","unlock_item","update_data"};
        for(unsigned i=0;i<sizeof keys/sizeof keys[0];i++){
            Value v=field(batch,keys[i]);
            if(v.tag!=0x50 || v.count) return 422;
        }
        Cursor cur={list.body,list.end};
        for(unsigned i=0;i<list.count;i++){
            Value v;
            if(!next_value(&cur,&v) || !copy_text(v,id,sizeof id) ||
               strlen(id)!=24 || strspn(id,hex)!=24) return 422;
        }
        return ack20(data,len);
    }
    if(purchase==1 && entitlement20(root)) {
        if(record46(root)) return 503;
        static unsigned notices;
        if(notices++<8) probe_log("INVENTORY entitlement acknowledged\n");
        return ack20(data,len);
    }
    if(sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)!=SQLITE_OK) return fail20("begin");
    struct changes changes={0};
    struct stream s={.out=output};
    time_t now=time(NULL);
    if(purchase==2) changes.purchase=2;
    int status=purchase==7?recover69(&s,root,&changes):purchase>=4?apply63(&s,root,&changes,purchase==5):purchase==3?apply61(&s,root,&changes):purchase==2?match_apply24(root,&changes,0):purchase?(now<0?503:apply_purchase(db,root,&changes,(uint32_t)(now/86400))):apply_krypt(db,root,&changes);
    if(status==503) fail20(purchase?(now<0?"clock":"purchase"):"krypt");
    int sync40=!status && changes.fresh40 && pending40==uid;
    if(sync40 && refresh40(&changes)) status=503;
    if(!status && ((purchase<3 && result(&s,&changes,NULL)) || seal26(&s))) status=fail20("response");
    if(!status && sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)!=SQLITE_OK) status=fail20("commit");
    if(status) {
        sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
        profile_free(s.p);
        return status;
    }
    if(sync40) pending40=0;
    if(changes.bought34) commit34(changes.bought34);
    *data=s.p; *len=s.size;
    return 200;
}

#include "towers26.inc"
#include "custom26.inc"

#include "stats38.h"
