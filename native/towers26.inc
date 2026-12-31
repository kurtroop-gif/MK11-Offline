#include "ag_read.h"
static const struct stage24 { const char *name,*data; unsigned size; } stages24[]={
#include "stages.inc"
};
static const struct stage24 *lookup24(const char *name) {
    for(size_t i=0;i<sizeof stages24/sizeof *stages24;i++)
        if(!strcmp(name,stages24[i].name)) return &stages24[i];
    return NULL;
}
static int date24(struct stream *s,uint32_t t) {
    unsigned char b[]={0x40,t>>24,t>>16,t>>8,t};
    return put(s,b,sizeof b);
}
static int cached24(Value list,time_t now) {
    if(list.count!=44) return 0;
    int permanent=0,klassic=0,sands=0;
    Value row;
    EACH(row,list) {
        char name[256];
        int64_t end;
        if(!copy_text(field(row,"name"),name,sizeof name) ||
           !integer(field(row,"endTimestamp"),&end) || end<0 || end>UINT32_MAX ||
           (end && end<=now) || (strcmp(name,"KlassicTowers") && !lookup24(name))) return 0;
        Value prev;
        EACH(prev,list) {
            if(prev.raw==row.raw) break;
            if(same(field(prev,"name"),name)) return 0;
        }
        if(!end) {
            permanent++;
            klassic|=!strcmp(name,"KlassicTowers");
            sands|=!strcmp(name,"SandsOfTime");
        }
    }
    return permanent==39 && klassic && sands;
}
static Value first31(Value a) {
    Value v={0};
    if(a.tag==0x50 && a.count){
        Cursor c={a.body,a.end};
        next_value(&c,&v);
    }
    return v;
}

#include "wire33.inc"
static int keyname37(const char *);
static int record24(struct stream *s,const char *name,uint32_t end,int cached,Value seed,int storage) {
    const struct stage24 *def=cached?lookup24(name):NULL;
    char id[288];
    if(end) snprintf(id,sizeof id,"offline-%s-%u",name,end);
    else snprintf(id,sizeof id,"offline-%s",name);
    int summon=end && keyname37(name);
    int dates=cached && !storage;
    int paid=dates && !end && paid32(field(seed,"stages"));
    if(header(s,0x60,4) || string(s,"unique_key") || string(s,name) ||
       string(s,"id") || string(s,id) || string(s,"expire_time") ||
       (dates?date24(s,end):(end || (strcmp(name,"KlassicTowers") && (storage || strcmp(name,"Tutorial"))))?number(s,end):put(s,"\1",1)) ||
       string(s,"data") || header(s,0x60,2+!!(dates||end)+2*paid+summon) ||
       (summon && (string(s,"type") || string(s,"key"))) ||
       string(s,"name") || string(s,name) || string(s,"stages")) return -1;
    Value stages=field(seed,"stages");
    if(paid){ if(stages32(s,name,stages)) return -1; } else if(stages.count) {
        if(put(s,stages.raw,stages.end-stages.raw)) return -1;
    } else if(def?put(s,def->data,def->size):header(s,0x50,0)) return -1;
    return (dates || end) && (string(s,"endTime") || (dates?date24(s,end):number(s,end)));
}
static int fetch24(const char *name,struct stream *copy,Value *record) {
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT record FROM portals WHERE name=?")) return -1;
    int rc=sqlite3_bind_text(q,1,name,-1,SQLITE_STATIC);
    if(rc==SQLITE_OK) rc=sqlite3_step(q);
    if(rc==SQLITE_ROW && !put(copy,sqlite3_column_blob(q,0),sqlite3_column_bytes(q,0)) &&
       decode(copy->p,copy->size,record) && same(field(*record,"unique_key"),name)) rc=SQLITE_DONE;
    sqlite3_finalize(q);
    return rc!=SQLITE_DONE;
}
static int save24(const char *name,struct stream *record) {
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"INSERT INTO portals VALUES(?,?) ON CONFLICT(name) DO UPDATE SET record=excluded.record WHERE record!=excluded.record")) return -1;
    int failed=sqlite3_bind_text(q,1,name,-1,SQLITE_STATIC)!=SQLITE_OK ||
        sqlite3_bind_blob(q,2,record->p,(int)record->size,SQLITE_STATIC)!=SQLITE_OK ||
        sqlite3_step(q)!=SQLITE_DONE;
    sqlite3_finalize(q);
    return failed;
}
#include "tower59.inc"
static int portal24(struct stream *s,const char *name,Value stamp,Value seed,int cached,time_t now) {
    struct stream copy={0},record={0};
    Value old={0};
    int rc=503,classic=!strcmp(name,"KlassicTowers");
    int64_t end=0,previous=0;
    if(fetch24(name,&copy,&old)) goto done;
    if(!classic) {
        if(old.tag && !integer(field(old,"expire_time"),&previous)) goto done;
        end=previous;
        if(stamp.tag && !integer(stamp,&end)) { rc=400; goto done; }
        if(end>=1000000000000LL) end/=1000;
        if(end>UINT32_MAX) { rc=400; goto done; }
        if(!cached && end<=now) { rc=204; goto done; }
        if(previous>now && previous!=end) { rc=422; goto done; }
    }
    Value stages=field(seed,"stages"),label=field(seed,"name");
    if((seed.tag && seed.tag!=0x60) || (label.tag && !same(label,name)) ||
       (stages.tag && stages.tag!=0x50)) { rc=400; goto done; }
    Value stored=field(old,"data");
    if(previous==end && field(stored,"stages").count) seed=stored;
    if(record24(&record,name,end,cached,seed,1) || complete59(&record) || save24(name,&record)) goto done;
    Value refreshed;
    if(!decode(record.p,record.size,&refreshed)) goto done;
    if(field(seed,"stages").count) seed=field(refreshed,"data");
    if(cached?record24(s,name,end,cached,seed,0):put(s,record.p,record.size)) goto done;
    rc=200;
done:
    profile_free(copy.p);
    profile_free(record.p);
    return rc;
}
/* 20261226_170734_263771: two zero timestamps, direct Kore array,
   null expiry, no endTime. Do not create or overwrite saved stages. */
static int startup28(Value list) {
    if(list.count!=2) return 0;
    int mask=0;
    Value row;
    EACH(row,list) {
        int64_t stamp;
        if(!integer(field(row,"endTimestamp"),&stamp) || stamp || field(row,"data").tag) return 0;
        Value key=field(row,"name");
        if(same(key,"Tutorial")) mask|=1;
        if(same(key,"KlassicTowers")) mask|=2;
    }
    return mask==3;
}
static int startup_record28(struct stream *s,const char *name){
    struct stream copy={0};
    Value old={0};
    int failed=fetch24(name,&copy,&old);
    if(!failed) failed=record24(s,name,0,0,field(old,"data"),0);
    profile_free(copy.p);
    return failed?503:200;
}
#include "key37.h"
static int list24(struct stream *s,Value req,time_t now,int *array) {
    Value list=field(req,"portals"),row;
    if(!list.tag) list=(Value){.tag=0x50,.count=1,.body=req.raw,.end=req.end};
    if(list.tag!=0x50 || list.count>255) return 400;
    int startup=startup28(list),sent37=0;
    struct active37 active={0};
    if(!startup && current37(&active,now)) return 503;
    *array=cached24(list,now);
    if(!startup && !*array && (header(s,0x60,1) || string(s,"portals"))) return 503;
    struct count26 count;
    if(start26(s,&count,0x50)) return 503;
    EACH(row,list) {
        char name[256]="KlassicTowers";
        Value key=row.tag==0x30?row:field(row,"name");
        if(row.raw==req.raw) {
            key=field(req,"unique_key");
            if(!key.tag) key=field(req,"portalName");
        } else if(!key.tag) return 400;
        if(key.tag && !copy_text(key,name,sizeof name)) return 400;
        if(keyname37(name)){
            if(strcmp(name,active.name) || sent37) continue;
            if(emit37(s,&active) || bump26(s,&count)) return 503;
            sent37=1;
            continue;
        }
        Value seed=field(row,"data");
        if(!seed.tag) seed=field(req,"data");
        int rc=startup?startup_record28(s,name):portal24(s,name,field(row,"endTimestamp"),seed,*array,now);
        if(rc==204) continue;
        if(rc!=200) return rc;
        if(bump26(s,&count)) return 503;
    }
    if(*array && active.end && !sent37 && (emit37(s,&active) || bump26(s,&count))) return 503;
    return 200;
}
#include "events26.inc"
static int purchase32(struct stream *s,const char *name,Value data,Value user){
    struct stream row={0};
    int failed=record24(&row,name,0,1,data,0) || header(s,0x60,5) ||
        put(s,row.p+2,row.size-2) || string(s,"rewards") || header(s,0x60,2) ||
        string(s,"items") || header(s,0x50,0) || string(s,"user_data") || put(s,user.raw,user.end-user.raw);
    profile_free(row.p);
    return failed;
}
#include "payment32.inc"
#include "activate32.inc"
static uint32_t cached_uid24;
int towers24(uint32_t uid,int kind,int kore,const void *raw,size_t size,unsigned char **data,size_t *len,struct response26 *output) {
    time_t now=time(NULL);
    if(!active19(uid) || now<=0) return 503;
    struct stream s={.out=output};
    Value req;
    int array=0,code=503,writing=0;
    if(kind && (!decode(raw,size,&req) || req.tag!=0x60)) return 400;
    if(kind<3 && kore && put(&s,kore_start,sizeof kore_start)) goto fail;
    if(!kind) {
        if(header(&s,0x60,3) || string(&s,"results") || header(&s,0x50,0) ||
           string(&s,"versiontime") || number(&s,now) ||
           string(&s,"expire_time") || number(&s,now+60)) goto fail;
    } else if(kind==1 || kind==3 || kind==4 || kind==5 || kind==6) {
        if(sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)!=SQLITE_OK) goto fail;
        writing=1;
        code=kind==6?summon37(&s,req,now):kind==5?activate32(&s,req):kind==4?unlock31(&s,req):kind==3?event24(&s,req,now):list24(&s,req,now,&array);
        if(code!=200) goto fail;
        code=503;
    } else {
        Value keys=field(req,"eventKeys"),key;
        if(keys.tag && keys.tag!=0x50) return profile_free(s.p),400;
        EACH(key,keys) if(key.tag!=0x30) return profile_free(s.p),400;
        int objects=cached_uid24==uid && keys.tag && !keys.count;
        if(!objects) { if(persistent24(&s,keys)) goto fail; }
        else if(header(&s,0x60,1) || string(&s,"eventObjects") ||
           header(&s,0x60,0)) goto fail;
    }
    if(kind<3 && kore && put(&s,kore_end,sizeof kore_end)) goto fail;
    if(seal26(&s)) goto fail;
    if(writing && sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)!=SQLITE_OK) goto fail;
    if(kind==1) cached_uid24=array?uid:0;
    *data=s.p; *len=s.size;
    return 200;
fail:
    if(writing) sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    profile_free(s.p);
    return code;
}

