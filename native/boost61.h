/* Only promote starter gear whose ID, sequence and definitions agree. */
static const struct level61 { const char *id,*slug,*first,*third,*ch; } levels61[]={
#include "levels61.inc"
};
#define COUNT61 (sizeof levels61/sizeof levels61[0])
static unsigned char unlocked61[COUNT61];
static int load61(void) {
    memset(unlocked61,0,sizeof unlocked61);
    sqlite3_stmt *q=NULL;
    if(prepare(&q,"SELECT id,handle FROM boosts61")) return -1;
    int rc;
    while((rc=sqlite3_step(q))==SQLITE_ROW){
        const char *id=(const char *)sqlite3_column_text(q,0);
        const char *handle=(const char *)sqlite3_column_text(q,1);
        if(!id || !handle) break;
        for(unsigned i=0;i<COUNT61;i++)
            if(!strcmp(id,levels61[i].id) && !strcmp(handle,levels61[i].third)) unlocked61[i]=1;
    }
    sqlite3_finalize(q);
    return rc!=SQLITE_DONE;
}
static const struct level61 *level61(Value item,int active) {
    Value id=field(item,"id");
    for(unsigned i=0;i<COUNT61;i++){
        const struct level61 *l=levels61+i;
        if((!active || unlocked61[i]) && same(id,l->id) && same(field(item,"item_slug"),l->slug) &&
           same(field(field(item,"data"),"ItemDefinitionHandle"),l->first)) return l;
    }
    return NULL;
}
#define XP68 "1C9416514C9AC843AC5C7DAACB2EFFAE"
static int64_t points59(const char *,const char *);
static int promoted61(struct stream *s,Value item,const struct level61 *l) {
    struct sockets63 slots;
    if(read63(l->id,&slots)) return -1;
    Value data=field(item,"data"),k,v;
    Cursor cur={data.body,data.end};
    int64_t xp=points59(l->id,l->third);
    if(put(s,item.raw,data.raw-item.raw) ||
       header(s,0x60,data.count+(xp && !field(data,"ChallengeUserData").tag))) return -1;
    if(xp && (string(s,"ChallengeUserData") || header(s,0x60,1) ||
              string(s,XP68) || number(s,xp))) return -1;
    while(next_value(&cur,&k) && next_value(&cur,&v)){
        if(xp && same(k,"ChallengeUserData")) continue;
        if(put(s,k.raw,k.end-k.raw)) return -1;
        if(same(k,"ItemDefinitionHandle")) { if(string(s,l->third)) return -1; }
        else if(same(k,"SocketOverrides")) { if(number(s,slots.types)) return -1; }
        else if(same(k,"Items")) {
            if(header(s,0x50,2) || string(s,slots.ids[0]) || string(s,slots.ids[1])) return -1;
        }
        else if(same(k,"ItemLevel")) { if(number(s,3)) return -1; }
        else if(put(s,v.raw,v.end-v.raw)) return -1;
    }
    return data.end<item.end?put(s,data.end,item.end-data.end):0;
}
