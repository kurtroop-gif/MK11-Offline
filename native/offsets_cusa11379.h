#pragma once
// /system_data/priv/appmeta/CUSA11379/param.sfo
// TITLE_ID=CUSA11379 VERSION=01.00 APP_VER=01.30 CATEGORY=gp
// CUSA11379. Zero means unconfigured. Supply verified values manually.
#define MK_CAPTURE_ADDR 0x0
#define MK_RESTORE_ADDR 0x0
#define MK_PRESETS_OFFSET 0x0
#define MK_KRYPT_OFFSET 0x0
#define MK_CHARACTER_OFFSET 0x0
#define MK_SLOT_OFFSET 0x0
#define MK_SKIN_OFFSET 0x0
#define MK_GEAR_OFFSET 0x0
#define MK_INTRO_OFFSET 0x0
#define MK_VICTORY_OFFSET 0x0
#define MK_ABILITIES_OFFSET 0x0
#define MK_COINS_OFFSET 0x0
#define MK_SOULS_OFFSET 0x0
#define MK_HEARTS_OFFSET 0x0
#define MK_CHESTS_OFFSET 0x0
#define MK_OBJECTS_OFFSET 0x0

#define OFFSET_LOADOUT_COMMIT_FN 0x0
#define OFFSET_PROFILE_RESET_FN 0x0
#define OFFSET_FIGHTER_DATA_GET_FN 0x0

// Verified readable context length and byte offsets required before use.
// Zero is reserved for unconfigured values.
#define LOADOUT_CTX_SIZE 0x0
#define FIELD_FIGHTER_ID 0x0
#define FIELD_VARIATION_SLOT 0x0
#define FIELD_SKIN_ID 0x0
#define FIELD_INTRO_ID 0x0
#define FIELD_VICTORY_ID 0x0
#define FIELD_ABILITY_COUNT 0x0
#define FIELD_ABILITIES 0x0
#define FIELD_GEAR_IDS 0x0

// ASCII file offsets in logs/eboot.bin only (not runtime addresses).
// mEquipmentData: 0x51a0732
// mLoadoutName: 0x51a0741
// SetLoadout: 0x518b5fb 0x518b657 0x51a14a8 0x51a14be 0x51a14d9
// mSkin: 0x30cd25d 0x50a31d5 0x50a3305 0x50ac27b 0x50b0242
// mIntro: 0x5211c4f 0x5212665
// mVictory:
// LoadoutData ASCII file offsets only: 0x52639a1 0x5263b71 0x5263eb0 0x5263fe1 0x5264001
#define WALLET_ENQUEUE_ADDR 0x0
#define WALLET_LOOKUP_ADDR 0x0
