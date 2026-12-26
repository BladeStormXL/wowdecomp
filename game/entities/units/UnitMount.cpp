#include "game/entities/units/UnitMount.h"
#include <cmath>
#include <cstdint>
#include <new>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/models/M2Model.h"
#include "engine/models/data/ModelData.h"
#include "engine/storm/storm.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/CreatureSoundDataRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/ecs/Ecs.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerLook.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFrame.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/SpellVisuals.h"
#include "game/spells/Spell_C.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/world/World.h"
#include "game/world/camera/Camera.h"

int32_t Units::s_dismountSoundKitId;

BOOL Units::IsMounted(Unit unit) {
    return Units::Mount(unit).m_displayId > 0 && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING);
}

void Units::RemoveMountModel(Unit unit) {
    if (Units::Mount(unit).m_model) {
        Units::Mount(unit).m_model->SetLoadedCallback(nullptr, nullptr);
        Units::Mount(unit).m_model->SetSequenceCallback(nullptr, 0);
        Units::Mount(unit).m_model->SetEventCallback(nullptr, 0);
        Units::Mount(unit).m_model->Release();
        unit.State().m_mount->m_model = nullptr;
        Units::ReleaseMountIfOnFoot(unit);
    }
}

void Units::SetMountModel(Unit unit, CM2Model* model) {
    if (model == Units::Mount(unit).m_model) {
        return;
    }

    unit->CleanUpVehicleBoneAnimsBeforeObjectModelChange();

    if (model) {
        model->m_refCount++;
    }

    if (Units::Mount(unit).m_model) {
        if (Units::Mount(unit).m_model->m_attachParent) {
            Units::Mount(unit).m_model->DetachFromParent();
        }

        Units::Mount(unit).m_model->SetLoadedCallback(nullptr, nullptr);
        Units::Mount(unit).m_model->Release();
    }

    if (model) {
        Units::MakeMount(unit).m_model = model;
    } else {
        unit.State().m_mount->m_model = nullptr;
        Units::ReleaseMountIfOnFoot(unit);
    }

    if (model) {
        model->SetLoadedCallback(CGObject_C::ModelLoadedCallback, unit.Object());
    } else if (unit->GetObjectModel()->IsLoaded(0, 0)) {
        unit->ModelChanged();
    } else {
        unit->SetBoundsDirty();
    }

    if (unit->m_worldObject) {
        World::ObjectSetModel(unit->m_worldObject, unit->GetObjectModel());
    }
}

void Units::StartMountTransition(Unit unit, const MountTransitionObject* transition, CEffect* effect) {
    STORM_ASSERT(!Units::Mount(unit).m_transitionObject);

    Units::MakeMount(unit).m_transitionObject = transition;
    Units::MakeEffects(unit).m_mountTransitionEffect = effect;
}

void Units::StopMountTransition(Unit unit) {
    if (unit.State().m_mount) {
        unit.State().m_mount->m_transitionObject = nullptr;
        Units::ReleaseMountIfOnFoot(unit);
    }

    if (unit.State().m_effects) {
        unit.State().m_effects->m_mountTransitionEffect = nullptr;
    }
}

bool Units::MountedCombatAllowed(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_ALLOW_MOUNTED_COMBAT) != 0;
    }

    return false;
}

const CreatureSoundDataRec* Units::GetMountSoundDataRec(Unit unit) {
    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(Units::Mount(unit).m_displayId);

    if (!displayInfo) {
        return nullptr;
    }

    // The sounds are those the DBC files give the look: the newer files name rows of a table the client does not read.
    const CreatureDisplayRow* stockDisplay = CreatureLooks::Stock(displayInfo);
    CreatureSoundDataRec* soundData = stockDisplay ? g_creatureSoundDataDB.GetRecord(stockDisplay->soundId) : nullptr;

    if (soundData) {
        return soundData;
    }

    const CreatureModelRow* stockModel = CreatureLooks::Stock(displayInfo, CreatureLooks::ModelOf(*displayInfo));
    return stockModel ? g_creatureSoundDataDB.GetRecord(stockModel->soundId) : nullptr;
}

uint32_t Units::GetCurrentMountAnimId(Unit unit) {
    if (Units::Mount(unit).m_model && Units::Mount(unit).m_model->IsLoaded(0, 0)) {
        return Units::Mount(unit).m_model->GetBoneSequenceId(M2_KEY_BONE_NONE);
    }

    return INVALID_ANIMATION;
}

BOOL Packet_SMSG_MOUNTSPECIAL_ANIM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    WOWGUID guid;
    msg->Get(guid.m_guid);
    Unit unit = Unit::Find(guid);

    if (unit && !Units::IsDeepInLiquid(unit) && guid != ClntObjMgrGetActivePlayer()) {
        unit->OnSpecialMountAnim();
    }

    return TRUE;
}

bool Units::CanCurrentFormMount(Unit unit) {
    if (Units::IsShapeShifted(unit)) {
        return false;
    }

    if (unit.Fields().unitFieldNativedisplayid == unit.Fields().unitFieldDisplayid) {
        return true;
    }

    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(unit.Fields().unitFieldDisplayid);
    const CreatureExtraRow* extra = CreatureLooks::ExtraOf(displayInfo);

    if (!extra) {
        return false;
    }

    if (displayInfo) {
        const CreatureModelRow* modelData = CreatureLooks::ModelOf(*displayInfo);

        if (modelData && (modelData->flags & CreatureModelDataRec::MODEL_FLAGS::CAN_MOUNT_WHILE_TRANSFORMED)) {
            return true;
        }
    }

    ChrRacesRec* race = g_chrRacesDB.GetRecord(extra->raceId);
    return race && (race->m_flags & ChrRacesRec::RACE_FLAGS::CAN_MOUNT);
}

bool Units::CanAutoDismount(Unit unit) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) {
        return false;
    }

    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !g_autoDismountCVar->m_intValue) {
        return false;
    }

    return !(unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) || g_autoDismountFlyingCVar->m_intValue;
}

const UnitMount Units::s_noMount;

// What a unit keeps of its mount is in a box that exists only while it is not plainly on foot. Each of the
// functions that takes something of a mount away ends by ReleaseMountIfOnFoot. The entity of the unit owns the box
// when there is one; a unit without entity frees it itself.
UnitMount& Units::MakeMount(Unit unit) {
    if (!unit.State().m_mount) {
        unit.State().m_mount = new UnitMount();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_MOUNT, unit.State().m_mount);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return *unit.State().m_mount;
}

void Units::ReleaseMountIfOnFoot(Unit unit) {
    if (!unit.State().m_mount || !unit.State().m_mount->OnFoot()) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_MOUNT);
    } else {
        delete unit.State().m_mount;
    }

    unit.State().m_mount = nullptr;
}

void Units::SetMountDisplayId(Unit unit, int32_t displayId) {
    if (displayId) {
        Units::MakeMount(unit).m_displayId = displayId;
    } else if (unit.State().m_mount) {
        unit.State().m_mount->m_displayId = 0;
        Units::ReleaseMountIfOnFoot(unit);
    }
}

void Units::SetMountAnimBehaviorId(Unit unit, int32_t animId) {
    if (animId != ANIM_MOUNT) {
        Units::MakeMount(unit).m_animBehaviorId = animId;
    } else if (unit.State().m_mount) {
        unit.State().m_mount->m_animBehaviorId = ANIM_MOUNT;
        Units::ReleaseMountIfOnFoot(unit);
    }
}

void Units::SetMountTransitionSpellId(Unit unit, uint32_t spellId) {
    if (spellId) {
        Units::MakeMount(unit).m_transitionSpellId = spellId;
    } else if (unit.State().m_mount) {
        unit.State().m_mount->m_transitionSpellId = 0;
        Units::ReleaseMountIfOnFoot(unit);
    }
}

void Units::CompleteMountTransition(Unit unit) {
    STORM_ASSERT(Units::Effects(unit).m_mountTransitionEffect);

    if (Units::Effects(unit).m_mountTransitionEffect) {
        Units::OnMountDisplayChanged(unit, Units::Effects(unit).m_mountTransitionEffect->m_displayId);
    }

    if (unit.State().m_effects) {
        unit.State().m_effects->m_mountTransitionEffect = nullptr;
    }

    if (unit.State().m_mount) {
        unit.State().m_mount->m_transitionObject = nullptr;
        Units::ReleaseMountIfOnFoot(unit);
    }
}

void Units::CancelShapeshiftForMount(Unit unit) {
    if (Units::IsShapeShifted(unit)) {
        Units::CancelShapeshift(unit);
    }

    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || unit.Fields().unitFieldNativedisplayid == unit.Fields().unitFieldDisplayid) {
        return;
    }

    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        AuraData& aura = unit.State().m_auras->m_data[i];

        if (!(aura.m_flags & AURA_FLAG_CANCELABLE) || !g_spellDB.GetRecord(aura.m_spellId, &spell)) {
            continue;
        }

        for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
            if (spell.m_effectAura[effect] != SPELL_AURA_MOD_SHAPESHIFT) {
                continue;
            }

            SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(spell.m_effectMiscValue[effect]);

            if (!form) {
                continue;
            }

            for (uint32_t d = 0; d < NUM_SHAPESHIFT_DISPLAY_IDS; d++) {
                if (!form->m_creatureDisplayID[d]) {
                    continue;
                }

                const CreatureDisplayRow* display = CreatureLooks::FindDisplay(form->m_creatureDisplayID[d]);
                const CreatureModelRow* model = display ? CreatureLooks::ModelOf(*display) : nullptr;

                if (model && static_cast<int32_t>(model->flags) >= 0) {
                    Spell_C_CancelAura(&spell, unit, -1);
                    break;
                }
            }
        }
    }
}

void Units::UpdateMountTransitionModel(Unit unit) {
    if (!Units::Mount(unit).m_transitionObject || !Units::Effects(unit).m_mountTransitionEffect || !Units::Effects(unit).m_mountTransitionEffect->m_model) {
        return;
    }

    C3Vector position = { 0.0f, 0.0f, 0.0f };
    C3Vector up = { 0.0f, 0.0f, 0.0f };
    C44Matrix inverse;
    float facing;
    SpellVisualsGetMountTransitionPosAndNormal(Units::Mount(unit).m_transitionObject, &position, &up, &facing);

    C44Matrix world = unit->m_worldModel->m_worldTransform;
    inverse = world.AffineInverse(unit->GetTrueScale());

    Units::Effects(unit).m_mountTransitionEffect->m_model->SetWorldTransform(position, facing, unit->GetTrueScale(), up, CM2Model::USE_MODEL_ALIGNMENT);

    C44Matrix transform = Units::Effects(unit).m_mountTransitionEffect->m_model->m_worldTransform;
    CM2Model* model = Units::Effects(unit).m_mountTransitionEffect->m_model;
    model->SetWorldTransform(transform * inverse);

    if (model->m_attachParent) {
        model->m_runtimeFlags |= M2_FLAGS::M2_ATTACHED_DRAW_ENABLED;
    } else {
        model->m_runtimeFlags |= M2_FLAGS::M2_DRAW_ENABLED;
    }

    if (model->m_attachParent) {
        model->m_runtimeFlags |= M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED;
    } else {
        model->m_runtimeFlags |= M2_FLAGS::M2_PARTICLES_ENABLED;
    }

    float alpha = unit->m_worldModel->m_fadeAlpha;
    Units::Effects(unit).m_mountTransitionEffect->m_model->SetFadeAlpha(SpellVisualsGetMountTransitionAlpha(Units::Mount(unit).m_transitionObject) * alpha);
}

void Units::DestroyUnitMount(Unit unit, int32_t doNotUpdateAnim) {
    if (!Units::Mount(unit).m_model) {
        return;
    }

    CM2Model* parent = unit->m_worldModel->m_attachParent;

    if (parent) {
        CM2Model* grandParent = parent->m_attachParent;
        uint32_t attachmentId = parent->m_attachmentId;
        unit->m_worldModel->m_runtimeFlags ^= (unit->m_worldModel->m_runtimeFlags ^ parent->m_runtimeFlags) & M2_FLAGS::M2_IGNORE_PARENT_EMISSIVE;
        unit->m_worldModel->DetachFromParent();

        if (grandParent) {
            unit->m_worldModel->AttachToParent(grandParent, attachmentId, nullptr, 0);
        }
    }

    CM2Model* mount = Units::Mount(unit).m_model;
    unit->m_worldModel->SetDiffuseTint(C3Vector(mount->m_diffuseTintR, mount->m_diffuseTintG, mount->m_diffuseTintB));
    Units::SetMountModel(unit, nullptr);
    Units::SetKeyBoneSequence(unit, unit->m_worldModel, M2_KEY_BONE_NONE, ANIM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 0, 1, 0);
    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESET_ON_MOUNT_REMOVAL;
    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    Units::UpdateSelectionRadius(unit);
    unit->UpdateEffectAttachments();
    unit.State().m_appearance->m_soundDataOverride = nullptr;

    if (unit->m_obj->m_guid == CGWorldFrame::GetActiveCamera()->m_targetGUID) {
        CGGameUI::ResetCamera(unit->m_obj->m_guid);
    }

    Units::PlayDismountSound(unit);

    if (doNotUpdateAnim) {
        Units::UpdateUnitCollisionBox(unit, 1, 0);
    }

    if (unit->GetObjectModel()->IsLoaded(0, 0)) {
        Units::InitWheels(unit);
    } else {
        unit.State().m_wheels.m_wheelMask = 0;
    }

    Units::UpdateObjectEffectAnimationStates(unit);
    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
}

void Units::CreateUnitMount(Unit unit, BOOL force, int32_t updateCollisionBox) {
    unit.State().m_wheels.m_wheelMask = 0;

    if (!Units::Mount(unit).m_model) {
        const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(Units::Mount(unit).m_displayId);

        if (!displayInfo) {
            return;
        }

        const CreatureModelRow* modelData = CreatureLooks::ModelOf(*displayInfo);

        if (!modelData) {
            return;
        }

        unit.State().m_mountScale = displayInfo->modelScale;
        CM2Model* mountModel = World::s_m2Scene->CreateModel(modelData->modelName, 0);
        STORM_ASSERT(mountModel);
        mountModel->SetSequenceCallback(&Units::MountAnimEndCallback, unit->m_obj->m_guid.m_guid);
        mountModel->SetEventCallback(&Units::AnimEventCallback, unit->m_obj->m_guid.m_guid);
        C44Matrix transform = unit->m_worldModel->m_worldTransform;
        mountModel->SetWorldTransform(transform);
        CCharacterComponent::ApplyMonsterGeosets(mountModel, displayInfo);
        CCharacterComponent::ReplaceMonsterSkin(mountModel, displayInfo, modelData);
        Units::SetMountModel(unit, mountModel);
        mountModel->Release();
        UnitMount& mount = Units::MakeMount(unit);
        const CreatureModelRow* stockModel = CreatureLooks::Stock(displayInfo, modelData);
        mount.m_footprintTextureId = stockModel ? stockModel->footprintTextureId : 0;
        mount.m_footprintLength = modelData->footprintTextureWidth * 0.027777778f;
        mount.m_footprintWidth = 0.027777778f * modelData->footprintTextureLength;
        unit.State().m_appearance->m_soundDataOverride = Units::GetMountSoundDataRec(unit);
        Units::Mount(unit).m_model->m_runtimeFlags ^= (Units::Mount(unit).m_model->m_runtimeFlags ^ unit->m_worldModel->m_runtimeFlags) & M2_FLAGS::M2_IGNORE_PARENT_EMISSIVE;
        unit->m_worldModel->m_runtimeFlags &= ~M2_FLAGS::M2_IGNORE_PARENT_EMISSIVE;
        CM2Model* parent = unit->m_worldModel->m_attachParent;
        uint32_t attachmentId = unit->m_worldModel->m_attachmentId;

        if (parent) {
            unit->m_worldModel->DetachFromParent();
        }

        unit->m_worldModel->AttachToParent(Units::Mount(unit).m_model, MODEL_ATTACHMENT_ID::ATTACH_SHIELD, nullptr, 0);

        if (parent) {
            Units::Mount(unit).m_model->AttachToParent(parent, attachmentId, nullptr, 0);
        }

        Units::SetKeyBoneSequence(unit, unit->m_worldModel, M2_KEY_BONE_NONE, Units::Mount(unit).m_animBehaviorId, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
        C44Matrix scale(1.0f / unit.State().m_mountScale);
        unit->m_worldModel->SetWorldTransform(scale);
        mountModel->SetDiffuseTint(C3Vector(unit->m_worldModel->m_diffuseTintR, unit->m_worldModel->m_diffuseTintG, unit->m_worldModel->m_diffuseTintB));
        unit->m_worldModel->SetFadeAlpha(1.0f);
        unit->m_worldModel->SetDiffuseTint(C3Vector(1.0f, 1.0f, 1.0f));
        unit->m_worldModel->SetEmissiveTint(C3Vector(0.0f, 0.0f, 0.0f));

        if ((unit->m_obj->m_type & TYPE_PLAYER) && updateCollisionBox && !Players::UpdateMountedCollisionBox(Player::From(unit), modelData->mountHeight, force)) {
            Units::Dismount(unit);
        }
    }

    CEffect* effect = Units::Effects(unit).m_mountTransitionEffect;

    if (effect && !(effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_DESTROY_PENDING)) {
        effect->MoveToDestroyList();
    }

    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_MOUNT;
    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);

    if (unit->m_obj->m_guid == CGWorldFrame::GetActiveCamera()->m_targetGUID) {
        CGGameUI::ResetCamera(unit->m_obj->m_guid);
    }

    Units::UpdateObjectEffectAnimationStates(unit);
}

void Units::MountAnimEndCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    Unit unit = Unit::Find(WOWGUID{ param });

    if (!unit) {
        return;
    }

    if (Units::Mount(unit).m_model && unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->IsBoneAnimPlaying(boneId)) {
        unit.State().m_vehicle->BoneAnimEndHandler(model, boneId, sequenceId, interrupted, time);
    } else {
        Units::MountAnimEndHandler(unit, model, boneId, sequenceId, interrupted, time);
    }
}

void Units::MountAnimEndHandler(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time) {
    if (unit.State().m_animation.m_awaitingEndAnimId == static_cast<int32_t>(sequenceId)) {
        unit.State().m_animation.m_awaitingEndAnimId = INVALID_ANIMATION;
    }

    if (sequenceId == ANIM_LIFT_OFF || sequenceId == ANIM_LAND) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_LIFT_OFF_OR_LAND;
    }

    if (sequenceId == ANIM_KNOCKDOWN) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_KNOCKDOWN;
    } else if (sequenceId == ANIM_JUMP_START) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START;
    }

    if (interrupted) {
        if (sequenceId == ANIM_JUMP_END || sequenceId == ANIM_JUMP_LAND_RUN) {
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_LANDING;
        }

        return;
    }

    unit.State().m_animation.m_animFlags = (unit.State().m_animation.m_animFlags & ~(UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE)) | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_MOUNT;
    Units::OnBaseAnimEnd(unit, model, boneId, sequenceId);
    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_ALL;
}

void Units::OnMountDisplayChanged(Unit unit, int32_t displayId) {
    int32_t current = Units::Mount(unit).m_displayId;

    if (displayId == current) {
        return;
    }

    if (!displayId && unit.State().m_vehicle && unit.State().m_vehicle->m_passengers.Head()) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
        return;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;

    if (current) {
        Units::DestroyUnitMount(unit, displayId == 0);
    }

    BOOL wasMounted = Units::Mount(unit).m_displayId == 0;
    Units::SetMountDisplayId(unit, displayId);

    if (displayId) {
        bool noTransition = Units::Mount(unit).m_transitionObject == nullptr;
        Units::CreateUnitMount(unit, 0, wasMounted);

        if (noTransition) {
            void* memory = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
            CEffect* effect = memory ? new (memory) CEffect() : nullptr;
            WOWGUID guid = unit->m_obj->m_guid;
            effect->AddSpecialEffect(SPECIALEFFECT_MOUNTPOOF, guid, CGObject_C::EffectOnceHandler);
            effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME;
            effect->Release();
        }
    }

    Units::CheckLoopSound(unit);
    unit->UpdateInteractIconAttach();
    PlayerNameTriggerNameRegenerate(unit->m_nameDesc);
    Units::CreateOrDestroyObjectEffectManager(unit);
}

void Units::Dismount(Unit unit) {
    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI)) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_CANCEL_MOUNT_AURA));
    msg.Finalize();
    ClientServices::Send2(&msg);

    if (!Units::Mount(unit).m_displayId) {
        return;
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_passengers.Head()) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
        return;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
    Units::DestroyUnitMount(unit, 1);
    Units::SetMountDisplayId(unit, 0);
    Units::CheckLoopSound(unit);
    unit->UpdateInteractIconAttach();
    PlayerNameTriggerNameRegenerate(unit->m_nameDesc);
    Units::CreateOrDestroyObjectEffectManager(unit);
}

BOOL Packet_SMSG_DISMOUNT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (!unit || !Units::Mount(unit).m_displayId) {
        return TRUE;
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_passengers.Head()) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
        return TRUE;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
    Units::DestroyUnitMount(unit, 1);
    Units::SetMountDisplayId(unit, 0);
    Units::CheckLoopSound(unit);
    unit->UpdateInteractIconAttach();
    PlayerNameTriggerNameRegenerate(unit->m_nameDesc);
    Units::CreateOrDestroyObjectEffectManager(unit);
    return TRUE;
}

void UnitBase::OnSpecialMountAnim(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    Units::PlayBaseAnimation(unit, ANIM_MOUNT_SPECIAL, ANIM_PLAY_FLAGS::PLAY_NONE);
}

void Units::MountTransitionSetCharacterTransform(Unit unit, float elapsed) {
    if (SpellVisualsGetMountTransitionHeight(Units::Mount(unit).m_transitionObject) == 0.0f) {
        ObjectBase::Animate(*unit, elapsed);
        return;
    }

    C3Vector normal = unit.State().m_movement->GetGroundNormal();

    if (normal.z >= 0.35721236f) {
        float dx = unit.State().m_steps.m_groundNormal.x - normal.x;
        float dy = unit.State().m_steps.m_groundNormal.y - normal.y;
        float dz = unit.State().m_steps.m_groundNormal.z - normal.z;
        float decay = static_cast<float>(pow(0.0018f, elapsed));
        unit.State().m_steps.m_groundNormal.x = dx * decay + normal.x;
        unit.State().m_steps.m_groundNormal.y = dy * decay + normal.y;
        unit.State().m_steps.m_groundNormal.z = dz * decay + normal.z;
    }

    CM2Model* mountModel = Units::Effects(unit).m_mountTransitionEffect->m_model;

    mountModel->EnsureInitialized();

    uint32_t modelFlags = mountModel->m_shared->Model().flags;
    CM2Model* model = unit->GetObjectModel();

    if (model) {
        model->SetWorldTransform(unit->GetPosition(), unit->GetRenderFacing(), unit->GetTrueScale(), unit.State().m_steps.m_groundNormal, modelFlags & (ModelData::F_TILT_X | ModelData::F_TILT_Y));
    }

    C44Matrix transform = unit->GetObjectModel()->m_worldTransform;
    C3Vector jump(0.0f, 0.0f, 0.0f);
    SpellVisualsComputeMountTransitionJumpVec(Units::Mount(unit).m_transitionObject, &jump);
    transform.d0 = transform.d0 + jump.x;
    transform.d1 = transform.d1 + jump.y;
    transform.d2 = transform.d2 + jump.z;

    CM2Model* objectModel = unit->GetObjectModel();
    objectModel->SetWorldTransform(transform);

    if (Units::Effects(unit).m_mountTransitionEffect) {
        Units::SetMountTransitionSpellId(unit, Units::Effects(unit).m_mountTransitionEffect->m_spellId);
    }
}
