static int r2_copy(void *dest, uintptr_t src, size_t size) {
    void *lo = 0, *hi = 0;
    int prot = 0;
    if (!src || sceKernelQueryMemoryProtection((void *)src, &lo, &hi, &prot) ||
        !(prot & 1) || src < (uintptr_t)lo || src >= (uintptr_t)hi ||
        size > (uintptr_t)hi - src) return 0;
    memcpy(dest, (void *)src, size);
    return 1;
}


// R2-09: the PS4 reset copies the saved word into the working word.
// Only products from the verified offline catalogue qualify.
#include "offsets.h"
#define R2_ENABLED (UINT64_C(1) << 32)
static int r2_catalogue_id(uint32_t id) {
    switch(id) {
    case 1200: case 1213: case 1202: case 1204: case 1211:
    case 1212: case 1210: case 302: case 0: case 702: return 1;
    default: return 0;
    }
}
#include "shop35.h"
