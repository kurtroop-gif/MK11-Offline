#pragma once
#include <stdint.h>

enum { MAX_PRESETS = 256, MAX_ABILITIES = 8, MAP_WORDS = 1024 };
enum { KRYPT_BITS_PER_WORD = 32, KRYPT_ID_LIMIT = MAP_WORDS * KRYPT_BITS_PER_WORD };

// Format v1 uses little-endian uint32_t throughout. These are local
// capacities, independent of the game's in-memory representation.
typedef struct {
    union { uint32_t character_id, fighter_id; };
    uint32_t variation_slot, skin_id, gear_ids[3];
    uint32_t intro_id;
    union { uint32_t victory_pose_id, victory_id; };
    uint32_t ability_count, abilities[MAX_ABILITIES];
} FighterPreset;

typedef struct {
    uint32_t coins, souls, hearts;
    // ID n corresponds to word n / 32, bit n % 32.
    uint32_t opened_chests[MAP_WORDS], opened_objects[MAP_WORDS];
} KryptState;

typedef struct {
    // MK11 v2 stores only this Krypt payload. See LegacyState for v1.
    KryptState krypt;
} OfflineState;

// Local slot policy, overridable at compile time.
#ifndef LOADOUT_SLOT_COUNT
#define LOADOUT_SLOT_COUNT 5u
#endif

// MKLD v2 keeps the explicit count and all eight ability IDs. MKLD v1
// had three fixed IDs and no count. Names include a terminating NUL.
typedef struct loadout_preset {
    uint32_t fighter_id;
    uint32_t variation_slot;
    uint32_t skin_id;
    uint32_t intro_id;
    uint32_t victory_id;
    uint32_t gear_ids[3];
    uint32_t abilities[MAX_ABILITIES];
    uint32_t ability_count;
    char name[32];
} loadout_preset_t;

_Static_assert(sizeof(loadout_preset_t) == 100, "Unexpected loadout preset layout");
