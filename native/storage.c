#include "loadout_bindings.h"
#include "kernel_io.h"
#include <string.h>

#ifndef STATE_DIR
#define STATE_DIR "/data/mk11_offline"
#endif
#if MK11_ENABLE_SELFTEST_V2
#define STORAGE_DIR STATE_DIR "/selftest"
#else
#define STORAGE_DIR STATE_DIR
#endif
#define STATE STORAGE_DIR "/state.bin"
#define LOADOUTS STORAGE_DIR "/loadouts.bin"

// Little-endian header. CRC covers the exact payload, including unused slots.
typedef struct {
    char magic[4];
    uint32_t version, bytes, crc;
} Header;

// Only the importer understands the old mixed state and 76-byte loadout records.
typedef struct {
    uint32_t count;
    FighterPreset presets[MAX_PRESETS];
    KryptState krypt;
} LegacyState;
typedef struct {
    uint32_t fighter_id, variation_slot, skin_id, intro_id, victory_id;
    uint32_t abilities[3], gear_ids[3];
    char name[32];
} LegacyPreset;
typedef struct { uint32_t count; LegacyPreset entries[MAX_PRESETS]; } LegacyTable;
typedef struct { uint32_t count; loadout_preset_t entries[MAX_PRESETS]; } Table;
typedef union { LegacyState old; KryptState current; } StateImage;
typedef union { LegacyTable old; Table current; } TableImage;
_Static_assert(sizeof(Header) == 16 && sizeof(LegacyState) == 25616 &&
               sizeof(LegacyTable) == 19460 && sizeof(KryptState) == 8204 &&
               sizeof(Table) == 25604, "disk layout changed");

typedef struct {
    const char *path, *tmp, *bak, *bak_tmp, *magic;
    size_t legacy_size, size;
} File;
#define FILE_SPEC(path, magic, old, current) \
    {path, path ".tmp", path ".bak", path ".bak.tmp", magic, sizeof(old), sizeof(current)}
static const File state_file = FILE_SPEC(STATE, "MK11", LegacyState, KryptState);
static const File table_file = FILE_SPEC(LOADOUTS, "MKLD", LegacyTable, Table);

// Single caller. Keep large disk images off the plugin stack. The original
// image stays intact until the staged replacement and backup are both synced.
static StateImage state;
static TableImage source;
static Table table;
static loadout_preset_t active_preset;
static int active_valid;
enum { CORRUPT = -10, VERSION = 2 };

static uint32_t crc32_bytes(const void *data, size_t len) {
    const unsigned char *p = data;
    uint32_t crc = UINT32_MAX;
    while (len--) {
        crc ^= *p++;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
    }
    return ~crc;
}

static int valid_preset(const loadout_preset_t *p) {
    if (!p || p->variation_slot >= LOADOUT_SLOT_COUNT ||
        p->ability_count > MAX_ABILITIES) return 0;
    for (size_t i = 0; i < sizeof p->name; ++i)
        if (!p->name[i]) return 1;
    return 0;
}

static int valid_image(const File *file, unsigned version, const void *image) {
    if (file == &state_file) {
        if (version == VERSION) return 1;
        const LegacyState *s = &((const StateImage *)image)->old;
        if (s->count > MAX_PRESETS) return 0;
        for (uint32_t i = 0; i < s->count; ++i)
            if (s->presets[i].ability_count > MAX_ABILITIES) return 0;
        return 1;
    }
    const TableImage *t = image;
    if (version == 1) return t->old.count <= MAX_PRESETS;
    if (t->current.count > MAX_PRESETS) return 0;
    for (uint32_t i = 0; i < t->current.count; ++i)
        if (!valid_preset(&t->current.entries[i])) return 0;
    return 1;
}

static int transfer(int fd, void *data, size_t left, int writing) {
    unsigned char *p = data;
    while (left) {
        size_t n = writing ? sceKernelWrite(fd, p, left) : sceKernelRead(fd, p, left);
        if (n > left) return STORAGE_ERROR;
        if (!n) return CORRUPT;
        p += n;
        left -= n;
    }
    return STORAGE_OK;
}

static int read_image(const File *file, const char *path, void *image, Header *h) {
    if (!file || !path || !image || !h) return STORAGE_ERROR;
#if MK11_ENABLE_SELFTEST_V2
    selftest_trace("v2:read_open ");
    selftest_trace(path);
    selftest_trace("\n");
#endif
    int fd = sceKernelOpen(path, O_RDONLY, 0);
    if (fd < 0) return IO_MISSING(fd) ? STORAGE_EMPTY : STORAGE_ERROR;
    int rc = transfer(fd, h, sizeof *h, 0);
    if (!rc && memcmp(h->magic, file->magic, 4)) rc = CORRUPT;
    // Do not overwrite a future version with an older backup.
    if (!rc && h->version != 1 && h->version != VERSION) rc = STORAGE_ERROR;
    if (!rc && h->bytes != (h->version == 1 ? file->legacy_size : file->size))
        rc = CORRUPT;
    if (!rc) rc = transfer(fd, image, h->bytes, 0);
    if (!rc) {
        unsigned char extra;
        size_t n = sceKernelRead(fd, &extra, 1);
        if (n > 1) rc = STORAGE_ERROR;
        else if (n || h->crc != crc32_bytes(image, h->bytes) ||
                 !valid_image(file, h->version, image)) rc = CORRUPT;
    }
    return sceKernelClose(fd) ? STORAGE_ERROR : rc;
}

static int read_pair(const File *file, void *image, Header *h) {
    int primary = read_image(file, file->path, image, h);
    if (primary == STORAGE_OK || primary == STORAGE_ERROR) return primary;
    int backup = read_image(file, file->bak, image, h);
    if (backup == STORAGE_OK) return STORAGE_BACKUP;
    return primary == STORAGE_EMPTY && backup == STORAGE_EMPTY ?
        STORAGE_EMPTY : STORAGE_ERROR;
}

static int stage(const char *path, const Header *h, const void *image) {
    if (!path || !h || !image) return STORAGE_ERROR;
#if MK11_ENABLE_SELFTEST_V2
    selftest_trace("v2:stage ");
    selftest_trace(path);
    selftest_trace("\n");
#endif
    int fd = sceKernelOpen(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return STORAGE_ERROR;
    int failed = transfer(fd, (void *)h, sizeof *h, 1) ||
                 transfer(fd, (void *)image, h->bytes, 1) || sceKernelFsync(fd);
    return sceKernelClose(fd) || failed ? STORAGE_ERROR : STORAGE_OK;
}

static int publish(const File *file, int prior, const Header *old,
                   const void *previous, const void *next) {
    Header h = {{0}, VERSION, file->size, crc32_bytes(next, file->size)};
    memcpy(h.magic, file->magic, 4);
    sceKernelMkdir(STORAGE_DIR, 0777);
    if (stage(file->tmp, &h, next)) return STORAGE_ERROR;
    if (prior == STORAGE_OK && stage(file->bak_tmp, old, previous)) return STORAGE_ERROR;
    // Neither live file changes until the primary rename succeeds. A crash
    // between renames leaves a complete new primary and the older backup.
#if MK11_ENABLE_SELFTEST_V2
    selftest_trace("v2:rename_primary\n");
#endif
    if (sceKernelRename(file->tmp, file->path)) return STORAGE_ERROR;
    if (prior == STORAGE_OK && sceKernelRename(file->bak_tmp, file->bak))
        return STORAGE_ERROR;
    return STORAGE_OK;
}

static uint32_t find_key(uint32_t id, uint32_t slot) {
    for (uint32_t i = 0; i < table.count; ++i)
        if (table.entries[i].fighter_id == id && table.entries[i].variation_slot == slot)
            return i;
    return table.count;
}

static int open_table(Header *h) {
    int rc = read_pair(&table_file, &source, h);
    if (rc < 0) return rc;
    if (rc != STORAGE_EMPTY && h->version == VERSION) {
        memcpy(&table, &source.current, sizeof table);
        return rc;
    }
#if MK11_ENABLE_SELFTEST_V2
    selftest_trace("v2:table_init\n");
#endif
    memset(&table, 0, sizeof table);
    if (rc == STORAGE_EMPTY) return rc;
    // v1 MKLD had no count per record. Keep all three slots, even zero IDs.
    for (uint32_t i = 0; i < source.old.count; ++i) {
        const LegacyPreset *p = &source.old.entries[i];
        loadout_preset_t *q = &table.entries[i];
        q->fighter_id = p->fighter_id;
        q->variation_slot = p->variation_slot;
        q->skin_id = p->skin_id;
        q->intro_id = p->intro_id;
        q->victory_id = p->victory_id;
        memcpy(q->gear_ids, p->gear_ids, sizeof p->gear_ids);
        memcpy(q->abilities, p->abilities, sizeof p->abilities);
        memcpy(q->name, p->name, sizeof p->name);
        q->ability_count = 3;
        if (!valid_preset(q) || find_key(q->fighter_id, q->variation_slot) != i)
            return STORAGE_CONFLICT;
        ++table.count;
    }
    return rc;
}

static void copy_fighter(loadout_preset_t *dst, const FighterPreset *src) {
    dst->fighter_id = src->fighter_id;
    dst->variation_slot = src->variation_slot;
    dst->skin_id = src->skin_id;
    dst->intro_id = src->intro_id;
    dst->victory_id = src->victory_id;
    memcpy(dst->gear_ids, src->gear_ids, sizeof dst->gear_ids);
    dst->ability_count = src->ability_count;
    memcpy(dst->abilities, src->abilities, sizeof dst->abilities);
}

// Preflight the complete merge. Never choose between divergent same-key
// records. A matching 3-slot v1 table may be extended by the legacy state.
static int migrate(const Header *sh) {
    const LegacyState *s = &state.old;
    if (s->count) {
        Header th = {0};
        int prior = open_table(&th);
        if (prior < 0) return prior;
        int changed = prior != STORAGE_OK || th.version == 1;
        for (uint32_t i = 0; i < s->count; ++i) {
            const FighterPreset *p = &s->presets[i];
            for (uint32_t j = 0; j < i; ++j)
                if (s->presets[j].fighter_id == p->fighter_id &&
                    s->presets[j].variation_slot == p->variation_slot)
                    return STORAGE_CONFLICT;
            uint32_t index = find_key(p->fighter_id, p->variation_slot);
            if (index >= MAX_PRESETS || p->variation_slot >= LOADOUT_SLOT_COUNT)
                return STORAGE_CONFLICT;
            loadout_preset_t candidate = {0};
            copy_fighter(&candidate, p);
            loadout_preset_t *dst = &table.entries[index];
            if (index < table.count) {
                memcpy(candidate.name, dst->name, sizeof candidate.name);
                if (!memcmp(&candidate, dst, sizeof candidate)) continue;
                if (th.version != 1 || index >= source.old.count ||
                    memcmp(&candidate, dst, offsetof(loadout_preset_t, abilities)) ||
                    memcmp(candidate.abilities, dst->abilities, sizeof source.old.entries[0].abilities))
                    return STORAGE_CONFLICT;
            } else ++table.count;
            memcpy(dst, &candidate, sizeof candidate);
            changed = 1;
        }
        // Commit presets first. If state publication fails, a retry matches
        // identical records and never duplicates them or rotates a good backup.
        if (changed && publish(&table_file, prior, &th, &source, &table))
            return STORAGE_ERROR;
    }
    // Preserve the original mixed image separately. A fallback to state.bin.bak
    // must never re-import obsolete fighters after later loadout edits.
    if (stage(STATE ".v1.tmp", sh, &state) ||
        sceKernelRename(STATE ".v1.tmp", STATE ".v1")) return STORAGE_ERROR;
    Header previous = {{'M','K','1','1'}, VERSION, sizeof(KryptState),
                       crc32_bytes(&s->krypt, sizeof s->krypt)};
    return publish(&state_file, STORAGE_OK, &previous, &s->krypt, &s->krypt);
}

static int open_state(Header *h) {
    int rc = read_pair(&state_file, &state, h);
    if (rc < 0 || rc == STORAGE_EMPTY || h->version == VERSION) return rc;
    int result = migrate(h);
    if (result) return result;
    memcpy(&state.current, &state.old.krypt, sizeof state.current);
    h->version = VERSION;
    h->bytes = sizeof state.current;
    h->crc = crc32_bytes(&state.current, h->bytes);
    return rc;
}

int storage_load(OfflineState *out) {
    if (!out) return STORAGE_ERROR;
    Header h;
    int rc = open_state(&h);
    if (rc == STORAGE_OK || rc == STORAGE_BACKUP)
        memcpy(&out->krypt, &state.current, sizeof state.current);
    return rc;
}

int storage_save(const OfflineState *in) {
    if (!in) return STORAGE_ERROR;
    Header h = {0};
    int rc = open_state(&h);
    if (rc < 0) return rc;
    return publish(&state_file, rc, &h, &state, &in->krypt);
}

static int prepare_table(Header *h) {
    Header sh;
    int rc = read_pair(&state_file, &state, &sh);
    if ((rc == STORAGE_OK || rc == STORAGE_BACKUP) && sh.version == 1) {
        int result = migrate(&sh);
        if (result) return result;
    }
    return open_table(h);
}

static int save_preset(const loadout_preset_t *p, int keep_name) {
    if (!valid_preset(p)) return STORAGE_ERROR;
    Header h = {0};
    int rc = prepare_table(&h);
    if (rc < 0) return rc;
    uint32_t i = find_key(p->fighter_id, p->variation_slot);
    if (i == MAX_PRESETS) return STORAGE_ERROR;
    loadout_preset_t next;
    memcpy(&next, p, sizeof next);
    if (i < table.count) {
        if (keep_name) memcpy(next.name, table.entries[i].name, sizeof next.name);
        if (!active_valid || memcmp(&active_preset, &table.entries[i], sizeof next)) {
            memcpy(&active_preset, &table.entries[i], sizeof next);
            active_valid = 1;
        }
        if (rc == STORAGE_OK && h.version == VERSION &&
            !memcmp(&active_preset, &next, sizeof next)) return STORAGE_OK;
    } else ++table.count;
    memcpy(&table.entries[i], &next, sizeof next);
    rc = publish(&table_file, rc, &h, &source, &table);
    if (!rc) {
        memcpy(&active_preset, &next, sizeof next);
        active_valid = 1;
    }
    return rc;
}

int loadout_store_save(const loadout_preset_t *p) {
    return save_preset(p, 0);
}

int loadout_store_load(uint32_t fighter, uint32_t slot, loadout_preset_t *out) {
    if (!out) return STORAGE_ERROR;
    Header h;
    int rc = prepare_table(&h);
    if (rc < 0) return rc;
    uint32_t i = find_key(fighter, slot);
    if (i == table.count) return STORAGE_EMPTY;
    memcpy(&active_preset, &table.entries[i], sizeof active_preset);
    active_valid = 1;
    memcpy(out, &active_preset, sizeof *out);
    return rc;
}

int loadout_serialize(const FighterPreset *p) {
    if (!p) return STORAGE_ERROR;
    loadout_preset_t record = {0};
    copy_fighter(&record, p);
    return save_preset(&record, 1);
}

int loadout_deserialize(uint32_t id, uint32_t slot, FighterPreset *out) {
    if (!out) return STORAGE_ERROR;
    loadout_preset_t record;
    int rc = loadout_store_load(id, slot, &record);
    if (rc != STORAGE_OK && rc != STORAGE_BACKUP) return rc;
    out->fighter_id = record.fighter_id;
    out->variation_slot = record.variation_slot;
    out->skin_id = record.skin_id;
    out->intro_id = record.intro_id;
    out->victory_id = record.victory_id;
    memcpy(out->gear_ids, record.gear_ids, sizeof out->gear_ids);
    out->ability_count = record.ability_count;
    memcpy(out->abilities, record.abilities, sizeof out->abilities);
    return rc;
}

KryptResult krypt_credit(KryptState *s, KryptReward reward) {
    if (!s) return KRYPT_INVALID;
    if (reward.coins < 0 || reward.souls < 0 || reward.hearts < 0)
        return KRYPT_NEGATIVE;

    // Validate the entire reward before changing any one balance.
    if (reward.coins > UINT32_MAX - s->coins ||
        reward.souls > UINT32_MAX - s->souls ||
        reward.hearts > UINT32_MAX - s->hearts)
        return KRYPT_OVERFLOW;
    s->coins += (uint32_t)reward.coins;
    s->souls += (uint32_t)reward.souls;
    s->hearts += (uint32_t)reward.hearts;
    return KRYPT_OK;
}

KryptResult krypt_open(KryptState *s, KryptKind kind, uint64_t id, KryptReward reward) {
    if (!s || id >= KRYPT_ID_LIMIT) return KRYPT_INVALID;
    uint32_t *map;
    switch (kind) {
        case KRYPT_CHEST: map = s->opened_chests; break;
        case KRYPT_OBJECT: map = s->opened_objects; break;
        default: return KRYPT_INVALID;
    }
    uint32_t *word = &map[id / KRYPT_BITS_PER_WORD];
    uint32_t mask = UINT32_C(1) << (id % KRYPT_BITS_PER_WORD);
    if (*word & mask) return KRYPT_ALREADY_OPEN;

    KryptResult rc = krypt_credit(s, reward);
    if (rc == KRYPT_OK) *word |= mask;
    return rc;
}
