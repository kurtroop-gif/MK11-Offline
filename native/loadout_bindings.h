#pragma once
#include "storage.h"
#include <stddef.h>

int loadout_bindings_ready(void);
int loadout_serialize(const FighterPreset *preset);
int loadout_deserialize(uint32_t fighter_id, uint32_t variation_slot,
                        FighterPreset *out);

int loadout_log_snapshot(const FighterPreset *preset);
uint64_t loadout_resolve_addr(uint64_t base, uint64_t offset);
// Local buffer ends with char name[32]. Failure leaves out untouched.
int loadout_snapshot_from_context(const void *ctx, size_t available, loadout_preset_t *out);
// Caller must supply a live buffer of at least the configured context size.
void loadout_on_commit(const void *ctx);

// Local preset field masks, independent of runtime memory offsets.
enum {
    LOADOUT_FIGHTER_ID = 1u << 0, LOADOUT_VARIATION_SLOT = 1u << 1,
    LOADOUT_SKIN_ID = 1u << 2, LOADOUT_INTRO_ID = 1u << 3,
    LOADOUT_VICTORY_ID = 1u << 4, LOADOUT_ABILITIES = 1u << 5,
    LOADOUT_GEAR_IDS = 1u << 6, LOADOUT_NAME = 1u << 7,
    LOADOUT_ALL_FIELDS = (1u << 8) - 1
};
// Returns zero for an unknown or null key.
uint32_t loadout_lookup_field(const char *key);

// Number of distinct configuration keys applied (0-12).
int loadout_load_offsets(void);

typedef struct {
    unsigned offsets_set, fields_set, align_ok, ability_count_set, bounds_ok;
    uint64_t ctx_size;
} loadout_status_t;

loadout_status_t loadout_validate_bindings(void);
