/* The native server serializes request handling. Rebuild only on an inventory read. */
#define XP59 "F96728394C6F53A7F19FA8AEC6D837B0"
struct progress59 {char id[192],handle[33]; int64_t points,seen;};
static struct progress59 progress59[512];
static unsigned used59;
static int load59(void) {
    used59=0;
    if(load61()) return -1;
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT m.raw,i.amount,m.rowid FROM matches m JOIN increments i ON i.tx=m.tx "
            "WHERE m.source='http' AND i.slug='Exp_ItemProgression' AND i.amount>0 ORDER BY m.rowid")) return -1;
    int rc;
    while((rc=sqlite3_step(q))==SQLITE_ROW) {
        Value root,row;
        int64_t amount=sqlite3_column_int64(q,1),seq=sqlite3_column_int64(q,2);
        if(amount>INT32_MAX || !decode(sqlite3_column_blob(q,0),sqlite3_column_bytes(q,0),&root)) continue;
        Value rows=field(field(root,"rewards"),"update_data");
        if(rows.tag!=0x50) continue;
        EACH(row,rows) {
            Value data=field(row,"item_data");
            int64_t value;
            char id[192],handle[33];
            if(!copy_text(field(row,"hydra_id"),id,sizeof id) || !id[0] ||
               !copy_text(field(data,"ItemDefinitionHandle"),handle,sizeof handle) || strlen(handle)!=32) continue;
            const char *key=XP59;
            for(unsigned j=0;j<COUNT61;j++){
                if(unlocked61[j] && !strcmp(id,levels61[j].id) && !strcmp(handle,levels61[j].third)){
                    key=XP68;
                    break;
                }
            }
            if(!integer(field(field(data,"ChallengeUserData"),key),&value)) continue;
            unsigned i=0;
            while(i<used59 && (strcmp(progress59[i].id,id) || strcmp(progress59[i].handle,handle))) i++;
            if(i==used59) {
                if(value!=amount || used59>=sizeof progress59/sizeof *progress59) continue;
                struct progress59 *p=&progress59[used59++];
                snprintf(p->id,sizeof p->id,"%s",id);
                snprintf(p->handle,sizeof p->handle,"%s",handle);
                p->points=0; p->seen=-1;
            }
            struct progress59 *p=&progress59[i];
            if(p->seen!=seq && (value==amount || value==p->points+amount) && p->points+amount<=INT32_MAX) {
                p->points+=amount; p->seen=seq;
            }
        }
    }
    sqlite3_finalize(q);
    return rc!=SQLITE_DONE;
}
static int challenge59(struct stream *s,int64_t amount) {
    return string(s,"ChallengeUserData") || header(s,0x60,1) || string(s,XP59) || number(s,amount);
}
static int64_t points59(const char *id,const char *handle) {
    for(unsigned i=0;i<used59;i++)
        if(!strcmp(progress59[i].id,id) && !strcmp(progress59[i].handle,handle)) return progress59[i].points;
    return 0;
}
/* Preserve the original AG bytes except for the nested data map. */
static int rows59(struct stream *s,const unsigned char *start,const unsigned char *end) {
    Cursor cur={start,end};
    Value item;
    while(cur.pos<end) {
        if(!next_value(&cur,&item)) return -1;
        const struct level61 *l=level61(item,1);
        if(l){
            if((start<item.raw && put(s,start,item.raw-start)) || promoted61(s,item,l)) return -1;
            start=item.end;
            continue;
        }
        Value id=field(item,"id");
        for(unsigned i=0;i<used59;i++) {
            if(!same(id,progress59[i].id)) continue;
            Value data=field(item,"data");
            if(!same(field(data,"ItemDefinitionHandle"),progress59[i].handle) ||
               field(data,"ChallengeUserData").tag) continue;
            if(put(s,start,data.raw-start) || header(s,0x60,data.count+1) ||
               put(s,data.body,data.end-data.body) || challenge59(s,progress59[i].points)) return -1;
            start=data.end;
            break;
        }
    }
    return start<end?put(s,start,end-start):0;
}
static int initial59(struct stream *s,Value items) {
    if(load59() || items.tag!=0x50) return -1;
    return header(s,0x50,items.count) || rows59(s,items.body,items.end);
}
extern int instance59(const char *,char *);
