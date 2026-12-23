#ifndef WOW_SOURCE_MAGIC_MAGICCLIENT_SPELLTABLE_H
#define WOW_SOURCE_MAGIC_MAGICCLIENT_SPELLTABLE_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

class SkillCostsDataRec;
class SkillLineAbilityRec;
class SkillRaceClassInfoRec;

struct HASHKEY_SKILLLINEREC {
    uint8_t m_race;
    uint8_t m_class;
    int32_t m_spellId;

    bool operator==(const HASHKEY_SKILLLINEREC& key) const {
        return this->m_race == key.m_race && this->m_class == key.m_class && this->m_spellId == key.m_spellId;
    }
};

struct RACECLASSINFO : public TSHashObject<RACECLASSINFO, HASHKEY_NONE> {
    const SkillRaceClassInfoRec* m_info;
    int32_t m_count;
};

struct SKILLCOSTSINFO : public TSHashObject<SKILLCOSTSINFO, HASHKEY_NONE> {
    const SkillCostsDataRec* m_info;
    int32_t m_count;
};

struct SKILLLINEREC : public TSHashObject<SKILLLINEREC, HASHKEY_SKILLLINEREC> {
    const SkillLineAbilityRec* m_ability;
};

struct SkillLineLinkInfo {
    const SkillLineAbilityRec* m_ability;
    uint32_t m_count;
};

void SpellTableInitialize();
void SpellTableDestroy();
bool SpellTableMatchRaceClass(int32_t race, int32_t classId, int32_t raceMask, int32_t classMask, int32_t excludeRace, int32_t excludeClass);
SkillLineAbilityRec* SpellTableLookupPetAbility(int32_t skillLine, int32_t spellId);
bool SpellTableGetSkillLineLinkInfo(int32_t skillLine, const SkillLineAbilityRec*& ability, uint32_t& count);
const SkillRaceClassInfoRec* SpellTableLookupInfo(int32_t race, int32_t classId, int32_t skillId);
SkillLineAbilityRec* SpellTableLookupAbility(int32_t race, int32_t classId, int32_t spellID);
int32_t GetSkillTierCost(const SkillRaceClassInfoRec* info, uint32_t step);

#endif
