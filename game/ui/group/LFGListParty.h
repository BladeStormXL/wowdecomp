#ifndef WOW_SOURCE_UI_LFGLISTPARTY_H
#define WOW_SOURCE_UI_LFGLISTPARTY_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "game/entities/objects/Object_C.h"
#include "game/ui/group/LFGRoles.h"
#include "game/ui/abilities/TalentInfo.h"

struct LFGListParty;

struct LFGListPlayer : public TSHashObject<LFGListPlayer, CHashKeyGUID> {
    public:
    int32_t indexPlayer;
    int32_t indexParty;
    LFGListParty* party;
    uint8_t level;
    uint8_t m_class;
    uint8_t race;
    uint8_t talents[MAX_TALENT_TABS]; // points spent per talent tab
    uint32_t armor;
    uint32_t spellDamage;
    uint32_t spellHeal;
    uint32_t critMelee;
    uint32_t critRanged;
    uint32_t critSpell;
    float mp5;
    float mp5Combat;
    uint32_t attackPower;
    uint32_t agility;
    uint32_t maxHealth;
    uint32_t maxMana;
    uint32_t unk_0064;
    float avgItemLevel;
    uint32_t defenseSkill;
    uint32_t dodge;
    uint32_t block;
    uint32_t parry;
    uint32_t haste;
    uint32_t expertise;
    int32_t areaID;
    uint8_t status; // SearchLFGGetResults "status" (FrameXML LFRFrame.lua)
    uint32_t leader;
    ROLE_FLAGS_8 roles;
    char comment[256];
    uint64_t unk_0198;
    uint32_t encounterMask;

    LFGListPlayer() : indexPlayer(-1), indexParty(-1), party(nullptr), leader(0) {
    }

    LFGListPlayer(const LFGListPlayer& source);
};

struct LFGListParty : public TSHashObject<LFGListParty, CHashKeyGUID> {
    public:
    int32_t indexParty;
    char comment[256];
    uint8_t roles[3]; // Counts for tank, healer, and damage roles.
    uint64_t unk_0128;
    uint32_t encounterMask;
    TSGrowableArray<LFGListPlayer*> playerList;

    LFGListParty() : indexParty(-1) {
    }

    LFGListParty(const LFGListParty& source);
    void AddPlayer(LFGListPlayer* player);
    void RemovePlayer(LFGListPlayer* player);
    LFGListPlayer* GetMember(uint32_t index) const;
    uint32_t GetNumMembers() const;
    LFGListPlayer* GetLeader() const { return this->playerList.Count() ? this->playerList.m_data[0] : nullptr; } // (inferred)
};

#endif
