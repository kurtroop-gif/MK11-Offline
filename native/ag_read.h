#pragma once
#include <stddef.h>
#include <stdint.h>
/* Views refer to the original packet, including the wire tag. */
typedef struct {
    const unsigned char *raw, *body, *end;
    unsigned count, tag;
} Value;
typedef struct { const unsigned char *pos,*end; } Cursor;
int decode(const void *raw,size_t size,Value *v);
Value field(Value obj,const char *key);
int same(Value text,const char *s);
int copy_text(Value v,char *s,size_t size);
int integer(Value v,int64_t *n);
int next_value(Cursor *cursor,Value *v);
#define EACH(v,arr) for(Cursor it_##v={(arr).body,(arr).end};next_value(&it_##v,&v);)
