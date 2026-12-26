#include "game/entities/players/PlayerSpells.h"
#include <cstdint>
#include <cstring>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/ConsoleVar.h"
#include "engine/math/cmath.h"
#include "engine/models/M2Model.h"
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/ui/script/FrameScript.h"
#include "game/app/LoadingScreen.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ItemSubClassRec.h"
#include "game/data/records/SpellCastTimesRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerBehaviour.h"
#include "game/entities/players/PlayerSkills.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/SpellTable.h"
#include "game/spells/Spell_C.h"
#include "game/ui/abilities/ClassTrainerFrame.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/abilities/TradeSkillFrame.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/world/World.h"

uint32_t Players::s_visibleAuraEffectDisplay;

uint32_t Players::s_visibleAuraEffectFlags;

int32_t Players::s_actionButtons[144];

TSGrowableArray<InitialSpellStruct> Players::s_initialSpells;

static uint32_t s_missileTrajectorySequence;

PlaySpellVisuaKitData::PlaySpellVisuaKitData(const SpellRec* spellRec, const SpellVisualKitRec* impactVisualKit, SPELL_VISUAL_KIT_TYPE kitType) {
    this->m_spellRec = spellRec;
    this->m_kitType = kitType;
    this->m_impactVisualKit = impactVisualKit;
    this->m_position = nullptr;
    this->m_transportGUID = WOWGUID();
    this->m_playAnim = TRUE;
    this->m_harmful = FALSE;
    this->m_skipBeamWait = FALSE;
    this->m_lightningAttachment = LIGHTNING_ATTACHMENT::NONE;
    this->m_someGUID = WOWGUID();
    this->m_effectFadeTime = 0;
}

int32_t Packet_SMSG_ACTION_BUTTONS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t state;
    msg->Get(state);
    uint32_t mode = state;
    Player player = ClntObjMgrGetActivePlayerObj();

    if (mode == ACTION_BUTTONS_STATE_PENDING) {
        if (player) {
            player.State().m_actionButtonsPending = 1;
        }

        return 1;
    }

    if (mode > ACTION_BUTTONS_STATE_LOAD_AND_APPLY) {
        return 1;
    }

    for (uint32_t i = 0; i < sizeof(Players::s_actionButtons) / sizeof(Players::s_actionButtons[0]); i++) {
        msg->Get(reinterpret_cast<uint32_t&>(Players::s_actionButtons[i]));
    }

    if (mode == ACTION_BUTTONS_STATE_LOAD_AND_APPLY && player) {
        player.State().m_actionButtonsPending = 0;

        for (uint32_t i = 0; i < sizeof(Players::s_actionButtons) / sizeof(Players::s_actionButtons[0]); i++) {
            int32_t action = Players::s_actionButtons[i];

            if (((action & CGActionBar::ACTION_MASK::ACTION_MASK_TAG) || Units::IsSpellKnown(player, action)) && ((action & CGActionBar::ACTION_MASK::ACTION_MASK_TAG) != CGActionBar::ACTION_TAG::ACTION_TAG_EQUIPMENT_SET || CGActionBar::IsEquipmentSetValid(action & CGActionBar::ACTION_MASK::ACTION_MASK_EQUIPMENT_SET_ID))) {
                CGActionBar::SetAction(i, action, 0, 1);
            } else {
                CGActionBar::RemoveAction(i);
            }
        }

        FrameScript_SignalEvent(SCRIPT_EVENT_ACTIONBAR_SLOT_CHANGED, "%d", 0);
    }

    return 1;
}

// SMSG_INITIAL_SPELLS category cooldown: top bit marks a cooldown on hold.
static const uint32_t INITIAL_SPELL_COOLDOWN_ON_HOLD = 0x80000000;

int32_t Packet_SMSG_INITIAL_SPELLS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t talentSpec;
    msg->Get(talentSpec);
    uint16_t count;
    msg->Get(count);
    Players::s_initialSpells.SetCount(count);

    for (uint16_t i = 0; i < count; i++) {
        msg->Get(Players::s_initialSpells[i].m_spellId);
        msg->Get(Players::s_initialSpells[i].m_slot);
    }

    msg->Get(count);
    if (count > 0) {
        count = static_cast<int32_t>(msg->clampCount(static_cast<uint32_t>(count), 1));
    }

    for (int32_t i = 0; i < count; i++) {
        uint32_t spellId;
        uint16_t itemId;
        uint16_t category;
        uint32_t spellCooldown;
        uint32_t categoryCooldown;
        msg->Get(spellId);
        msg->Get(itemId);
        msg->Get(category);
        msg->Get(spellCooldown);
        msg->Get(categoryCooldown);
        bool onHold = (categoryCooldown & INITIAL_SPELL_COOLDOWN_ON_HOLD) != 0;
        categoryCooldown &= ~INITIAL_SPELL_COOLDOWN_ON_HOLD;
        Spell_C_SetCooldownLeft(spellId, itemId, category, spellCooldown, categoryCooldown, onHold, 0);
    }

    return 1;
}

int32_t Packet_SMSG_REMOVED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t spellId;
    msg->Get(spellId);
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::DelKnownSpell(player, spellId, 0);
        return 1;
    }

    for (uint32_t i = 0; i < Players::s_initialSpells.Count(); i++) {
        if (Players::s_initialSpells[i].m_spellId == spellId) {
            Players::s_initialSpells[i].m_spellId = 0;
            Players::s_initialSpells[i].m_slot = 0;
        }
    }

    return 1;
}

int32_t Packet_SMSG_LEARNED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t spellId;
    uint16_t slot;
    msg->Get(spellId);
    msg->Get(slot);

    if (SFile::IsStreamingMode() && !LoadingScreenDrawing()) {
        PrefetchSpellVisuals(spellId);
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::AddKnownSpell(player, spellId, static_cast<int16_t>(slot), 1, 1);
    } else {
        InitialSpellStruct* spell = Players::s_initialSpells.New();
        spell->m_spellId = spellId;
        spell->m_slot = slot;
    }

    return 1;
}

int32_t Packet_SMSG_SUPERCEDED_SPELL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t oldSpellId;
    uint32_t newSpellId;
    msg->Get(oldSpellId);
    msg->Get(newSpellId);

    if (SFile::IsStreamingMode() && !LoadingScreenDrawing()) {
        PrefetchSpellVisuals(newSpellId);
    }

    CGActionBar::ReplaceSpell(oldSpellId, newSpellId);
    CGSpellBook::ReplaceSpell(oldSpellId, newSpellId);
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::DelKnownSpell(player, oldSpellId, 1);
        Players::AddKnownSpell(player, newSpellId, 0, 0, 0);
        CGClassTrainer::RefreshList();
        return 1;
    }

    uint32_t i;

    for (i = 0; i < Players::s_initialSpells.Count(); i++) {
        if (Players::s_initialSpells[i].m_spellId == oldSpellId) {
            Players::s_initialSpells[i].m_spellId = newSpellId;
            break;
        }
    }

    if (i == Players::s_initialSpells.Count()) {
        InitialSpellStruct* spell = Players::s_initialSpells.New();
        spell->m_spellId = newSpellId;
        spell->m_slot = 0;
    }

    CGClassTrainer::RefreshList();
    return 1;
}

void Players::AddKnownSpell(Player player, int32_t spellID, int32_t slot, BOOL learned, int32_t addToBook) {
    if (spellID > g_spellDB.GetMaxID()) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "NOSPELLIDFOUND|%d", spellID);
        return;
    }

    if (addToBook) {
        if (learned) {
            CGActionBar::ReplaceSpell(0, spellID);
        }

        CGSpellBook::AddKnownSpell(spellID, learned, 0);
    }

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellID, &spell)) {
        return;
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(player.Fields().raceID, player.Fields().classId, spellID);
    SkillLineRec* skillLine = ability ? g_skillLineDB.GetRecord(ability->m_skillLine) : nullptr;

    if (skillLine && skillLine->m_ID == SKILL_LINE_COMPANIONS) {
        player.State().m_knowledge.m_companionSpells.Add(1, &spellID);
    }

    if (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_IS_TRADESKILL) {
        if (skillLine) {
            HASHKEY_NONE key;
            TRADESKILLLINE* line = player.State().m_knowledge.m_tradeSkillLines.Ptr(skillLine->m_ID, key);

            if (!line) {
                line = player.State().m_knowledge.m_tradeSkillLines.New(skillLine->m_ID, key, 0, 0);
            }

            *line->spells.New() = spellID;
        }

        CGTradeSkillInfo::RefreshList(1);
    } else if (spell.m_effect[0] == SPELL_EFFECT_FEED_PET) {
        SpellSetFeedPetSpell(spell.m_ID);
    } else if (spell.m_effect[0] == SPELL_EFFECT_TITAN_GRIP) {
        if (!Players::HasEquipBypassSkill(player, spellID)) {
            player.State().m_knowledge.m_equipBypassSkills.Add(1, &spellID);
        }
    } else {
        bool proficiency = false;

        for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            if (spell.m_effect[i] == SPELL_EFFECT_PROFICIENCY) {
                proficiency = true;
                break;
            }
        }

        if (proficiency) {
            for (int32_t i = 0; i < g_itemSubClassDB.GetNumRecords(); i++) {
                ItemSubClassRec* rec = g_itemSubClassDB.GetRecordByIndex(i);

                if (rec->m_classID <= 0 || rec->m_classID != spell.m_equippedItemClass || 1 << rec->m_subClassID != spell.m_equippedItemSubclass) {
                    continue;
                }

                int32_t skill = rec->m_generatedID;

                if (skill) {
                    HASHKEY_NONE key;
                    PROFICIENCYSPELL* proficiencySpell = player.State().m_knowledge.m_proficiencySpells.Ptr(skill, key);

                    if (!proficiencySpell) {
                        proficiencySpell = player.State().m_knowledge.m_proficiencySpells.New(skill, key, 0, 0);
                    }

                    proficiencySpell->m_spellId = spellID;
                }

                break;
            }
        }
    }

    if (learned) {
        CGClassTrainer::RefreshList();
    }

    if (spell.m_effect[0] == SPELL_EFFECT_DUAL_WIELD) {
        Players::s_dualWieldSpell = spellID;
    }
}

int32_t GetModalNextSpell() {
    return s_cvAutoRangedCombat->m_intValue ? CGSpellBook::m_autoRangedSpell : 0;
}

void Spell_C_SeedMissileTrajectorySequence(uint32_t guidLow) {
    s_missileTrajectorySequence = guidLow;
}

static uint32_t SetTrajectoryCheckBit(uint32_t value, uint32_t shift) {
    uint32_t masked = value & ~(1u << shift);
    uint32_t fold = masked ^ (masked >> 16);
    fold ^= fold >> 8;
    fold = (fold ^ (fold >> 4)) & 0xF;
    return masked | (((0x28D7 >> fold) & 1) << shift);
}

uint32_t Spell_C_EncodeSequenceIntoMissileTrajectory(uint32_t* pitch, uint32_t* speed, uint32_t* source, uint32_t* dest) {
    uint32_t sequence = s_missileTrajectorySequence++;
    uint32_t key[2];
    key[0] = (((source[0] ^ (source[2] & 0xF000)) & 0x2F000) ^ (source[1] & 0x300EE630) ^ (pitch[0] & 0x6000CF0) ^ (dest[1] & 0x60E0400) ^ (speed[0] & 0x240E00) ^ (dest[0] & 0xA9070F01) ^ sequence) | 0x1010101;
    key[1] = 0;
    uint32_t hash = SStrHash(reinterpret_cast<const char*>(key), 1, 0);

    pitch[0] = (pitch[0] & ~0x3u) | ((hash >> 10) & 1) | ((hash >> 27) & 2);
    speed[0] = (speed[0] & ~0x9u) | ((hash >> 1) & 1) | ((hash >> 19) & 8);
    source[0] = (source[0] & ~0x6u) | (((hash & 0x8000) | ((hash >> 9) & 0x10000)) >> 14);
    source[1] ^= ((hash >> 1) ^ source[1]) & 2;
    source[1] ^= ((hash >> 11) ^ source[1]) & 8;
    source[2] ^= ((hash >> 6) ^ source[2]) & 8;
    source[2] ^= ((hash >> 28) ^ source[2]) & 4;
    dest[0] = (dest[0] & ~0x6u) | ((hash >> 6) & 2) | ((hash >> 3) & 4);
    dest[1] ^= ((hash >> 29) ^ dest[1]) & 1;
    dest[1] ^= ((hash >> 3) ^ dest[1]) & 8;
    dest[2] ^= ((hash >> 20) ^ dest[2]) & 1;
    dest[2] ^= ((hash >> 10) ^ dest[2]) & 4;

    pitch[0] = SetTrajectoryCheckBit(pitch[0], 3);
    speed[0] = SetTrajectoryCheckBit(speed[0], 1);
    source[0] = SetTrajectoryCheckBit(source[0], 3);
    source[1] = SetTrajectoryCheckBit(source[1], 2);
    source[2] = SetTrajectoryCheckBit(source[2], 0);
    dest[0] = SetTrajectoryCheckBit(dest[0], 0);
    dest[1] = SetTrajectoryCheckBit(dest[1], 2);
    dest[2] = SetTrajectoryCheckBit(dest[2], 1);
    return dest[2];
}

int32_t Packet_SMSG_SEND_UNLEARN_SPELLS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT_FATAL(msg);

    if (msgId != SMSG_SEND_UNLEARN_SPELLS) {
        return 1;
    }

    // A spell takes 4 bytes of the packet: a list that claims more of them than the packet holds is dropped.
    uint32_t count = msg->count<uint32_t>(4);
    CGSpellBook::m_unlearnedSpells.SetCount(count);

    for (int32_t i = 0; i < static_cast<int32_t>(count); i++) {
        uint32_t spellId;
        msg->Get(spellId);
        CGSpellBook::m_unlearnedSpells.m_data[i] = spellId;
    }

    return 1;
}

Item Players::EquippedItemMeetSpellRequirements(Player player, const SpellRec* spell, uint32_t slotMask) {
    if ((player.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) || (player.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND)) {
        if (Units::IsDisarmed(player, 0)) {
            slotMask &= ~0x8000;
        }

        if (Units::IsDisarmed(player, 1)) {
            slotMask &= ~0x10000;
        }
    }

    if (player.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_RANGED) {
        slotMask &= ~0x20000;
    }

    for (int32_t slot = 0; slot < NUM_INVENTORY_SLOTS; slot++) {
        if (!((1 << slot) & slotMask)) {
            continue;
        }

        Item item = player.State().m_items.m_bag.GetItemPointer(slot);

        if (item && Items::IsUsable(item) && spell->m_equippedItemClass == static_cast<int32_t>(Items::GetClassID(item)) && ((1 << Items::GetSubtypeID(item)) & spell->m_equippedItemSubclass)) {
            return item;
        }
    }

    return nullptr;
}

void Players::CastRandomCritter(Player player) {
    uint32_t count = player.State().m_knowledge.m_companionSpells.m_count;

    if (count) {
        Spell_C::CastSpell(player.State().m_knowledge.m_companionSpells.m_data[rand() % count], nullptr, WOWGUID{ 0 }, false);
    }
}

int32_t ClientPlaySpellVisualHandler(WOWGUID guid, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit && Units::IsHostileCritter(unit)) {
        const SpellRec* spell = static_cast<const SpellRec*>(param);

        if (!spell) {
            SErrDisplayAppFatalMessage("", "", 0);
        }

        const SpellVisualRec* visual = GetSpellVisual(spell);

        if (visual) {
            SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_targetImpactKit);

            if (kit) {
                PlaySpellVisuaKitData data(spell, kit, SPELL_VISUAL_KIT_TARGET_IMPACT);
                unit->PlaySpellVisualKit(data);
            }
        }
    }

    return 1;
}

void EnumVisibleForAuraEffect(const SpellRec* spell, int32_t display, int32_t flags) {
    Players::s_visibleAuraEffectDisplay = display;
    Players::s_visibleAuraEffectFlags = display ? flags : 0;
    ClntObjMgrEnumVisibleObjects(ClientPlaySpellVisualHandler, const_cast<SpellRec*>(spell));
}

void Players::DelKnownSpell(Player player, int32_t spellId, BOOL silent) {
    if (spellId > g_spellDB.GetMaxID()) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "NOSPELLIDFOUND|%d", spellId);
        return;
    }

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return;
    }

    bool notify = silent == 0;

    if (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_IS_TRADESKILL) {
        SkillLineAbilityRec* ability = SpellTableLookupAbility(player.Fields().raceID, player.Fields().classId, spellId);
        SkillLineRec* skillLine = ability ? g_skillLineDB.GetRecord(ability->m_skillLine) : nullptr;

        if (skillLine) {
            HASHKEY_NONE key;
            TRADESKILLLINE* line = player.State().m_knowledge.m_tradeSkillLines.Ptr(skillLine->m_ID, key);

            if (line) {
                for (uint32_t i = line->spells.m_count; i; ) {
                    i--;

                    if (line->spells.m_data[i] == spellId) {
                        uint32_t last = line->spells.m_count - 1;

                        if (i < last) {
                            memcpy(&line->spells.m_data[i], &line->spells.m_data[i + 1], sizeof(int32_t) * (last - i));
                        }

                        line->spells.SetCount(last);
                        CGTradeSkillInfo::RefreshList(1);
                        break;
                    }
                }
            }
        }
    } else {
        if (spell.m_effect[0] == SPELL_EFFECT_TITAN_GRIP) {
            Players::RemoveEquipBypassSkill(player, spellId);
        }

        if (notify && !(spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_DO_NOT_DISPLAY_SPELLBOOK_AURA_ICON_COMBAT_LOG)) {
            if (*spell.m_nameSubtext_lang) {
                char text[512];
                SStrPrintf(text, sizeof(text), "%s (%s)", spell.m_name_lang, spell.m_nameSubtext_lang);
                CGGameUI::DisplayError(ERR_SPELL_UNLEARNED_S, text);
            } else {
                CGGameUI::DisplayError(ERR_SPELL_UNLEARNED_S, spell.m_name_lang);
            }
        }
    }

    CGSpellBook::DelKnownSpell(spellId, 0);
    CGActionBar::RemoveMacro(spellId);

    if (!silent) {
        CGClassTrainer::RefreshList();
    }

    if (spellId == Players::s_dualWieldSpell) {
        Players::s_dualWieldSpell = 0;
    }

    if (spellId == CGGameUI::GetCursorSpell()) {
        CGGameUI::DropCursorSpell();
    }
}

uint32_t GetVisibleAuraEffectDisplay() {
    return Players::s_visibleAuraEffectDisplay;
}

uint32_t GetVisibleAuraEffectFlags() {
    return Players::s_visibleAuraEffectFlags;
}

int32_t PlayerBase::GetSpellCastingTime(const CGObject_C& object, const SpellRec* spell) {
    Player player = Player::Of(object);

    if (!spell) {
        return 0;
    }

    SpellCastTimesRec* castTime = g_spellCastTimesDB.GetRecord(spell->m_castingTimeIndex);

    if (!castTime) {
        return 0;
    }

    int32_t time = castTime->m_base + castTime->m_perLevel * static_cast<int32_t>(static_cast<uint32_t>(Units::GetSpellRank(player, spell)) / 5 - spell->m_baseLevel);

    if (time < castTime->m_minimum) {
        time = castTime->m_minimum;
    }

    if (Units::IsActivePlayer(player)) {
        Spell_C_ModifySpellValue(spell, time, SPELLMOD_CASTING_TIME);
    }

    if (!(spell->m_attributes & (SPELL_ATTR0::SPELL_ATTR0_IS_ABILITY | SPELL_ATTR0::SPELL_ATTR0_IS_TRADESKILL)) && !(spell->m_attributesExC & SPELL_ATTR3::SPELL_ATTR3_IGNORE_CASTER_MODIFIERS) && time > 0) {
        const CGUnitData* fields = &player.Fields();

        if (fnotequal(fields->unitModCastSpeed, 1.0f)) {
            time = static_cast<int32_t>(time * fields->unitModCastSpeed);
        }
    }

    if (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        time += SPELL_RANGED_CAST_TIME_EXTRA_MS;
    }

    return time <= 0 ? 0 : time;
}

int32_t PlayerBase::GetSpellRank(const CGObject_C& object, const SpellRec* spell) {
    Player player = Player::Of(object);

    SpellRec weaponSpell;
    const SpellRec* rankSpell = spell;
    int32_t spellId = Players::SpellUsesWeaponSkill(player, spell);

    if (spellId != spell->m_ID) {
        if (!g_spellDB.GetRecord(spellId, &weaponSpell)) {
            return 0;
        }

        rankSpell = &weaponSpell;
    }

    SkillLineAbilityRec* ability = SpellTableLookupAbility(player.Fields().raceID, player.Fields().classId, spellId);

    if (!ability) {
        return 0;
    }

    int32_t rank = Players::GetSkillRank(player, ability->m_skillLine);
    int32_t maxLevel = rankSpell->m_maxLevel;

    if (maxLevel > 0 && rank >= 5 * maxLevel) {
        rank = 5 * maxLevel;
    }

    if (rank < 0) {
        rank = 0;
    }

    return rank;
}

void PlayerBase::OnSpellEffectClear(CGObject_C& object, CEffect* effect) {
    Player player = Player::Of(object);

    bool updateAnimation = effect->m_kitRec && effect->m_kitRec->m_animID > 0 && (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_AURA_ANIMATION);
    ObjectBase::OnSpellEffectClear(object, effect);

    if (updateAnimation) {
        Units::UpdateBaseAnimation(player, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }
}
