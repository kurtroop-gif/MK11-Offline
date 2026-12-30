#pragma once
struct definition { char slug[33],handle[33]; int shortened,starter; };
const struct definition *definition(const char *slug);
int gear_ids(const char *tx,int position,const struct definition *def,char id[192],char instance[33]);
