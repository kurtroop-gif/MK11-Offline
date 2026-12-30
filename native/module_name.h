#pragma once
#include <stddef.h>
// Kernel module records may contain a sandbox path or a bare name.
static const char *module_leaf(const char *path, size_t capacity) {
    const char *leaf = path;
    for (size_t i = 0; i < capacity; ++i) {
        if (!path[i]) return leaf;
        if (path[i] == '/' || path[i] == 92) leaf = path + i + 1;
    }
    return NULL;
}

static char module_lower(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c + ('a'-'A')) : c;
}

static int module_equals(const char *name, const char *value) {
    while (*value) if (module_lower(*name++) != module_lower(*value++)) return 0;
    return *name == 0;
}

static inline int module_matches(const char *name, const char *stem) {
    if (!name) return 0;
    while (*stem) if (module_lower(*name++) != module_lower(*stem++)) return 0;
    return !*name || module_equals(name, ".sprx") || module_equals(name, ".prx") ||
           module_equals(name, ".so");
}
