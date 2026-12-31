/* Recompute from unique committed requests, including D58. Never replay grants. */
static int count59(const char *portal,const char *id,const char *event,int stage,int index) {
    char path[128];
    snprintf(path,sizeof path,"data.stages.%d.events.%d.data.completions",stage,index);
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT request FROM portal_updates WHERE instr(request,cast(? as blob))>0")) return -1;
    if(sqlite3_bind_text(q,1,id,-1,SQLITE_STATIC)){sqlite3_finalize(q);return -1;}
    int count=0,rc;
    while((rc=sqlite3_step(q))==SQLITE_ROW) {
        Value req,cmd;
        int64_t i,j,n;
        if(!decode(sqlite3_column_blob(q,0),sqlite3_column_bytes(q,0),&req) ||
           !same(field(req,"portalName"),portal) || !same(field(req,"portalId"),id) ||
           !same(field(req,"eventName"),event) ||
           !integer(field(req,"stageIndex"),&i) || i!=stage ||
           !integer(field(req,"eventIndex"),&j) || j!=index) continue;
        Value commands=field(req,"updateCommands");
        if(commands.tag!=0x50) continue;
        EACH(cmd,commands) {
            if(same(field(cmd,"path"),path) && same(field(cmd,"updateType"),"inc") &&
               integer(field(cmd,"value"),&n) && n==1){count++;break;}
        }
    }
    sqlite3_finalize(q);
    return rc==SQLITE_DONE?count:-1;
}
static int complete59(struct stream *record) {
    Value obj,st,ev;
    char portal[256],id[288],event[256];
    if(!decode(record->p,record->size,&obj) ||
       !copy_text(field(obj,"unique_key"),portal,sizeof portal) ||
       !copy_text(field(obj,"id"),id,sizeof id)) return -1;
    struct stream out={0};
    const unsigned char *start=obj.raw;
    Value stages=field(field(obj,"data"),"stages");
    int i=-1;
    EACH(st,stages) {
        i++;
        int j=-1;
        Value events=field(st,"events");
        EACH(ev,events) {
            j++;
            Value data=field(ev,"data");
            if(!field(data,"score").tag || !copy_text(field(ev,"name"),event,sizeof event)) continue;
            int n=count59(portal,id,event,i,j);
            if(n<0) goto fail;
            Value old=field(data,"completions");
            int64_t total=0;
            if(!n || (old.tag && (!integer(old,&total) || total>=n))) continue;
            if(put(&out,start,data.raw-start) || header(&out,0x60,data.count+!old.tag)) goto fail;
            if(old.tag) {
                if(put(&out,data.body,old.raw-data.body) || number(&out,n)) goto fail;
                start=old.end;
            } else {
                if(put(&out,data.body,data.end-data.body) || string(&out,"completions") || number(&out,n)) goto fail;
                start=data.end;
            }
        }
    }
    if(out.size) {
        if(start<obj.end && put(&out,start,obj.end-start)) goto fail;
        profile_free(record->p);
        *record=out;
    }
    return 0;
fail:
    profile_free(out.p);
    return -1;
}
