#include "kernel_io.h"
#include "loadout_bindings.h"
#include "offsets_cusa11379.h"
#include <string.h>

#ifndef STATE_DIR
#define STATE_DIR "/data/mk11_offline"
#endif

enum {
    IDX_OFFSET_LOADOUT_COMMIT_FN,
    IDX_OFFSET_PROFILE_RESET_FN,
    IDX_OFFSET_FIGHTER_DATA_GET_FN,
    IDX_FIELD_FIGHTER_ID,
    IDX_FIELD_VARIATION_SLOT,
    IDX_FIELD_SKIN_ID,
    IDX_FIELD_INTRO_ID,
    IDX_FIELD_VICTORY_ID,
    IDX_FIELD_ABILITY_COUNT,
    IDX_FIELD_ABILITIES,
    IDX_FIELD_GEAR_IDS,
    IDX_LOADOUT_CTX_SIZE,
    KEY_COUNT
};
static const char *const keys[KEY_COUNT] = {
    "OFFSET_LOADOUT_COMMIT_FN",
    "OFFSET_PROFILE_RESET_FN",
    "OFFSET_FIGHTER_DATA_GET_FN",
    "FIELD_FIGHTER_ID",
    "FIELD_VARIATION_SLOT",
    "FIELD_SKIN_ID",
    "FIELD_INTRO_ID",
    "FIELD_VICTORY_ID",
    "FIELD_ABILITY_COUNT",
    "FIELD_ABILITIES",
    "FIELD_GEAR_IDS",
    "LOADOUT_CTX_SIZE",
};
static const uint64_t defaults[KEY_COUNT] = {
    OFFSET_LOADOUT_COMMIT_FN,
    OFFSET_PROFILE_RESET_FN,
    OFFSET_FIGHTER_DATA_GET_FN,
    FIELD_FIGHTER_ID,
    FIELD_VARIATION_SLOT,
    FIELD_SKIN_ID,
    FIELD_INTRO_ID,
    FIELD_VICTORY_ID,
    FIELD_ABILITY_COUNT,
    FIELD_ABILITIES,
    FIELD_GEAR_IDS,
    LOADOUT_CTX_SIZE,
};

// Optional diagnostics are independent of the 12 required binding keys.
static uint64_t pending_wallet[2], wallet[2];
void wallet_trace_addresses(uint64_t *enqueue, uint64_t *lookup) {
    *enqueue = wallet[0];
    *lookup = wallet[1];
}
static int parsed_keys;
static uint64_t overrides[KEY_COUNT];
static const uint64_t *settings = defaults;

static int key_equal(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

static int parse_setting(char *line, uint64_t *values, unsigned *seen) {
    if (!*line || *line == '#' || *line == ';') return 0;
    char *v = line;
    while (*v && *v != '=') ++v;
    if (!*v) return -1;
    *v++ = 0;
    if (v[0] != '0' || (v[1] != 'x' && v[1] != 'X') || !v[2]) return -1;
    uint64_t value = 0;
    for (v += 2; *v; ++v) {
        unsigned digit;
        if (*v >= '0' && *v <= '9') digit = *v - '0';
        else if (*v >= 'a' && *v <= 'f') digit = *v - 'a' + 10;
        else if (*v >= 'A' && *v <= 'F') digit = *v - 'A' + 10;
        else return -1;
        if (value > (UINT64_MAX >> 4)) return -1;
        value = (value << 4) | digit;
    }
    if (key_equal(line, "FIELD_ABILITIES_ARRAY")) line = "FIELD_ABILITIES";
    else if (key_equal(line, "FIELD_GEAR_IDS_ARRAY")) line = "FIELD_GEAR_IDS";
    if (key_equal(line, "WALLET_ENQUEUE_ADDR")) {
        pending_wallet[0] = value;
        return 0;
    }
    if (key_equal(line, "WALLET_LOOKUP_ADDR")) {
        pending_wallet[1] = value;
        return 0;
    }
    for (size_t i = 0; i < KEY_COUNT; ++i) {
        if (key_equal(line, keys[i])) {
            values[i] = value;
            *seen |= 1u << i;
            return 0;
        }
    }
    return -1;
}

// Called at startup, before callbacks. Publish only a complete valid file.
static int read_settings(int fd, uint64_t *values) {
    unsigned seen = 0;
    static char block[512], line[128];
    size_t used = 0;
    for (;;) {
        size_t n = sceKernelRead(fd, block, sizeof block);
        if (n > sizeof block) return -1;
        if (!n) break;
        for (size_t i = 0; i < n; ++i) {
            char c = block[i];
            if (c == '\n') {
                if (used && line[used-1] == '\r') --used;
                line[used] = 0;
                if (parse_setting(line, values, &seen)) return -1;
                used = 0;
            } else {
                if (!c || used == sizeof line - 1) return -1;
                line[used++] = c;
            }
        }
    }
    line[used] = 0;
    if (parse_setting(line, values, &seen)) return -1;
    int count = 0;
    for (; seen; seen &= seen - 1) ++count;
    return count;
}

int loadout_load_offsets(void) {
    wallet[0] = pending_wallet[0] = WALLET_ENQUEUE_ADDR;
    wallet[1] = pending_wallet[1] = WALLET_LOOKUP_ADDR;
    parsed_keys = 0;
    settings = defaults;
    int fd = sceKernelOpen(STATE_DIR "/offsets.ini", O_RDONLY, 0);
    if (fd < 0) return 0;
    volatile uint64_t *dst = overrides;
    for (size_t i = 0; i < KEY_COUNT; ++i) dst[i] = defaults[i];
    int rc = read_settings(fd, overrides);
    if (sceKernelClose(fd) || rc < 0) return 0;
    parsed_keys = rc;
    wallet[0] = pending_wallet[0];
    wallet[1] = pending_wallet[1];
    settings = overrides;
    return rc;
}

static char *append_uint(char *dst, uint32_t value) {
    char digits[10];
    unsigned n = 0;
    do {
        digits[n++] = (char)('0' + value % 10);
        value /= 10;
    } while (value);
    while (n) *dst++ = digits[--n];
    return dst;
}

static char *append_ids(char *dst, const uint32_t *ids, size_t count) {
    *dst++ = '[';
    for (size_t i = 0; i < count; ++i) {
        if (i) *dst++ = ',';
        dst = append_uint(dst, ids[i]);
    }
    *dst++ = ']';
    return dst;
}

#ifndef STATE_DIR
#define STATE_DIR "/data/mk11_offline"
#endif

int loadout_log_snapshot(const FighterPreset *p) {
    if (!p || p->ability_count > MAX_ABILITIES) return -1;
    const size_t gear_count = sizeof p->gear_ids / sizeof p->gear_ids[0];
    // Reserve space for labels, delimiters and ten decimal digits per ID.
    char line[128 + 11 * (5 + MAX_ABILITIES + sizeof p->gear_ids / sizeof(uint32_t))];
    char *dst = line;
#define LABEL(s) do { memcpy(dst, s, sizeof(s)-1); dst += sizeof(s)-1; } while (0)
    LABEL("fighter_id="); dst = append_uint(dst, p->fighter_id);
    LABEL(" variation_slot="); dst = append_uint(dst, p->variation_slot);
    LABEL(" skin_id="); dst = append_uint(dst, p->skin_id);
    LABEL(" intro_id="); dst = append_uint(dst, p->intro_id);
    LABEL(" victory_id="); dst = append_uint(dst, p->victory_id);
    LABEL(" abilities="); dst = append_ids(dst, p->abilities, p->ability_count);
    LABEL(" gear_ids="); dst = append_ids(dst, p->gear_ids, gear_count);
#undef LABEL
    *dst++ = '\n';
    int fd = sceKernelOpen(STATE_DIR "/loadout.log", O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) return -1;
    size_t len = (size_t)(dst - line);
    size_t written = sceKernelWrite(fd, line, len);
    return sceKernelClose(fd) == 0 && written == len ? 0 : -1;
}

uint64_t loadout_resolve_addr(uint64_t base, uint64_t offset) {
    return base && offset ? base + offset : 0;
}

// Local adapter contract only. The final 32 bytes hold the inline name.
// No game layout is inferred from this convention.
enum { NAME_BYTES = sizeof(((loadout_preset_t *)0)->name) };
typedef struct { unsigned key; size_t dst, width; } Field;
#define FIELD(key, member) {IDX_FIELD_##key, offsetof(loadout_preset_t, member), \
                            sizeof(((loadout_preset_t *)0)->member)}
static const Field fields[] = {
    FIELD(FIGHTER_ID, fighter_id), FIELD(VARIATION_SLOT, variation_slot),
    FIELD(SKIN_ID, skin_id), FIELD(INTRO_ID, intro_id), FIELD(VICTORY_ID, victory_id),
    FIELD(ABILITY_COUNT, ability_count), FIELD(GEAR_IDS, gear_ids),
    FIELD(ABILITIES, abilities)
};
#undef FIELD
enum { FIELD_COUNT = sizeof fields / sizeof fields[0] };
_Static_assert(KEY_COUNT == 12 && FIELD_COUNT == 8 && MAX_ABILITIES == 8,
               "Update the binding contract and diagnostic counters");

loadout_status_t loadout_validate_bindings(void) {
    uint64_t size = settings[IDX_LOADOUT_CTX_SIZE];
    loadout_status_t s = {.align_ok = !(size & 3u),
                          .ctx_size = size,
                          .ability_count_set = settings[IDX_FIELD_ABILITY_COUNT] != 0,
                          .bounds_ok = size >= NAME_BYTES && size <= PTRDIFF_MAX};
    for (unsigned i = 0; i < 3; ++i) {
        uint64_t address = settings[i];
        s.offsets_set += address != 0;
        if (address & 3u) s.align_ok = 0;
    }
    uint64_t limit = s.bounds_ok ? size - NAME_BYTES : 0;
    for (unsigned i = 0; i < FIELD_COUNT; ++i) {
        uint64_t start = settings[fields[i].key];
        s.fields_set += start != 0;
        if (start & 3u) s.align_ok = 0;
        if (!start || start > limit || fields[i].width > limit - start) {
            s.bounds_ok = 0;
            continue;
        }
        for (unsigned j = 0; j < i; ++j) {
            uint64_t other = settings[fields[j].key];
            if (other < start ? start - other < fields[j].width
                              : other - start < fields[i].width)
                s.bounds_ok = 0;
        }
    }
    return s;
}

int loadout_bindings_ready(void) {
    loadout_status_t s = loadout_validate_bindings();
    return parsed_keys == KEY_COUNT && s.offsets_set == 3 && s.fields_set == FIELD_COUNT &&
           s.ctx_size && s.ability_count_set && s.align_ok && s.bounds_ok;
}

int loadout_snapshot_from_context(const void *ctx, size_t available, loadout_preset_t *out) {
    if (!loadout_bindings_ready() || !ctx || !out) return STORAGE_ERROR;
    size_t size = settings[IDX_LOADOUT_CTX_SIZE];
    if (size > available || size > UINTPTR_MAX - (uintptr_t)ctx) return STORAGE_ERROR;
    const unsigned char *base = ctx;
    loadout_preset_t p = {0};
    for (unsigned i = 0; i < FIELD_COUNT; ++i) {
        const Field *f = &fields[i];
        if (f->key == IDX_FIELD_ABILITIES) continue;
        memcpy((unsigned char *)&p + f->dst, base + settings[f->key], f->width);
    }
    if (p.ability_count > MAX_ABILITIES || p.variation_slot >= LOADOUT_SLOT_COUNT)
        return STORAGE_ERROR;
    memcpy(p.abilities, base + settings[IDX_FIELD_ABILITIES],
           p.ability_count * sizeof p.abilities[0]);
    const unsigned char *name = base + size - NAME_BYTES;
    size_t length = 0;
    while (length < NAME_BYTES && name[length]) ++length;
    if (length == NAME_BYTES) return STORAGE_ERROR;
    memcpy(p.name, name, length);
    memcpy(out, &p, sizeof p);
    return STORAGE_OK;
}

// Unregistered. The caller must own a readable buffer of LOADOUT_CTX_SIZE bytes.
// Only log a validated snapshot. Persistent writes are explicit in the host test.
void loadout_on_commit(const void *ctx) {
    loadout_preset_t p;
    if (loadout_snapshot_from_context(ctx, settings[IDX_LOADOUT_CTX_SIZE], &p)) return;
    FighterPreset log = {.fighter_id=p.fighter_id, .variation_slot=p.variation_slot,
                         .skin_id=p.skin_id, .intro_id=p.intro_id,
                         .victory_id=p.victory_id, .ability_count=p.ability_count};
    memcpy(log.gear_ids, p.gear_ids, sizeof log.gear_ids);
    memcpy(log.abilities, p.abilities, sizeof log.abilities);
    loadout_log_snapshot(&log);
}

// Local conventions only. SetLoadout applies to the entire preset.
static const struct {
    const char *key;
    uint32_t fields;
} field_map[] = {
    {"mEquipmentData", LOADOUT_SKIN_ID | LOADOUT_GEAR_IDS},
    {"mLoadoutName", LOADOUT_NAME},
    {"SetLoadout", LOADOUT_ALL_FIELDS},
    {"mSkin", LOADOUT_SKIN_ID},
    {"mIntro", LOADOUT_INTRO_ID},
    {"mGear", LOADOUT_GEAR_IDS}
};

uint32_t loadout_lookup_field(const char *key) {
    if (!key) return 0;
    for (size_t i = 0; i < sizeof field_map / sizeof field_map[0]; ++i)
        if (!strcmp(key, field_map[i].key)) return field_map[i].fields;
    return 0;
}

