#pragma once
#include <sqlite3.h>
#include "ag_read.h"

enum {MAX_PAGES=128, MAX_GEAR=64};
struct changes {
    char tx[129];
    Value user;
    unsigned bought34;
    int reward,corrected,purchase,fresh40,portal70;
    int page[MAX_PAGES],pages;
    char gear[MAX_GEAR][129];
    int gears;
};
/* Caller holds BEGIN IMMEDIATE through response generation. */
int apply_krypt(sqlite3 *db,Value batch,struct changes *out);
int apply_purchase(sqlite3 *db,Value root,struct changes *out,uint32_t day);
