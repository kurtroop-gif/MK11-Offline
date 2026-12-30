#include "response26.h"
#pragma once
#include <stdint.h>
#include <stddef.h>
int profile_open(uint32_t uid);
void profile_close(void);
int profile_load(uint32_t uid, int kore, unsigned char **data, size_t *len);
void profile_free(void *data);
int profile_shop(uint32_t uid, uint32_t day, int kore, unsigned char **data, size_t *len,struct response26 *output);
int profile_route(const char *path);
int profile_default(uint32_t uid,int index,int kore,unsigned char **data,size_t *len,struct response26 *output);
int profile_inventory(uint32_t uid,int kore,unsigned char **data,size_t *len,struct response26 *output);
int profile_init(void);
void profile_shutdown(void);
int profile_batch(uint32_t uid,int purchase,const void *body,size_t length,unsigned char **data,size_t *len,struct response26 *output);
void *profile_alloc(int size);
