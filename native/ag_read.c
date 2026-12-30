#include "ag_read.h"
#include <string.h>
#include <sqlite3.h>

static uint64_t read_be(const unsigned char *p,size_t n) {
    uint64_t a=0;
    while(n--) a=(a<<8)|*p++;
    return a;
}
static int utf8(const unsigned char *p,unsigned n) {
    for(unsigned i=0;i<n;) {
        unsigned a=p[i++];
        if(a<128) continue;
        if(a<194 || a>244) return 0;
        unsigned extra=a<224?1:a<240?2:3;
        if(extra>n-i || (a==224 && p[i]<160) || (a==237 && p[i]>=160) ||
           (a==240 && p[i]<144) || (a==244 && p[i]>=144)) return 0;
        while(extra--) if((p[i++]&192)!=128) return 0;
    }
    return 1;
}
struct key_view {const unsigned char *text; unsigned n;};
static int unique_key(struct key_view *table,unsigned mask,Value k) {
    unsigned slot=0;
    for(unsigned i=0;i<k.count;i++) slot=slot*31+k.body[i];
    slot&=mask;
    while(table[slot].text) {
        if(table[slot].n==k.count && !memcmp(table[slot].text,k.body,k.count)) return 0;
        slot=(slot+1)&mask;
    }
    table[slot]=(struct key_view){k.body,k.count};
    return 1;
}
static int read_one(Cursor *c,Value *v,unsigned depth,int check) {
    if(depth>32 || c->pos==c->end) return 0;
    v->raw=c->pos;
    unsigned tag=*c->pos++,length=0;
    v->tag=tag;
    v->count=0;
    if(tag==1 || tag==2 || tag==3) length=0;
    else if(tag==0x11) length=1;
    else if(tag==0x13) length=2;
    else if(tag==0x15 || tag==0x40) length=4;
    else if(tag==0x16 || tag==0x21) length=8;
    else {
        unsigned kind=tag&240;
        if(tag>=0x33 && tag<=0x35) kind=0x33;
        if((kind!=0x30 && kind!=0x33 && kind!=0x50 && kind!=0x60) || tag-kind>2) return 0;
        unsigned width=1u<<(tag-kind);
        if((size_t)(c->end-c->pos)<width) return 0;
        v->count=(unsigned)read_be(c->pos,width);
        c->pos+=width;
        v->tag=kind;
        if(kind==0x30 || kind==0x33) length=v->count;
        else {
            if(v->count>(size_t)(c->end-c->pos) || (kind==0x60 && v->count>2048)) return 0;
            v->body=c->pos;
            struct key_view small[8],*table=NULL;
            unsigned cap=8;
            if(kind==0x60 && check && v->count>1) {
                while(cap<v->count*2) cap*=2;
                table=cap==8?small:sqlite3_malloc((int)(cap*sizeof *table));
                if(!table) return 0;
                memset(table,0,cap*sizeof *table);
            }
            int ok=1;
            for(unsigned i=0;i<v->count && ok;i++) {
                Value k,x;
                if(kind==0x60)
                    ok=read_one(c,&k,depth+1,check) && k.tag==0x30 && k.count<=512 &&
                       (!table || unique_key(table,cap-1,k));
                if(ok) ok=read_one(c,&x,depth+1,check);
            }
            if(table && table!=small) sqlite3_free(table);
            if(!ok) return 0;
            v->end=c->pos;
            return 1;
        }
    }
    if(length>(size_t)(c->end-c->pos) || (check && v->tag==0x30 && !utf8(c->pos,length))) return 0;
    v->body=c->pos;
    c->pos+=length;
    v->end=c->pos;
    return 1;
}
int next_value(Cursor *c,Value *v) {return read_one(c,v,0,0);}
int decode(const void *raw,size_t n,Value *v) {
    if(!raw || !n || n>1048576) return 0;
    Cursor c={raw,(const unsigned char*)raw+n};
    return read_one(&c,v,0,1) && c.pos==c.end;
}
int same(Value v,const char *s) {
    return v.tag==0x30 && v.count==strlen(s) && !memcmp(v.body,s,v.count);
}
int copy_text(Value v,char *s,size_t size) {
    if(v.tag!=0x30 || v.count==0 || v.count>=size || memchr(v.body,0,v.count)) return 0;
    memcpy(s,v.body,v.count); s[v.count]=0; return 1;
}
int integer(Value v,int64_t *n) {
    if(v.tag!=0x11 && v.tag!=0x13 && v.tag!=0x15 && v.tag!=0x16) return 0;
    *n=(int64_t)read_be(v.body,(size_t)(v.end-v.body));
    return 1;
}
Value field(Value obj,const char *key) {
    if(obj.tag==0x60) {
        Cursor c={obj.body,obj.end};
        Value k,v;
        while(next_value(&c,&k) && next_value(&c,&v))
            if(same(k,key)) return v;
    }
    return (Value){0};
}
