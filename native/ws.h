#pragma once
#include <stddef.h>
#include <stdint.h>
#include <time.h>
struct ws {
    char key[25];
    unsigned char mask[4], control[125], hdr[14], out[256];
    size_t have, left, pos, sent, size;
    int upgrade, protocol, auth, closing, opcode, fragmented;
    time_t last;
};
int ws_handshake(struct ws *w, char *buf, size_t size);
int ws_tick(struct ws *w, int fd, short ev, time_t now);
