#include "fragments39.h"
/* Reserve count headers, then encode each inventory row exactly once. */
static int inventory26(struct stream *s,int kore,const struct changes *changes,int sale) {
    sqlite3_stmt *q=NULL;
    if(load59()) return -1;
    unsigned coins=0,groups=0;
    int compact=changes && !sale && changes->gears;
    const char *tx=changes && changes->portal70?changes->tx:NULL;
    unsigned starters=tx || sale || compact?0:STARTERS;
    int rc,page=-1;
    sqlite3_int64 mask=0;
    if(kore && put(s,kore_start,sizeof kore_start)) return -1;
    struct fragment26 *map=reserve26(s->out);
    if(!map || string(s,"items")) return -1;
    struct fragment26 *items=reserve26(s->out);
    if(!items) return -1;
    if(prepare(&q,"SELECT slug,sum(amount) AS total FROM (SELECT slug,amount FROM increments "
        "UNION ALL SELECT slug,amount FROM krypt_credits UNION ALL SELECT slug,amount FROM krypt_deltas "
        "UNION ALL SELECT 'Exp_Koins',-cost FROM krypt_purchases "
        "UNION ALL SELECT 'Exp_BrutalityHearts',hearts FROM krypt_purchases) "
        "WHERE ?3=0 AND (?2 IS NULL OR slug IN (SELECT slug FROM increments WHERE tx=?2)) GROUP BY slug "
        "HAVING ?1 OR total!=0 OR slug IN ('Exp_Koins','Exp_SoulFragments','Exp_BrutalityHearts','Exp_PremiumCurrency') "
        "ORDER BY CASE slug WHEN 'Exp_Koins' THEN 0 WHEN 'Exp_SoulFragments' THEN 1 "
        "WHEN 'Exp_BrutalityHearts' THEN 2 ELSE 3 END,slug")) goto fail;
    if(tx && sqlite3_bind_text(q,2,tx,-1,SQLITE_STATIC)) goto fail;
    if(sqlite3_bind_int(q,3,tx && sale) || sqlite3_bind_int(q,1,compact || sale || tx)!=SQLITE_OK) goto fail;
    while((rc=sqlite3_step(q))==SQLITE_ROW) {
        if(currency(s,(const char *)sqlite3_column_text(q,0),sqlite3_column_int64(q,1))) goto fail;
        coins++;
    }
    if(rc!=SQLITE_DONE) goto fail;
    sqlite3_finalize(q); q=NULL;
    if(sale!=1 && match_items24(s,&coins,tx)) goto fail;
    if(compact) {
        if(current_gear(s,changes)) goto fail;
        coins+=(unsigned)changes->gears;
    } else if(!tx && sale!=2 && stored_gear(s,sale,&coins)) goto fail;
    if(starters && cosmetics46(s,&coins)) goto fail;
    if(starters) {
        for(unsigned i=0;i<LEGACY67;i++) {
            const struct legacy67 *c=legacy67+i;
            int refs=owned113(c->id);
            if(refs<0) goto fail;
            if(!refs) continue;
            char instance[33];
            const struct definition *def=definition(c->slug);
            if(!def || instance59(c->id,instance) || identified67(s,def,c->id,instance,c->slug,"")) goto fail;
            coins++;
        }
    }
    if(tag26(items,0x50,coins+starters) ||
       (starters && rows59(s,starter_rows,starter_rows+sizeof starter_rows))) goto fail;
    struct fragment26 *pages=NULL;
    if(prepare(&q,"SELECT page,bit FROM (SELECT page,bit FROM krypt_unlocks UNION ALL SELECT page,bit FROM match_unlocks) "
                  "WHERE ?1 IS NULL OR page IN (SELECT page FROM match_unlocks WHERE tx=?1) ORDER BY page")) goto fail;
    if(tx && sqlite3_bind_text(q,1,tx,-1,SQLITE_STATIC)) goto fail;
    while((rc=sqlite3_step(q))==SQLITE_ROW) {
        int current=sqlite3_column_int(q,0);
        if(current<0) goto fail;
        if(!pages && (string(s,"game_unlockables") || !(pages=reserve26(s->out)))) goto fail;
        if(current!=page) {
            if(page>=0 && append_page(s,page,mask)) goto fail;
            mask=0; page=current; groups++;
        }
        mask|=sqlite3_column_int64(q,1);
    }
    if(rc!=SQLITE_DONE || (page>=0 && append_page(s,page,mask))) goto fail;
    sqlite3_finalize(q);
    return tag26(map,0x60,1+!!groups+!!sale) || (groups && tag26(pages,0x50,groups)) ||
        (kore && put(s,kore_end,sizeof kore_end)) ||
        (sale && (string(s,"user_data") || reward39(s,changes)));
fail:
    sqlite3_finalize(q);
    return -1;
}
int profile_inventory(uint32_t uid,int kore,unsigned char **data,size_t *len,struct response26 *out) {
    if(!active19(uid) || sqlite3_exec(db,"BEGIN",NULL,NULL,NULL)) return -1;
    struct stream s={.out=out};
    if(inventory26(&s,kore,NULL,0) || seal26(&s) || sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)) {
        sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
        return -1;
    }
    *data=NULL; *len=s.size;
    return 0;
}
