#include "refs47.h"
static const struct slot24 {const char *ch,*slug,*id,*slot;} slots24[]={
#include "slots.inc"
};
static int raw24(struct stream *s,Value v) {
    return !v.raw || put(s,v.raw,v.end-v.raw);
}
static int merge24(struct stream *s,Value base,Value patch,const char *ch) {
    struct count26 mark;
    if(start26(s,&mark,0x60)) return 503;
    Value maps[]={base,patch};
    for(int i=0;i<2;i++) {
        if(!maps[i].tag) continue;
        if(maps[i].tag!=0x60) return 422;
        Cursor c={maps[i].body,maps[i].end};
        Value k,v;
        while(next_value(&c,&k) && next_value(&c,&v)) {
            char key[256];
            if(!copy_text(k,key,sizeof key)) return 422;
            if(!i && field(patch,key).tag) continue;
            if(raw24(s,k)) return 503;
            if(bump26(s,&mark)) return 503;
            if(ch && i) {
                char prefix[16];
                snprintf(prefix,sizeof prefix,"Slot_%s_",ch);
                if(strncmp(key,prefix,9) || v.tag!=0x30) return 422;
                const char *name=key+9;
                int valid=!strcmp(name,"GearA") || !strcmp(name,"GearB") || !strcmp(name,"GearC") ||
                    !strcmp(name,"Icon") || !strcmp(name,"Skin");
                const char *types[]={"Ability","Intro","Victory"};
                for(int j=0;j<3;j++) for(int b=1;b<=(j?5:3);b++) {
                    char tmp[24];
                    snprintf(tmp,sizeof tmp,"%s_%d",types[j],b);
                    if(!strcmp(name,tmp)) valid=1;
                }
                if(!valid) return 422;
                const char *id="";
                for(size_t j=0;j<sizeof slots24/sizeof *slots24 && v.count;j++) {
                    const struct slot24 *a=slots24+j;
                    if(strcmp(ch,a->ch) || (*a->slot && strcmp(a->slot,name) &&
                       (strcmp(a->slot,"Ability") || strncmp(name,"Ability_",8)))) continue;
                    if(same(v,a->id)) { id=a->id; break; }
                    if(v.count>6 && !memcmp(v.body,"local_",6) && strlen(a->slug)>=v.count-6 &&
                       !memcmp(v.body+6,a->slug,v.count-6)) {
                        if(*id) { id=""; break; }
                        id=a->id;
                    }
                }
                char ref47[192];
                if(!*id && v.count && (!strcmp(name,"Skin") || !strncmp(name,"Gear",4) || !strcmp(name,"Icon"))){
                    int accepted=reference47(ch,name,v,ref47);
                    if(accepted<0) return 503;
                    if(accepted) id=ref47;
                }
                if(string(s,id)) return 503;
            } else if(raw24(s,v)) return 503;
        }
    }
    return 0;
}
static int preset24(const char *ch,Value *base) {
    char path[128];
    snprintf(path,sizeof path,"/ssc/invoke/inventory_create_initial_inventory?character_key=%s",ch);
    int i=profile_route(path);
    return i>=0 && decode(defaults[i].data,defaults[i].length,base);
}
static Value variants24(Value base,const char *ch) {
    return field(field(field(base,"data"),ch),"loadouts");
}
static int lookup_loadout24(const char *ch,const char *key,struct stream *buf,Value *row) {
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT value,deleted FROM loadouts24 WHERE ch=? AND name=?")) return -1;
    int rc=sqlite3_bind_text(q,1,ch,-1,SQLITE_STATIC) || sqlite3_bind_text(q,2,key,-1,SQLITE_STATIC);
    if(!rc) rc=sqlite3_step(q);
    int state=-1;
    if(rc==SQLITE_DONE) state=0;
    if(rc==SQLITE_ROW) {
        if(sqlite3_column_int(q,1)) state=2;
        else if(!put(buf,sqlite3_column_blob(q,0),sqlite3_column_bytes(q,0)) &&
                decode(buf->p,buf->size,row)) state=1;
    }
    sqlite3_finalize(q);
    return state;
}
static int store_loadout24(const char *ch,const char *key,struct stream *row) {
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"INSERT INTO loadouts24 VALUES(?,?,?,0,1) ON CONFLICT(ch,name) DO UPDATE SET "
                  "rowid=CASE WHEN deleted THEN (SELECT max(rowid)+1 FROM loadouts24) ELSE rowid END,value=excluded.value,deleted=0,changed=1")) return 503;
    int failed=sqlite3_bind_text(q,1,ch,-1,SQLITE_STATIC) || sqlite3_bind_text(q,2,key,-1,SQLITE_STATIC) ||
        sqlite3_bind_blob(q,3,row->p,(int)row->size,SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE;
    sqlite3_finalize(q);
    return failed?503:0;
}
static int variant24(struct stream *s,Value row) {
    return header(s,0x60,3) || string(s,"loadout_key") || raw24(s,field(row,"loadout_key")) ||
        string(s,"items") || raw24(s,field(row,"items")) || string(s,"data") || raw24(s,field(row,"data"));
}
static int blank24(Value row) {
    char key[128];
    if(!copy_text(field(row,"loadout_key"),key,sizeof key) || strlen(key)<4 ||
       (strcmp(key+3,"_DefaultLoadout1") && strcmp(key+3,"_DefaultLoadout2"))) return 0;
    Value items=field(row,"items"),k,v;
    Cursor c={items.body,items.end};
    while(next_value(&c,&k) && next_value(&c,&v)) if(v.count) return 0;
    return 1;
}
static int group24(struct stream *s,const char *ch,Value base) {
    struct count26 mark;
    if(header(s,0x60,1) || string(s,"loadouts") || start26(s,&mark,0x50)) return 503;
    Value initial=variants24(base,ch),v;
    EACH(v,initial) {
        char key[128];
        struct stream buf={0};
        Value saved={0};
        if(!copy_text(field(v,"loadout_key"),key,sizeof key)) return 503;
        int state=lookup_loadout24(ch,key,&buf,&saved);
        if(state==1 && blank24(saved)) saved=(Value){0};
        int failed=state<0 || header(s,0x60,3) || string(s,"loadout_key") || string(s,key) ||
            string(s,"items") || merge24(s,field(v,"items"),field(saved,"items"),NULL) ||
            string(s,"data") || merge24(s,field(v,"data"),field(saved,"data"),NULL);
        profile_free(buf.p);
        if(failed) return 503;
        if(bump26(s,&mark)) return 503;
    }
    sqlite3_stmt *q=NULL;
    if(!s->out) return 0; /* Only two built-in presets for clone lookup. */
    if(prepare(&q,base.tag?
       "SELECT value FROM loadouts24 NOT INDEXED WHERE ch=? AND deleted=0 AND name NOT IN (ch||'_DefaultLoadout1',ch||'_DefaultLoadout2') ORDER BY rowid":
       "SELECT value FROM loadouts24 NOT INDEXED WHERE ch=? AND deleted=0 AND changed=1 ORDER BY rowid")) return 503;
    int rc=sqlite3_bind_text(q,1,ch,-1,SQLITE_STATIC);
    if(!rc) while((rc=sqlite3_step(q))==SQLITE_ROW) {
        if(!decode(sqlite3_column_blob(q,0),sqlite3_column_bytes(q,0),&v) || variant24(s,v)) break;
        if(bump26(s,&mark)) break;
    }
    sqlite3_finalize(q);
    return rc==SQLITE_DONE?0:503;
}
static int edit24(struct stream *s,Value req,int kind) {
    char ch[4],key[128]={0};
    Value who=field(req,kind==3?"char_key":"character_key"),base;
    if(kind==2 && !who.tag) who=field(req,"char_key");
    if(!copy_text(who,ch,sizeof ch) || strlen(ch)!=3 || !preset24(ch,&base)) return 422;
    if(kind==0) {
        if(req.count!=1) return 422;
        return header(s,0x60,2) || string(s,"items") || initial59(s,field(base,"items")) ||
            string(s,"data") || header(s,0x60,1) || string(s,ch) || group24(s,ch,base)?503:0;
    }
    if(kind==1) {
        Value items=field(req,"items");
        if(req.count!=1+!!items.tag || (items.tag && (items.tag!=0x50 || items.count))) return 422;
        return header(s,0x60,1) || string(s,"items") || header(s,0x50,0)?503:0;
    }
    Value label=field(req,"loadout_key");
    if((kind!=2 || label.count) && !copy_text(label,key,sizeof key)) return 422;
    if(*key && (strncmp(key,ch,3) || key[3]!='_')) return 422;
    if(kind==4) {
        if(req.count!=2 || strncmp(key+4,"CustomLoadout",13) || key[17]<'1' || key[17]>'9') return 422;
        for(int i=18;key[i];i++) if(key[i]<'0'||key[i]>'9') return 422;
        sqlite3_stmt *q=NULL;
        if(prepare(&q,"UPDATE loadouts24 SET deleted=1 WHERE ch=? AND name=?")) return 503;
        int failed=sqlite3_bind_text(q,1,ch,-1,SQLITE_STATIC) || sqlite3_bind_text(q,2,key,-1,SQLITE_STATIC) ||
            sqlite3_step(q)!=SQLITE_DONE;
        sqlite3_finalize(q);
        return failed || header(s,0x60,0)?503:0;
    }
    struct stream buf={0},row={0},src={0},metadata={0};
    int rc=503,state=0;
    Value old={0},items=field(req,"loadout_items"),data=field(req,"loadout_data");
    Value name=field(req,"name_bytestream"),source=field(req,"source_loadout_id");
    if(items.tag==1) items=(Value){0};
    if(data.tag==1) data=(Value){0};
    if(!*key) {
        for(int i=1;i<INT32_MAX;i++) {
            snprintf(key,sizeof key,"%s_CustomLoadout%d",ch,i);
            state=lookup_loadout24(ch,key,&buf,&old);
            if(state!=1) break;
            profile_free(buf.p); buf=(struct stream){0}; old=(Value){0};
        }
        if(state==1) goto done;
    } else state=lookup_loadout24(ch,key,&buf,&old);
    if(state<0) goto done;
    if(kind==3 && state==2) {rc=0; goto done;}
    if(kind==2) {
        if(!strncmp(key+4,"DefaultLoadout",14) || (source.tag && source.tag!=0x30) ||
           (name.tag && name.tag!=0x33) || (field(req,"char_key").tag && !same(field(req,"char_key"),ch))) {
            rc=422; goto done;
        }
        if(state==1) { if(put(&row,buf.p,buf.size)) goto done; goto respond; }
        if(!items.tag) items=field(req,"items");
        if(!data.tag) data=field(req,"data");
        Value choices=variants24(base,ch),v;
        if(source.count) {
            char from[128];
            if(!copy_text(source,from,sizeof from) || strlen(from)<4) {rc=422; goto done;}
            if(!strcmp(from+3,"_DefaultLoadout1") || !strcmp(from+3,"_DefaultLoadout2")) {
                Value group;
                if(group24(&src,ch,base) || !decode(src.p,src.size,&group)) goto done;
                choices=field(group,"loadouts");
            } else {
                int found=lookup_loadout24(ch,from,&src,&old);
                if(found<0) goto done;
                if(found!=1) {rc=422; goto done;}
                choices=(Value){0};
            }
        }
        EACH(v,choices) {
            Value id=field(v,"loadout_key");
            if(!source.count || (source.count==id.count && !memcmp(source.body,id.body,id.count))) {
                old=v; break;
            }
        }
        if(!old.tag) {rc=422; goto done;}
        if(header(&metadata,0x60,2+!!name.tag) || string(&metadata,"LoadoutVersion") || number(&metadata,5) ||
           string(&metadata,"Flags") || number(&metadata,0) ||
           (name.tag && (string(&metadata,"NameByteStream") || raw24(&metadata,name)))) goto done;
    } else if(!items.tag && !data.tag) { rc=422; goto done; }
    Value previous=field(old,"data");
    if(kind==2 && !decode(metadata.p,metadata.size,&previous)) goto done;
    if(header(&row,0x60,4) || string(&row,"char_key") || string(&row,ch) ||
       string(&row,"loadout_key") || string(&row,key) || string(&row,"items")) goto done;
    rc=merge24(&row,field(old,"items"),items,ch);
    if(rc) goto done;
    if(string(&row,"data")) {rc=503; goto done;}
    rc=merge24(&row,previous,data,NULL);
    if(rc) goto done;
    rc=store_loadout24(ch,key,&row);
    if(rc || kind==3) goto done;
respond:
    if(!name.tag && !source.tag) rc=put(s,row.p,row.size)?503:0;
    else {
        Value v;
        rc=!decode(row.p,row.size,&v) || header(s,0x60,3) || string(s,"items") || header(s,0x50,0) ||
            string(s,"data") || header(s,0x60,1) || string(s,ch) || group24(s,ch,base) ||
            string(s,"new_loadouts") || header(s,0x60,1) || string(s,ch) || header(s,0x60,1) ||
            string(s,"loadouts") || header(s,0x50,1) || variant24(s,v)?503:0;
    }
done:
    profile_free(buf.p); profile_free(row.p); profile_free(src.p); profile_free(metadata.p);
    return rc;
}
static int read24(struct stream *s,int updates) {
    struct count26 mark;
    if((!updates && (header(s,0x60,1) || string(s,"loadouts"))) ||
       start26(s,&mark,updates?0x60:0x50)) return 503;
    sqlite3_stmt *q=NULL;
    if(prepare(&q,updates?"SELECT DISTINCT ch FROM loadouts24 WHERE changed=1 AND deleted=0":
                          "SELECT value FROM loadouts24 WHERE deleted=0 ORDER BY rowid")) return 503;
    int rc;
    while((rc=sqlite3_step(q))==SQLITE_ROW) {

        if(updates) {
            const char *ch=(const char *)sqlite3_column_text(q,0);
            if(!ch || string(s,ch) || group24(s,ch,(Value){0})) break;
        } else {
            Value row;
            if(!decode(sqlite3_column_blob(q,0),sqlite3_column_bytes(q,0),&row)) break;
            if(blank24(row)) continue;
            if(raw24(s,row)) break;
        }
        if(bump26(s,&mark)) break;
    }
    sqlite3_finalize(q);
    return rc==SQLITE_DONE?0:503;
}
int custom24(uint32_t uid,int kind,int kore,const void *body,size_t length,unsigned char **data,size_t *len,struct response26 *output) {
    if(!active19(uid)) return 503;
    Value req={0},v;
    if(kind!=5 && !decode(body,length,&req)) return 400;
    if(kind==3 && (req.tag!=0x50 || !req.count || req.count>255)) return 422;
    struct stream s={.out=output};
    int rc=503;
    if(sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)) return 503;
    if(sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS loadouts24(ch TEXT,name TEXT,value BLOB,deleted INTEGER,"
        "changed INTEGER,PRIMARY KEY(ch,name))",NULL,NULL,NULL) || (kore && put(&s,kore_start,sizeof kore_start))) goto fail;
    if(kind==3) {
        if(sqlite3_exec(db,"UPDATE loadouts24 SET changed=0 WHERE changed=1",NULL,NULL,NULL)) goto fail;
        EACH(v,req) if((rc=edit24(&s,v,kind))) goto fail;
    }
    rc=kind==3 || kind==5?read24(&s,kind==3):edit24(&s,req,kind);
    if(rc) goto fail;
    rc=503;
    if((kore && put(&s,kore_end,sizeof kore_end)) || seal26(&s) || sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)) goto fail;
    *data=s.p; *len=s.size;
    return 200;
fail:
    sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    profile_free(s.p);
    return rc;
}
