#pragma once
#include <stdint.h>
#include <stddef.h>
#include <fcntl.h>
#ifdef __FreeBSD__
#include <sys/types.h>
int32_t sceKernelMkdir(const char *, mode_t);
int32_t sceKernelOpen(const char *, int32_t, mode_t);
size_t sceKernelRead(int32_t, void *, size_t);
size_t sceKernelWrite(int32_t, const void *, size_t);
int32_t sceKernelClose(int32_t);
#define IO_MISSING(fd) ((uint32_t)(fd) == 0x80020002u)
#else
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#define sceKernelMkdir mkdir
#define sceKernelOpen open
#define sceKernelRead read
#define sceKernelWrite write
#define sceKernelClose close
#define IO_MISSING(fd) (errno == ENOENT)
#endif

#ifdef __FreeBSD__
int32_t sceKernelFsync(int32_t);
int32_t sceKernelRename(const char *, const char *);
#else
#include <stdio.h>
#define sceKernelFsync fsync
#define sceKernelRename rename
#endif
