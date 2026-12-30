#pragma once
#include <stddef.h>
#include <stdint.h>
#include <sqlite3.h>
struct candidate { char slug[33],first[33]; int starter; };
struct selection { int form; const struct candidate *item; int sold; };
int shop_daily(sqlite3 *db,uint32_t day,struct selection items[10]);
int shop_body(sqlite3 *db,uint32_t day,unsigned char *out,size_t capacity);

int receipt34(sqlite3 *,uint32_t,int,const char *);
void commit34(unsigned);
