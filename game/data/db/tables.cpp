#include <cstdint>
#include "engine/storm/storm.h"
#include "game/data/db/DBClient.h"
#include "game/data/db/tables.h"

static ClientGameTable<gtBarberShopCostBaseRec> s_gtBarberShopCostBase("BarberShopCostBase", &g_gtBarberShopCostBaseDB);

static ClientGameTable<gtCombatRatingsRec> s_gtCombatRatings("CombatRatings", &g_gtCombatRatingsDB);

static ClientGameTable<gtChanceToMeleeCritRec> s_gtChanceToMeleeCrit("ChanceToMeleeCrit", &g_gtChanceToMeleeCritDB);

static ClientGameTable<gtChanceToMeleeCritBaseRec> s_gtChanceToMeleeCritBase("ChanceToMeleeCritBase", &g_gtChanceToMeleeCritBaseDB);

static ClientGameTable<gtChanceToSpellCritRec> s_gtChanceToSpellCrit("ChanceToSpellCrit", &g_gtChanceToSpellCritDB);

static ClientGameTable<gtChanceToSpellCritBaseRec> s_gtChanceToSpellCritBase("ChanceToSpellCritBase", &g_gtChanceToSpellCritBaseDB);

static ClientGameTable<gtNPCManaCostScalerRec> s_gtNPCManaCostScaler("NPCManaCostScaler", &g_gtNPCManaCostScalerDB);

static ClientGameTable<gtOCTRegenHPRec> s_gtOCTRegenHP("OCTRegenHP", &g_gtOCTRegenHPDB);

static ClientGameTable<gtOCTRegenMPRec> s_gtOCTRegenMP("OCTRegenMP", &g_gtOCTRegenMPDB);

static ClientGameTable<gtRegenHPPerSptRec> s_gtRegenHPPerSpt("RegenHPPerSpt", &g_gtRegenHPPerSptDB);

static ClientGameTable<gtRegenMPPerSptRec> s_gtRegenMPPerSpt("RegenMPPerSpt", &g_gtRegenMPPerSptDB);

static ClientGameTable<gtOCTClassCombatRatingScalarRec> s_gtOCTClassCombatRatingScalar("OCTClassCombatRatingScalar", &g_gtOCTClassCombatRatingScalarDB);

static ClientGameTableBase* s_gameTables[NUM_GAMETABLES] = { &s_gtBarberShopCostBase, &s_gtCombatRatings, &s_gtChanceToMeleeCrit, &s_gtChanceToMeleeCritBase, &s_gtChanceToSpellCrit, &s_gtChanceToSpellCritBase, &s_gtNPCManaCostScaler, &s_gtOCTRegenHP, &s_gtOCTRegenMP, &s_gtRegenHPPerSpt, &s_gtRegenMPPerSpt, &s_gtOCTClassCombatRatingScalar };

ClientGameTableBase::ClientGameTableBase(const char* name) {
    this->m_name = name;
    this->m_info = nullptr;
}

void ClientGameTableBase::Initialize() {
    for (int32_t i = 0; i <= g_gameTablesDB.GetNumRecords(); i++) {
        GameTablesRec* rec = g_gameTablesDB.GetRecordByIndex(i);

        if (!SStrCmpI(this->m_name, rec->m_name, STORM_MAX_STR)) {
            this->m_info = rec;

            break;
        }
    }

    STORM_ASSERT(m_info);
}

void GameTablesInitialize() {
    for (uint32_t i = 0; i < sizeof(s_gameTables) / sizeof(s_gameTables[0]); i++) {
        s_gameTables[i]->Initialize();
    }
}

float GetGameTableValue(GAME_TABLE tableEnum, int32_t rowIndex, int32_t columnIndex) {
    STORM_ASSERT(tableEnum < NUM_GAMETABLES);
    return s_gameTables[tableEnum]->EvaluateTable(rowIndex, columnIndex);
}
