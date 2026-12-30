#pragma once
#include <stddef.h>
#include <stdint.h>

struct krypt_reader;
int krypt_busy(void);
struct krypt_reader *krypt_begin(uint32_t uid,int kore,size_t *length);
int krypt_read(struct krypt_reader *r,void *dst,size_t capacity,size_t *used);
void krypt_end(struct krypt_reader **reader);
