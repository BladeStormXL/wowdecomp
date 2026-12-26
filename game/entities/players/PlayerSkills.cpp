#include "game/entities/players/PlayerSkills.h"
#include <cstdint>
#include <iterator>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ItemSetRec.h"
#include "game/data/records/ItemSubClassRec.h"
#include "game/data/records/SpellRec.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerBehaviour.h"
#include "game/entities/players/PlayerCombat.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/SpellTable.h"
#include "game/ui/abilities/SpellBookFrame.h"

static int32_t s_defenseSpellId;

uint32_t Players::s_playerProficiencies[ITEM_CLASS::NUM_ITEM_CLASSES];

TSFixedArray<uint32_t> Players::s_weaponSkills;

int32_t Players::s_dualWieldSpell;

static int32_t GetWeaponSubClassCount(int32_t* count) {
    STORM_ASSERT_FATAL(count);

    int32_t maxSubClass = 0;
    BOOL found = 0;
    int32_t index = g_itemSubClassDB.GetNumRecords();

    while (index--) {
        const ItemSubClassRec* rec = g_itemSubClassDB.GetRecordByIndex(index);

        if (rec->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            found = 1;

            if (maxSubClass <= rec->m_subClassID) {
                maxSubClass = rec->m_subClassID;
            }
        }
    }

    *count = maxSubClass + 1;

    return found;
}

void Players::InitWeaponSkills() {
    int32_t count;

    if (!GetWeaponSubClassCount(&count)) {
        return;
    }

    Players::s_weaponSkills.SetCount(count);

    for (uint32_t i = 0; i < static_cast<uint32_t>(count); i++) {
        Players::s_weaponSkills.m_data[i] = 0;
    }

    s_defenseSpellId = 0;

    SpellRec rec;
    int32_t index = g_spellDB.GetNumRecords();

    while (index--) {
        STORM_ASSERT_FATAL(g_spellDB.GetRecordByIndex(index, &rec));

        if (!(rec.m_attributes & SPELL_ATTR0::SPELL_ATTR0_PASSIVE)) {
            continue;
        }

        if (!s_defenseSpellId && rec.m_effect[0] == SPELL_EFFECT_DEFENSE) {
            s_defenseSpellId = rec.m_ID;
        }

        if (rec.m_equippedItemClass != ITEM_CLASS::ITEM_CLASS_WEAPON) {
            continue;
        }

        int32_t mask = rec.m_equippedItemSubclass;
        int32_t singleBit = 1;

        if (!mask || ((mask - 1) & mask)) {
            singleBit = 0;
        }

        int32_t subClass = 0x7FFFFFFF;

        for (int32_t bit = 0; static_cast<uint32_t>(bit) < 32; bit++) {
            if (((1 << bit) & mask) && bit < subClass) {
                subClass = bit;
            }
        }

        if (!mask) {
            subClass = -1;
        }

        if (singleBit && subClass < count) {
            Players::s_weaponSkills.m_data[subClass] = rec.m_ID;
        }
    }
}

uint32_t Players::GetSkillValue(Player player, int32_t index) {
    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    uint32_t rank = player.PlayerData().m_playerSkillInfo[index].m_rank;

    if (rank) {
        rank += player.PlayerData().m_playerSkillInfo[index].m_permBonus;
    }

    return rank;
}

uint32_t Players::GetSkillMaxRank(Player player, int32_t index) {
    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    uint32_t rank = player.PlayerData().m_playerSkillInfo[index].m_maxRank;

    if (rank) {
        rank += player.PlayerData().m_playerSkillInfo[index].m_permBonus;
    }

    return rank;
}

uint32_t Players::GetProficiency(uint8_t itemClass) {
    if (itemClass >= sizeof(Players::s_playerProficiencies) / sizeof(Players::s_playerProficiencies[0])) {
        return ITEM_PROFICIENCY_NO_MASK;
    }

    return Players::s_playerProficiencies[itemClass];
}

int32_t Packet_SMSG_SET_PROFICIENCY(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t itemClass;
    uint32_t mask;
    msg->Get(itemClass);
    msg->Get(mask);

    if (itemClass >= std::size(Players::s_playerProficiencies)) {
        return 1;
    }

    Players::s_playerProficiencies[itemClass] = mask;
    ConsolePrintf("Proficiency in item class %d set to %08x", itemClass, mask);

    return 1;
}

bool Players::CanDualWield() {
    return Players::s_dualWieldSpell != 0;
}

bool Players::HasEquipBypassSkill(Player player, int32_t skillId) {
    for (uint32_t i = 0; i < player.State().m_knowledge.m_equipBypassSkills.m_count; i++) {
        if (player.State().m_knowledge.m_equipBypassSkills.m_data[i] == skillId) {
            return true;
        }
    }

    return false;
}

int32_t Players::GetSkillIndex(Player player, int32_t skillId) {
    int32_t index = 0;

    for (uint32_t i = 0; i < NUM_PLAYER_SKILLS; i++) {
        uint16_t id = Units::IsActivePlayer(player) ? player.PlayerData().m_playerSkillInfo[i].m_skillId : 0;

        if (id == skillId) {
            break;
        }

        index++;
    }

    if (index == 128) {
        return -1;
    }

    return index;
}

int32_t Players::SpellUsesWeaponSkill(Player player, const SpellRec* spell) {
    if (spell->m_targets & SPELL_TARGET_TYPE::TARGET_FLAG_ITEM) {
        return spell->m_ID;
    }

    if ((spell->m_attributesExB & SPELL_ATTR2::SPELL_ATTR2_IGNORE_WEAPONSKILL) || spell->m_effect[0] == SPELL_EFFECT_WEAPON || spell->m_equippedItemClass != ITEM_CLASS::ITEM_CLASS_WEAPON || !spell->m_equippedItemSubclass) {
        return spell->m_ID;
    }

    for (uint32_t slot = 0; slot < NUM_VIRTUAL_MONSTER_SLOTS; slot++) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(player, static_cast<VIRTUAL_MONSTER_SLOT>(slot), false);

        if (item && item->m_classID == spell->m_equippedItemClass && ((1 << item->m_subclassID) & spell->m_equippedItemSubclass) && Players::s_weaponSkills.m_data[item->m_subclassID]) {
            return Players::s_weaponSkills.m_data[item->m_subclassID];
        }
    }

    return spell->m_ID;
}

int32_t Players::GetEquipBypassSkill(Player player, uint32_t index) {
    if (index < player.State().m_knowledge.m_equipBypassSkills.m_count) {
        return player.State().m_knowledge.m_equipBypassSkills.m_data[index];
    }

    return 0;
}

bool Players::GetExpandedSkillRank(Player player, int32_t skillId, int32_t& rank, int32_t& bonus) {
    int32_t index = Players::GetSkillIndex(player, skillId);

    if (index < 0) {
        return false;
    }

    rank = Players::GetSkillValue(player, index);
    bonus = Units::IsActivePlayer(player) ? player.PlayerData().m_playerSkillInfo[index].m_tempBonus : 0;

    return true;
}

int32_t Players::GetSkillRank(Player player, int32_t skillId) {
    int32_t index = Players::GetSkillIndex(player, skillId);

    if (index < 0) {
        return 0;
    }

    int16_t bonus = Units::IsActivePlayer(player) ? player.PlayerData().m_playerSkillInfo[index].m_tempBonus : 0;
    int32_t rank = bonus + Players::GetSkillValue(player, index);

    return rank < 0 ? 0 : rank;
}

int32_t Players::GetLanguageSkill(Player player, uint32_t language, uint32_t& skill) {
    skill = 0;

    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    // The language comes from a chat packet: one the client does not know is one the character does not speak.
    if (language >= CGSpellBook::m_languageSpells.Count()) {
        return 0;
    }

    int32_t languageSpell = CGSpellBook::m_languageSpells.m_data[language];

    if (!languageSpell) {
        if (!(player.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_COMPREHEND_LANGUAGES)) {
            return 0;
        }

        SpellRec spell;

        for (uint32_t i = 0; i < Units::GetAuraCount(player); i++) {
            if (!g_spellDB.GetRecord(player.State().m_auras->m_data[i].m_spellId, &spell)) {
                continue;
            }

            for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
                if (spell.m_effectAura[j] == SPELL_AURA_COMPREHEND_LANGUAGE && spell.m_effectMiscValue[j] == static_cast<int32_t>(language)) {
                    skill = 300;
                    return 1;
                }
            }
        }

        return 0;
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(player.Fields().raceID, player.Fields().classId, languageSpell);

    if (!ability) {
        return 0;
    }

    for (int32_t i = 0; i < NUM_PLAYER_SKILLS; i++) {
        uint16_t skillId = Units::IsActivePlayer(player) ? player.PlayerData().m_playerSkillInfo[i].m_skillId : 0;

        if (skillId == ability->m_skillLine) {
            if (!g_skillLineDB.GetRecord(ability->m_skillLine)) {
                return 0;
            }

            int32_t modifier = Players::GetSkillModifier(player, i);
            skill = Players::GetSkillValue(player, i) + modifier;
            return 1;
        }
    }

    return 0;
}

int16_t Players::GetSkillModifier(Player player, int32_t index) {
    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return player.PlayerData().m_playerSkillInfo[index].m_tempBonus;
}

bool Players::MeetsItemSetSkill(Player player, const ItemSetRec* set) {
    if (set->m_requiredSkill) {
        int32_t index = Players::GetSkillIndex(player, set->m_requiredSkill);

        if (index < 0 || static_cast<int32_t>(Players::GetSkillValue(player, index)) < set->m_requiredSkillRank) {
            return false;
        }
    }

    return true;
}

void Players::RemoveEquipBypassSkill(Player player, int32_t spellId) {
    bool found = false;

    for (uint32_t i = 0; i < player.State().m_knowledge.m_equipBypassSkills.m_count; i++) {
        if (player.State().m_knowledge.m_equipBypassSkills.m_data[i] == spellId) {
            found = true;
        } else if (!found) {
            continue;
        }

        uint32_t count = player.State().m_knowledge.m_equipBypassSkills.m_count;

        if (i) {
            if (i < count - 1) {
                player.State().m_knowledge.m_equipBypassSkills.m_data[i - 1] = player.State().m_knowledge.m_equipBypassSkills.m_data[i];
            }

            if (i == player.State().m_knowledge.m_equipBypassSkills.m_count - 1) {
                player.State().m_knowledge.m_equipBypassSkills.SetCount(i);
            }
        } else if (count == 1) {
            player.State().m_knowledge.m_equipBypassSkills.m_count = 0;
        }
    }
}

uint16_t Players::GetSkillLineID(Player player, int32_t index) {
    if (Units::IsActivePlayer(player)) {
        return player.PlayerData().m_playerSkillInfo[index].m_skillId;
    }

    return 0;
}

void Players::GetRangedAttackSkillRank(Player player, int32_t& rank, int32_t& bonus) {
    bonus = 0;
    rank = 0;
    int32_t spellId = 0;
    const CGUnitVirtualItem* item = Units::GetVirtualItem(player, VIRTUAL_MONSTER_SLOT_RANGED, false);

    if (!item || item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
        uint32_t subclass = item ? item->m_subclassID : ClientDBGetUnarmedWeapon();

        if (subclass < Players::s_weaponSkills.m_count) {
            spellId = Players::s_weaponSkills.m_data[subclass];
        }
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(player.Fields().raceID, player.Fields().classId, spellId);

    if (ability && ability->m_spell == spellId) {
        Players::GetExpandedSkillRank(player, ability->m_skillLine, rank, bonus);
    }

    bonus += static_cast<int32_t>(Players::GetCombatRatingPct(player, COMBAT_RATING::CR_WEAPON_SKILL) - 0.5f);
    bonus += static_cast<int32_t>(Players::GetCombatRatingPct(player, COMBAT_RATING::CR_WEAPON_SKILL_RANGED) - 0.5f);
}

uint16_t Players::GetSkillStep(Player player, int32_t index) {
    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return player.PlayerData().m_playerSkillInfo[index].m_step;
}

int32_t Players::GetSkillLineForSlot(Player player, int32_t hand) {
    int32_t spell = 0;

    if (hand < 3) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(player, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);

        if (!item || item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            uint32_t subclass = item ? item->m_subclassID : ClientDBGetUnarmedWeapon();

            if (subclass < Players::s_weaponSkills.Count()) {
                spell = Players::s_weaponSkills.m_data[subclass];
            }
        }
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(player.Fields().raceID, player.Fields().classId, spell);

    if (ability && ability->m_spell == spell) {
        return ability->m_skillLine;
    }

    return 0;
}

TSGrowableArray<int32_t>* Players::GetTradeSkillSpells(Player player, int32_t skillLine) {
    TRADESKILLLINE* line = player.State().m_knowledge.m_tradeSkillLines.Ptr(skillLine, HASHKEY_NONE());

    return line ? &line->spells : nullptr;
}

void PlayerBase::GetDefenseSkillRank(const CGObject_C& object, int32_t& rank, int32_t& bonus) {
    Player player = Player::Of(object);

    int32_t defenseSpell = s_defenseSpellId;
    bonus = 0;
    rank = 0;
    SkillLineAbilityRec* ability = SpellTableLookupAbility(player.Fields().raceID, player.Fields().classId, defenseSpell);

    if (ability && ability->m_spell == s_defenseSpellId) {
        Players::GetExpandedSkillRank(player, ability->m_skillLine, rank, bonus);
    }

    bonus += static_cast<int32_t>(Players::GetCombatRatingPct(player, COMBAT_RATING::CR_DEFENSE_SKILL) - 0.5f);
}

void PlayerBase::GetAttackSkillRank(const CGObject_C& object, int32_t hand, int32_t& rank, int32_t& bonus) {
    Player player = Player::Of(object);

    bonus = 0;
    rank = 0;
    int32_t skillSpell = 0;

    if (hand < 3) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(player, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);
        uint32_t subclass;

        if (!item) {
            subclass = ClientDBGetUnarmedWeapon();
        } else if (item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            subclass = item->m_subclassID;
        } else {
            subclass = 0xFFFFFFFF;
        }

        if (subclass < Players::s_weaponSkills.Count()) {
            skillSpell = Players::s_weaponSkills.m_data[subclass];
        }
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(player.Fields().raceID, player.Fields().classId, skillSpell);

    if (ability && ability->m_spell == skillSpell) {
        Players::GetExpandedSkillRank(player, ability->m_skillLine, rank, bonus);
    }

    Player self = player;
    bonus += static_cast<int32_t>(Players::GetCombatRatingPct(self, COMBAT_RATING::CR_WEAPON_SKILL) - 0.5f);

    if (hand == 0) {
        bonus += static_cast<int32_t>(Players::GetCombatRatingPct(self, COMBAT_RATING::CR_WEAPON_SKILL_MAINHAND) - 0.5f);
    } else if (hand == 1) {
        bonus += static_cast<int32_t>(Players::GetCombatRatingPct(self, COMBAT_RATING::CR_WEAPON_SKILL_OFFHAND) - 0.5f);
    }
}
