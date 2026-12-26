#include "game/entities/units/UnitWeapons.h"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/base/Handle.h"
#include "engine/base/Types.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/models/M2Model.h"
#include "engine/models/data/ModelData.h"
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "game/data/db2/CreatureLooks.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/AnimationDataRec.h"
#include "game/data/records/ChrClassesRec.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/effects/CDrawBowString.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/WTOBJECT.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerItems.h"
#include "game/entities/players/PlayerLook.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimationKinds.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/SpellEnums.h"
#include "game/ui/character/BarberShop.h"
#include "game/ui/framework/GameUI.h"
#include "game/world/World.h"

INVENTORY_SLOTS Units::s_virtualItemInvSlots[2] = { INVSLOT_MAINHAND, INVSLOT_OFFHAND };

void Units::UpdateWeaponTrails(Unit unit, const uint32_t* color, uint32_t duration) {
    if (unit.State().m_appearance->m_sheatheState != WEAPONMODE_NORMALMODE) {
        return;
    }

    for (int32_t i = 0; i < 2; i++) {
        if (unit.State().m_weapons.m_weaponTrails[i]) {
            WeaponTrailSetDrawTrail(unit.State().m_weapons.m_weaponTrails[i], color, duration);
        }
    }
}

void Units::UpdateHandItemAnimEffects(Unit unit, bool force) {
    uint32_t sequence;

    if (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        if (unit.State().m_animation.m_splitBone == -1 || (sequence = unit->m_worldModel->GetBoneSequenceId(unit.State().m_animation.m_splitBone)) == INVALID_ANIMATION) {
            sequence = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
        }
    } else {
        sequence = INVALID_ANIMATION;
    }

    AnimationDataRec* rec = g_animationDataDB.GetRecord(sequence);

    if (rec && (rec->m_weaponflags & AnimationDataRec::ANIM_WEAPON_FLAG_UNKNOWN_2) && !force) {
        Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);

        if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE) {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE;
            Units::ShowHandItemSpellEffects(unit, FALSE, FALSE);
        }

        return;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
            Units::SetSheatheState(unit, WEAPONMODE_RANGEDMODE, TRUE, FALSE);
        }

        if (sequence != ANIM_LOAD_BOW && sequence != ANIM_LOAD_RIFLE && sequence != ANIM_LOAD_THROWN && !IsRangedWeaponAnim(sequence) && rec) {
            if (rec->m_weaponflags & AnimationDataRec::ANIM_WEAPON_FLAG_SHEATHE) {
                Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
            } else if (rec->m_weaponflags & AnimationDataRec::ANIM_WEAPON_FLAG_UNSHEATHE) {
                Units::SetSheatheState(unit, WEAPONMODE_NORMALMODE, TRUE, FALSE);
            }
        }

        return;
    }

    if (unit.State().m_spells.m_castSpellId) {
        SpellRec spellRec;

        if (g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spellRec) && !(spellRec.m_attributes & SPELL_ATTR0::SPELL_ATTR0_DO_NOT_SHEATH)) {
            Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
        }

        if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE) {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE;
            Units::ShowHandItemSpellEffects(unit, FALSE, FALSE);
        }

        return;
    }

    if (unit.State().m_fight.m_combat.m_attacking.m_guid && IsMeleeAttackAnim(sequence)) {
        Units::SetSheatheState(unit, WEAPONMODE_NORMALMODE, TRUE, FALSE);

        if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE) {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE;
            Units::ShowHandItemSpellEffects(unit, FALSE, FALSE);
        }

        return;
    }

    if (rec) {
        int32_t weaponFlags = rec->m_weaponflags;

        if ((weaponFlags & AnimationDataRec::ANIM_WEAPON_FLAG_SHEATHE) && !force) {
            Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
            return;
        }

        if (weaponFlags & AnimationDataRec::ANIM_WEAPON_FLAG_UNSHEATHE) {
            Units::SetSheatheState(unit, WEAPONMODE_NORMALMODE, TRUE, FALSE);
            return;
        }
    }

    if (unit.State().m_fight.m_combat.m_attacking.m_guid) {
        Units::SetSheatheState(unit, WEAPONMODE_NORMALMODE, TRUE, FALSE);
        return;
    }

    if (Units::IsActivePlayer(unit) || unit.State().m_appearance->m_sheatheState == unit.Fields().sheatheState) {
        Units::SetHandItemSpellEffectsVisible(unit, TRUE);
    } else {
        Units::SetSheatheState(unit, static_cast<WEAPONMODE>(unit.Fields().sheatheState), TRUE, FALSE);
    }
}

BOOL Units::IsTwoHanded(const CGUnitVirtualItem* item) {
    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        return FALSE;
    }

    switch (item->m_subclassID) {
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_POLEARM:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_STAFF:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SPEAR:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FISHING_POLE:
            return TRUE;

        default:
            return FALSE;
    }
}

uint32_t Units::GetCombatReadyAnim(Unit unit) {
    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);

    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);
    }

    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        return ANIM_READY_UNARMED;
    }

    uint32_t anim = ANIM_READY_2H - (Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false) != nullptr);

    switch (item->m_subclassID) {
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FIST_WEAPON:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MISCELLANEOUS:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_DAGGER:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FISHING_POLE:
            return ANIM_READY_1H;

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC2:
            return anim;

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_POLEARM:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_STAFF:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SPEAR:
            return ANIM_READY_2HL;

        default:
            return ANIM_READY_UNARMED;
    }
}

uint32_t UnitBase::GetVirtualItemDisplayID(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot) {
    Unit unit = Unit::Of(object);

    return unit.State().m_weapons.m_virtualItemDisplayId[slot];
}

BOOL Units::IsDisarmed(Unit unit, int32_t hand) {
    if (hand == 2) {
        return FALSE;
    }

    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

        if (!hand) {
            return item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON;
        }

        if (!Units::IsDisarmed(unit, 0)) {
            const CGUnitVirtualItem* offhand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true);

            if (offhand && offhand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
                return TRUE;
            }
        }
    }

    return hand == 1 && (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND);
}

BOOL Units::CanEquipItemsInThisForm(Unit unit) {
    if ((unit->m_obj->m_type & TYPE_PLAYER) && unit.State().m_appearance->m_modelData && (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL) && unit.State().m_appearance->m_displayInfoExtra && (unit.State().m_appearance->m_displayInfoExtra->flags & CreatureExtraRow::FLAGS::HAS_BAKED_TEXTURE)) {
        return TRUE;
    }

    if (unit.State().m_appearance->m_shapeshiftSuppressed) {
        return TRUE;
    }

    CGUnitData* other = &unit.Fields();

    if (unit.State().m_appearance->m_displayId) {
        return unit.State().m_appearance->m_displayId == other->unitFieldNativedisplayid;
    }

    return other->unitFieldNativedisplayid == other->unitFieldDisplayid;
}

const CGUnitVirtualItem* UnitBase::GetVirtualItem(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, bool ignoreDisarm) {
    Unit unit = Unit::Of(object);

    STORM_ASSERT(!unit->IsA(TYPE_PLAYER));

    if (!Units::GetVirtualItemDisplayID(unit, slot)) {
        return nullptr;
    }

    if (ignoreDisarm) {
        return &unit.State().m_weapons.m_virtualItem[slot];
    }

    if (slot == VIRTUAL_MONSTER_SLOT_MAINHAND) {
        if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) {
            const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

            if (item) {
                if (item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
                    return &unit.State().m_weapons.m_virtualItem[VIRTUAL_MONSTER_SLOT_MAINHAND];
                }

                return nullptr;
            }
        }
    } else if (slot == VIRTUAL_MONSTER_SLOT_OFFHAND) {
        if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) {
            Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

            if (!Units::IsDisarmed(unit, 0)) {
                const CGUnitVirtualItem* offhand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true);

                if (offhand && offhand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
                    return nullptr;
                }
            }
        }

        if (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND) {
            return nullptr;
        }
    } else if (slot == VIRTUAL_MONSTER_SLOT_RANGED) {
        if (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_RANGED) {
            return nullptr;
        }
    }

    return &unit.State().m_weapons.m_virtualItem[slot];
}

int32_t UnitBase::GetVirtualItemDisplayRec(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, ItemDisplayInfoRec& rec) {
    Unit unit = Unit::Of(object);

    return g_itemDisplayInfoDB.GetRecord(unit.State().m_weapons.m_virtualItemDisplayId[slot], &rec);
}

void Units::UpdateAmmoModel(Unit unit, uint32_t displayId, uint32_t invType) {
    if (unit.State().m_appearance->m_ammoDisplayId == displayId && unit.State().m_appearance->m_ammoModel) {
        return;
    }

    int32_t noAttach = 0;

    if (unit.State().m_appearance->m_ammoModel) {
        if (unit.State().m_appearance->m_ammoModel->m_attachParent) {
            unit.State().m_appearance->m_ammoModel->DetachFromParent();
        }

        unit.State().m_appearance->m_ammoModel->Release();
        unit.State().m_appearance->m_ammoModel = nullptr;
    }

    unit.State().m_appearance->m_ammoDisplayId = displayId;

    if (!displayId) {
        return;
    }

    uint32_t ammoType = INVTYPE_AMMO;
    const CGUnitVirtualItem* ranged = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

    if (invType == Units::AUTO_AMMO_INVENTORY_TYPE) {
        if (ranged) {
            ammoType = (ranged->m_inventoryType == INVTYPE_THROWN) + INVTYPE_AMMO;
        }
    } else {
        ammoType = invType;
    }

    if (ranged && ranged->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && (ranged->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_GUN || ranged->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW)) {
        noAttach = 1;
    }

    ItemDisplayInfoRec rec;

    if (g_itemDisplayInfoDB.GetRecord(unit.State().m_appearance->m_ammoDisplayId, &rec)) {
        unit.State().m_appearance->m_ammoModel = CCharacterComponent::MakeAmmoModel(unit->m_worldModel, &rec, ammoType);
    }

    if (unit.State().m_appearance->m_ammoModel && !noAttach && (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED) && ammoType == INVTYPE_AMMO) {
        unit.State().m_appearance->m_ammoModel->AttachToParent(unit->m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_HANDARROW, nullptr, 0);
    }
}

WEAPONMODE Units::ResolveSheathState(WEAPONMODE weaponMode, const CGUnitVirtualItem* mainHand, const CGUnitVirtualItem* offHand) {
    if (weaponMode == WEAPONMODE::WEAPONMODE_NORMALMODE) {
        if (!mainHand && (!offHand || offHand->m_inventoryType == INVTYPE_HOLDABLE)) {
            return WEAPONMODE::WEAPONMODE_SHEATHEDMODE;
        }
    } else if (weaponMode == WEAPONMODE::WEAPONMODE_SHEATHEDMODE) {
        if ((offHand && offHand->m_inventoryType == INVTYPE_SHIELD) || (mainHand && mainHand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) || (offHand && offHand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON)) {
            return WEAPONMODE::WEAPONMODE_NORMALMODE;
        }
    }

    return weaponMode;
}

void Units::ClearWeaponTrailHandles(Unit unit) {
    for (int32_t i = 0; i < 2; i++) {
        Units::ClearWeaponTrail(unit, i);
    }
}

void Units::ShowHandItemSpellEffects(Unit unit, BOOL show, BOOL force) {
    SpellRec spell;
    uint32_t flags = unit.State().m_clientFlags;
    BOOL visible = ((flags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE) != 0) & (unit.State().m_appearance->m_sheatheState == WEAPONMODE_SHEATHEDMODE) & (unit.State().m_spells.m_castSpellId == 0) & show;

    if (!force && (visible == static_cast<int32_t>((flags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_SHOWN) != 0) || !(flags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_HAND_ITEM_SPELL_EFFECTS))) {
        return;
    }

    flags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_HAND_ITEM_SPELL_EFFECTS;
    unit.State().m_clientFlags = flags;

    if (visible) {
        for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
            if (!unit.State().m_auras->m_handItemSpellIds[i] || !g_spellDB.GetRecord(unit.State().m_auras->m_handItemSpellIds[i], &spell)) {
                continue;
            }

            SpellVisualRec visualRec;
            const SpellVisualRec* visual = unit->GetAppropriateSpellVisual(&spell, visualRec, 0, 0);

            if (visual && visual->m_stateKit && (visual->m_flags & SPELL_VISUAL_FLAG_HAND_EFFECTS_ACT_LIKE_ITEMS)) {
                SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_stateKit);

                if (kit) {
                    if (!(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_SHOWN)) {
                        PlaySpellVisuaKitData data(&spell, kit, SPELL_VISUAL_KIT_STATE);
                        data.m_playAnim = FALSE;
                        unit->PlaySpellVisualKit(data);
                        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_SHOWN;
                    }

                    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_HAND_ITEM_SPELL_EFFECTS;
                }
            }
        }
    } else {
        unit.State().m_clientFlags = flags & ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_SHOWN;

        for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
            if (!unit.State().m_auras->m_handItemSpellIds[i] || !g_spellDB.GetRecord(unit.State().m_auras->m_handItemSpellIds[i], &spell)) {
                continue;
            }

            SpellVisualRec visualRec;
            const SpellVisualRec* visual = unit->GetAppropriateSpellVisual(&spell, visualRec, 0, 0);

            if (visual && visual->m_stateKit && (visual->m_flags & SPELL_VISUAL_FLAG_HAND_EFFECTS_ACT_LIKE_ITEMS) && g_spellVisualKitDB.GetRecord(visual->m_stateKit)) {
                unit->ClearSpellEffect(unit.State().m_auras->m_handItemSpellIds[i], 1);
                unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_HAND_ITEM_SPELL_EFFECTS;
            }
        }
    }
}

void Units::SetHandItemSpellEffectsVisible(Unit unit, BOOL visible) {
    uint32_t flags = unit.State().m_clientFlags;

    if (visible == static_cast<int32_t>((flags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE) != 0)) {
        return;
    }

    if (visible) {
        unit.State().m_clientFlags = flags | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE;
        Units::ShowHandItemSpellEffects(unit, visible, FALSE);
    } else {
        unit.State().m_clientFlags = flags & ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE;
        Units::ShowHandItemSpellEffects(unit, visible, FALSE);
    }
}

void Units::SetSheatheState(Unit unit, WEAPONMODE weaponMode, BOOL instant, BOOL noSend) {
    if (Units::IsPlayingWeaponAnim(unit)) {
        weaponMode = Units::ResolveSheathState(weaponMode, Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false), Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false));
    }

    if (weaponMode == WEAPONMODE::WEAPONMODE_RANGEDMODE && (unit->m_obj->m_type & TYPE_PLAYER)) {
        ChrClassesRec* classRec = g_chrClassesDB.GetRecord(unit.Fields().classId);

        if (!classRec || (classRec->m_flags & ChrClassesRec::CLASS_FLAGS::HAS_RELIC_SLOT)) {
            return;
        }
    }

    if (weaponMode == unit.State().m_appearance->m_sheatheState) {
        return;
    }

    if (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_DO_NOT_SHEATHE) && !noSend) {
        return;
    }

    if (!unit->m_worldModel) {
        return;
    }

    if (instant) {
        Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, TRUE, TRUE, FALSE);
        Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, TRUE, TRUE, FALSE);
    }

    WEAPONMODE oldState = unit.State().m_appearance->m_sheatheState;
    unit.State().m_appearance->m_sheatheState = weaponMode;
    unit.State().m_appearance->m_previousSheatheState = oldState;

    if (Units::IsActivePlayer(unit) && !noSend) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SET_SHEATHED));
        msg.Put(static_cast<uint32_t>(unit.State().m_appearance->m_sheatheState));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    if (weaponMode) {
        Units::ShowHandItemSpellEffects(unit, FALSE, FALSE);
    }

    if (instant) {
        Units::SetSheatheStateInstant(unit);
    } else {
        Units::SetSheatheStateAnimate(unit);
    }
}

void Units::ApplyComponentItemsFromEffects(Unit unit) {
    for (CEffect* effect = unit->m_effectList; effect;) {
        CEffect* next = effect->m_next;

        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_ITEM_VISUAL) {
            effect->ApplyItemVisual();
        }

        effect = next;
    }
}

void Units::BowModelLoaded(CM2Model* model, void* arg) {
    if (model->HasEvent(M2_EVENT_ID::WeaponTop_WTT) && model->HasEvent(M2_EVENT_ID::WeaponBottom_WTB)) {
        model->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_20;
        model->m_drawCallback = &CDrawBowString::UnitDrawBowStringCB;
        model->m_drawArg = arg;
        return;
    }

    model->EnsureInitialized();

    const ModelData& data = model->m_shared->Model();
    SysMsgPrintf(SYSMSG_WARNING, "Bow model '%s' equipped without proper events.  Bowstring won't draw.", data.names.data() + data.name);
}

BOOL Units::ShowRangedWeapon(Unit unit, bool sheathed, bool* rightHand) {
    if (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::NO_ATTACHED_WEAPONS) {
        return FALSE;
    }

    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

    if (!item) {
        return FALSE;
    }

    Units::CancelRangedMode(unit);
    bool isRightHand = item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN;

    if (rightHand) {
        *rightHand = isRightHand;
    }

    if (unit.State().m_appearance->m_rangedWeaponModel) {
        unit.State().m_appearance->m_rangedWeaponModel->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_20;
        unit.State().m_appearance->m_rangedWeaponModel->m_drawCallback = nullptr;
        unit.State().m_appearance->m_rangedWeaponModel->m_drawArg = nullptr;
        unit.State().m_appearance->m_rangedWeaponModel->Release();
    }

    if (!sheathed) {
        unit->m_worldModel->DetachAllChildrenById(ATTACH_HANDR);
        unit->m_worldModel->DetachAllChildrenById(ATTACH_HANDL);
        unit->m_worldModel->DetachAllChildrenById(ATTACH_SHIELD);
    }

    ItemDisplayInfoRec displayRec;
    const ItemDisplayInfoRec* displayRecPtr = nullptr;

    if (Units::GetVirtualItemDisplayRec(unit, VIRTUAL_MONSTER_SLOT_RANGED, displayRec)) {
        displayRecPtr = &displayRec;
    }

    MODEL_ATTACHMENT_ID link = CCharacterComponent::AddHandItem(unit->m_worldModel, displayRecPtr, INVSLOT_RANGED, static_cast<SHEATHE_TYPE>(item->m_sheatheType), sheathed, false, isRightHand, 0);

    if (unit.State().m_appearance->m_characterComponent) {
        unit.State().m_appearance->m_characterComponent->SetItemSlotUsingAttachSlot(ITEMSLOT_NONE, link);
    }

    CM2Model* child = unit->m_worldModel->m_attachList;

    while (child && child->m_attachmentId != static_cast<uint32_t>(link)) {
        child = child->m_attachNext;
    }

    unit.State().m_appearance->m_rangedWeaponModel = child;

    if (child) {
        child->m_refCount++;
        unit.State().m_appearance->m_rangedWeaponModel->SetSequenceCallback(nullptr, 0);

        if (item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_BOW) {
            unit.State().m_appearance->m_rangedWeaponModel->SetLoadedCallback(&Units::BowModelLoaded, unit.Object());
        }
    }

    if (unit.State().m_appearance->m_characterComponent && (unit->m_obj->m_type & TYPE_PLAYER)) {
        if (sheathed) {
            unit.State().m_appearance->m_characterComponent->RemoveItem(ITEMSLOT_11);
        } else if (!isRightHand) {
            Item ammo = Player::From(unit).State().m_items.m_bag.FindItemOfClass(ITEM_CLASS_QUIVER, 0, BAG_SEARCH_BAG_SLOTS);

            if (ammo) {
                unit.State().m_appearance->m_characterComponent->AddItem(ITEMSLOT_11, Items::GetDisplayID(ammo), 0);
            }
        }
    }

    bool track = false;

    if (unit.State().m_spells.m_castSpellId && (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING)) {
        SpellRec spell;

        if (g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spell) && (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_TRACK_TARGET_IN_CAST_PLAYER_ONLY) && (!(spell.m_facingCasterFlags & SPELL_FACING_FLAG_IN_FRONT) || Units::IsInFrontOfTargetWithGuid(unit, CGGameUI::m_lockedTarget))) {
            track = true;
        }
    } else if (unit.Fields().unitChannelSpell) {
        SpellRec spell;

        if (g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL)) {
            track = true;
        }
    }

    if (Units::IsActivePlayer(unit) && track) {
        Units::SetTrackingTarget(unit, CGGameUI::m_lockedTarget, TRACKTYPE_SPELLPRECAST);
    }

    if (sheathed) {
        Units::ShowHandItemSpellEffects(unit, TRUE, FALSE);
    }

    return TRUE;
}

int32_t Units::SheatheHandItem(Unit unit, uint32_t hand, int32_t sheathe) {
    CM2Model* model = unit->m_worldModel;

    if (!model) {
        return 0;
    }

    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);

    if (!item) {
        return 0;
    }

    bool mainHand = !hand || item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN;
    MODEL_ATTACHMENT_ID handLink;

    switch (hand) {
        case VIRTUAL_MONSTER_SLOT_MAINHAND: {
            handLink = ATTACH_HANDR;
            break;
        }

        case VIRTUAL_MONSTER_SLOT_OFFHAND: {
            handLink = item->m_inventoryType != INVTYPE_SHIELD ? ATTACH_HANDL : ATTACH_SHIELD;
            break;
        }

        case VIRTUAL_MONSTER_SLOT_RANGED: {
            handLink = mainHand ? ATTACH_HANDR : ATTACH_HANDL;
            break;
        }

        default: {
            return 0;
        }
    }

    MODEL_ATTACHMENT_ID from;
    MODEL_ATTACHMENT_ID to;

    if (sheathe) {
        from = handLink;
        to = CCharacterComponent::GetSheatheLink(static_cast<SHEATHE_TYPE>(item->m_sheatheType), mainHand);
    } else {
        to = handLink;
        from = CCharacterComponent::GetSheatheLink(static_cast<SHEATHE_TYPE>(item->m_sheatheType), mainHand);
    }

    bool skipAdd = false;

    if (Units::IsActivePlayer(unit) && CGBarberShop::IsEnabled() && item->m_inventoryType == INVTYPE_SHIELD) {
        skipAdd = true;
        to = ATTACH_NONE;
    }

    CM2Model* child = model->m_attachList;

    while (child && child->m_attachmentId != static_cast<uint32_t>(from)) {
        child = child->m_attachNext;
    }

    if (child) {
        child->m_refCount++;
        child->DetachFromParent();

        if (to != ATTACH_NONE) {
            child->AttachToParent(model, to, nullptr, 0);
        }

        child->Release();

        if (handLink) {
            COMP_HAND_SLOT slot = static_cast<COMP_HAND_SLOT>(handLink != ATTACH_HANDR);

            if (to == handLink) {
                CCharacterComponent::ComponentCloseFingers(model, slot);
            } else {
                CCharacterComponent::ComponentOpenFingers(model, slot);
            }
        }

        if (hand == 2) {
            if (!sheathe) {
                return 1;
            }

            Units::AddHandItem(unit, 0);
            Units::AddHandItem(unit, 1);
        }
    } else if (!skipAdd) {
        Units::AddHandItem(unit, hand);
    }

    if (sheathe && mainHand) {
        Units::ShowHandItemSpellEffects(unit, TRUE, FALSE);
    }

    return 1;
}

void Units::SetSheatheStateInstant(Unit unit) {
    switch (unit.State().m_appearance->m_sheatheState) {
        case WEAPONMODE_SHEATHEDMODE: {
            if (unit.State().m_appearance->m_previousSheatheState == WEAPONMODE_NORMALMODE) {
                Units::SheatheHandItem(unit, 0, 1);
                Units::SheatheHandItem(unit, 1, 1);
            } else if (unit.State().m_appearance->m_previousSheatheState == WEAPONMODE_RANGEDMODE) {
                unit->m_worldModel->DetachAllChildrenById(MODEL_ATTACHMENT_ID::ATTACH_HANDARROW);

                if (unit.State().m_appearance->m_characterComponent && (unit->m_obj->m_type & TYPE_PLAYER)) {
                    unit.State().m_appearance->m_characterComponent->RemoveItem(ITEMSLOT_11);
                }

                if (!Units::s_trackingType) {
                    Units::ClearTrackingTarget(unit, false, true);
                }

                const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

                if (item) {
                    if (item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN) {
                        unit->m_worldModel->DetachAllChildrenById(ATTACH_HANDR);
                        CCharacterComponent::ComponentOpenFingers(unit->m_worldModel, COMP_HAND_RIGHT);
                    } else {
                        unit->m_worldModel->DetachAllChildrenById(ATTACH_HANDL);
                        CCharacterComponent::ComponentOpenFingers(unit->m_worldModel, COMP_HAND_LEFT);
                    }

                    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_HANDS;
                    return;
                }
            }

            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_HANDS;
            return;
        }

        case WEAPONMODE_NORMALMODE: {
            if (unit.State().m_appearance->m_previousSheatheState == WEAPONMODE_RANGEDMODE) {
                Units::ShowRangedWeapon(unit, true, nullptr);
            }

            if (Units::SheatheHandItem(unit, 0, 0)) {
                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
            }

            if (Units::SheatheHandItem(unit, 1, 0)) {
                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
            }

            return;
        }

        case WEAPONMODE_RANGEDMODE: {
            if (unit.State().m_appearance->m_previousSheatheState == WEAPONMODE_NORMALMODE) {
                Units::SheatheHandItem(unit, 0, 1);
                Units::SheatheHandItem(unit, 1, 1);
            }

            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_HANDS;
            bool rightHand;

            if (Units::ShowRangedWeapon(unit, false, &rightHand)) {
                if (rightHand) {
                    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
                } else {
                    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
                }
            }

            return;
        }

        default: {
            return;
        }
    }
}

int32_t Units::UnsheatheRightWeapon(Unit unit) {
    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;

    if (!unit.State().m_appearance->m_previousSheatheState) {
        return 0;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_NORMALMODE) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);

        if (!item) {
            return 0;
        }

        Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
        return 1;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item && (item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN)) {
            Units::ShowRangedWeapon(unit, true, nullptr);
            Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
            return 1;
        }
    }

    return 0;
}

int32_t Units::UnsheatheLeftWeapon(Unit unit) {
    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;

    if (!unit.State().m_appearance->m_previousSheatheState) {
        return 0;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_NORMALMODE) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

        if (!item) {
            return 0;
        }

        Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
        return 1;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item && item->m_inventoryType != INVTYPE_RANGEDRIGHT && item->m_inventoryType != INVTYPE_THROWN) {
            Units::ShowRangedWeapon(unit, true, nullptr);
            Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
            return 1;
        }
    }

    return 0;
}

void Units::SetSheatheStateAnimate(Unit unit) {
    switch (unit.State().m_appearance->m_previousSheatheState) {
        case WEAPONMODE_SHEATHEDMODE: {
            break;
        }

        case WEAPONMODE_NORMALMODE: {
            const CGUnitVirtualItem* right = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
            const CGUnitVirtualItem* left = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

            if (right) {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ((1 << right->m_sheatheType) & 0x88) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
            } else {
                Units::UnsheatheRightWeapon(unit);
            }

            if (left) {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ((1 << left->m_sheatheType) & 0x88) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
            } else {
                Units::UnsheatheLeftWeapon(unit);
            }

            return;
        }

        case WEAPONMODE_RANGEDMODE: {
            unit->m_worldModel->DetachAllChildrenById(MODEL_ATTACHMENT_ID::ATTACH_HANDARROW);

            if (unit.State().m_appearance->m_characterComponent && (unit->m_obj->m_type & TYPE_PLAYER)) {
                unit.State().m_appearance->m_characterComponent->RemoveItem(ITEMSLOT_11);
            }

            if (!Units::s_trackingType) {
                Units::ClearTrackingTarget(unit, false, true);
            }

            const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

            if (!item) {
                break;
            }

            if (item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN) {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
                Units::UnsheatheLeftWeapon(unit);
            } else {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
                Units::UnsheatheRightWeapon(unit);
            }

            return;
        }

        default: {
            return;
        }
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_NORMALMODE) {
        const CGUnitVirtualItem* right = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
        const CGUnitVirtualItem* left = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

        if (right) {
            Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ((1 << right->m_sheatheType) & 0x88) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
        }

        if (left) {
            Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ((1 << left->m_sheatheType) & 0x88) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
        }
    } else if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item) {
            Units::ShowRangedWeapon(unit, true, nullptr);

            if (item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN) {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
            } else {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
            }
        }
    }
}

void Units::ExchangeSheathedWeapon(Unit unit, const C3Vector* position, uint32_t hand, uint32_t flag) {
    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);
    const CGUnitVirtualItem* ranged = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);
    WEAPONMODE state;
    bool sheathe;

    if ((flag & unit.State().m_animation.m_animFlags) && (state = unit.State().m_appearance->m_sheatheState) != 0) {
        sheathe = false;
    } else {
        state = unit.State().m_appearance->m_previousSheatheState;
        sheathe = true;
    }

    if (state != WEAPONMODE_RANGEDMODE) {
        Units::SheatheHandItem(unit, hand, sheathe);
        SI2::PlaySheatheSound(item, sheathe, position, unit->m_obj->m_guid == Units::s_activeMover);
    } else if (!ranged || (ranged->m_inventoryType == INVTYPE_RANGED ? hand != 0 : (static_cast<uint8_t>(ranged->m_inventoryType - INVTYPE_THROWN) > 1 || hand != 1))) {
        Units::ShowRangedWeapon(unit, sheathe, nullptr);
        SI2::PlaySheatheSound(ranged, sheathe, position, unit->m_obj->m_guid == Units::s_activeMover);
    }

    if (unit.State().m_appearance->m_previousSheatheState == WEAPONMODE_RANGEDMODE) {
        Units::AddHandItem(unit, 0);
    }

    WOWGUID guid = unit->m_obj->m_guid;
    CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_MODEL);
}

void Units::RefreshComponentItem(Unit unit, int32_t slot) {
    STORM_ASSERT(slot < NUM_ITEM_SLOT);
    if (Units::CanEquipItemsInThisForm(unit) && (unit->m_obj->m_type & TYPE_PLAYER)) {
        Player playerPtr = Player::From(unit);
        STORM_ASSERT(playerPtr);

        if (!playerPtr->GetBag()) {
            return;
        }

        INVENTORY_SLOTS invSlot = CCharacterComponent::GetInvSlotForItemSlot(static_cast<ITEM_SLOT>(slot));

        if (invSlot == -1) {
            return;
        }

        unit.State().m_appearance->m_characterComponent->RemoveItem(static_cast<ITEM_SLOT>(slot));
        const VisibleItem_C* item = Players::GetVisibleItem(playerPtr, invSlot);

        if (item && abs(item->m_itemId)) {
            Players::EquipVisibleItem(playerPtr, item, invSlot);
        }
    } else if (unit.State().m_appearance->m_characterComponent && unit.State().m_appearance->m_displayInfoExtra) {
        unit.State().m_appearance->m_characterComponent->RemoveItem(static_cast<ITEM_SLOT>(slot));
        const auto items = CreatureLooks::ItemsOf(*unit.State().m_appearance->m_displayInfoExtra, unit.State().m_appearance->m_modelData);
        const int32_t displayId = static_cast<size_t>(slot) < items.size() ? items[slot] : 0;

        if (displayId) {
            unit.State().m_appearance->m_characterComponent->AddItem(static_cast<ITEM_SLOT>(slot), displayId, 0);
        }
    }
}

void Units::ClearWeaponTrail(Unit unit, int32_t hand) {
    if (unit.State().m_weapons.m_weaponTrails[hand]) {
        WeaponTrailClose(unit.State().m_weapons.m_weaponTrails[hand]);
        unit.State().m_weapons.m_weaponTrails[hand] = nullptr;
    }
}

void Units::AddHandItem(Unit unit, int32_t hand) {
    if ((unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::NO_ATTACHED_WEAPONS) || !unit->m_worldModel) {
        return;
    }

    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);

    if (!item) {
        return;
    }

    ItemDisplayInfoRec displayRec;

    if (!Units::GetVirtualItemDisplayRec(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), displayRec)) {
        return;
    }

    SHEATHE_TYPE sheatheType = static_cast<SHEATHE_TYPE>(item->m_sheatheType);
    bool sheathed;

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        sheathed = hand != 2;
    } else if (hand == 1 && Units::IsPlayingUnarmedAnim(unit)) {
        sheathed = Units::ResolveSheathState(unit.State().m_appearance->m_sheatheState, Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false), item) == WEAPONMODE_SHEATHEDMODE;
    } else {
        sheathed = unit.State().m_appearance->m_sheatheState == WEAPONMODE_SHEATHEDMODE;
    }

    bool shield = item->m_inventoryType == INVTYPE_SHIELD;
    bool ranged = item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN;
    uint32_t attachId;
    INVENTORY_SLOTS invSlot;
    bool mainHand;

    if (hand == 0) {
        const CGUnitVirtualItem* mainItem;

        if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) && (mainItem = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true)) && mainItem->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            return;
        }

        attachId = MODEL_ATTACHMENT_ID::ATTACH_HANDR;
        invSlot = INVSLOT_MAINHAND;
        mainHand = true;
    } else if (hand == 1) {
        const CGUnitVirtualItem* offItem;

        if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) {
            Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

            if (!Units::IsDisarmed(unit, 0) && (offItem = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true)) && offItem->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
                return;
            }
        }

        if (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND) {
            return;
        }

        const CGUnitVirtualItem* mainItem;

        if (!(unit->m_obj->m_type & TYPE_PLAYER) && (mainItem = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false)) && mainItem->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            uint8_t subclass = mainItem->m_subclassID;

            if (subclass == ITEM_SUBCLASS_WEAPON_AXE2 || subclass == ITEM_SUBCLASS_WEAPON_MACE2 || subclass == ITEM_SUBCLASS_WEAPON_SWORD2 || subclass == ITEM_SUBCLASS_WEAPON_STAFF
                || subclass == ITEM_SUBCLASS_WEAPON_EXOTIC2 || subclass == ITEM_SUBCLASS_WEAPON_POLEARM || subclass == ITEM_SUBCLASS_WEAPON_SPEAR || subclass == ITEM_SUBCLASS_WEAPON_FISHING_POLE) {
                return;
            }
        }

        attachId = MODEL_ATTACHMENT_ID::ATTACH_HANDL;
        invSlot = INVSLOT_OFFHAND;
        mainHand = false;
    } else {
        if (unit.State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE) {
            CCharacterComponent::RemoveHandItem(unit->m_worldModel, INVSLOT_RANGED, SHEATHE_NONE, false);
            return;
        }

        if (!Units::IsDisarmed(unit, !ranged)) {
            Units::ShowRangedWeapon(unit, false, nullptr);
        }

        return;
    }

    CM2Model* model = nullptr;

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        for (CM2Model* attached = unit->m_worldModel->m_attachList; attached; attached = attached->m_attachNext) {
            if (attached->m_attachmentId == attachId) {
                attached->m_refCount++;
                model = attached;
                attached->DetachFromParent();
                break;
            }
        }
    }

    MODEL_ATTACHMENT_ID link = CCharacterComponent::AddHandItem(unit->m_worldModel, &displayRec, invSlot, sheatheType, sheathed, shield, ranged, 0);

    if (unit.State().m_appearance->m_characterComponent) {
        unit.State().m_appearance->m_characterComponent->SetItemSlotUsingAttachSlot(ITEMSLOT_NONE, link);
    }

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        MODEL_ATTACHMENT_ID visualLink = sheathed ? CCharacterComponent::GetSheatheLink(static_cast<SHEATHE_TYPE>(item->m_sheatheType), mainHand) : static_cast<MODEL_ATTACHMENT_ID>(attachId);
        Players::UpdateHandItemVisual(Player::From(unit), visualLink, hand);
    }

    if (model) {
        STORM_ASSERT(model->GetParent() == NULL);
        model->AttachToParent(unit->m_worldModel, attachId, nullptr, 0);
        model->Release();
    }
}

void Units::SetWeaponTrail(Unit unit, CM2Model* model, uint32_t hand) {
    if (hand > 1) {
        return;
    }

    if (unit.State().m_weapons.m_weaponTrails[hand]) {
        WeaponTrailClose(unit.State().m_weapons.m_weaponTrails[hand]);
    }

    unit.State().m_weapons.m_weaponTrails[hand] = nullptr;
    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);

    if (!item) {
        return;
    }

    uint32_t link = unit.Fields().sheatheState ? (hand != 0 ? MODEL_ATTACHMENT_ID::ATTACH_HANDL : MODEL_ATTACHMENT_ID::ATTACH_HANDR) : CCharacterComponent::GetSheatheLink(static_cast<SHEATHE_TYPE>(item->m_sheatheType), hand == 0);

    for (CM2Model* attached = model->m_attachList; attached; attached = attached->m_attachNext) {
        if (attached->m_attachmentId == link) {
            unit.State().m_weapons.m_weaponTrails[hand] = WeaponTrailCreate(attached);
            return;
        }
    }
}

bool Units::IsPlayingWeaponAnim(Unit unit) {
    uint32_t sequence;

    if (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        if (unit.State().m_animation.m_splitBone == -1 || (sequence = unit->m_worldModel->GetBoneSequenceId(unit.State().m_animation.m_splitBone)) == INVALID_ANIMATION) {
            sequence = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
        }
    } else {
        sequence = INVALID_ANIMATION;
    }

    if (Units::IsWeaponAnimBehavior(sequence)) {
        return true;
    }

    return IsMeleeAttackAnim(sequence) && !Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
}

CM2Model* Units::CreateItemModel(Unit unit, uint32_t displayId, uint32_t inventoryType, float* scale) {
    if (scale) {
        *scale = 1.0f;
    }

    const char* path;

    switch (inventoryType) {
        case INVTYPE_HEAD:
            path = "Item\\ObjectComponents\\Head\\";
            break;
        case INVTYPE_SHOULDERS:
            path = "Item\\ObjectComponents\\Shoulder\\";
            break;
        case INVTYPE_SHIELD:
            path = "Item\\ObjectComponents\\Shield\\";
            break;
        case INVTYPE_AMMO:
            path = "Item\\ObjectComponents\\Ammo\\";
            break;
        case INVTYPE_QUIVER:
            path = "Item\\ObjectComponents\\Quiver\\";
            break;
        default:
            path = "Item\\ObjectComponents\\Weapon\\";
            break;
    }

    ItemDisplayInfoRec rec;

    if (!g_itemDisplayInfoDB.GetRecord(displayId, &rec)) {
        return nullptr;
    }

    uint32_t index;

    if (*rec.m_modelName[0]) {
        index = 0;
    } else if (*rec.m_modelName[1]) {
        index = 1;
    } else {
        return nullptr;
    }

    char fileName[260];

    if (inventoryType == INVTYPE_HEAD) {
        int32_t sex = unit.State().m_appearance->m_displayInfoExtra ? unit.State().m_appearance->m_displayInfoExtra->sexId : unit.Fields().sex;
        ChrRacesRec* race = g_chrRacesDB.GetRecord(sex);

        if (!race) {
            return nullptr;
        }

        SStrPrintf(fileName, sizeof(fileName), "%s%s_%s%s.mdx", path, rec.m_modelName[index], race->m_ClientPrefix, Units::s_genderSuffix[sex]);
    } else {
        SStrPrintf(fileName, sizeof(fileName), "%s%s", path, rec.m_modelName[index]);
    }

    CM2Model* model = World::s_m2Scene->CreateModel(fileName, 0);

    if (!model) {
        return nullptr;
    }

    if (*rec.m_modelTexture[index]) {
        SStrPrintf(fileName, sizeof(fileName), "%s%s", path, rec.m_modelTexture[index]);
        CStatus status;
        HTEXTURE texture = CreateTexture(fileName, &status);

        if (texture) {
            model->ReplaceTexture(M2TEX_OBJECT_SKIN, texture);
            HandleClose(reinterpret_cast<HOBJECT>(texture));
        }
    }

    CCharacterComponent::ComponentUtilAddItemVisual(model, rec.m_itemVisual);
    CM2Model* worldModel = unit->m_worldModel;

    if (scale && worldModel && worldModel->IsLoaded(0, 0)) {
        uint32_t attachId;

        switch (inventoryType) {
            case INVTYPE_HEAD:
                attachId = MODEL_ATTACHMENT_ID::ATTACH_HELM;
                break;
            case INVTYPE_SHIELD:
                attachId = MODEL_ATTACHMENT_ID::ATTACH_SHIELD;
                break;
            case INVTYPE_WEAPONOFFHAND:
                attachId = MODEL_ATTACHMENT_ID::ATTACH_HANDL;
                break;
            case INVTYPE_AMMO:
            case INVTYPE_THROWN:
                attachId = MODEL_ATTACHMENT_ID::ATTACH_NONE;
                break;
            default:
                attachId = MODEL_ATTACHMENT_ID::ATTACH_HANDR;
                break;
        }

        if (worldModel->HasAttachment(attachId)) {
            C44Matrix transform = worldModel->GetAttachmentWorldTransform(attachId);
            *scale = sqrtf(transform.a1 * transform.a1 + transform.a2 * transform.a2 + transform.a0 * transform.a0);
        }
    }

    return model;
}

CM2Model* Units::CreateItemModel(Unit unit, uint32_t hand, float* scale) {
    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), true);

    if (!item) {
        return nullptr;
    }

    return Units::CreateItemModel(unit, Units::GetVirtualItemDisplayID(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand)), item->m_inventoryType, scale);
}
