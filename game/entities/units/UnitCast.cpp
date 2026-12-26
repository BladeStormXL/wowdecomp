#include "game/entities/units/UnitCast.h"
#include <cstdint>
#include <cstring>
#include <new>
#include <windows.h>
#include "engine/base/Types.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/cmath.h"
#include "engine/models/M2Model.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/ecs/Ecs.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/ViolenceLevels.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAnimationKinds.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitMissiles.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/NewerVisuals.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/SpellVisuals.h"
#include "game/spells/Spell_C.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/ui/pvp/BattlefieldInfo.h"
#include "game/ui/world-overlay/NamePlateFrame.h"
#include "game/world/World.h"
#include "game/world/time/FrameTime.h"

void Units::UpdateDelayedSpellVisualKits(Unit unit) {
    uint32_t count = Units::Effects(unit).m_delayedSpellVisualKits.m_count;
    int32_t pending = 0;

    if (!count) {
        return;
    }

    for (uint32_t i = 0; i < count; i++) {
        DelayedSpellVisualKit* delayed = &Units::Effects(unit).m_delayedSpellVisualKits.m_data[i];

        if (!(delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::IN_USE)) {
            continue;
        }

        if (static_cast<int32_t>(FrameTime::s_curTimeMs - delayed->m_activationTime) < 0) {
            pending++;
            continue;
        }

        if (delayed->m_activationType == DelayedSpellVisualKit::ACTIVATION_TYPE::SCHEDULED) {
            SpellRec spellRec;

            if (g_spellDB.GetRecord(delayed->m_spellId, &spellRec)) {
                SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(delayed->m_kitId);

                if (kit) {
                    PlaySpellVisuaKitData data(&spellRec, kit, delayed->m_kitType);

                    if (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::HAS_POSITION) {
                        data.m_position = &delayed->m_position;
                        data.m_transportGUID = delayed->m_targetGuid;
                    }

                    data.m_playAnim = (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::PLAY_ANIM) != 0;
                    data.m_harmful = (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::HARMFUL) != 0;
                    data.m_skipBeamWait = TRUE;
                    data.m_lightningAttachment = delayed->m_lightningAttachment;
                    unit->PlaySpellVisualKit(data);
                }
            }
        }

        delayed->m_flags &= ~DelayedSpellVisualKit::DELAY_FLAGS::IN_USE;
    }

    if (!pending && count) {
        unit.State().m_effects->m_delayedSpellVisualKits.SetCount(0);
    }
}

void Units::SaveChainSpellLocation(Unit unit, const C3Vector* location) {
    if (location) {
        unit.State().m_spells.m_chainSpellLocation = *location;
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_CHAIN_SPELL_LOCATION;
    } else {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_CHAIN_SPELL_LOCATION;
    }
}

void Units::SetCastingSpell(Unit unit, uint8_t castCount, int32_t spellId) {
    unit.State().m_spells.m_castCount = castCount;
    unit.State().m_spells.m_castSpellId = spellId;
}

void Units::SetCastingAutoRepeat(Unit unit, bool enable) {
    if (enable) {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT;
    } else {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT;
    }
}

void Units::SetCastingAnim(Unit unit, bool enable) {
    if (enable) {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING;
    } else {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING;
    }
}

void Units::ClearPrecastMissileModel(Unit unit, uint8_t castCount) {
    if (castCount && castCount != unit.State().m_spells.m_precastCastCount) {
        return;
    }

    CM2Model* model = unit.State().m_spells.m_precastMissileModel;

    if (model) {
        if (model->m_attachParent) {
            model->DetachFromParent();
        }

        unit.State().m_spells.m_precastMissileModel->Release();
        unit.State().m_spells.m_precastMissileModel = nullptr;
        unit.State().m_spells.m_precastCastCount = 0;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
}

void Units::CreateFishingLineEffect(Unit unit) {
    GameObject bobber = GameObject::Find(unit.Fields().unitFieldChannelObject);

    if (!bobber || !unit.Fields().unitChannelSpell || bobber.Fields().m_typeID != TYPE_FISHINGNODE) {
        return;
    }

    for (CM2Model* attached = unit->m_worldModel->m_attachList; attached; attached = attached->m_attachNext) {
        if (attached->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_HANDR) {
            if (!Units::Effects(unit).m_fishingLineEffect) {
                void* memory = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                Units::MakeEffects(unit).m_fishingLineEffect = memory ? new (memory) CEffect() : nullptr;
                WOWGUID target = unit.Fields().unitFieldChannelObject;
                Units::Effects(unit).m_fishingLineEffect->AddFishingLine(unit.Object(), target);
            }

            return;
        }
    }
}

void Units::SaveChainSpellTargets(Unit unit, const TSStackArray<WOWGUID>& targets) {
    unit.State().m_spells.m_chainSpellTargets.m_count = 0;
    uint32_t i = targets.m_count;

    while (i) {
        i--;
        const WOWGUID& target = targets.m_data[i];

        if (target != unit->m_obj->m_guid) {
            unit.State().m_spells.m_chainSpellTargets.New(target);
        }
    }
}

DelayedSpellVisualKit* Units::DelaySpellVisualKit(Unit unit, int32_t spellId, int32_t kitId, SPELL_VISUAL_KIT_TYPE kitType, const C3Vector* position, WOWGUID targetGuid, BOOL playAnim, BOOL harmful, int32_t lightningAttachment, DelayedSpellVisualKit::ACTIVATION_TYPE activationType, int32_t activationTime) {
    uint32_t index;

    for (index = 0; index < Units::Effects(unit).m_delayedSpellVisualKits.m_count; index++) {
        if (!(Units::Effects(unit).m_delayedSpellVisualKits.m_data[index].m_flags & DelayedSpellVisualKit::DELAY_FLAGS::IN_USE)) {
            break;
        }
    }

    if (index == Units::Effects(unit).m_delayedSpellVisualKits.m_count) {
        Units::MakeEffects(unit).m_delayedSpellVisualKits.SetCount(Units::Effects(unit).m_delayedSpellVisualKits.m_count + 1);
    }

    DelayedSpellVisualKit* kit = &unit.State().m_effects->m_delayedSpellVisualKits.m_data[index];
    kit->m_spellId = spellId;
    kit->m_kitType = kitType;
    kit->m_kitId = kitId;

    if (position) {
        kit->m_position = *position;
        kit->m_flags |= DelayedSpellVisualKit::DELAY_FLAGS::HAS_POSITION;
        kit->m_targetGuid = targetGuid;
    } else {
        kit->m_position.x = 0.0f;
        kit->m_position.y = 0.0f;
        kit->m_position.z = 0.0f;
        kit->m_flags &= ~DelayedSpellVisualKit::DELAY_FLAGS::HAS_POSITION;
        kit->m_targetGuid = WOWGUID();
    }

    kit->m_lightningAttachment = lightningAttachment;
    kit->m_flags = (kit->m_flags & ~DelayedSpellVisualKit::DELAY_FLAGS::PLAY_ANIM_OR_HARMFUL) |
        DelayedSpellVisualKit::DELAY_FLAGS::IN_USE |
        (playAnim ? DelayedSpellVisualKit::DELAY_FLAGS::PLAY_ANIM : 0) |
        (harmful ? DelayedSpellVisualKit::DELAY_FLAGS::HARMFUL : 0);
    kit->m_activationType = activationType;
    kit->m_activationTime = activationTime;
    return kit;
}

void Units::UpdateSpellCastBars(Unit unit, uint32_t time) {
    CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit);

    if (!namePlate || unit->m_obj->m_guid != CGGameUI::m_lockedTarget) {
        return;
    }

    int32_t channelSpell = Units::Cast(unit).m_channelSpellId;

    if (channelSpell) {
        uint32_t end = Units::Cast(unit).m_channelEndTime;
        bool notInterruptible = Units::IsCastNotInterruptible(unit);
        namePlate->SetCastBarValues(0.0f, (end - Units::Cast(unit).m_channelStartTime) * 0.001f, (end - time) * 0.001f, channelSpell, true, notInterruptible);
        return;
    }

    int32_t castSpell = Units::Cast(unit).m_castingSpellId;

    if (castSpell) {
        uint32_t start = Units::Cast(unit).m_castStartTime;
        bool notInterruptible = Units::IsCastNotInterruptible(unit);
        namePlate->SetCastBarValues(0.0f, (Units::Cast(unit).m_castEndTime - start) * 0.001f, (time - start) * 0.001f, castSpell, false, notInterruptible);
        return;
    }

    Units::StopNamePlateSpellbar(unit);
}

void Units::OnChannelUpdate(Unit unit, int32_t remaining) {
    // A unit that shows neither cast nor channel has no times to move.
    if (unit.State().m_cast) {
        uint32_t duration = unit.State().m_cast->m_channelEndTime - unit.State().m_cast->m_channelStartTime;
        uint32_t end = remaining + OsGetAsyncTimeMs();
        unit.State().m_cast->m_channelEndTime = end;
        unit.State().m_cast->m_channelStartTime = end - duration;
    }

    Units::ResetUICastingSpell(unit);
}

void Units::SpellInterrupted(Unit unit, uint8_t castCount, int32_t spellId) {
    if (!unit.State().m_spells.m_castSpellId || spellId != unit.State().m_spells.m_castSpellId || castCount != unit.State().m_spells.m_castCount) {
        return;
    }

    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING;

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        Units::CancelRangedMode(unit);
    }

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    Units::ReleaseMissiles(unit);

    if (unit->m_obj->m_guid == Units::s_activeMover && Units::IsActiveMoverTracking(unit, Units::s_spellInterruptTrackingMask)) {
        Units::ClearTrackingTarget(unit, false, true);
    }
}

// What a unit shows of its cast and of its channel is in a box that exists only while it shows one of them. All
// that reads the times or the object of a cast asks for the spell first, so a unit without box answers as one whose
// spells are both 0. The entity of the unit owns the box when there is one.
const UnitCast Units::s_noCast;

UnitCast& Units::MakeCast(Unit unit) {
    if (!unit.State().m_cast) {
        unit.State().m_cast = new UnitCast();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_CAST, unit.State().m_cast);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return *unit.State().m_cast;
}

void Units::ReleaseCastIfIdle(Unit unit) {
    if (!unit.State().m_cast || unit.State().m_cast->m_castingSpellId || unit.State().m_cast->m_channelSpellId) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_CAST);
    } else {
        delete unit.State().m_cast;
    }

    unit.State().m_cast = nullptr;
}

void Units::ResetUICastingSpell(Unit unit) {
    if (unit.State().m_cast) {
        unit.State().m_cast->m_castingSpellId = 0;
        unit.State().m_cast->m_castStartTime = 0;
        unit.State().m_cast->m_castEndTime = 0;
    }

    Units::UpdateSpellCastBars(unit, FrameTime::s_curTimeMs);
    Units::ReleaseCastIfIdle(unit);
}

int32_t Units::GetPrecastStartAnim(Unit unit) {
    SpellRec spell;

    if (!g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spell)) {
        return -1;
    }

    const SpellVisualRec* visual = GetSpellVisual(&spell);

    if (!visual) {
        return -1;
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_precastKit);

    if (!kit) {
        return -1;
    }

    return kit->m_startAnimID;
}

void Units::ClearUIChannel(Unit unit) {
    if (unit.State().m_cast) {
        unit.State().m_cast->m_channelSpellId = 0;
        unit.State().m_cast->m_channelStartTime = 0;
        unit.State().m_cast->m_channelEndTime = 0;
    }

    Units::UpdateSpellCastBars(unit, FrameTime::s_curTimeMs);
    Units::ReleaseCastIfIdle(unit);
}

void Units::DelayCast(Unit unit, int32_t delay) {
    if (unit.State().m_cast) {
        unit.State().m_cast->m_castStartTime += delay;
        unit.State().m_cast->m_castEndTime += delay;
    }

    Units::ClearUIChannel(unit);
}

void Units::SetUICastingDirect(Unit unit, int32_t spellId, const WOWGUID& target, uint32_t start, uint32_t end) {
    UnitCast& cast = Units::MakeCast(unit);
    cast.m_castingSpellId = spellId;
    cast.m_castingObject = target;
    cast.m_castStartTime = start;
    cast.m_castEndTime = end;

    if (unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget) {
        SpellRec spell;

        if (g_spellDB.GetRecord(spellId, &spell)) {
            Units::ProcessCastNotInterruptible(unit, &spell);
        }
    }

    Units::ClearUIChannel(unit);
}

void Units::SetUIChannelDirect(Unit unit, int32_t spellId, uint32_t start, uint32_t end) {
    UnitCast& cast = Units::MakeCast(unit);
    cast.m_channelSpellId = spellId;
    cast.m_channelStartTime = start;
    cast.m_channelEndTime = end;

    if (unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget) {
        SpellRec spell;

        if (g_spellDB.GetRecord(spellId, &spell)) {
            Units::ProcessCastNotInterruptible(unit, &spell);
        }
    }

    Units::ResetUICastingSpell(unit);
}

void Units::UpdateChainTargets(Unit unit, const TSStackArray<WOWGUID>& targets, int32_t spellId) {
    WOWGUID first = targets.m_count ? targets.m_data[0] : WOWGUID{ 0 };

    if (first && first != unit.Fields().unitFieldChannelObject) {
        SpellRec spell;

        if (g_spellDB.GetRecord(spellId, &spell) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_IS_CHANNELLED)) {
            unit.Fields().unitFieldChannelObject = targets.m_data[0];
        }
    }

    Units::SaveChainSpellTargets(unit, targets);
    Units::OnChannelSpellChanged(unit, spellId);
}

void Units::SetUICastingSpell(Unit unit, int32_t spellId, const WOWGUID& target, int32_t castTime) {
    UnitCast& cast = Units::MakeCast(unit);
    cast.m_castingSpellId = spellId;
    cast.m_castingObject = target;
    cast.m_castStartTime = FrameTime::s_curTimeMs;
    cast.m_castEndTime = castTime + FrameTime::s_curTimeMs;

    int32_t arenaIndex;

    if (unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget || CGBattlefieldInfo::GetArenaOpponentIndex(unit->m_obj->m_guid, &arenaIndex)) {
        SpellRec spell;

        if (g_spellDB.GetRecord(spellId, &spell)) {
            Units::ProcessCastNotInterruptible(unit, &spell);
        }
    }

    Units::ClearUIChannel(unit);
}

void Units::SetUIChannelSpell(Unit unit, int32_t spellId, int32_t duration) {
    UnitCast& cast = Units::MakeCast(unit);
    cast.m_channelSpellId = spellId;
    cast.m_channelStartTime = FrameTime::s_curTimeMs;
    cast.m_channelEndTime = duration + FrameTime::s_curTimeMs;

    int32_t arenaIndex;

    if (unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget || CGBattlefieldInfo::GetArenaOpponentIndex(unit->m_obj->m_guid, &arenaIndex)) {
        SpellRec spell;

        if (g_spellDB.GetRecord(spellId, &spell)) {
            Units::ProcessCastNotInterruptible(unit, &spell);
        }
    }

    Units::ResetUICastingSpell(unit);
}

void Units::OnChannelSpellChanged(Unit unit, int32_t oldSpell) {
    if (oldSpell) {
        NewerVisuals::ChannelEnd(unit, oldSpell);
        Units::ReleaseAurasBySpell(unit, oldSpell);

        float alpha = unit->GetBaseAlpha();
        uint32_t time = 1000;

        if (Units::Effects(unit).m_auraEffects) {
            alpha *= Units::Effects(unit).m_auraEffects->m_alpha;

            if (Units::Effects(unit).m_auraEffects->m_fadeTime) {
                time = Units::Effects(unit).m_auraEffects->m_fadeTime;
            }
        }

        unit->DoFade(alpha, time);
        Units::ReleaseEffectsBySpell(unit, oldSpell);
        unit->ClearSpellEffect(oldSpell, 1);

        if (Units::Effects(unit).m_fishingLineEffect) {
            Units::Effects(unit).m_fishingLineEffect->Release();
            unit.State().m_effects->m_fishingLineEffect = nullptr;
        }

        for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
            if (unit.State().m_auras->m_handItemSpellIds[i] && unit.State().m_auras->m_handItemSpellIds[i] == static_cast<uint32_t>(oldSpell)) {
                unit.State().m_auras->m_handItemSpellIds[i] = 0;
            }
        }
    }

    if (unit.Fields().unitChannelSpell) {
        Units::UpdateChannelEffects(unit);
        return;
    }

    SpellRec spell;

    if (g_spellDB.GetRecord(oldSpell, &spell) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL) && Units::IsActiveMoverTracking(unit, 2)) {
        Units::ClearTrackingTarget(unit, false, true);
    }

    unit->ClearSpellEffect(oldSpell, 1);

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    // WoWFix335 missing-pre-cast-animation: original ends with UpdateBaseAnimation(0, -1)
}

void Units::HandleSpellEventSound(Unit unit) {
    if (!unit.State().m_spells.m_castSpellId) {
        return;
    }

    SpellRec spell;

    if (!g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spell)) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "NOSPELLIDFOUND|%d", unit.State().m_spells.m_castSpellId);
        return;
    }

    SpellVisualRec visualRec;
    const SpellVisualRec* visual = unit->GetAppropriateSpellVisual(&spell, visualRec, 0, 0);

    if (!visual) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "SPELLVISUALIDNOTFOUND|%d", spell.m_spellVisualID[0]);
        return;
    }

    if (visual->m_animEventSoundID) {
        C3Vector position = unit->GetPosition();
        position.z += 1.0f;
        SI2::PlaySoundKit(visual->m_animEventSoundID, &position, nullptr, nullptr, 0, nullptr, 1, 0);
    }
}

BOOL UnitBase::PlaySpellVisualKit_DelayLightningEffects(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, WOWGUID guid, BOOL playAnim, BOOL harmful, BOOL skipBeamWait, int32_t lightningAttachment, uint32_t unusedFlags, const SpellVisualRec* visual) {
    Unit unit = Unit::Of(object);

    if (!spell || !visual || !Spell_C_SpellVisualHasChainEffect(visual) || skipBeamWait || !(kit->m_flags & SpellVisualKitRec::KIT_FLAGS::WAIT_FOR_BEAM_ACTIVATION)) {
        return FALSE;
    }

    Units::DelaySpellVisualKit(unit, spell->m_ID, kit->m_ID, type, position, guid, playAnim, harmful, lightningAttachment, DelayedSpellVisualKit::ACTIVATION_TYPE::WAIT_FOR_BEAM, FrameTime::s_curTimeMs + DelayedSpellVisualKit::TIMING::BEAM_WAIT_TIMEOUT_MS);
    return TRUE;
}

void UnitBase::PlaySpellVisualKit_HandleWeapons(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, const C3Vector* position, WOWGUID guid, uint32_t fadeTime, uint32_t flags, void (*callback)(CM2Model*, uint32_t, uint32_t, int32_t, uint32_t, uint64_t), BOOL* hasEffect) {
    Unit unit = Unit::Of(object);

    int32_t spellId = 0;

    if (spell) {
        spellId = spell->m_ID;
    }

    SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(kit->m_leftWeaponEffect);

#if defined(WOWDECOMP_ASSERTIONS)
    if (effectName) {
        STORM_ASSERT(Units::GetModelData(unit));
    }
#endif

    if (effectName && !(Units::GetModelData(unit)->flags & CreatureModelDataRec::MODEL_FLAGS::NO_ATTACHED_WEAPONS)) {
        if (!spell || !(spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_DO_NOT_SHEATH)) {
            Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
        }

        unit->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_HANDL, 0, spellId, kit, effectName, &flags, callback, position, guid, fadeTime, nullptr);
        *hasEffect = TRUE;
    }

    effectName = g_spellVisualEffectNameDB.GetRecord(kit->m_rightWeaponEffect);

#if defined(WOWDECOMP_ASSERTIONS)
    if (effectName) {
        STORM_ASSERT(Units::GetModelData(unit));
    }
#endif

    if (effectName && !(Units::GetModelData(unit)->flags & CreatureModelDataRec::MODEL_FLAGS::NO_ATTACHED_WEAPONS)) {
        if (!spell || !(spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_DO_NOT_SHEATH)) {
            Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
        }

        unit->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_HANDR, 0, spellId, kit, effectName, &flags, callback, position, guid, fadeTime, nullptr);
        *hasEffect = TRUE;
    }
}

void UnitBase::PlaySpellVisualKit_PlayAnims(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, BOOL playAnim, BOOL harmful, WOWGUID guid, uint32_t effectFadeTime, const SpellVisualRec* visual, uint32_t effectFlags, BOOL hasEffect) {
    Unit unit = Unit::Of(object);

    int32_t spellId = 0;

    if (spell) {
        spellId = spell->m_ID;
    }

    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED;

    if (spell && (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) && (type == SPELL_VISUAL_KIT_PRECAST || type == SPELL_VISUAL_KIT_CAST)) {
        Units::SetSheatheState(unit, WEAPONMODE_RANGEDMODE, TRUE, FALSE);
    }

    if (playAnim) {
        uint8_t playbackFlags = ANIM_PLAY_FLAGS::PLAY_NONE;

        if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::FORCE_SPECIFIC_ANIMATION) {
            playbackFlags = ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION;
        }

        if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::BYPASS_ANIMATION_TIERS) {
            playbackFlags |= ANIM_PLAY_FLAGS::PLAY_BYPASS_ANIMATION_TIERS;
        }

        if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL) {
            playbackFlags |= ANIM_PLAY_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL;
        }

        if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::DO_NOT_SHEATHE_WEAPON) {
            playbackFlags |= ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON;
        }

        if (spell && (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_DO_NOT_SHEATH)) {
            playbackFlags |= ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON;
        }

        if (visual && static_cast<uint32_t>(visual->m_missileModel) >= SPELL_MISSILE_MODEL_HAND_WEAPON_UNSIGNED_MIN) {
            playbackFlags |= ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON;
        }

        if ((effectFlags & CEffect::EFFECT_FLAGS::EFFECT_PRECAST) && kit->m_startAnimID >= 0) {
            Units::PlayBaseAnimation(unit, kit->m_startAnimID, playbackFlags);
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_PRECAST_START;
        } else if (kit->m_animID >= 0) {
            SpellVisualKitRec* castKit = visual ? g_spellVisualKitDB.GetRecord(visual->m_castKit) : nullptr;
            bool sameAnim = castKit && castKit->m_animID > 0 && castKit->m_animID == Units::GetCurrentTorsoAnimId(unit);
            bool noCastTime = Units::GetSpellCastingTime(unit, spell) <= 0;
            BOOL holdCast = (effectFlags & CEffect::EFFECT_FLAGS::EFFECT_PRECAST) && !noCastTime && sameAnim;
            BOOL holdChannel = (effectFlags & CEffect::EFFECT_FLAGS::EFFECT_AURA_ANIMATION) && sameAnim;

            if (type == SPELL_VISUAL_KIT_STATE) {
                if (!holdChannel && !hasEffect) {
                    CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
                    WOWGUID owner = unit->m_obj->m_guid;
                    effect->AddAnimKitEffect(spellId, kit, &owner, effectFlags, effectFadeTime);
                    effect->Release();
                }

                int32_t animId = kit->m_animID;

                if (Units::GetCurrentTorsoAnimId(unit) != animId) {
                    if (IsDeadOrDyingAnim(animId)) {
                        Units::PlayBaseAnimation(unit, animId, playbackFlags);
                    }

                    Units::UpdateBaseAnimation(unit, playbackFlags, ANIM_SELECTION_FLAGS::ALL);
                }
            } else if (!(effectFlags & CEffect::EFFECT_FLAGS::EFFECT_PRECAST) || (!noCastTime && !holdCast)) {
                if (Units::IsWoundAnim(kit->m_animID)) {
                    Units::PlayWoundAnimKit(unit, kit->m_animID == ANIM_COMBAT_CRITICAL);
                } else {
                    Units::PlayBaseAnimation(unit, kit->m_animID, playbackFlags);
                }

                if (effectFlags & CEffect::EFFECT_FLAGS::EFFECT_SET_SPECIAL_IDLE) {
                    unit.State().m_animation.m_specialIdleAnim = kit->m_animID;
                }
            }

            if (!hasEffect && (holdCast || holdChannel)) {
                CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
                WOWGUID owner = unit->m_obj->m_guid;
                effect->AddAnimKitEffect(spellId, kit, &owner, effectFlags, effectFadeTime);
                effect->Release();
            }

            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_PRECAST_START;
        }

        if (harmful) {
            Units::PlayWoundAnimKit(unit, 0);
        }
    }

    Units::CreateProceduralEffect(unit, spell, visual, kit, 0, effectFlags, guid);

    if (unit.State().m_weapons.m_pendingWeaponTrailDuration) {
        Units::UpdateWeaponTrails(unit, &unit.State().m_weapons.m_pendingWeaponTrailColor, unit.State().m_weapons.m_pendingWeaponTrailDuration);
        unit.State().m_weapons.m_pendingWeaponTrailDuration = 0;
    }

    if (!(effectFlags & CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND) && kit->m_soundID) {
        CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
        effect->m_flags = effectFlags;
        effect->m_kitRec = kit;
        effect->AddSoundEffect(kit->m_soundID, 0, spellId, position, unit.Object(), effectFadeTime);
        effect->Release();
    }

    if (!hasEffect && kit->m_shakeID > 0) {
        C3Vector objectPosition;
        const C3Vector* shakePosition = position;

        if (!shakePosition) {
            objectPosition = unit->GetPosition();
            shakePosition = &objectPosition;
        }

        SpellVisualsPlayCameraShakeID(kit->m_shakeID, shakePosition);
    }
}

void Units::PlayAnimationOfVisual(Unit unit, uint32_t animId, bool keep) {
    if (Units::IsWoundAnim(animId)) {
        Units::PlayWoundAnimKit(unit, animId == ANIM_COMBAT_CRITICAL);
        return;
    }

    Units::PlayBaseAnimation(unit, animId, ANIM_PLAY_FLAGS::PLAY_NONE);

    if (keep) {
        unit.State().m_animation.m_specialIdleAnim = static_cast<int32_t>(animId);
    }
}

void Units::ClearCastingSpell(Unit unit, int32_t spellId, bool clearChannel, bool fullClear) {
    if (spellId != unit.State().m_spells.m_castSpellId) {
        return;
    }

    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING;
    Units::SetCastingSpell(unit, 0, 0);
    unit.State().m_spells.m_castSchoolImmunities = 0;
    unit.State().m_spells.m_castImmunities = 0;

    if (!fullClear) {
        return;
    }

    if (clearChannel) {
        if (Units::IsAutoTracking(unit) && !Units::s_trackingType) {
            CGObject_C* target = ClntObjMgrObjectPtr(Units::s_trackingGUID, TYPE_OBJECT, __FILE__, __LINE__);

            if (target) {
                C3Vector targetPosition = target->GetPosition();
                C3Vector position = unit->GetPosition();
                float facing = CalculateFacingTo(&position, &targetPosition);
                C3Vector none = C3Vector();
                WOWGUID guid = WOWGUID();
                static_cast<CGPlayer_C*>(unit.Object())->ClickToMove(TRACKTYPE_FACE, &guid, &none, facing);
            }
        }

        SpellRec spell;

        if (g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL) && Units::IsActiveMoverTracking(unit, 2)) {
            Units::ClearTrackingTarget(unit, false, true);
        }
    }

    unit.State().m_spells.m_chainSpellTargets.SetCount(0);

    if (spellId != Spell_C_GetAutoRepeatingSpell()) {
        Units::CancelRangedMode(unit);
    }

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    if (Units::IsActivePlayer(unit)) {
        CGGameUI::CloseLoot(true, (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVING_MASK) != 0, false);
    }
}

void Units::OnChannelObjectChanged(Unit unit, WOWGUID oldObject, int32_t oldSpell) {
    CGObject_C* object = ClntObjMgrObjectPtr(oldObject, TYPE_OBJECT, __FILE__, __LINE__);

    if (object && oldSpell) {
        object->ClearEffectKit(oldSpell, SPELL_VISUAL_KIT_STATE, 0, 0, 0);
        object->ClearEffectKit(oldSpell, SPELL_VISUAL_KIT_IMPACT, 0, 0, 0);
        object->ClearEffectKit(oldSpell, SPELL_VISUAL_KIT_CASTER_IMPACT, 0, 0, 0);
        object->ClearEffectKit(oldSpell, SPELL_VISUAL_KIT_TARGET_IMPACT, 0, 0, 0);
    }

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    GameObject gameObject = GameObject::Find(unit.Fields().unitFieldChannelObject);

    if (gameObject && unit.Fields().unitChannelSpell && gameObject.Fields().m_typeID == TYPE_FISHINGNODE) {
        if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_NORMALMODE) {
            Units::CreateFishingLineEffect(unit);
        } else {
            Units::SetSheatheState(unit, WEAPONMODE_NORMALMODE, TRUE, FALSE);
        }

        return;
    }

    if (!ClntObjMgrObjectPtr(unit.Fields().unitFieldChannelObject, TYPE_UNIT, __FILE__, __LINE__)) {
        return;
    }

    SpellRec spell;

    if (g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL) && Units::IsActivePlayer(unit)) {
        WOWGUID target = unit.Fields().unitFieldChannelObject;
        Units::SetTrackingTarget(unit, target, TRACKTYPE_SPELLCHANNEL);
    }
}

void Units::UpdateChannelEffects(Unit unit) {
    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_TRACK_CHANNEL_TARGET;
    SpellRec spell;

    if (!g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell)) {
        return;
    }

    if (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_TRACK_CHANNEL_TARGET;

        if (Units::IsActivePlayer(unit)) {
            WOWGUID target = unit.Fields().unitFieldChannelObject;
            Units::SetTrackingTarget(unit, target, TRACKTYPE_SPELLCHANNEL);
        }
    }

    const SpellVisualRec* visual = GetSpellVisual(&spell);

    if (!visual) {
        NewerVisuals::ChannelStart(unit, &spell, unit.Fields().unitFieldChannelObject);
        return;
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_channelKit);

    if (!kit) {
        return;
    }

    BOOL playAnim = TRUE;
    SpellVisualKitRec* castKit = g_spellVisualKitDB.GetRecord(visual->m_castKit);

    if (castKit && Units::GetCurrentTorsoAnimId(unit) == static_cast<uint32_t>(castKit->m_animID)) {
        playAnim = FALSE;
    }

    PlaySpellVisuaKitData data(&spell, kit, SPELL_VISUAL_KIT_STATE);
    data.m_playAnim = playAnim;
    unit->PlaySpellVisualKit(data);
    Units::CreateFishingLineEffect(unit);
}

void Units::RemoveChannelEffects(Unit unit, int32_t spellId) {
    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        if (unit.State().m_auras->m_handItemSpellIds[i] == static_cast<uint32_t>(spellId)) {
            return;
        }
    }

    CEffect* effect = unit->m_effectList;

    while (effect) {
        CEffect* current = effect;
        effect = effect->m_next;

        if (current->m_spellId == static_cast<uint32_t>(spellId) && (current->m_flags & (CEffect::EFFECT_FLAGS::EFFECT_PRECAST | CEffect::EFFECT_FLAGS::EFFECT_AURA_ANIMATION | CEffect::EFFECT_FLAGS::EFFECT_USE_SUPPLIED_POSITION))) {
            current->MoveToDestroyList();
        }
    }
}

const SpellVisualRec* UnitBase::GetAppropriateSpellVisual(const CGObject_C& object, const SpellRec* spellRec, SpellVisualRec& visual, int32_t visualId, int32_t lowViolenceVisualId) {
    Unit unit = Unit::Of(object);

    STORM_ASSERT(spellRec);

    int32_t id = visualId;
    const SpellVisualRec* weapon = nullptr;
    const SpellVisualRec* base;
    const SpellVisualRec* primary = nullptr;

    // A spell of a newer visual is played from its own rows: neither an other visual nor the one of the weapon.
    if (NewerVisuals::Of(spellRec)) {
        return nullptr;
    }

    if (visualId) {
        if (ViolenceGetLevel() < VIOLENCELEVEL_HIGH && lowViolenceVisualId) {
            id = lowViolenceVisualId;
        }

        base = g_spellVisualDB.GetRecord(id);
        primary = GetSpellVisual(spellRec);
    } else {
        base = GetSpellVisual(spellRec);
    }

    if (spellRec->m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        uint32_t displayId = Units::GetVirtualItemDisplayID(unit, VIRTUAL_MONSTER_SLOT_RANGED);
        ItemDisplayInfoRec itemRec;

        if (g_itemDisplayInfoDB.GetRecord(displayId, &itemRec) && itemRec.m_spellVisualID) {
            weapon = g_spellVisualDB.GetRecord(itemRec.m_spellVisualID);
        }
    }

    if (base) {
        visual = *base;

        if (primary) {
            visual.m_precastKit = primary->m_precastKit;
            visual.m_castKit = primary->m_castKit;
            visual.m_impactKit = primary->m_impactKit;
            visual.m_casterImpactKit = primary->m_casterImpactKit;
            visual.m_targetImpactKit = primary->m_targetImpactKit;
        }
    } else {
        if (!weapon) {
            return nullptr;
        }

        memset(&visual, 0, sizeof(visual));
    }

    if (weapon) {
        if (!visual.m_precastKit) {
            visual.m_precastKit = weapon->m_precastKit;
        }

        if (!visual.m_castKit) {
            visual.m_castKit = weapon->m_castKit;
        }

        if (!visual.m_impactKit) {
            visual.m_impactKit = weapon->m_impactKit;
        }

        if (!visual.m_casterImpactKit) {
            visual.m_casterImpactKit = weapon->m_casterImpactKit;
        }

        if (!visual.m_targetImpactKit) {
            visual.m_targetImpactKit = weapon->m_targetImpactKit;
        }

        if (!visual.m_hasMissile && weapon->m_hasMissile) {
            visual.m_hasMissile = 1;
            visual.m_missileModel = weapon->m_missileModel;
        }

        if (!visual.m_missileAttachment) {
            visual.m_missileAttachment = weapon->m_missileAttachment;
        }

        if (!visual.m_missileDestinationAttachment) {
            visual.m_missileDestinationAttachment = weapon->m_missileDestinationAttachment;
        }

        if (!visual.m_missileFollowGroundHeight) {
            visual.m_missileFollowGroundHeight = weapon->m_missileFollowGroundHeight;
        }

        if (!visual.m_missileFollowGroundDropSpeed) {
            visual.m_missileFollowGroundDropSpeed = weapon->m_missileFollowGroundDropSpeed;
        }

        if (!visual.m_missileFollowGroundApproach) {
            visual.m_missileFollowGroundApproach = weapon->m_missileFollowGroundApproach;
        }

        if (!visual.m_missileFollowGroundFlags) {
            visual.m_missileFollowGroundFlags = weapon->m_missileFollowGroundFlags;
        }

        if (!visual.m_missileMotion) {
            visual.m_missileMotion = weapon->m_missileMotion;
        }

        if (!visual.m_missileSound) {
            visual.m_missileSound = weapon->m_missileSound;
        }

        if (!visual.m_animEventSoundID) {
            visual.m_animEventSoundID = weapon->m_animEventSoundID;
        }
    }

    return &visual;
}

void UnitBase::ConnectToLightningThisFrame(CGObject_C& object, uint32_t spellId, int32_t attachment) {
    Unit unit = Unit::Of(object);

    ObjectBase::ConnectToLightningThisFrame(object, spellId, attachment);

    SpellRec spellRec;
    spellRec.m_ID = 0;

    for (uint32_t i = 0; i < Units::Effects(unit).m_delayedSpellVisualKits.m_count; i++) {
        DelayedSpellVisualKit* delayed = &Units::Effects(unit).m_delayedSpellVisualKits.m_data[i];

        if (!(delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::IN_USE) || delayed->m_activationType != DelayedSpellVisualKit::ACTIVATION_TYPE::WAIT_FOR_BEAM || delayed->m_spellId != static_cast<int32_t>(spellId) || delayed->m_lightningAttachment != attachment) {
            continue;
        }

        if (spellRec.m_ID || g_spellDB.GetRecord(spellId, &spellRec)) {
            SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(delayed->m_kitId);

            if (kit) {
                PlaySpellVisuaKitData data(&spellRec, kit, delayed->m_kitType);

                if (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::HAS_POSITION) {
                    data.m_position = &delayed->m_position;
                    data.m_transportGUID = delayed->m_targetGuid;
                }

                data.m_harmful = (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::HARMFUL) != 0;
                data.m_playAnim = (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::PLAY_ANIM) != 0;
                data.m_skipBeamWait = TRUE;
                data.m_lightningAttachment = delayed->m_lightningAttachment;
                unit->PlaySpellVisualKit(data);
            }
        }

        Units::Effects(unit).m_delayedSpellVisualKits.m_data[i].m_flags &= ~DelayedSpellVisualKit::DELAY_FLAGS::IN_USE;
    }
}

void Units::AttachPrecastMissileModel(Unit unit, const SpellVisualRec* visual, uint8_t castCount) {
    CM2Model* precast = unit.State().m_spells.m_precastMissileModel;

    if (precast) {
        if (precast->m_attachParent) {
            precast->DetachFromParent();
        }

        unit.State().m_spells.m_precastMissileModel->Release();
        unit.State().m_spells.m_precastMissileModel = nullptr;
        unit.State().m_spells.m_precastCastCount = 0;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;

    if (!visual || visual->m_missileAttachment == -1) {
        return;
    }

    int32_t raw = visual->m_flags & SPELL_VISUAL_FLAG_RAW_ATTACHMENT_IDS;

    if (!unit->GetObjectModel() || !unit->GetObjectModel()->IsLoaded(0, 0) || !Units::HasAttachmentForEffect(unit, visual->m_missileAttachment, raw)) {
        return;
    }

    SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(visual->m_missileModel);

    if (!effectName || !*effectName->m_fileName) {
        return;
    }

    uint32_t attachId = raw ? visual->m_missileAttachment : Units::s_effectAttachmentIds[visual->m_missileAttachment];
    unit.State().m_spells.m_precastMissileModel = World::s_m2Scene->CreateModel(effectName->m_fileName, M2_MODEL_CREATE_FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL);
    C44Matrix world = unit->GetObjectModel()->m_worldTransform;
    C3Vector position;
    position.x = 0.0f;
    position.y = 0.0f;
    position.z = 0.0f;
    float scale = effectName->m_scale / CMath::sqrt_(world.a1 * world.a1 + world.a2 * world.a2 + world.a0 * world.a0);
    unit.State().m_spells.m_precastMissileModel->SetWorldTransform(position, -HALF_PI, scale);
    unit.State().m_spells.m_precastMissileModel->AttachToParent(unit->GetObjectModel(), attachId, nullptr, 0);
    unit.State().m_spells.m_precastCastCount = castCount;
}
