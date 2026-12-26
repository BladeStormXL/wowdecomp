#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/models/M2Model.h"
#include "engine/storm/stpl.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/entities/items/Items.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/network/Types.h"

class CDataStore;
class SpellRec;
class SpellVisualKitRec;

class PlaySpellVisuaKitData {
    public:
    enum LIGHTNING_ATTACHMENT : int32_t {
        NONE = -1,
    };

    const SpellRec* m_spellRec;
    const SpellVisualKitRec* m_impactVisualKit;
    SPELL_VISUAL_KIT_TYPE m_kitType;
    C3Vector* m_position;
    WOWGUID m_transportGUID;
    BOOL m_playAnim;
    BOOL m_harmful;
    BOOL m_skipBeamWait;
    uint32_t m_lightningAttachment;
    WOWGUID m_someGUID;
    uint32_t m_effectFadeTime;

    PlaySpellVisuaKitData(const SpellRec* spellRec, const SpellVisualKitRec* impactVisualKit, SPELL_VISUAL_KIT_TYPE kitType);
};

int32_t ClientPlaySpellVisualHandler(WOWGUID guid, void* param);
void EnumVisibleForAuraEffect(const SpellRec* spell, int32_t display, int32_t flags);
int32_t Packet_SMSG_LEARNED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_REMOVED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SUPERCEDED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_INITIAL_SPELLS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

// SMSG_ACTION_BUTTONS state byte.
enum ACTION_BUTTONS_STATE : uint8_t {
    ACTION_BUTTONS_STATE_LOAD = 0, // Reads the buttons only.
    ACTION_BUTTONS_STATE_LOAD_AND_APPLY = 1, // Reads the buttons and puts the valid ones on the action bar.
    ACTION_BUTTONS_STATE_PENDING = 2, // No buttons follow; marks the player's buttons as pending.
};

int32_t Packet_SMSG_ACTION_BUTTONS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_SEND_UNLEARN_SPELLS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
void Spell_C_SeedMissileTrajectorySequence(uint32_t guidLow);
int32_t GetModalNextSpell();

// SPELL_AURA_CHANGE_MODEL_FOR_ALL_HUMANOIDS misc value B bits (GetVisibleAuraEffectFlags).
// With HOSTILE_PLAYERS_ONLY, IsHostileCritter keeps only players hated by the active player.
enum AURA_CHANGE_MODEL_FLAGS : uint32_t {
    AURA_CHANGE_MODEL_HOSTILE_PLAYERS_ONLY = 0x1,
};

uint32_t GetVisibleAuraEffectDisplay();
uint32_t GetVisibleAuraEffectFlags();

struct InitialSpellStruct {
    uint32_t m_spellId;
    uint16_t m_slot;
    uint16_t unused_0006;
};

/** The spells of a player: learned and forgotten, cast time and rank, glyphs, runes, what the action bar holds. */
namespace Players {
    inline float GetRuneRegen(Player player, int32_t i) {
#if defined(WOWDECOMP_ASSERTIONS)
        constexpr int32_t NUM_RUNE_TYPES = CGPlayerLocalData::NUM_RUNE_TYPES;
        STORM_ASSERT(i >= 0 && i < NUM_RUNE_TYPES);
#endif
        return player.PlayerData().m_playerRuneRegen1[i];
    }

    inline uint32_t GetNoReagentCostMask(Player player, int32_t i) {
        STORM_ASSERT(i >= 0 && i < NUM_SPELL_CLASSES_MASK);
        return player.PlayerData().m_playerNoReagentCost1[i];
    }

    inline uint32_t GetGlyphSlot(Player player, uint32_t index) {
        STORM_ASSERT(index < 6);
        return player.PlayerData().m_playerFieldGlyphSlots1[index];
    }

    inline uint32_t GetGlyph(Player player, uint32_t index) {
        STORM_ASSERT(index < 6);
        return player.PlayerData().m_playerFieldGlyphs1[index];
    }

    inline bool IsGlyphSlotEnabled(Player player, uint32_t index) {
        STORM_ASSERT(index < 6);
        return (player.PlayerData().m_playerGlyphsEnabled & (1 << index)) != 0;
    }

    inline uint32_t GetGlyphFieldIndex(uint32_t offset) {
        return (offset - offsetof(CGPlayerLocalData, m_playerFieldGlyphs1)) / sizeof(uint32_t);
    }

    void AddKnownSpell(Player player, int32_t spellID, int32_t slot, BOOL learned, int32_t addToBook);
    Item EquippedItemMeetSpellRequirements(Player player, const SpellRec* spell, uint32_t slotMask);
    void CastRandomCritter(Player player);
    void DelKnownSpell(Player player, int32_t spellId, BOOL silent);
    extern uint32_t s_visibleAuraEffectDisplay;
    extern uint32_t s_visibleAuraEffectFlags;
    extern int32_t s_actionButtons[144];
    extern TSGrowableArray<InitialSpellStruct> s_initialSpells;
}
