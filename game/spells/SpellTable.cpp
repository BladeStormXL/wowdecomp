#include "game/spells/SpellTable.h"
#include "game/data/db/DBClient.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "engine/memory/CDataAllocator.h"
#include "game/ui/abilities/SkillInfo.h"
#include "game/data/records/SkillLineRec.h"
#include "game/data/records/SkillCostsDataRec.h"
#include "game/data/records/SkillRaceClassInfoRec.h"

static bool s_skillLineLinkInfoDirty;

static TSHashTable<RACECLASSINFO, HASHKEY_NONE> s_raceClassInfo;

static TSHashTable<SKILLCOSTSINFO, HASHKEY_NONE> s_skillCostsInfo;

class SkillLineRecTable : public TSHashTable<SKILLLINEREC, HASHKEY_SKILLLINEREC> {
    public:
    void InternalDelete(SKILLLINEREC* ptr) override;
    SKILLLINEREC* InternalNew(TSExplicitList<SKILLLINEREC>* listptr, size_t extrabytes, uint32_t flags) override;
};

static SkillLineRecTable s_skillLineRecs;

static TSGrowableArray<SkillLineLinkInfo> s_skillLineLinkInfo;

static CDataAllocator s_skillLineRecAllocator(sizeof(SKILLLINEREC), 0x1000);

void SkillLineRecTable::InternalDelete(SKILLLINEREC* ptr) {
    s_skillLineRecAllocator.Delete(ptr);
}

SKILLLINEREC* SkillLineRecTable::InternalNew(TSExplicitList<SKILLLINEREC>* listptr, size_t extrabytes, uint32_t flags) {
    STORM_ASSERT(extrabytes == 0); // 12213 (CDataAllocator.h:213): the allocator-backed table template
    SKILLLINEREC* rec = s_skillLineRecAllocator.New<SKILLLINEREC>(1);
    listptr->LinkToHead(rec);
    return rec;
}

bool SpellTableMatchRaceClass(int32_t race, int32_t classId, int32_t raceMask, int32_t classMask, int32_t excludeRace, int32_t excludeClass) {
    if (excludeRace) {
        raceMask = ~raceMask;
    }

    if (excludeClass) {
        classMask = ~classMask;
    }

    return (!raceMask || ((1 << (race - 1)) & raceMask)) && (!classMask || ((1 << (classId - 1)) & classMask));
}

SkillLineAbilityRec* SpellTableLookupPetAbility(int32_t skillLine, int32_t spellId) {
    for (int32_t i = 0; i < g_skillLineAbilityDB.GetNumRecords(); i++) {
        SkillLineAbilityRec* ability = g_skillLineAbilityDB.GetRecordByIndex(i);

        if (ability->m_skillLine == skillLine && ability->m_spell == spellId) {
            return ability;
        }
    }

    return nullptr;
}

bool SpellTableGetSkillLineLinkInfo(int32_t skillLine, const SkillLineAbilityRec*& ability, uint32_t& count) {
    for (uint32_t i = 0; i < s_skillLineLinkInfo.Count(); i++) {
        if (s_skillLineLinkInfo.m_data[i].m_ability->m_skillLine == skillLine) {
            ability = s_skillLineLinkInfo.m_data[i].m_ability;
            count = s_skillLineLinkInfo.m_data[i].m_count;
            return true;
        }
    }

    return false;
}

const SkillRaceClassInfoRec* SpellTableLookupInfo(int32_t race, int32_t classId, int32_t skillId) {
    HASHKEY_NONE key;
    RACECLASSINFO* info = s_raceClassInfo.Ptr(skillId, key);

    if (!info) {
        return nullptr;
    }

    const SkillRaceClassInfoRec* rec = info->m_info;

    for (int32_t i = 0; i < info->m_count; i++, rec++) {
        if ((!rec->m_raceMask || ((1 << (race - 1)) & rec->m_raceMask)) && (!rec->m_classMask || ((1 << (classId - 1)) & rec->m_classMask))) {
            return rec;
        }
    }

    return nullptr;
}

int32_t CGSkillInfo::GetSkillCostField(const SkillRaceClassInfoRec* info, int32_t skillValue) {
    SkillLineRec* skillLine = g_skillLineDB.GetRecord(info->m_skillID);

    if (!skillLine || !skillLine->m_skillCostsID) {
        return 0;
    }

    HASHKEY_NONE key;
    SKILLCOSTSINFO* costs = s_skillCostsInfo.Ptr(skillLine->m_skillCostsID, key);

    if (!costs || skillValue > costs->m_count) {
        return 0;
    }

    return costs->m_info[skillValue - 1].m_cost[info->m_skillCostIndex];
}

static bool SpellTableAddSkillLineRec(int32_t race, int32_t classId, const SkillLineAbilityRec* ability) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player && race != player->Fields().raceID && classId != player->Fields().classId) {
        return false;
    }

    if (!SpellTableLookupInfo(race, classId, ability->m_skillLine) || !SpellTableMatchRaceClass(race, classId, ability->m_raceMask, ability->m_classMask, ability->m_excludeRace, ability->m_excludeClass)) {
        return false;
    }

    HASHKEY_SKILLLINEREC key;
    key.m_race = static_cast<uint8_t>(race);
    key.m_class = static_cast<uint8_t>(classId);
    key.m_spellId = ability->m_spell;

    SKILLLINEREC* rec = s_skillLineRecs.New(ability->m_spell, key, 0, 0);
    rec->m_ability = ability;
    return true;
}

static void SpellTableBuildSkillLineLinkInfo() {
    SkillLineLinkInfo* link = nullptr;
    bool first = true;
    int32_t lastSkillLine = -1;

    for (int32_t i = 0; i < g_charBaseInfoDB.GetNumRecords(); i++) {
        CharBaseInfoRec* base = g_charBaseInfoDB.GetRecordByIndex(i);
        uint8_t race = static_cast<uint8_t>(base->m_raceID);

        if (!g_chrRacesDB.GetRecord(race)) {
            continue;
        }

        for (int32_t j = 0; j < g_skillLineAbilityDB.GetNumRecords(); j++) {
            SkillLineAbilityRec* ability = g_skillLineAbilityDB.GetRecordByIndex(j);
            SpellTableAddSkillLineRec(race, static_cast<uint8_t>(base->m_classID), ability);

            if (!first) {
                continue;
            }

            if (lastSkillLine == ability->m_skillLine) {
                if (link) {
                    link->m_count++;
                }

                continue;
            }

            SkillLineRec* skillLine = g_skillLineDB.GetRecord(ability->m_skillLine);

            if (skillLine && skillLine->m_canLink) {
                link = s_skillLineLinkInfo.New();
                link->m_ability = ability;
                link->m_count = 1;
                lastSkillLine = ability->m_skillLine;
            } else {
                link = nullptr;
            }
        }

        first = false;
    }

    s_skillLineLinkInfoDirty = false;
}

void SpellTableInitialize() {
    RACECLASSINFO* raceClassInfo = nullptr;
    int32_t lastSkill = -1;

    for (int32_t i = 0; i < g_skillRaceClassInfoDB.GetNumRecords(); i++) {
        SkillRaceClassInfoRec* rec = g_skillRaceClassInfoDB.GetRecordByIndex(i);

        if (rec->m_skillID == lastSkill) {
            raceClassInfo->m_count++;
            continue;
        }

        HASHKEY_NONE key;
        raceClassInfo = s_raceClassInfo.New(rec->m_skillID, key, 0, 0);
        raceClassInfo->m_info = rec;
        raceClassInfo->m_count = 1;
        lastSkill = rec->m_skillID;
    }

    SKILLCOSTSINFO* skillCostsInfo = nullptr;
    int32_t lastCosts = -1;

    for (int32_t i = 0; i < g_skillCostsDataDB.GetNumRecords(); i++) {
        SkillCostsDataRec* rec = g_skillCostsDataDB.GetRecordByIndex(i);

        if (rec->m_skillCostsID == lastCosts) {
            skillCostsInfo->m_count++;
            continue;
        }

        HASHKEY_NONE key;
        skillCostsInfo = s_skillCostsInfo.New(rec->m_skillCostsID, key, 0, 0);
        skillCostsInfo->m_info = rec;
        skillCostsInfo->m_count = 1;
        lastCosts = rec->m_skillCostsID;
    }

    s_skillLineLinkInfoDirty = true;
}

SkillLineAbilityRec* SpellTableLookupAbility(int32_t race, int32_t classId, int32_t spellID) {
    if (s_skillLineLinkInfoDirty) {
        SpellTableBuildSkillLineLinkInfo();
    }

    HASHKEY_SKILLLINEREC key;
    key.m_race = static_cast<uint8_t>(race);
    key.m_class = static_cast<uint8_t>(classId);
    key.m_spellId = spellID;

    SKILLLINEREC* rec = s_skillLineRecs.Ptr(spellID, key);

    if (rec) {
        return const_cast<SkillLineAbilityRec*>(rec->m_ability);
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return nullptr;
    }

    if (player->Fields().raceID == race && player->Fields().classId == classId) {
        return nullptr;
    }

    for (int32_t i = 0; i < g_skillLineAbilityDB.GetNumRecords(); i++) {
        SkillLineAbilityRec* ability = g_skillLineAbilityDB.GetRecordByIndex(i);

        if (ability->m_spell == spellID && SpellTableLookupInfo(race, classId, ability->m_skillLine) && SpellTableMatchRaceClass(race, classId, ability->m_raceMask, ability->m_classMask, ability->m_excludeRace, ability->m_excludeClass)) {
            return ability;
        }
    }

    return nullptr;
}

int32_t GetSkillTierCost(const SkillRaceClassInfoRec* info, uint32_t step) {
    if (!info->m_skillTierID) {
        return 0;
    }

    SkillTiersRec* tier = g_skillTiersDB.GetRecord(info->m_skillTierID);

    if (!tier || step >= 16) {
        return 0;
    }

    return tier->m_cost[step];
}

void SpellTableDestroy() {
    s_skillLineRecs.Clear();
    s_skillLineLinkInfoDirty = true;
    s_raceClassInfo.Clear();
    s_skillCostsInfo.Clear();
    s_skillLineRecAllocator.Clear(typeid(SKILLLINEREC).name(), SLOG_OBJECT, 1);
    s_skillLineLinkInfo.m_count = 0;
}
