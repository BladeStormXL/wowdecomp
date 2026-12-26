#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Explicit enemy and friend factions of a FactionTemplate.dbc record.
constexpr int32_t NUM_FACTION_TEMPLATE_RELATIONS = 4;

// FactionTemplate.dbc flags tested by the client; names follow EnumeratedString FactionTemplate::Flags.
enum FACTION_TEMPLATE_FLAGS : int32_t {
    FACTION_TEMPLATE_FLAG_NONE                       = 0x00000000,
    // Hostile to the active player while they are flagged for contested PvP.
    FACTION_TEMPLATE_FLAG_ATTACK_PVP_ACTIVE_PLAYERS = 0x00001000,
};

// Bits of m_factionGroup, m_friendGroup and m_enemyGroup: 1 << FactionGroup.dbc m_maskID,
// named after the FactionGroup.dbc rows.
enum FACTION_GROUP_MASK : int32_t {
    FACTION_GROUP_MASK_PLAYER   = 0x1,
    FACTION_GROUP_MASK_ALLIANCE = 0x2,
    FACTION_GROUP_MASK_HORDE    = 0x4,
    FACTION_GROUP_MASK_MONSTER  = 0x8,
};

class FactionTemplateRec {
    public:
    int32_t m_ID;
    int32_t m_faction;
    int32_t m_flags; // FACTION_TEMPLATE_FLAGS
    int32_t m_factionGroup; // FACTION_GROUP_MASK
    int32_t m_friendGroup;
    int32_t m_enemyGroup;
    int32_t m_enemies [NUM_FACTION_TEMPLATE_RELATIONS];
    int32_t m_friend [NUM_FACTION_TEMPLATE_RELATIONS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\FactionTemplate.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&FactionTemplateRec::m_ID),
            &FactionTemplateRec::m_faction,
            &FactionTemplateRec::m_flags,
            &FactionTemplateRec::m_factionGroup,
            &FactionTemplateRec::m_friendGroup,
            &FactionTemplateRec::m_enemyGroup,
            &FactionTemplateRec::m_enemies,
            &FactionTemplateRec::m_friend);
    }
};
