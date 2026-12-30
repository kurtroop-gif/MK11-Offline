#pragma once
#include <stddef.h>
#include <stdint.h>

/* Immutable fragments and late-bound AG counts are inserted between the
 * encoded rows during transmission. Offsets refer to dynamic bytes only. */
struct fragment26 {
    size_t at, size;
    const unsigned char *bytes;
    unsigned char header[5];
};
struct response26 {
    struct fragment26 parts[320];
    unsigned count, next, slot;
    size_t stored, buffered, pos, part_pos, remaining;
    int file, sealed;
    char path[128];
    unsigned char cache[131072];
    unsigned char block[32768];
};
int read26(struct response26 *out,void *dst,size_t cap,size_t *used);
void close26(struct response26 *out);
