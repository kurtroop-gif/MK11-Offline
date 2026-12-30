#pragma once

#ifndef MK11_ENABLE_SELFTEST_V2
#define MK11_ENABLE_SELFTEST_V2 0
#endif
#include "state_schema.h"

// Serialize all calls on one thread. Load leaves output intact on error.
// First access migrates legacy mixed state. Conflicting records or capacity
// overflow leave the original files untouched. No migration at plugin startup.
enum { STORAGE_CONFLICT = -2, STORAGE_ERROR = -1, STORAGE_OK, STORAGE_BACKUP, STORAGE_EMPTY };
int storage_load(OfflineState *out);
int storage_save(const OfflineState *state);

// In-memory MK11 v2 operations. Persist only successful changes with storage_save.
// Signed inputs allow rejection of negative rewards before narrowing to uint32_t.
typedef struct { int64_t coins, souls, hearts; } KryptReward;
typedef enum { KRYPT_CHEST, KRYPT_OBJECT } KryptKind;
typedef enum {
    KRYPT_OVERFLOW = -3, KRYPT_NEGATIVE = -2, KRYPT_INVALID = -1,
    KRYPT_OK = 0, KRYPT_ALREADY_OPEN = 1
} KryptResult;

KryptResult krypt_credit(KryptState *state, KryptReward reward);
KryptResult krypt_open(KryptState *state, KryptKind kind, uint64_t id, KryptReward reward);

// Separate fixed-size records in loadouts.bin. Same single-thread contract.
// STORAGE_EMPTY indicates an absent key, STORAGE_BACKUP a recovered record.
int loadout_store_save(const loadout_preset_t *p);
int loadout_store_load(uint32_t fighter_id, uint32_t variation_slot,
                       loadout_preset_t *out);

#if MK11_ENABLE_SELFTEST_V2
void selftest_trace(const char *message);
#endif
