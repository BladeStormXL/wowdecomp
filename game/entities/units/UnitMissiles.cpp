#include "game/entities/units/UnitMissiles.h"
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/models/M2Model.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/AnimationDataRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/SpellMissileMotionRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/effects/Missile_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/ui/action-bars/PetInfo.h"
#include "game/world/World.h"

uint32_t Units::s_missileTrajectoryTargetingSpell;

uint32_t Units::s_pitchMissileTrajectoryTargetingNextFrame;

void Units::ReleaseMissiles(Unit unit) {
    C3Vector position;
    position = Units::GetMissileFirePosition(unit);
    Units::ReleaseMissiles(unit, position);
}

void Units::PreStartUpdatingMissileTrajectory(Unit unit, int32_t spellId, uint32_t castId) {
    unit.State().m_trajectory.m_missileTrajectorySpell = spellId;
    unit.State().m_trajectory.m_missileTrajectoryCastId = castId;
}

void Units::StartUpdatingMissileTrajectory(Unit unit, int32_t spellId, uint32_t start, uint32_t end) {
    if (spellId == unit.State().m_trajectory.m_missileTrajectorySpell) {
        unit.State().m_trajectory.m_missileTrajectoryStart = start;
        unit.State().m_trajectory.m_missileTrajectoryEnd = end;
    }
}

void Units::StopUpdatingMissileTrajectory(Unit unit, int32_t spellId) {
    if (spellId == unit.State().m_trajectory.m_missileTrajectorySpell) {
        unit.State().m_trajectory.m_missileTrajectorySpell = 0;
        unit.State().m_trajectory.m_missileTrajectoryCastId = 0;
        unit.State().m_trajectory.m_missileTrajectoryStart = 0;
        unit.State().m_trajectory.m_missileTrajectoryReleased = 0;
    }
}

BOOL Units::IsUpdatingMissileTrajectory(Unit unit) {
    return unit.State().m_trajectory.m_missileTrajectoryCastId && unit.State().m_trajectory.m_missileTrajectoryStart;
}

BOOL Units::IsMissileTrajectoryUpdateWaitingForMissileRelease(Unit unit) {
    return unit.State().m_trajectory.m_missileTrajectoryCastId && unit.State().m_trajectory.m_missileTrajectoryStart && unit.State().m_trajectory.m_missileTrajectoryReleased;
}

void Units::DeleteMissiles(Unit unit) {
    while (Units::Effects(unit).m_missileList) {
        STORM_ASSERT(Units::Effects(unit).m_missileList->m_caster == unit->m_obj->m_guid);
        Units::Effects(unit).m_missileList->DeleteSelf();
    }
}

C3Vector Units::GetMissileFirePosition(Unit unit) {
    CM2Model* model = unit->m_worldModel;

    if (model && model->IsLoaded(0, 0)) {
        if (model->HasEvent(M2_EVENT_ID::MissileReleaseLeft_CSL)) {
            return model->GetEventPosition(M2_EVENT_ID::MissileReleaseLeft_CSL);
        }

        if (model->HasEvent(M2_EVENT_ID::MissileReleaseRight_CSR)) {
            return model->GetEventPosition(M2_EVENT_ID::MissileReleaseRight_CSR);
        }

        if (model->HasEvent(M2_EVENT_ID::MissileRelease_CST)) {
            return model->GetEventPosition(M2_EVENT_ID::MissileRelease_CST);
        }

        if (unit.State().m_vehiclePassenger) {
            return unit->GetModelPosition();
        }
    }

    return unit->GetPosition();
}

void Units::ReleaseMissiles(Unit unit, const C3Vector& position) {
    if (Units::Effects(unit).m_missileList) {
        Units::CancelRangedMode(unit);
    }

    SpellRec spell;

    while (Units::Effects(unit).m_missileList) {
        STORM_ASSERT(Units::Effects(unit).m_missileList->m_caster == unit->m_obj->m_guid);
        CM2Model* model = Units::Effects(unit).m_missileList->m_model;

        if (model) {
            if (!model->IsLoaded(0, 0)) {
                unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MISSILE_RELEASE_PENDING;
                break;
            }

            Units::Effects(unit).m_missileList->m_model->SetFadeAlpha(1.0f);
        }

        if (Units::IsMissileTrajectoryUpdateWaitingForMissileRelease(unit) && unit.State().m_trajectory.m_missileTrajectoryReleased == Units::Effects(unit).m_missileList->m_castID) {
            Units::SendFinalMissileTrajectoryUpdate(unit);
        }

        PendingSpellCast* cast = Spell_C_GetDelayedTrajectoryCast();

        if (cast && Units::Effects(unit).m_missileList->m_castID == cast->m_data.m_castCount) {
            if (!Spell_C_SendDelayedMissileTrajectoryCast(unit)) {
                if (!Units::Effects(unit).m_missileList) {
                    break;
                }

                if (unit.State().m_spells.m_precastMissileModel == Units::Effects(unit).m_missileList->m_model) {
                    if (unit.State().m_spells.m_precastMissileModel) {
                        if (unit.State().m_spells.m_precastMissileModel->m_attachParent) {
                            unit.State().m_spells.m_precastMissileModel->DetachFromParent();
                        }

                        unit.State().m_spells.m_precastMissileModel->Release();
                        unit.State().m_spells.m_precastMissileModel = nullptr;
                        unit.State().m_spells.m_precastCastCount = 0;
                    }

                    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
                }

                Units::Effects(unit).m_missileList->DeleteSelf();
                continue;
            }

            if (!Units::Effects(unit).m_missileList) {
                break;
            }
        }

        CM2Model* precast = unit.State().m_spells.m_precastMissileModel;

        if (precast && precast == Units::Effects(unit).m_missileList->m_model) {
            precast->Animate();
            C44Matrix transform = precast->m_matrixF4 * precast->m_scene->m_viewInv;

            if (unit.State().m_spells.m_precastMissileModel) {
                if (unit.State().m_spells.m_precastMissileModel->m_attachParent) {
                    unit.State().m_spells.m_precastMissileModel->DetachFromParent();
                }

                unit.State().m_spells.m_precastMissileModel->Release();
                unit.State().m_spells.m_precastMissileModel = nullptr;
                unit.State().m_spells.m_precastCastCount = 0;
            }

            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
            Units::Effects(unit).m_missileList->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_USE_ANIMATED_MODEL_TRANSFORM;
            CM2Model* missileModel = Units::Effects(unit).m_missileList->m_model;
            missileModel->SetWorldTransform(transform);
            C3Vector firePosition(transform.d0, transform.d1, transform.d2);
            Units::Effects(unit).m_missileList->FireMissiles(&firePosition);
            continue;
        }

        // Only the place a spell chooses for its missile needs the record of the spell: a missile without one leaves
        // from the place given, and leaves the list as the others do.
        C3Vector overridePosition = C3Vector();

        if (g_spellDB.GetRecord(Units::Effects(unit).m_missileList->m_spellID, &spell) && Units::OverrideMissileFirePos(unit, &overridePosition, &spell)) {
            Units::Effects(unit).m_missileList->FireMissiles(&overridePosition);
        } else {
            Units::Effects(unit).m_missileList->FireMissiles(&position);
        }
    }

    if (unit.State().m_spells.m_precastMissileModel) {
        if (unit.State().m_spells.m_precastMissileModel->m_attachParent) {
            unit.State().m_spells.m_precastMissileModel->DetachFromParent();
        }

        unit.State().m_spells.m_precastMissileModel->Release();
        unit.State().m_spells.m_precastMissileModel = nullptr;
        unit.State().m_spells.m_precastCastCount = 0;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
}

void Units::CreateMissile(Unit unit, const WOWGUID* target, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, int32_t hit, MISS_REASON missReason, MISS_REASON reflectResult, const SpellVisualRec* rec, int32_t spellId, const TSStackArray<WOWGUID>* targets, const TSStackArray<MISS_REASON>* missReasons, const TSStackArray<MISS_REASON>* reflectResults, uint32_t delay) {
    STORM_ASSERT(rec);

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return;
    }

    float scale = 1.0f;
    CM2Model* model = nullptr;

    if (unit.State().m_spells.m_precastMissileModel && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED)) {
        unit.State().m_spells.m_precastMissileModel->m_refCount++;
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
        model = unit.State().m_spells.m_precastMissileModel;
        SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

        if (effectName && *effectName->m_fileName) {
            scale = effectName->m_scale;
        }
    } else if (rec->m_missileModel) {
        switch (rec->m_missileModel) {
            case SPELL_MISSILE_MODEL_AMMUNITION_5:
            case SPELL_MISSILE_MODEL_AMMUNITION:
                model = Units::CreateItemModel(unit, ammoDisplayId, ammoInventoryType, nullptr);
                break;

            case SPELL_MISSILE_MODEL_RANGED:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_RANGED, &scale);
                break;

            case SPELL_MISSILE_MODEL_OFFHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, &scale);
                break;

            case SPELL_MISSILE_MODEL_MAINHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, &scale);
                break;

            default: {
                SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

                if (effectName && *effectName->m_fileName) {
                    model = World::s_m2Scene->CreateModel(effectName->m_fileName, M2_MODEL_CREATE_FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL);
                    scale = effectName->m_scale;
                }

                break;
            }
        }
    } else if (ammoDisplayId) {
        ItemDisplayInfoRec displayRec;

        if (g_itemDisplayInfoDB.GetRecord(ammoDisplayId, &displayRec)) {
            model = CCharacterComponent::MakeAmmoModel(unit->m_worldModel, &displayRec, ammoInventoryType);
        }
    }

    if (!model) {
        model = World::s_m2Scene->CreateModel("Spells\\ErrorCube.mdx", 0);
    }

    AnimationDataRec* animation = g_animationDataDB.GetRecord(Units::GetCurrentTorsoAnimId(unit));

    if (animation && (animation->m_behaviorID == ANIM_ATTACK_RIFLE || animation->m_behaviorID == ANIM_LOAD_RIFLE || animation->m_behaviorID == ANIM_HOLD_RIFLE)) {
        model->SetFadeAlpha(0.0f);
    }

    CMissile* missile = CMissile::NewMissile();
    missile->m_model = model;
    missile->m_caster = unit->m_obj->m_guid;
    missile->m_targetGuid = *target;
    missile->m_spellID = spell.m_ID;
    missile->m_castID = data->m_castCount;
    missile->m_speed = spell.m_speed;
    missile->m_baseSpeed = spell.m_speed;
    missile->m_hitResult = missReason;
    missile->m_missReason = reflectResult;

    if (hit) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
    }

    if (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && (item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_BOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_THROWN)) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_ATTACH_ON_HIT;
        }
    }

    if (missReason == MISS_REFLECTED && (spell.m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_REFLECTION_ONLY_DEFENDS)) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_REFLECT_AS_DEFLECT;
    }

    missile->m_scale = scale;
    missile->m_soundKitID = rec->m_missileSound;
    const SpellVisualRec* spellVisual = GetSpellVisual(&spell);

    if (spellVisual) {
        float height = spellVisual->m_missileFollowGroundHeight * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (height <= MISSILE_MIN_HEIGHT) {
            height = MISSILE_MIN_HEIGHT;
        }

        missile->m_groundOffset = height;
        float rate = spellVisual->m_missileFollowGroundDropSpeed * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (rate <= MISSILE_MIN_GROUND_DROP_SPEED) {
            rate = MISSILE_MIN_GROUND_DROP_SPEED;
        }

        missile->m_followGroundRate = rate;
        float approach = SPELL_VISUAL_GROUND_PARAMETER_SCALE * spellVisual->m_missileFollowGroundApproach;

        if (approach < 0.0f) {
            approach = 0.0f;
        } else if (approach >= 1.0f) {
            approach = 1.0f;
        }

        missile->m_followGroundStart = approach;
        missile->m_motionFlags = spellVisual->m_missileFollowGroundFlags;

        if (spellVisual->m_missileFollowGroundFlags & SPELL_VISUAL_FOLLOW_GROUND_ENABLED) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_GROUND_FOLLOW_SETUP_MASK;
        }
    }

    int32_t attachment = (rec->m_flags & SPELL_VISUAL_FLAG_RAW_ATTACHMENT_IDS) ? rec->m_missileDestinationAttachment : Units::s_effectAttachmentIds[rec->m_missileDestinationAttachment];
    C3Vector offset(rec->m_missileImpactOffset[0], -rec->m_missileImpactOffset[1], rec->m_missileImpactOffset[2]);
    bool hasOffset = 0.0f != offset.x || 0.0f != offset.y || offset.z != 0.0f;

    if (*target) {
        missile->m_attachmentID = attachment;
        missile->m_attachOffset = offset;
        CGObject_C* object = ClntObjMgrObjectPtr(*target, TYPE_OBJECT, __FILE__, __LINE__);

        if (object) {
            missile->m_impactPos = object->GetPosition();
        }
    } else {
        if ((data->m_targetFlags & SPELL_TARGET_TYPE::TARGET_FLAG_LOCATION_MASK) == SPELL_TARGET_TYPE::TARGET_FLAG_LOCATION_MASK) {
            missile->m_position = data->m_sourcePos;
            missile->m_impactPos = data->m_destPos;
            missile->m_transportGuid = data->m_destTarget;
        } else if (data->m_targetFlags & SPELL_TARGET_TYPE::TARGET_FLAG_DEST_LOCATION) {
            missile->m_impactPos = data->m_destPos;
            missile->m_transportGuid = data->m_destTarget;
        } else if (data->m_targetFlags & SPELL_TARGET_TYPE::TARGET_FLAG_SOURCE_LOCATION) {
            missile->m_impactPos = data->m_sourcePos;
            missile->m_transportGuid = data->m_sourceTarget;
        } else {
            if (!targets->m_count) {
                missile->DeleteSelf();
                return;
            }

            missile->m_targetGuid = targets->m_data[0];
            missile->m_attachmentID = attachment;
            missile->m_attachOffset = offset;
            CGObject_C* object = ClntObjMgrObjectPtr(targets->m_data[0], TYPE_OBJECT, __FILE__, __LINE__);

            if (object) {
                missile->m_impactPos = object->GetPosition();
            }

            goto targetsDone;
        }

        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
        missile->m_attachmentID = MODEL_ATTACHMENT_ID::ATTACH_NONE;

        if (hasOffset) {
            C44Matrix matrix = unit.State().m_vehiclePassenger ? unit->GetModelMatrix() : unit->GetMatrix();
            matrix.d0 = 0.0f;
            matrix.d1 = 0.0f;
            matrix.d2 = 0.0f;
            C3Vector rotated = offset * matrix;
            missile->m_impactPos.x = missile->m_impactPos.x + rotated.x;
            missile->m_impactPos.y = rotated.y + missile->m_impactPos.y;
            missile->m_impactPos.z = rotated.z + missile->m_impactPos.z;
        }
    }

targetsDone:
    uint32_t multiTarget = spell.m_attributesExD & SPELL_ATTR4::SPELL_ATTR4_BOUNCY_CHAIN_MISSILES;

    if (!*target && targets->m_count) {
        if (!multiTarget && !(data->m_targetFlags & SPELL_TARGET_TYPE::TARGET_FLAG_LOCATION_MASK)) {
            missile->m_flags &= ~MISSILE_FLAGS::MISSILE_FLAG_BOUNCING;
            goto flagsDone;
        }

        missile->m_targets.Set(targets->m_count, reinterpret_cast<const uint64_t*>(targets->m_data));

        if (missReasons && missReasons->m_count) {
            missile->m_targetHitResults.Set(missReasons->m_count, missReasons->m_data);
        }

        if (reflectResults && reflectResults->m_count) {
            missile->m_targetMissReasons.Set(reflectResults->m_count, reflectResults->m_data);
        }
    }

    if (multiTarget) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_BOUNCING;
    } else {
        missile->m_flags &= ~MISSILE_FLAGS::MISSILE_FLAG_BOUNCING;
    }

flagsDone:
    missile->m_currentTarget = 0;
    int32_t missileCount = 1;

    if (spellVisual && spellVisual->m_missileMotion) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_MOTION_SCRIPT_SETUP_MASK;
        missile->InstallMotionScriptFunction(spellVisual->m_missileMotion);
        SpellMissileMotionRec* motion = g_spellMissileMotionDB.GetRecord(spellVisual->m_missileMotion);

        if (motion && motion->m_missileCount >= 1) {
            missileCount = motion->m_missileCount;
        }
    }

    missile->m_castTime = OsGetAsyncTimeMs();
    missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
    unit.State().m_spells.m_lastMissileTime = missile->m_castTime;

    if (data->m_castFlags & PendingSpellCastData::CastFlags::CAST_HAS_TRAJECTORY) {
        missile->m_pitch = data->m_elevation;
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_TRAJECTORY_SETUP_MASK;
        missile->m_trajectorySpeed = data->m_missileSpeed;
        missile->m_arrivalTime = delay + missile->m_castTime;
    }

    if ((Units::IsLocalClientControlled(unit)) || (unit->m_obj->m_guid == CGPetInfo::GetPet(0) && !unit.Fields().unitFieldCharmedby)) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_LOCAL_COLLISION_DETECTION;
    }

    missile->m_missileCount = missileCount;

    if (missileCount > 1) {
        missile->m_missileIndex = 0;

        for (int32_t i = 1; i < missileCount; i++) {
            missile = CMissile::CopyMissile(missile);
            missile->m_missileIndex = i;
            missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
        }
    }

    if (rec->m_flags & SPELL_VISUAL_FLAG_FIRE_ALL_MISSILES_INSTANTLY) {
        C3Vector position = Units::GetMissileFirePosition(unit);
        Units::ReleaseMissiles(unit, position);
    }
}

void Units::CreateMissile(Unit unit, const SpellCastTargetPoint* point, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, const SpellVisualRec* rec, int32_t spellId, uint32_t delay) {
    STORM_ASSERT(rec);

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return;
    }

    float scale = 1.0f;
    CM2Model* model = nullptr;

    if (unit.State().m_spells.m_precastMissileModel && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED)) {
        unit.State().m_spells.m_precastMissileModel->m_refCount++;
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
        model = unit.State().m_spells.m_precastMissileModel;
        SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

        if (effectName && *effectName->m_fileName) {
            scale = effectName->m_scale;
        }
    } else if (rec->m_missileModel) {
        switch (rec->m_missileModel) {
            case SPELL_MISSILE_MODEL_AMMUNITION_5:
            case SPELL_MISSILE_MODEL_AMMUNITION:
                model = Units::CreateItemModel(unit, ammoDisplayId, ammoInventoryType, nullptr);
                break;

            case SPELL_MISSILE_MODEL_RANGED:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_RANGED, &scale);
                break;

            case SPELL_MISSILE_MODEL_OFFHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, &scale);
                break;

            case SPELL_MISSILE_MODEL_MAINHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, &scale);
                break;

            default: {
                SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

                if (effectName && *effectName->m_fileName) {
                    model = World::s_m2Scene->CreateModel(effectName->m_fileName, M2_MODEL_CREATE_FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL);
                    scale = effectName->m_scale;
                }

                break;
            }
        }
    } else if (ammoDisplayId) {
        ItemDisplayInfoRec displayRec;

        if (g_itemDisplayInfoDB.GetRecord(ammoDisplayId, &displayRec)) {
            model = CCharacterComponent::MakeAmmoModel(unit->m_worldModel, &displayRec, ammoInventoryType);
        }
    }

    if (!model) {
        model = World::s_m2Scene->CreateModel("Spells\\ErrorCube.mdx", 0);
    }

    AnimationDataRec* animation = g_animationDataDB.GetRecord(Units::GetCurrentTorsoAnimId(unit));

    if (animation && (animation->m_behaviorID == ANIM_ATTACK_RIFLE || animation->m_behaviorID == ANIM_LOAD_RIFLE || animation->m_behaviorID == ANIM_HOLD_RIFLE)) {
        model->SetFadeAlpha(0.0f);
    }

    CMissile* missile = CMissile::NewMissile();
    missile->m_model = model;
    missile->m_caster = unit->m_obj->m_guid;
    missile->m_targetGuid = WOWGUID();
    missile->m_spellID = spell.m_ID;
    missile->m_castID = data->m_castCount;
    missile->m_speed = spell.m_speed;
    missile->m_baseSpeed = spell.m_speed;
    missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
    missile->m_hitResult = MISS_NONE;
    missile->m_missReason = MISS_NONE;

    if (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && (item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_BOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_THROWN)) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_ATTACH_ON_HIT;
        }
    }

    missile->m_scale = scale;
    missile->m_soundKitID = rec->m_missileSound;
    const SpellVisualRec* spellVisual = GetSpellVisual(&spell);

    if (spellVisual) {
        float height = spellVisual->m_missileFollowGroundHeight * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (height <= MISSILE_MIN_HEIGHT) {
            height = MISSILE_MIN_HEIGHT;
        }

        missile->m_groundOffset = height;
        float rate = spellVisual->m_missileFollowGroundDropSpeed * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (rate <= MISSILE_MIN_GROUND_DROP_SPEED) {
            rate = MISSILE_MIN_GROUND_DROP_SPEED;
        }

        missile->m_followGroundRate = rate;
        float approach = SPELL_VISUAL_GROUND_PARAMETER_SCALE * spellVisual->m_missileFollowGroundApproach;

        if (approach < 0.0f) {
            approach = 0.0f;
        } else if (approach >= 1.0f) {
            approach = 1.0f;
        }

        missile->m_followGroundStart = approach;
        missile->m_motionFlags = spellVisual->m_missileFollowGroundFlags;

        if (spellVisual->m_missileFollowGroundFlags & SPELL_VISUAL_FOLLOW_GROUND_ENABLED) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_GROUND_FOLLOW_SETUP_MASK;
        }
    }

    C3Vector offset(rec->m_missileImpactOffset[0], -rec->m_missileImpactOffset[1], rec->m_missileImpactOffset[2]);
    bool hasOffset = 0.0f != offset.x || 0.0f != offset.y || offset.z != 0.0f;
    missile->m_impactPos = point->m_position;
    missile->m_transportGuid = point->m_transport;
    missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
    missile->m_attachmentID = MODEL_ATTACHMENT_ID::ATTACH_NONE;

    if (hasOffset) {
        C44Matrix matrix = unit.State().m_vehiclePassenger ? unit->GetModelMatrix() : unit->GetMatrix();
        matrix.d0 = 0.0f;
        matrix.d1 = 0.0f;
        matrix.d2 = 0.0f;
        C3Vector rotated = offset * matrix;
        missile->m_impactPos.x = missile->m_impactPos.x + rotated.x;
        missile->m_impactPos.y = rotated.y + missile->m_impactPos.y;
        missile->m_impactPos.z = rotated.z + missile->m_impactPos.z;
    }

    missile->m_flags &= ~MISSILE_FLAGS::MISSILE_FLAG_BOUNCING;
    missile->m_currentTarget = 0;
    int32_t missileCount = 1;

    if (spellVisual && spellVisual->m_missileMotion) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_MOTION_SCRIPT_SETUP_MASK;
        missile->InstallMotionScriptFunction(spellVisual->m_missileMotion);
        SpellMissileMotionRec* motion = g_spellMissileMotionDB.GetRecord(spellVisual->m_missileMotion);

        if (motion && motion->m_missileCount >= 1) {
            missileCount = motion->m_missileCount;
        }
    }

    missile->m_castTime = OsGetAsyncTimeMs();
    missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
    unit.State().m_spells.m_lastMissileTime = missile->m_castTime;

    if (data->m_castFlags & PendingSpellCastData::CastFlags::CAST_HAS_TRAJECTORY) {
        missile->m_pitch = data->m_elevation;
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_TRAJECTORY_SETUP_MASK;
        missile->m_trajectorySpeed = data->m_missileSpeed;
        missile->m_arrivalTime = delay + missile->m_castTime;
    }

    if ((Units::IsLocalClientControlled(unit)) || (unit->m_obj->m_guid == CGPetInfo::GetPet(0) && !unit.Fields().unitFieldCharmedby)) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_LOCAL_COLLISION_DETECTION;
    }

    missile->m_missileCount = missileCount;

    if (missileCount > 1) {
        missile->m_missileIndex = 0;

        for (int32_t i = 1; i < missileCount; i++) {
            missile = CMissile::CopyMissile(missile);
            missile->m_missileIndex = i;
            missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
        }
    }

    if (rec->m_flags & SPELL_VISUAL_FLAG_FIRE_ALL_MISSILES_INSTANTLY) {
        C3Vector position = Units::GetMissileFirePosition(unit);
        Units::ReleaseMissiles(unit, position);
    }
}

void Units::CreateMissile(Unit unit, const TSStackArray<SpellCastTargetPoint>* points, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, const SpellVisualRec* rec, int32_t spellId, uint32_t delay) {
    STORM_ASSERT(rec);

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return;
    }

    float scale = 1.0f;
    CM2Model* model = nullptr;

    if (unit.State().m_spells.m_precastMissileModel && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED)) {
        unit.State().m_spells.m_precastMissileModel->m_refCount++;
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
        model = unit.State().m_spells.m_precastMissileModel;
        SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

        if (effectName && *effectName->m_fileName) {
            scale = effectName->m_scale;
        }
    } else if (rec->m_missileModel) {
        switch (rec->m_missileModel) {
            case SPELL_MISSILE_MODEL_AMMUNITION_5:
            case SPELL_MISSILE_MODEL_AMMUNITION:
                model = Units::CreateItemModel(unit, ammoDisplayId, ammoInventoryType, nullptr);
                break;

            case SPELL_MISSILE_MODEL_RANGED:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_RANGED, &scale);
                break;

            case SPELL_MISSILE_MODEL_OFFHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, &scale);
                break;

            case SPELL_MISSILE_MODEL_MAINHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, &scale);
                break;

            default: {
                SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

                if (effectName && *effectName->m_fileName) {
                    model = World::s_m2Scene->CreateModel(effectName->m_fileName, M2_MODEL_CREATE_FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL);
                    scale = effectName->m_scale;
                }

                break;
            }
        }
    } else if (ammoDisplayId) {
        ItemDisplayInfoRec displayRec;

        if (g_itemDisplayInfoDB.GetRecord(ammoDisplayId, &displayRec)) {
            model = CCharacterComponent::MakeAmmoModel(unit->m_worldModel, &displayRec, ammoInventoryType);
        }
    }

    if (!model) {
        model = World::s_m2Scene->CreateModel("Spells\\ErrorCube.mdx", 0);
    }

    AnimationDataRec* animation = g_animationDataDB.GetRecord(Units::GetCurrentTorsoAnimId(unit));

    if (animation && (animation->m_behaviorID == ANIM_ATTACK_RIFLE || animation->m_behaviorID == ANIM_LOAD_RIFLE || animation->m_behaviorID == ANIM_HOLD_RIFLE)) {
        model->SetFadeAlpha(0.0f);
    }

    CMissile* missile = CMissile::NewMissile();
    missile->m_model = model;
    missile->m_caster = unit->m_obj->m_guid;
    missile->m_targetGuid = WOWGUID();
    missile->m_spellID = spell.m_ID;
    missile->m_castID = data->m_castCount;
    missile->m_speed = spell.m_speed;
    missile->m_baseSpeed = spell.m_speed;
    missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
    missile->m_hitResult = MISS_NONE;
    missile->m_missReason = MISS_NONE;

    if (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && (item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_BOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_THROWN)) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_ATTACH_ON_HIT;
        }
    }

    missile->m_scale = scale;
    missile->m_soundKitID = rec->m_missileSound;
    const SpellVisualRec* spellVisual = GetSpellVisual(&spell);

    if (spellVisual) {
        float height = spellVisual->m_missileFollowGroundHeight * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (height <= MISSILE_MIN_HEIGHT) {
            height = MISSILE_MIN_HEIGHT;
        }

        missile->m_groundOffset = height;
        float rate = spellVisual->m_missileFollowGroundDropSpeed * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (rate <= MISSILE_MIN_GROUND_DROP_SPEED) {
            rate = MISSILE_MIN_GROUND_DROP_SPEED;
        }

        missile->m_followGroundRate = rate;
        float approach = SPELL_VISUAL_GROUND_PARAMETER_SCALE * spellVisual->m_missileFollowGroundApproach;

        if (approach < 0.0f) {
            approach = 0.0f;
        } else if (approach >= 1.0f) {
            approach = 1.0f;
        }

        missile->m_followGroundStart = approach;
        missile->m_motionFlags = spellVisual->m_missileFollowGroundFlags;

        if (spellVisual->m_missileFollowGroundFlags & SPELL_VISUAL_FOLLOW_GROUND_ENABLED) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_GROUND_FOLLOW_SETUP_MASK;
        }
    }

    int32_t attachment = (rec->m_flags & SPELL_VISUAL_FLAG_RAW_ATTACHMENT_IDS) ? rec->m_missileDestinationAttachment : Units::s_effectAttachmentIds[rec->m_missileDestinationAttachment];
    missile->m_impactPos = points->m_data[0].m_position;
    missile->m_transportGuid = points->m_data[0].m_transport;
    missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
    missile->m_attachmentID = attachment;
    missile->m_attachOffset = C3Vector(rec->m_missileImpactOffset[0], -rec->m_missileImpactOffset[1], rec->m_missileImpactOffset[2]);
    missile->m_targetPoints.Set(points->m_count, points->m_data);
    missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_BOUNCING;
    missile->m_currentTarget = 0;
    int32_t missileCount = 1;

    if (spellVisual && spellVisual->m_missileMotion) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_MOTION_SCRIPT_SETUP_MASK;
        missile->InstallMotionScriptFunction(spellVisual->m_missileMotion);
        SpellMissileMotionRec* motion = g_spellMissileMotionDB.GetRecord(spellVisual->m_missileMotion);

        if (motion && motion->m_missileCount >= 1) {
            missileCount = motion->m_missileCount;
        }
    }

    missile->m_castTime = OsGetAsyncTimeMs();
    missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
    unit.State().m_spells.m_lastMissileTime = missile->m_castTime;

    if (data->m_castFlags & PendingSpellCastData::CastFlags::CAST_HAS_TRAJECTORY) {
        missile->m_pitch = data->m_elevation;
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_TRAJECTORY_SETUP_MASK;
        missile->m_trajectorySpeed = data->m_missileSpeed;
        missile->m_arrivalTime = delay + missile->m_castTime;
    }

    if ((Units::IsLocalClientControlled(unit)) || (unit->m_obj->m_guid == CGPetInfo::GetPet(0) && !unit.Fields().unitFieldCharmedby)) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_LOCAL_COLLISION_DETECTION;
    }

    missile->m_missileCount = missileCount;

    if (missileCount > 1) {
        missile->m_missileIndex = 0;

        for (int32_t i = 1; i < missileCount; i++) {
            missile = CMissile::CopyMissile(missile);
            missile->m_missileIndex = i;
            missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
        }
    }

    if (rec->m_flags & SPELL_VISUAL_FLAG_FIRE_ALL_MISSILES_INSTANTLY) {
        C3Vector position = Units::GetMissileFirePosition(unit);
        Units::ReleaseMissiles(unit, position);
    }
}

int32_t Units::OverrideMissileFirePos(Unit unit, C3Vector* position, const SpellRec* spell) {
    if (!unit->m_worldModel || !unit->m_worldModel->IsLoaded(0, 0)) {
        return 0;
    }

    const SpellVisualRec* visual = GetSpellVisual(spell);

    if (!visual) {
        return 0;
    }

    C3Vector offset;

    if (visual->m_missileAttachment == -1) {
        if (0.0f == visual->m_missileCastOffset[0] && 0.0f == visual->m_missileCastOffset[1] && 0.0f == visual->m_missileCastOffset[2]) {
            return 0;
        }

        CM2Model* model = unit->m_worldModel;

        if (model && model->IsLoaded(0, 0) && model->HasAttachment(Units::s_effectAttachmentIds[12])) {
            offset.x = visual->m_missileCastOffset[0];
            offset.y = -visual->m_missileCastOffset[1];
            offset.z = visual->m_missileCastOffset[2];
            *position = Units::GetAttachmentPosition(unit, Units::s_effectAttachmentIds[12], &offset);
            return 1;
        }

        C44Matrix matrix = unit->GetModelMatrix();
        matrix.d0 = 0.0f;
        matrix.d1 = 0.0f;
        matrix.d2 = 0.0f;
        offset.x = visual->m_missileCastOffset[0];
        offset.y = -visual->m_missileCastOffset[1];
        offset.z = visual->m_missileCastOffset[2];
        C3Vector rotated = offset * matrix;
        *position = unit->GetModelPosition() + rotated;
        return 1;
    }

    int32_t raw = visual->m_flags & SPELL_VISUAL_FLAG_RAW_ATTACHMENT_IDS;

    if (!Units::HasAttachmentForEffect(unit, visual->m_missileAttachment, raw)) {
        return 0;
    }

    offset.x = visual->m_missileCastOffset[0];
    offset.y = -visual->m_missileCastOffset[1];
    offset.z = visual->m_missileCastOffset[2];
    *position = Units::GetAttachmentPositionForEffect(unit, visual->m_missileAttachment, offset, raw);
    return 1;
}
