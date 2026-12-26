#include "game/data/dbc/tables.h"
#include "engine/storm/storm.h"
#include "game/data/dbc/DBClient.h"

/** One of the tables: the name GameTables.dbc knows its size by, and its values, a column of rows after another. */
struct GameTable {
    const char* name;
    float (*value)(int32_t number);
    const GameTablesRec* size = nullptr;
};

template <auto& TABLE>
static float ValueOf(int32_t number) {
    const auto* rec = TABLE.GetRecord(number);
    STORM_ASSERT(rec);
    return rec->m_data;
}

// In the order of GAME_TABLE.
static GameTable s_gameTables[NUM_GAMETABLES] = {
    { "BarberShopCostBase", &ValueOf<g_gtBarberShopCostBaseDB> },
    { "CombatRatings", &ValueOf<g_gtCombatRatingsDB> },
    { "ChanceToMeleeCrit", &ValueOf<g_gtChanceToMeleeCritDB> },
    { "ChanceToMeleeCritBase", &ValueOf<g_gtChanceToMeleeCritBaseDB> },
    { "ChanceToSpellCrit", &ValueOf<g_gtChanceToSpellCritDB> },
    { "ChanceToSpellCritBase", &ValueOf<g_gtChanceToSpellCritBaseDB> },
    { "NPCManaCostScaler", &ValueOf<g_gtNPCManaCostScalerDB> },
    { "OCTRegenHP", &ValueOf<g_gtOCTRegenHPDB> },
    { "OCTRegenMP", &ValueOf<g_gtOCTRegenMPDB> },
    { "RegenHPPerSpt", &ValueOf<g_gtRegenHPPerSptDB> },
    { "RegenMPPerSpt", &ValueOf<g_gtRegenMPPerSptDB> },
    { "OCTClassCombatRatingScalar", &ValueOf<g_gtOCTClassCombatRatingScalarDB> },
};

void GameTablesInitialize() {
    for (GameTable& table : s_gameTables) {
        table.size = nullptr;

        for (const GameTablesRec& rec : g_gameTablesDB.Rows()) {
            if (!SStrCmpI(table.name, rec.m_name, STORM_MAX_STR)) {
                table.size = &rec;
                break;
            }
        }

        STORM_ASSERT(table.size);
    }
}

float GetGameTableValue(GAME_TABLE tableEnum, int32_t rowIndex, int32_t columnIndex) {
    STORM_ASSERT(tableEnum < NUM_GAMETABLES);
    const GameTable& table = s_gameTables[tableEnum];
    STORM_ASSERT(static_cast<uint32_t>(rowIndex) < static_cast<uint32_t>(table.size->m_numRows));
    STORM_ASSERT(static_cast<uint32_t>(columnIndex) < static_cast<uint32_t>(table.size->m_numColumns));
    return table.value(rowIndex + columnIndex * table.size->m_numRows);
}
