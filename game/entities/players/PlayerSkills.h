#pragma once

#include <cstdint>
#include "engine/storm/stpl.h"
#include "game/entities/players/Player.h"
#include "game/network/Types.h"

class CDataStore;
class ItemSetRec;
class SpellRec;

int32_t Packet_SMSG_SET_PROFICIENCY(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** What a player has learned to do: its skills, the weapons and armour it may use. */
namespace Players {
    uint32_t GetProficiency(uint8_t itemClass);
    bool CanDualWield();
    void GetRangedAttackSkillRank(Player player, int32_t& rank, int32_t& bonus);
    int32_t GetLanguageSkill(Player player, uint32_t language, uint32_t& skill);
    int16_t GetSkillModifier(Player player, int32_t index);
    uint16_t GetSkillStep(Player player, int32_t index);
    int32_t GetSkillLineForSlot(Player player, int32_t hand);
    int32_t GetEquipBypassSkill(Player player, uint32_t index);
    bool GetExpandedSkillRank(Player player, int32_t skillId, int32_t& rank, int32_t& bonus);
    int32_t GetSkillIndex(Player player, int32_t skillId);
    TSGrowableArray<int32_t>* GetTradeSkillSpells(Player player, int32_t skillLine);
    uint32_t GetSkillMaxRank(Player player, int32_t index);
    int32_t GetSkillRank(Player player, int32_t skillId);
    uint32_t GetSkillValue(Player player, int32_t index);
    uint16_t GetSkillLineID(Player player, int32_t index);
    bool MeetsItemSetSkill(Player player, const ItemSetRec* set);
    bool HasEquipBypassSkill(Player player, int32_t skillId);
    void RemoveEquipBypassSkill(Player player, int32_t spellId);
    int32_t SpellUsesWeaponSkill(Player player, const SpellRec* spell);
    extern uint32_t s_playerProficiencies[ITEM_CLASS::NUM_ITEM_CLASSES];
    extern TSFixedArray<uint32_t> s_weaponSkills;
    extern int32_t s_dualWieldSpell;
    void InitWeaponSkills();
}
