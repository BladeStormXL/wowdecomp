#pragma once

#include <cstdint>
#include "engine/storm/stpl.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitState.h"

/** The spells of a trade skill that the player knows. */
struct TRADESKILLLINE : public TSHashObject<TRADESKILLLINE, HASHKEY_NONE> {
    TSGrowableArray<int32_t> spells;
};

/** The spell that gives the player the use of a kind of weapon or armour. */
struct PROFICIENCYSPELL : public TSHashObject<PROFICIENCYSPELL, HASHKEY_NONE> {
    int32_t m_spellId;
};

/** How long an enchantment lasts, told before the item was there. */
struct PlayerPendingItemExpiration : public TSLinkedNode<PlayerPendingItemExpiration> {
    WOWGUID m_itemGuid;
    int32_t m_slot;
    int32_t m_duration;
};

/** A dance made by a player: its moves, played one after the other. */
struct PlayerDance {
    int16_t* m_moves;
    int32_t m_start;
    int32_t m_count;
};

// Farsight and automatic combat, not the PLAYER_FLAGS of the server.
enum COMBAT_MODE_FLAGS : uint32_t {
    COMBAT_MODE_NONE                        = 0x00000000u,
    COMBAT_MODE_FAR_SIGHT                   = 0x00000001u,
    COMBAT_MODE_AUTO_COMBAT                 = 0x00000002u,
    COMBAT_MODE_AUTO_RANGED                 = 0x00000004u,
    COMBAT_MODE_EXIT_WHEN_NOT_REPEATING     = 0x00000008u,
    COMBAT_MODE_AUTO_MASK                   = 0x0000000Eu,
};

/** What a player learnt that no field of the server says. */
struct PlayerKnowledge {
    TSHashTable<TRADESKILLLINE, HASHKEY_NONE> m_tradeSkillLines;
    TSHashTable<PROFICIENCYSPELL, HASHKEY_NONE> m_proficiencySpells;
    TSGrowableArray<int32_t> m_equipBypassSkills;
    TSGrowableArray<int32_t> m_companionSpells;
};

/** What a player wears and carries. */
struct PlayerItems {
    CGBag_C m_bag; // the slots of the fields as a bag: what it wears, its backpack, its bank, its keys
    CGUnitVirtualItem m_virtualItems [NUM_VIRTUAL_MONSTER_SLOTS] = {};
    int32_t m_gemCounts [4] = {}; // the gems of what it wears, by the bit of their SOCKET_COLOR
    TSExplicitList<PlayerPendingItemExpiration, 0> m_pendingItemExpirations;
    uint32_t m_pendingItemCacheCount = 0;
};

/** What a player strikes at by itself, and whether it looks elsewhere. */
struct PlayerCombatMode {
    uint32_t m_combatModeFlags = COMBAT_MODE_FLAGS::COMBAT_MODE_NONE; // COMBAT_MODE_FLAGS
    uint32_t m_combatModeTime = 0;
    WOWGUID m_combatTarget = WOWGUID();
};

/** The body or the chest a player takes from. */
struct PlayerLooting {
    WOWGUID m_lootTarget = WOWGUID();
    uint8_t m_autoLoot = 0;
};

/** The dance a player is in, and the move it is at. */
struct PlayerDancing {
    PlayerDance* m_dance = nullptr; // the player owns it
    int32_t m_danceMoveIndex = 0;
};

/** How long the own character was played, and the time of the answer that said it. */
struct PlayerPlayedTime {
    int32_t m_playedTime = -1; // seconds, -1 until the server has said it
    uint32_t m_playedTimeBase = 0;
};

/**
 * What the client keeps of a player beside its fields: what it keeps of every unit, then this. Every player has one,
 * from its birth to its death, in a box of its own kind instead of that of the other units.
 */
struct PlayerState : UnitState {
    // How the client shows it standing. The own character leads and the server follows.
    UNITSTANDSTATE m_clientStandState = UNIT_STANDING;
    uint32_t m_pvpCooldownTimestamp = 0;
    uint32_t m_actionButtonsPending = 0;

    PlayerKnowledge m_knowledge;
    PlayerItems m_items;
    PlayerCombatMode m_combatMode;
    PlayerLooting m_looting;
    PlayerDancing m_dancing;
    PlayerPlayedTime m_played;
};

inline PlayerState& Player::State() const {
    return static_cast<PlayerState&>(*this->Object()->m_state);
}
