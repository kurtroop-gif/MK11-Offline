#include "transactions.h"
#include <string.h>
#include <limits.h>
#include "shop.h"
#include "stock.h"

#define MISC "MK11KryptMiscSaveData"
#define DOOR "Krypt_STI_CY_Design__MK11KryptStaticActor_166"
#define METEOR "mbRaidenMeteorDestroyed"
#define PREMIUM "Exp_PremiumCurrency"
enum { GEM=128, HORN=2048 };
static const char *const coins[]={"Exp_Koins","Exp_SoulFragments","Exp_BrutalityHearts"};
static const char *const costs[]={"mKoinCost","mSoulCost","mHeartCost"};
struct state {
    int meteor,intact,door,key_target,gem,horn;
    int64_t price[3],paid[3];
};
static int query(sqlite3 *db,sqlite3_stmt **q,const char *sql,const char *text) {
    int rc=sqlite3_prepare_v2(db,sql,-1,q,NULL);
    if(rc==SQLITE_OK && text) rc=sqlite3_bind_text(*q,1,text,-1,SQLITE_TRANSIENT);
    if(rc!=SQLITE_OK) { sqlite3_finalize(*q); *q=NULL; return 0; }
    return 1;
}
static int execute(sqlite3_stmt *q,int ok) {
    int rc=ok && sqlite3_step(q)==SQLITE_DONE;
    return sqlite3_finalize(q)==SQLITE_OK && rc;
}
static int blob(sqlite3 *db,const char *sql,const char *name,Value v) {
    sqlite3_stmt *q;
    if(!query(db,&q,sql,name)) return 0;
    return execute(q,sqlite3_bind_blob(q,2,v.raw,(int)(v.end-v.raw),SQLITE_STATIC)==SQLITE_OK);
}
static Value prop(Value stream,const char *key) {
    Value rows=field(stream,"propertiesArray"),row,v={0};
    if(rows.tag==0x50) EACH(row,rows) {
        Value entry=field(row,key);
        if(entry.tag) v=field(entry,"value");
    }
    return v;
}
static int measure(Value stream,const char *key,int64_t *n) {
    Value v=prop(stream,key);
    *n=0;
    return !v.tag || (integer(v,n) && *n>=0 && *n<=INT_MAX);
}
static int compare_record(const char *name,Value prev,Value stream,struct state *s) {
    if(!strcmp(name,MISC)) {
        static const char *const flags[]={"mbHammerUnlocked","mbSpearUnlocked","mbAmuletUnlocked","mbBlindfoldUnlocked",METEOR};
        for(unsigned i=0;i<sizeof flags/sizeof *flags;i++) {
            unsigned old=prop(prev,flags[i]).tag,now=prop(stream,flags[i]).tag;
            if((now && now!=2 && now!=3) || (old==2 && now!=2)) return 0;
        }
        s->intact=prop(prev,METEOR).tag==3;
        s->meteor=prop(stream,METEOR).tag==2 && prop(prev,METEOR).tag!=2;
        return 1;
    }
    if(!prop(stream,"mNumTimesOpened").tag) return !prop(prev,"mNumTimesOpened").tag;
    int64_t count,before,respawn,old_respawn;
    if(!measure(stream,"mNumTimesOpened",&count) || !measure(prev,"mNumTimesOpened",&before) ||
       !measure(stream,"mNumTimesRespawned",&respawn) || !measure(prev,"mNumTimesRespawned",&old_respawn)) return 0;
    if(count<=before) return count==before || (respawn>old_respawn && strcmp(name,DOOR));
    int paid=0;
    for(int i=0;i<3;i++) {
        int64_t price;
        if(!measure(stream,costs[i],&price)) return 0;
        s->price[i]+=price;
        if(price) paid=1;
    }
    if(!strcmp(name,DOOR)) {
        int64_t uid;
        if(before || count!=1 || !integer(field(stream,"uniqueId"),&uid) || uid!=2657871413LL) return 0;
        s->door=1;
    } else if(!paid) s->key_target=1;
    return 1;
}
static int records(sqlite3 *db,Value changes,struct state *s) {
    Cursor c={changes.body,changes.end};
    Value key,record;
    while(next_value(&c,&key)) {
        char name[513];
        if(!copy_text(key,name,sizeof name) || !next_value(&c,&record)) return 0;
        Value stream=field(record,"dataStream");
        if(stream.tag!=0x60) return 0;
        sqlite3_stmt *q;
        if(!query(db,&q,"SELECT raw FROM records WHERE name=?",name)) return 0;
        int rc=sqlite3_step(q);
        Value old={0};
        int valid=rc==SQLITE_DONE || (rc==SQLITE_ROW &&
            decode(sqlite3_column_blob(q,0),(size_t)sqlite3_column_bytes(q,0),&old));
        valid=valid && compare_record(name,field(old,"dataStream"),stream,s);
        sqlite3_finalize(q);
        if(!valid || !blob(db,"INSERT OR REPLACE INTO records VALUES(?,?)",name,record)) return 0;
    }
    return 1;
}
static int unlock(sqlite3 *db,struct changes *out,int page,int64_t bit) {
    sqlite3_stmt *q;
    if(!query(db,&q,"INSERT OR IGNORE INTO krypt_unlocks VALUES(?,?,?)",out->tx)) return 0;
    if(!execute(q,sqlite3_bind_int(q,2,page)==SQLITE_OK && sqlite3_bind_int64(q,3,bit)==SQLITE_OK)) return 0;
    for(int i=0;i<out->pages;i++) if(out->page[i]==page) return 1;
    if(out->pages==MAX_PAGES) return 0;
    out->page[out->pages++]=page;
    return 1;
}
static int story(sqlite3 *db,Value inv,Value changes,struct state *s,struct changes *out) {
    Value bits=field(inv,"game_unlockables"),row;
    EACH(row,bits) {
        int64_t page,bit;
        if(!integer(field(row,"page_num"),&page) || page<0 || page>INT_MAX ||
           !integer(field(row,"unlock_bit"),&bit) || !bit) return 0;
        if(page==60 && (bit&(GEM|HORN))) {
            if(bit==GEM) s->gem++;
            else if(bit==HORN) s->horn++;
            else return 0;
        }
    }
    if(s->gem>1 || (s->gem && !s->meteor) || s->horn!=s->door || (s->door && s->meteor)) return 0;
    if(s->meteor || s->door) {
        sqlite3_stmt *q;
        if(!query(db,&q,"SELECT bit FROM krypt_unlocks WHERE page=60",NULL)) return 0;
        int64_t mask=0;
        int rc;
        while((rc=sqlite3_step(q))==SQLITE_ROW) mask|=sqlite3_column_int64(q,0);
        sqlite3_finalize(q);
        if(rc!=SQLITE_DONE || (mask&HORN)) return 0;
        if(s->meteor) {
            if(mask&GEM) return 0;
            if(!s->gem) {
                if(!s->intact || changes.count!=1 || bits.count || field(inv,"add_game_item").count) return 0;
                Value deltas=field(inv,"inc_consumable");
                EACH(row,deltas) {
                    int64_t n;
                    if(!integer(field(row,"inc_amount"),&n) || n<0) return 0;
                }
                out->corrected=out->reward=1;
                return unlock(db,out,60,GEM);
            }
        } else {
            if(!(mask&GEM) || sqlite3_exec(db,"DELETE FROM krypt_unlocks WHERE page=60 AND bit=128",NULL,NULL,NULL)!=SQLITE_OK ||
               sqlite3_changes(db)<1) return 0;
        }
    }
    EACH(row,bits) {
        int64_t page,bit;
        if(!integer(field(row,"page_num"),&page) || !integer(field(row,"unlock_bit"),&bit) ||
           !unlock(db,out,(int)page,bit)) return 0;
    }
    return 1;
}
static int delta(sqlite3 *db,const char *tx,const char *slug,int64_t amount) {
    sqlite3_stmt *q;
    if(!query(db,&q,"INSERT INTO krypt_deltas VALUES(?,?,?) ON CONFLICT(tx,slug) DO UPDATE SET amount=amount+excluded.amount",tx)) return 0;
    return execute(q,sqlite3_bind_text(q,2,slug,-1,SQLITE_TRANSIENT)==SQLITE_OK &&
                     sqlite3_bind_int64(q,3,amount)==SQLITE_OK);
}
static int amounts(sqlite3 *db,Value inv,struct state *s,struct changes *out) {
    Value rows=field(inv,"inc_consumable"),row;
    int keys=0;
    EACH(row,rows) {
        char slug[129];
        int64_t n;
        if(!integer(field(row,"inc_amount"),&n) || n < -INT_MAX || n>INT_MAX ||
           !copy_text(field(row,"item_slug"),slug,sizeof slug)) return 0;
        if(n<0) {
            for(int i=0;i<3;i++) if(!strcmp(slug,coins[i])) s->paid[i]-=n;
            if(!strcmp(slug,"SkeletonKey") && (++keys!=1 || n!=-1 || !s->key_target)) return 0;
        }
        if(!delta(db,out->tx,slug,n)) return 0;
    }
    for(int i=0;i<3;i++) if(s->paid[i]<s->price[i]) return 0;
    Value data=field(out->user,"data");
    int spend=0,custom=0;
    if(data.tag==0x60) {
        Cursor c={data.body,data.end};
        Value k,group;
        while(next_value(&c,&k) && next_value(&c,&group)) {
            Value items=field(group,"items");
            if(items.tag!=0x50) continue;
            EACH(row,items) {
                Value detail=field(row,"source_detail");
                if(detail.tag==0x30 && detail.count>=6 && !memcmp(detail.body,"KRYPT_",6)) custom=1;
                for(int i=0;i<3;i++) if(s->paid[i] && same(field(row,"source"),"KRYPT") &&
                    same(field(row,"slug"),coins[i])) spend=1;
            }
        }
    }
    if(spend && !custom && !delta(db,out->tx,PREMIUM,10)) return 0;
    return 1;
}
static int gear(sqlite3 *db,const char *tx,int pos,const char *slug) {
    sqlite3_stmt *q;
    if(!query(db,&q,"INSERT INTO krypt_gear VALUES(?,?,?)",tx)) return 0;
    return execute(q,sqlite3_bind_int(q,2,pos)==SQLITE_OK &&
                   sqlite3_bind_text(q,3,slug,-1,SQLITE_TRANSIENT)==SQLITE_OK);
}
/* Trade checks mirror the local server. The capture has no PS4 recipe table. */
static int trade_type(Value user) {
    Value data=field(user,"data");
    if(data.tag!=0x60) return 0;
    Cursor cursor={data.body,data.end};
    int type=0;
    Value key,group,row;
    while(next_value(&cursor,&key) && next_value(&cursor,&group)) {
        Value items=field(group,"items");
        if(items.tag!=0x50) continue;
        EACH(row,items) {
            Value tag=field(row,"source_detail");
            if(same(tag,"KRYPT_SHRINE")) type|=1;
            if(same(tag,"KRYPT_FORGE")) type|=2;
        }
    }
    return type;
}
static int can_spend(sqlite3 *db,const char *slug,int64_t amount) {
    sqlite3_stmt *q;
    if(!query(db,&q,"SELECT COALESCE(SUM(n),0) FROM (SELECT amount n FROM increments WHERE slug=?1 "
        "UNION ALL SELECT amount FROM krypt_credits WHERE slug=?1 UNION ALL SELECT amount FROM krypt_deltas WHERE slug=?1 "
        "UNION ALL SELECT -cost FROM krypt_purchases WHERE ?1='Exp_Koins' "
        "UNION ALL SELECT hearts FROM krypt_purchases WHERE ?1='Exp_BrutalityHearts')",slug)) return 0;
    int ok=sqlite3_step(q)==SQLITE_ROW && sqlite3_column_int64(q,0)>=amount;
    sqlite3_finalize(q);
    return ok;
}
/* PS4 failed craft: Recipe lists fees only, without an unlockTracker.
   valid_trade checks available funds before calling this. */
static int forge_fees(Value user,Value inc) {
    Value data=field(user,"data"),recipe=field(data,"Recipe"),fees=field(recipe,"items");
    if(data.count!=1 || recipe.count!=1 || fees.tag!=0x50 ||
       !inc.count || inc.count>3 || fees.count!=inc.count) return 0;
    Cursor costs={inc.body,inc.end};
    unsigned seen=0;
    Value fee,cost;
    EACH(fee,fees) {
        int64_t a,b;
        if(!next_value(&costs,&cost) || !integer(field(cost,"inc_amount"),&a) || a>=0 ||
           !integer(field(fee,"amount"),&b) || a!=b ||
           !same(field(fee,"source"),"KRYPT") || !same(field(fee,"source_detail"),"KRYPT_FORGE") ||
           !same(field(fee,"itemType"),"Currency")) return 0;
        unsigned i=0;
        while(i<3 && !same(field(cost,"item_slug"),coins[i])) i++;
        if(i==3 || (seen & (1u<<i)) || !same(field(fee,"slug"),coins[i])) return 0;
        seen|=1u<<i;
    }
    return seen!=0;
}
static int valid_trade(sqlite3 *db,Value inv,Value user) {
    int type=trade_type(user);
    if(type==3) return 0;
    Value inc=field(inv,"inc_consumable"),row,prev;
    Value grants=field(inv,"game_unlockables"),items=field(inv,"add_game_item");
    int currency=0,material=0,output=grants.count || items.count;
    if(inc.count>256 || grants.count>256 || items.count>MAX_GEAR) return 0;
    EACH(row,inc) {
        int64_t n;
        char slug[129];
        if(!integer(field(row,"inc_amount"),&n) || n < -INT_MAX || n>INT_MAX ||
           !copy_text(field(row,"item_slug"),slug,sizeof slug)) return 0;
        if(n>=0) { if(n) output=1; continue; }
        int64_t spent=-n;
        EACH(prev,inc) {
            if(prev.raw==row.raw) break;
            int64_t m;
            if(same(field(prev,"item_slug"),slug) && integer(field(prev,"inc_amount"),&m) && m<0) spent-=m;
        }
        if(!can_spend(db,slug,spent)) return 0;
        if(type==1 && strcmp(slug,coins[0])) return 0;
        if(!strcmp(slug,coins[0]) || !strcmp(slug,coins[1]) || !strcmp(slug,coins[2])) currency=1;
        else if(strcmp(slug,PREMIUM)) material=1;
    }
    if(!type) return 1;
    if(type==2 && !output) return forge_fees(user,inc);
    if(!currency || !output || (type==2 && !material)) return 0;
    if(type==2) return 1;
    EACH(row,grants) {
        int64_t page,bits;
        if(!integer(field(row,"page_num"),&page) || !integer(field(row,"unlock_bit"),&bits)) return 0;
        EACH(prev,grants) {
            if(prev.raw==row.raw) break;
            int64_t p,b;
            if(integer(field(prev,"page_num"),&p) && integer(field(prev,"unlock_bit"),&b) &&
                p==page && (b&bits)) return 0;
        }
        sqlite3_stmt *q;
        if(!query(db,&q,"SELECT 1 FROM krypt_unlocks WHERE page=?1 AND (bit & ?2)!=0 "
            "UNION ALL SELECT 1 FROM match_unlocks WHERE page=?1 AND (bit & ?2)!=0 LIMIT 1",NULL)) return 0;
        int ok=sqlite3_bind_int64(q,1,page)==SQLITE_OK && sqlite3_bind_int64(q,2,bits)==SQLITE_OK &&
            sqlite3_step(q)==SQLITE_DONE;
        sqlite3_finalize(q);
        if(!ok) return 0;
    }
    return 1;
}
static int equipment(sqlite3 *db,Value inv,struct changes *out) {
    Value rows=field(inv,"add_game_item"),row;
    if(rows.count>MAX_GEAR) return 0;
    EACH(row,rows) {
        char *slug=out->gear[out->gears];
        if(!copy_text(field(row,"item_slug"),slug,129)) return 0;
        sqlite3_stmt *q;
        if(!query(db,&q,"SELECT first_slug FROM krypt_sequences WHERE slug=?",slug)) return 0;
        int rc=sqlite3_step(q);
        if(rc==SQLITE_ROW) {
            const unsigned char *first=sqlite3_column_text(q,0);
            int n=sqlite3_column_bytes(q,0);
            if(!first || n<=0 || n>128) {sqlite3_finalize(q);return 0;}
            memcpy(slug,first,(size_t)n+1);
        }
        sqlite3_finalize(q);
        if(trade_type(out->user)==1) {
            if(!query(db,&q,"SELECT 1 FROM (SELECT slug FROM krypt_gear UNION ALL SELECT slug FROM match_gear "
                "UNION ALL SELECT slug FROM krypt_purchases) g LEFT JOIN krypt_sequences k ON g.slug=k.slug "
                "WHERE COALESCE(k.first_slug,g.slug)=? LIMIT 1",slug)) return 0;
            int fresh=sqlite3_step(q)==SQLITE_DONE;
            sqlite3_finalize(q);
            if(!fresh) return 0;
        }
        if((rc!=SQLITE_ROW && rc!=SQLITE_DONE) || !gear(db,out->tx,out->gears,slug)) return 0;
        out->gears++;
    }
    return 1;
}
static int apply_new(sqlite3 *db,Value root,Value inv,Value updates,struct changes *out) {
    Cursor c={inv.body,inv.end};
    Value key,list;
    while(next_value(&c,&key) && next_value(&c,&list)) {
        if(same(key,"user_data")) continue;
        if(list.tag!=0x50) return 0;
        if(!list.count) continue;
        if(!same(key,"game_unlockables") && !same(key,"inc_consumable") && !same(key,"add_game_item")) return 0;
        out->reward=1;
    }
    struct state s={0};
    if(!valid_trade(db,inv,out->user) || !records(db,updates,&s) || !story(db,inv,updates,&s,out)) return 0;
    if(!out->corrected && (!amounts(db,inv,&s,out) || !equipment(db,inv,out))) return 0;
    return blob(db,"INSERT INTO batches VALUES(?,?)",out->tx,root);
}
int apply_krypt(sqlite3 *db,Value root,struct changes *out) {
    Value inv=field(root,"inventory_update"),updates=field(root,"interactable_updates");
    out->user=field(inv,"user_data");
    if(root.tag!=0x60 || root.count!=3 || updates.tag!=0x60 ||
       !same(field(root,"bgnd_name"),"bgnd_krypt_shangtsungisland") ||
       !copy_text(field(out->user,"transaction_id"),out->tx,sizeof out->tx)) return 422;
    if(!strncmp(out->tx,"store:",6)) return 422;
    sqlite3_stmt *q;
    if(!query(db,&q,"SELECT raw FROM batches WHERE tx=? COLLATE NOCASE",out->tx)) return 503;
    int rc=sqlite3_step(q);
    int match=rc==SQLITE_ROW && sqlite3_column_bytes(q,0)==root.end-root.raw &&
        !memcmp(sqlite3_column_blob(q,0),root.raw,(size_t)(root.end-root.raw));
    sqlite3_finalize(q);
    if(rc==SQLITE_ROW) return match?0:409;
    if(rc!=SQLITE_DONE) return 503;
    if(!apply_new(db,root,inv,updates,out)) return 422;
    out->fresh40=1;
    return 0;
}

int apply_purchase(sqlite3 *db,Value root,struct changes *out,uint32_t day) {
    out->purchase=1;
    out->user=field(root,"user_data");
    if(!copy_text(field(out->user,"transaction_id"),out->tx,sizeof out->tx) ||
       !out->tx[strspn(out->tx," \t\r\n")]) return 422;
    sqlite3_stmt *q;
    if(sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS store_spendables (tx TEXT PRIMARY KEY COLLATE NOCASE,"
        "slug TEXT NOT NULL,raw BLOB NOT NULL)",NULL,NULL,NULL)!=SQLITE_OK ||
        !query(db,&q,"SELECT raw FROM store_sales WHERE tx=?1 UNION ALL SELECT raw FROM store_spendables WHERE tx=?1",out->tx)) return 503;
    int rc=sqlite3_step(q);
    int replay=rc==SQLITE_ROW && sqlite3_column_bytes(q,0)==root.end-root.raw &&
        !memcmp(sqlite3_column_blob(q,0),root.raw,(size_t)(root.end-root.raw));
    sqlite3_finalize(q);
    if(rc==SQLITE_ROW) return replay?0:409;
    if(rc!=SQLITE_DONE) return 503;
    Cursor cursor={root.body,root.end};
    Value k,v;
    while(next_value(&cursor,&k) && next_value(&cursor,&v)) {
        if(same(k,"user_data")) continue;
        if(v.tag!=0x50 || (v.count && !same(k,"inc_consumable") && !same(k,"add_game_item"))) return 422;
    }
    Value inc=field(root,"inc_consumable"),add=field(root,"add_game_item"),row;
    if(inc.count+add.count!=2 || add.count>1) return 422;
    int paid=0;
    Value target={0};
    EACH(row,inc) {
        Value slug=field(row,"item_slug");
        int64_t amount;
        if(!integer(field(row,"inc_amount"),&amount)) return 422;
        if(same(slug,PREMIUM) && amount==-PRICE) paid++;
        else if(amount==1 && !add.count) target=slug;
        else return 422;
    }
    EACH(row,add) target=field(row,"item_slug");
    if(paid!=1 || target.tag!=0x30) return 422;
    struct selection items[10];
    if(shop_daily(db,day,items)) return 503;
    int slot=-1;
    const char *slug=NULL,*first=NULL;
    for(int i=0;i<10;i++) {
        const struct candidate *item=items[i].item;
        if(items[i].sold) continue;
        if(item && add.count && (same(target,item->slug) || same(target,item->first))) {
            slot=i; slug=item->slug; first=item->first;
        } else if(!item && !add.count && same(target,extra_names[items[i].form])) {
            slot=i; slug=extra_names[items[i].form]; out->bought34=1u<<items[i].form;
        }
    }
    if(!slug) return 422;
    if(!query(db,&q,"SELECT COALESCE(SUM(amount),0) FROM (SELECT amount FROM increments WHERE slug=?1 "
        "UNION ALL SELECT amount FROM krypt_credits WHERE slug=?1 UNION ALL SELECT amount FROM krypt_deltas WHERE slug=?1)",PREMIUM)) return 503;
    rc=sqlite3_step(q);
    int funds=rc==SQLITE_ROW && sqlite3_column_int64(q,0)>=PRICE;
    sqlite3_finalize(q);
    if(!funds) return rc==SQLITE_ROW?422:503;
    char tx[136]="store:";
    memcpy(tx+6,out->tx,strlen(out->tx)+1);
    if(!receipt34(db,day,slot,slug) || !delta(db,tx,PREMIUM,-PRICE)) return 503;
    if(first) {
        if(!gear(db,tx,0,first) || !query(db,&q,"INSERT INTO store_sales VALUES(?,?,?,?)",out->tx)) return 503;
    } else {
        if(!delta(db,tx,slug,1) || !query(db,&q,"INSERT INTO store_spendables VALUES(?,?,?)",out->tx)) return 503;
    }
    if(!execute(q,sqlite3_bind_text(q,2,slug,-1,SQLITE_STATIC)==SQLITE_OK &&
        (!first || sqlite3_bind_text(q,3,first,-1,SQLITE_STATIC)==SQLITE_OK) &&
        sqlite3_bind_blob(q,first?4:3,root.raw,(int)(root.end-root.raw),SQLITE_STATIC)==SQLITE_OK)) return 503;
    out->reward=1;
    return 0;
}
