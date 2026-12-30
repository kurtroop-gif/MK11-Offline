// Internal Test24 only. Use kernel file I/O before the C runtime checks.
#include <stddef.h>
#include <stdint.h>
#ifndef HOST_TEST
#include <fcntl.h>
#include <orbis/libkernel.h>
#endif
#define TEST_DIR "/data/mk11_offline/test24/"
static const char *const imports[] = {
#include "required.inc"
    NULL
};

static void note(int fd,const char *s){(void)fd; (void)s;}

#include "module_name.h"

static int (*get_user44)(int *);
int foreground44(int *uid) {
    return get_user44 ? get_user44(uid) : -1;
}
static int check_imports(int fd) {
    static const char *const names[] = {
        "libkernel.sprx", "libSceLibcInternal.sprx", "libSceNet.sprx",
        "libSceNetCtl.sprx", "libSceSysmodule.sprx"
    };
    enum { total = sizeof names / sizeof names[0] };
    OrbisKernelModule modules[256];
    int32_t handles[total];
    for (size_t j = 0; j < total; ++j) handles[j] = -1;
    size_t count = 0;
    if (sceKernelGetModuleList(modules, 256, &count) || count > 256) {
        note(fd, "Cannot list loaded modules");
        return 0;
    }
    for (size_t i = 0; i < count; i++) {
        OrbisKernelModuleInfo info = {0};
        info.size = sizeof info;
        if (sceKernelGetModuleInfo(modules[i], &info)) continue;
        const char *leaf = module_leaf(info.name, sizeof info.name);
        if (!leaf) continue;
        if (module_matches(leaf,"libSceUserService")) {
            void *ptr=NULL;
            if(!sceKernelDlsym(modules[i],"sceUserServiceGetForegroundUser",&ptr) && ptr)
                get_user44=(int (*)(int *))ptr;
        }
        for (size_t j = 0; j < total; ++j)
            if (module_equals(leaf, names[j])) handles[j] = (int32_t)modules[i];
    }
    size_t used = 0;
    for (size_t j = 0; j < total; ++j) {
        note(fd, names[j]);
        if (handles[j] < 0)
            handles[j] = (int32_t)sceKernelLoadStartModule(names[j], 0, NULL, 0, NULL, NULL);
        if (handles[j] < 0) {
            char code[] = "error 0x00000000";
            for (unsigned k = 0; k < 8; ++k)
                code[15-k] = "0123456789abcdef"[((uint32_t)handles[j] >> (4*k)) & 15];
            note(fd,code);
            continue;
        }
        note(fd, "Handle OK");
        modules[used++] = (OrbisKernelModule)handles[j];
    }
    if (!used) return 0;
    int ok = 1;
    for (size_t i = 0; imports[i]; ++i) {
        size_t j;
        for (j = 0; j < used; ++j) {
            void *symbol = NULL;
            if (!sceKernelDlsym(modules[j],imports[i],&symbol) && symbol) break;
        }
        if (j == used) {
            if (ok) note(fd, "Unavailable imports");
            note(fd, imports[i]);
            ok = 0;
        }
    }
    return ok;
}

int server_imports_ready(void) { return check_imports(-1); }
