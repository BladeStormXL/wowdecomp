#include "game/entities/units/UnitEffects.h"
#include <climits>
#include <cstdint>
#include <new>
#include <windows.h>
#include "engine/console/ConsoleVar.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/CImVector.h"
#include "engine/math/cmath.h"
#include "engine/math/crandom.h"
#include "engine/models/M2Model.h"
#include "engine/models/data/ModelData.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/data/records/TerrainTypeRec.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/ecs/Ecs.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/ObjectEffect.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitFrame.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTint.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/SpellVisuals.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/AreaList.h"
#include "game/world/World.h"
#include "game/world/camera/Camera.h"
#include "game/world/map/Types.h"
#include "game/world/time/FrameTime.h"

static const float UNDERWATER_BUBBLE_THRESHOLD = 5.0f;

// Units::CreateRipple ripple type, chosen from the movement flags or the trigger.
enum RIPPLE_TYPE : uint32_t {
    RIPPLE_IDLE = 0,
    RIPPLE_TURN = 1,
    RIPPLE_MOVE = 2,
    RIPPLE_SPLASH = 3, // From RIPPLE_TRIGGER_UNKNOWN_201; its only producer also plays the splash sound.
    NUM_RIPPLE_TYPES = 4,
};

static uint8_t s_rippleDirectional[NUM_RIPPLE_TYPES] = { 0, 0, 1, 0 };

const uint32_t Units::s_effectAttachmentIds[16] = { MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_HEAD, MODEL_ATTACHMENT_ID::ATTACH_TORSOSPELL, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPELLLEFTHAND, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPELLRIGHTHAND, MODEL_ATTACHMENT_ID::ATTACH_BREATH, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPECIAL1, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPECIAL2, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPECIAL3, MODEL_ATTACHMENT_ID::ATTACH_TORSOBLOODFRONT, MODEL_ATTACHMENT_ID::ATTACH_TORSOBLOODBACK, MODEL_ATTACHMENT_ID::ATTACH_SPELLHANDOMNI, MODEL_ATTACHMENT_ID::ATTACH_SPELLHANDDIRECTED, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPELLRIGHTHAND, MODEL_ATTACHMENT_ID::ATTACH_LEFTFOOT, MODEL_ATTACHMENT_ID::ATTACH_RIGHTFOOT };

void Units::UpdateBreathState(Unit unit, uint32_t time) {
    int32_t liquidType;
    float height;
    int32_t unknown4;
    unit.State().m_clientFlags &= ~(UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_UNDERWATER_BREATH_PARTICLES | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COLD_BREATH_PARTICLES);

    if (World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &height, &unknown4)) {
        float headHeight = unit->m_height * unit->m_scale;

        if (headHeight + UNDERWATER_BUBBLE_THRESHOLD < height - unit->GetPosition().z) {
            unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_UNDERWATER_BREATH_PARTICLES;
            unit.State().m_water.m_nextBreathCheckTime = time + 10000;
            return;
        }
    }

    if (AreaListZoneHasBreathParticles(unit->m_worldObject)) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COLD_BREATH_PARTICLES;
    }

    unit.State().m_water.m_nextBreathCheckTime = time + 10000;
}

void Units::UpdateModelTint(Unit unit, uint32_t time) {
    CImVector color;
    color.b = 0xFF;
    color.g = 0xFF;
    color.r = 0xFF;
    color.a = 0xFF;

    if (!Units::GetFlashColor(unit, time, color) && Units::Effects(unit).m_procEffects) {
        color = Units::Effects(unit).m_procEffects->m_color;
    }

    float r = color.r * ONE_OVER_255;
    float g = color.g * ONE_OVER_255;
    float b = ONE_OVER_255 * color.b;
    CM2Model* model = unit->GetObjectModel();
    model->SetDiffuseTint(C3Vector(r, g, b));
}

void Units::CreateRipple(Unit unit, uint32_t trigger) {
    int32_t liquidType;
    float liquidHeight;
    int32_t unknown4;

    if (!World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &liquidHeight, &unknown4)) {
        return;
    }

    int32_t flag8;
    int32_t flag9;
    World::QueryObjectLiquidFlags(unit->m_worldObject, &flag8, &flag9);

    if (!flag8) {
        return;
    }

    uint32_t type = RIPPLE_IDLE;

    if (trigger != RIPPLE_TRIGGER_UPDATE) {
        unit.State().m_water.m_nextRippleTime = 0;

        if (trigger == RIPPLE_TRIGGER_UNKNOWN_201) {
            type = RIPPLE_SPLASH;
        }
    } else {
        uint32_t flags = unit.State().m_movement->m_flags;

        if (flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK) {
            type = RIPPLE_MOVE;
        } else if (flags & MOVEMENTFLAG_TURN_MASK) {
            type = RIPPLE_TURN;
        }
    }

    float maxDepth = unit.State().m_movement->m_collisionHeight + unit.State().m_movement->m_collisionHeight;

    if (maxDepth <= 1.0f) {
        maxDepth = 1.0f;
    }

    float halfDepth = maxDepth * 0.5f;
    float depth = liquidHeight - unit->GetPosition().z;

    if (!(depth < maxDepth)) {
        return;
    }

    uint32_t time = FrameTime::s_curTimeMs;

    if (unit.State().m_water.m_nextRippleTime && static_cast<int32_t>(time - unit.State().m_water.m_nextRippleTime) < 0) {
        return;
    }

    C3Vector position = unit->GetPosition();
    position.z = liquidHeight;
    float speedFactor = 1.0f;
    float speed = unit.State().m_movement->m_currentSpeed;

    if (s_rippleDirectional[type] && speed > 0.0001f) {
        if (speed >= 20.0f) {
            speedFactor = 2.5f / 20.0f;
        } else {
            speedFactor = 2.5f / speed;
        }
    }

    float invSpeed = 1.0f / speedFactor;
    float facing = unit->GetFacing();
    float scale = unit->GetScale() * 0.33333334f;
    float size = (CRandom::ufloat_(g_rndSeed) * 0.2f - 0.1f + 1.0f) * scale;

    if (size < 0.33333334f) {
        size = 0.33333334f;
    } else if (size >= 1.6666666f) {
        size = 1.6666666f;
    }

    float alpha = CRandom::ufloat_(g_rndSeed) * 0.1f - 0.05f + 0.65f;
    float rippleSpeed = (CRandom::ufloat_(g_rndSeed) * 1.5f - 0.75f + 3.75f) * 12.0f * 0.027777778f * invSpeed;
    float width = 0.16666667f;
    float depthFactor = 1.0f;

    if (depth > halfDepth) {
        depthFactor = (maxDepth - depth) / (maxDepth - halfDepth) * 0.5f + 0.5f;
        width = 0.16666667f * depthFactor;
        alpha = depthFactor * alpha;
        size = depthFactor * size;
    }

    if (type == RIPPLE_IDLE) {
        width = width * 0.8f;
        rippleSpeed = rippleSpeed * 0.25f;
        size = size * 0.6f;
    }

    uint8_t directional = s_rippleDirectional[type];
    float angle;

    if (directional) {
        angle = facing;
        uint32_t flags = unit.State().m_movement->m_flags;

        if (flags & MOVEMENTFLAG_STRAFE_LEFT) {
            if (flags & MOVEMENTFLAG_FORWARD) {
                angle = angle + 0.7853982f;
            } else if (flags & MOVEMENTFLAG_BACKWARD) {
                angle = angle + 2.3561945f;
            } else {
                angle = angle + HALF_PI;
            }
        } else if (flags & MOVEMENTFLAG_STRAFE_RIGHT) {
            if (flags & MOVEMENTFLAG_FORWARD) {
                angle = angle - 0.7853982f;
            } else if (flags & MOVEMENTFLAG_BACKWARD) {
                angle = angle - 2.3561945f;
            } else {
                angle = angle - HALF_PI;
            }
        } else if (flags & MOVEMENTFLAG_BACKWARD) {
            angle = angle + PI;
        }
    } else {
        angle = CRandom::ufloat_(g_rndSeed) * TWO_PI;
    }

    World::CreateWaterRipple(position, angle, size, alpha, width, rippleSpeed, directional, unit->m_obj->m_guid == Units::s_activeMover);

    if (s_rippleDirectional[type]) {
        unit.State().m_water.m_nextRippleTime = time - static_cast<int32_t>(depthFactor * speedFactor * 0.25f * -1000.0f);
    } else {
        unit.State().m_water.m_nextRippleTime = CRandom::dice_(50, g_rndSeed) + time + 400;
    }
}

void Units::UnRootEffects(Unit unit) {
    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        effect->m_flags &= ~CEffect::EFFECT_FLAGS::EFFECT_FOLLOW_SOURCE_POSITION;
    }
}

void Units::GetFootprintInfo(Unit unit, int32_t* id, float* size) {
    STORM_ASSERT(id);
    STORM_ASSERT(size);

    float length;
    float width;

    if (Units::Mount(unit).m_displayId <= 0 || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING) || !Units::Mount(unit).m_model) {
        *id = unit.State().m_steps.m_footprintTextureId;
        float scale = unit->GetTrueScale();
        length = unit.State().m_steps.m_footprintLength * scale;
        width = scale * unit.State().m_steps.m_footprintWidth;
    } else {
        *id = Units::Mount(unit).m_footprintTextureId;
        float scale = unit->GetTrueScale();
        length = Units::Mount(unit).m_footprintLength * scale;
        width = scale * Units::Mount(unit).m_footprintWidth;
    }

    size[1] = width;
    size[0] = length;
}

void Units::UpdateObjectEffectAnimationStates(Unit unit) {
    if (!unit->m_effectManager) {
        return;
    }

    M2BoneSequenceInfo sequences[3];
    Units::GetCurrentAnimationInfo(unit, &sequences[0], &sequences[1], &sequences[2], 1);

    if (Units::Mount(unit).m_model) {
        if (!Units::Mount(unit).m_model->IsLoaded(0, 0)) {
            return;
        }

        if (sequences[0].m_sequenceId < ANIM_COUNT) {
            sequences[0].m_sequenceId = Units::Mount(unit).m_model->ResolveSequenceFallback(sequences[0].m_sequenceId);
        }
    }

    if (unit->m_worldModel) {
        if (!unit->m_worldModel->IsLoaded(0, 0)) {
            return;
        }

        if (sequences[1].m_sequenceId < ANIM_COUNT) {
            sequences[1].m_sequenceId = unit->m_worldModel->ResolveSequenceFallback(sequences[1].m_sequenceId);
        }

        if (sequences[2].m_sequenceId < ANIM_COUNT) {
            sequences[2].m_sequenceId = unit->m_worldModel->ResolveSequenceFallback(sequences[2].m_sequenceId);
        }
    }

    struct {
        OBJECT_EFFECT_STATE m_state;
        int32_t m_slot;
    } states[3];

    int32_t count = 0;

    for (int32_t slot = 0; slot < 3; slot++) {
        if (sequences[slot].m_sequenceId != INVALID_ANIMATION) {
            states[count].m_state = FindObjectEffectStateFromAnimID(sequences[slot].m_sequenceId, sequences[slot].m_variationIndex);
            states[count].m_slot = slot;
            count++;
        }
    }

    OBJECT_EFFECT_STATE previous[3];
    previous[0] = unit.State().m_animation.m_animEffectStates[0];
    previous[1] = unit.State().m_animation.m_animEffectStates[1];
    previous[2] = unit.State().m_animation.m_animEffectStates[2];

    for (int32_t i = 0; i < 3; i++) {
        if (unit.State().m_animation.m_animEffectStates[i]) {
            int32_t j;

            for (j = 0; j < count; j++) {
                if (unit.State().m_animation.m_animEffectStates[i] == states[j].m_state) {
                    break;
                }
            }

            if (j == count) {
                unit.State().m_animation.m_animEffectStates[i] = OBJECT_EFFECT_STATE_INVALID;
            }
        }
    }

    for (int32_t i = 0; i < count; i++) {
        OBJECT_EFFECT_STATE state = states[i].m_state;
        int32_t j;

        for (j = 0; j < 3; j++) {
            if (unit.State().m_animation.m_animEffectStates[j] == state) {
                break;
            }
        }

        if (j != 3) {
            continue;
        }

        if (state) {
            unit->m_effectManager->EnterState(state, 1, 0);

            if (state == OBJECT_EFFECT_STATE_ANIM_DEATH || state == OBJECT_EFFECT_STATE_ANIM_DEAD) {
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_MOVING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_NOT_MOVING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_ASCENDING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_DESCENDING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_TURNING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_NOT_TURNING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_SIDEWAYS, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_SIDEWAYS, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_SIDEWAYS, 1);
            }
        }

        unit.State().m_animation.m_animEffectStates[states[i].m_slot] = state;
    }

    for (int32_t i = 0; i < 3; i++) {
        if (previous[i]) {
            int32_t j;

            for (j = 0; j < count; j++) {
                if (previous[i] == states[j].m_state) {
                    break;
                }
            }

            if (j == count) {
                unit->m_effectManager->ExitState(previous[i], 1);
            }
        }
    }
}

BOOL Units::HasAttachmentForEffect(Unit unit, uint32_t id, int32_t raw) {
    CM2Model* model = unit->m_worldModel;

    if (!model || !model->IsLoaded(0, 0)) {
        return FALSE;
    }

    if (raw) {
        return model->HasAttachment(id);
    }

    if (id == 13) {
        return model->HasAttachment(Units::s_effectAttachmentIds[4]);
    }

    return model->HasAttachment(Units::s_effectAttachmentIds[id]);
}

C3Vector Units::GetAttachmentPositionForEffect(Unit unit, uint32_t id, const C3Vector& offset, int32_t raw) {
    if (raw) {
        return Units::GetAttachmentPosition(unit, id, &offset);
    }

    if (id != 13) {
        return Units::GetAttachmentPosition(unit, Units::s_effectAttachmentIds[id], &offset);
    }

    for (CM2Model* model = unit->m_worldModel->m_attachList; model; model = model->m_attachNext) {
        if (model->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_HANDR) {
            for (int32_t attach = 4; attach >= 0; attach--) {
                if (model->HasAttachment(attach)) {
                    return offset * model->GetAttachmentWorldTransform(attach);
                }
            }

            break;
        }
    }

    return Units::GetAttachmentPosition(unit, Units::s_effectAttachmentIds[4], &offset);
}

// The colour a unit flashes with is in a box that exists only from the start of a flash to the first frame the
// unit is drawn after its end. The entity of the unit owns the box when there is one; a unit without entity frees it
// itself.
UnitTint& Units::MakeTint(Unit unit) {
    if (!unit.State().m_tint) {
        unit.State().m_tint = new UnitTint();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_TINT, unit.State().m_tint);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return *unit.State().m_tint;
}

void Units::ReleaseTint(Unit unit) {
    if (!unit.State().m_tint) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_TINT);
    } else {
        delete unit.State().m_tint;
    }

    unit.State().m_tint = nullptr;
}

bool Units::GetFlashColor(Unit unit, uint32_t time, CImVector& color) {
    const UnitTint* tint = unit.State().m_tint;

    if (!tint) {
        return false;
    }

    uint32_t start = tint->m_flashStartTime + tint->m_flashDelay;
    uint32_t elapsed = time - start;

    if (static_cast<int32_t>(elapsed) < 0) {
        color = tint->m_flashColor;
        return true;
    }

    uint32_t duration = tint->m_flashDuration;

    if (static_cast<int32_t>(time - duration - start) >= 0) {
        Units::ReleaseTint(unit);
        return false;
    }

    int32_t t = static_cast<int32_t>((1.0f - static_cast<float>(elapsed) / static_cast<float>(duration)) * 255.0f);
    CImVector flash = tint->m_flashColor;

    if (t) {
        color.InterpColor(t, &flash);
    }

    return true;
}

void Units::ReleaseEffectsBySpell(Unit unit, int32_t spellId) {
    CEffect* effect = Units::Effects(unit).m_procEffects;

    while (effect) {
        CEffect* next = effect->m_next;

        if (effect->m_spellId == spellId) {
            effect->Release();
        }

        effect = next;
    }
}

void WeaponTrailsInitialize() {
}

void Units::UpdateObjectEffectMovementStates(Unit unit) {
    if (!unit->m_effectManager) {
        return;
    }

    unit->m_effectManager->EnterState((unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK) ? OBJECT_EFFECT_STATE_MOVEMENT_MOVING : OBJECT_EFFECT_STATE_MOVEMENT_NOT_MOVING, 1, 0);

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_ASCENDING) {
        unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_ASCENDING, 1, 0);
    } else if (unit.State().m_movement->m_flags & MOVEMENTFLAG_DESCENDING) {
        unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_DESCENDING, 1, 0);
    }

    unit->m_effectManager->EnterState((unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) ? OBJECT_EFFECT_STATE_MOVEMENT_TURNING : OBJECT_EFFECT_STATE_MOVEMENT_NOT_TURNING, 1, 0);

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) {
        unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING, 1, 0);

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_BACKWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_MASK) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_SIDEWAYS, 1, 0);

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1, 0);
            }

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_RIGHT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT, 1, 0);
            }
        }
    } else if (Units::IsBelowHalfBaseSpeed(unit)) {
        unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING, 1, 0);

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_BACKWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_MASK) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_SIDEWAYS, 1, 0);

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1, 0);
            }

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_RIGHT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT, 1, 0);
            }
        }
    } else if (Units::IsRunning(unit)) {
        unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING, 1, 0);

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_BACKWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_MASK) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_SIDEWAYS, 1, 0);

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1, 0);
            }

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_RIGHT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT, 1, 0);
            }
        }
    }

    uint32_t flags = unit.State().m_movement->m_flags;

    if (!(flags & MOVEMENTFLAG_MOVE_MASK)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD, 1);
    } else if (flags & MOVEMENTFLAG_FLYING) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) ? OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD : OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1);
    } else if (Units::IsBelowHalfBaseSpeed(unit)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) ? OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD : OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1);
    } else if (Units::IsRunning(unit)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) ? OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD : OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1);
    }

    flags = unit.State().m_movement->m_flags;

    if (!(flags & MOVEMENTFLAG_STRAFE_MASK)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_SIDEWAYS, 1);
    } else if (flags & MOVEMENTFLAG_FLYING) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) ? OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT : OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1);
    } else if (Units::IsBelowHalfBaseSpeed(unit)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) ? OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT : OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1);
    } else if (Units::IsRunning(unit)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) ? OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT : OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1);
    }

    unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK) ? OBJECT_EFFECT_STATE_MOVEMENT_NOT_MOVING : OBJECT_EFFECT_STATE_MOVEMENT_MOVING, 1);
    unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) ? OBJECT_EFFECT_STATE_MOVEMENT_NOT_TURNING : OBJECT_EFFECT_STATE_MOVEMENT_TURNING, 1);

    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_ASCENDING)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_ASCENDING, 1);
    }

    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_DESCENDING)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_DESCENDING, 1);
    }
}

const UnitEffects Units::s_noEffects;

UnitEffects& Units::MakeEffects(Unit unit) {
    if (!unit.State().m_effects) {
        unit.State().m_effects = new UnitEffects();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_EFFECTS, unit.State().m_effects);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return *unit.State().m_effects;
}

void Units::ReleaseEffectsIfNone(Unit unit) {
    if (!unit.State().m_effects || !unit.State().m_effects->HoldsNone()) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_EFFECTS);
    } else {
        delete unit.State().m_effects;
    }

    unit.State().m_effects = nullptr;
}

void Units::CreateOrDestroyObjectEffectManager(Unit unit) {
    int32_t displayId = Units::Mount(unit).m_displayId;

    if (!displayId) {
        displayId = unit.State().m_appearance->m_displayId;

        if (!displayId || unit.Fields().unitFieldNativedisplayid != unit.Fields().unitFieldDisplayid) {
            displayId = unit.Fields().unitFieldDisplayid;
        }
    }

    const CreatureDisplayRow* displayInfo = CreatureLooks::Stock(CreatureLooks::FindDisplay(displayId));
    int32_t packageId = displayInfo ? displayInfo->objectEffectPackageId : 0;

    if (unit->m_effectManager && unit->m_effectManager->m_packageId != packageId) {
        unit.State().m_animation.m_animEffectStates[0] = OBJECT_EFFECT_STATE_INVALID;
        unit.State().m_animation.m_animEffectStates[1] = OBJECT_EFFECT_STATE_INVALID;
        unit.State().m_animation.m_animEffectStates[2] = OBJECT_EFFECT_STATE_INVALID;
        delete unit->m_effectManager;
        unit->m_effectManager = nullptr;
    }

    if (!packageId || unit->m_effectManager) {
        return;
    }

    void* mem = SMemAlloc(sizeof(CObjectEffectManager), __FILE__, __LINE__, 0);
    unit->m_effectManager = mem ? new (mem) CObjectEffectManager() : nullptr;

    if (unit->m_effectManager->Init(displayInfo->objectEffectPackageId, unit.Object())) {
        unit.State().m_animation.m_animEffectStates[0] = OBJECT_EFFECT_STATE_INVALID;
        unit.State().m_animation.m_animEffectStates[1] = OBJECT_EFFECT_STATE_INVALID;
        unit.State().m_animation.m_animEffectStates[2] = OBJECT_EFFECT_STATE_INVALID;
        Units::UpdateObjectEffectMovementStates(unit);
    } else {
        delete unit->m_effectManager;
        unit->m_effectManager = nullptr;
    }
}

void Units::CreateProceduralEffect(Unit unit, const SpellRec* spell, const SpellVisualRec* visual, const SpellVisualKitRec* kit, int32_t expireTime, uint32_t flags, WOWGUID guid) {
    uint32_t spellId = spell ? spell->m_ID : 0;

    for (uint32_t i = 0; i < NUM_SPELL_VISUAL_CHAR_PROCS; i++) {
        float param0 = kit->m_charParamZero[i];
        float param1 = kit->m_charParamOne[i];
        float param2 = kit->m_charParamTwo[i];
        float param3 = kit->m_charParamThree[i];

        switch (kit->m_charProc[i]) {
            case SPELL_VISUAL_CHAR_PROC_CHAIN_LIGHTNING:
            case SPELL_VISUAL_CHAR_PROC_CHAIN_LIGHTNING_12: {
                void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                WOWGUID self = unit->m_obj->m_guid;
                effect->AddLightning(expireTime, spellId, kit, &self, flags & (CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND | CEffect::EFFECT_FLAGS::EFFECT_SOUND_ONLY | CEffect::EFFECT_FLAGS::EFFECT_DETACHED_SOUND));
                effect->Release();

                WOWGUID source = WOWGUID();
                Unit target = unit;
                const WOWGUID* targets;
                uint32_t count;

                if ((flags & CEffect::EFFECT_FLAGS::EFFECT_AURA_ANIMATION) && guid && guid != unit->m_obj->m_guid) {
                    target = Unit::Find(guid);

                    if (!target) {
                        break;
                    }

                    source = unit->m_obj->m_guid;
                    targets = &source;
                    count = 1;
                } else if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_CHAIN_SPELL_LOCATION) {
                    targets = nullptr;
                    count = 0;
                } else if (spellId == unit.Fields().unitChannelSpell && unit.Fields().unitFieldChannelObject && unit.State().m_spells.m_chainSpellTargets.Count() <= 1) {
                    targets = &unit.Fields().unitFieldChannelObject;
                    count = 1;
                } else {
                    if (!unit.State().m_spells.m_chainSpellTargets.Count()) {
                        unit.State().m_spells.m_chainSpellTargets.SetCount(0);
                        break;
                    }

                    targets = unit.State().m_spells.m_chainSpellTargets.m_data;
                    count = unit.State().m_spells.m_chainSpellTargets.Count();
                }

                const C3Vector* location = (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_CHAIN_SPELL_LOCATION) ? &unit.State().m_spells.m_chainSpellLocation : nullptr;
                SpellVisualsCreateChainLightning(target, effect, static_cast<int32_t>(param0), param2 != 0.0f, param3 != 0.0f, spellId, targets, count, effect->m_lightning, 12, location, unit.State().m_spells.m_lightningSequence);
                unit.State().m_spells.m_chainSpellTargets.SetCount(0);

                if ((unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_CHAIN_SPELL_LOCATION) && spell && visual && visual->m_impactAreaKit != kit->m_ID) {
                    SpellVisualKitRec* areaKit = g_spellVisualKitDB.GetRecord(visual->m_impactAreaKit);
                    C3Vector position = unit.State().m_spells.m_chainSpellLocation;

                    if (areaKit) {
                        PlaySpellVisuaKitData data(spell, areaKit, SPELL_VISUAL_KIT_AT_POSITION);
                        data.m_position = &position;
                        data.m_playAnim = FALSE;
                        data.m_lightningAttachment = unit.State().m_spells.m_lightningSequence;
                        unit->PlaySpellVisualKit(data);
                    }
                }

                unit.State().m_spells.m_lightningSequence += 2;
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_COLOR_TINT: {
                if (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_HARMFUL_VERTEX_COLORING) && SpellRec::IsHelpfulOrHarmful(spell) == SPELL_DISPOSITION_HARMFUL) {
                    break;
                }

                Units::ReleaseEffectsBySpell(unit, spellId);
                void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                effect->m_spellId = spellId;
                *reinterpret_cast<uint32_t*>(&effect->m_color) = static_cast<int32_t>(param0) | 0xFF000000;
                effect->LinkTo(&Units::MakeEffects(unit).m_procEffects);
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_ECLIPSE: {
                CImVector color;
                *reinterpret_cast<uint32_t*>(&color) = static_cast<uint32_t>(static_cast<int64_t>(param0)) | 0xFF000000;
                SpellVisualsHandleEclipse(color, param1, spell);
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_WEAPON_TRAIL: {
                unit.State().m_weapons.m_pendingWeaponTrailColor = (static_cast<int32_t>(param3) << 24) | static_cast<int32_t>(param0);
                unit.State().m_weapons.m_pendingWeaponTrailDuration = static_cast<int32_t>(param2);
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_FREEZE_ANIMATION: {
                void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                WOWGUID self = unit->m_obj->m_guid;
                effect->CreateProceduralEffectImpl(expireTime, param0, spellId, kit, &self, flags & (CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND | CEffect::EFFECT_FLAGS::EFFECT_SOUND_ONLY | CEffect::EFFECT_FLAGS::EFFECT_DETACHED_SOUND));
                effect->Release();
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_FLASH_COLOR: {
                if (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_HARMFUL_VERTEX_COLORING) && SpellRec::IsHelpfulOrHarmful(spell) == SPELL_DISPOSITION_HARMFUL) {
                    break;
                }

                uint32_t color = static_cast<int32_t>(param0) | 0xFF000000;
                int32_t duration = FloatToInt64(param2 * 1000.0f);
                int32_t delay = FloatToInt64(param1 * 1000.0f);

                // A flash that starts when the clock of the frames reads 0 is none.
                if (!FrameTime::s_curTimeMs) {
                    Units::ReleaseTint(unit);
                    break;
                }

                UnitTint& tint = Units::MakeTint(unit);
                tint.m_flashStartTime = FrameTime::s_curTimeMs;
                tint.m_flashColor = CImVector(static_cast<uint8_t>(color), static_cast<uint8_t>(color >> 8), static_cast<uint8_t>(color >> 16), static_cast<uint8_t>(color >> 24));
                tint.m_flashDelay = delay;
                tint.m_flashDuration = duration;
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_ALPHA: {
                Units::ReleaseAurasBySpell(unit, spellId);

                if (param0 >= 0.0f && param0 <= 1.0f) {
                    void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                    CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                    effect->m_spellId = spellId;
                    effect->m_alpha = param0;
                    effect->m_kitRec = kit;

                    if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::IGNORE_PARENT_EFFECTIVE_ALPHA) {
                        effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_IGNORE_PARENT_EFFECTIVE_ALPHA;
                    }

                    unit->m_fade->m_skipMountAlpha = (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::SKIP_MOUNT_ALPHA) != 0;
                    effect->m_fadeTime = FloatToInt64(param2 * 1000.0f);
                    effect->LinkTo(&Units::MakeEffects(unit).m_auraEffects);
                }

                Units::ApplyModelFade(unit);
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_PROCEDURAL_FADE: {
                uint8_t alpha = static_cast<uint8_t>(FloatToInt64(unit->GetBaseAlpha() * param0));
                int32_t endAlpha = FloatToInt64(param2);
                int32_t hold = FloatToInt64(param3);
                int32_t type = FloatToInt64(param1);
                Units::StartProceduralFade(unit, alpha, type, 500, hold, endAlpha);
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_MOUNT_TRANSITION: {
                if (Units::IsMounted(unit) || Units::Mount(unit).m_model) {
                    break;
                }

                void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                WOWGUID self = unit->m_obj->m_guid;
                effect->AddMountTransition(spellId, kit, &self);
                effect->m_flags |= flags & (CEffect::EFFECT_FLAGS::EFFECT_PRECAST | CEffect::EFFECT_FLAGS::EFFECT_SET_SPECIAL_IDLE);
                effect->Release();
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_ITEM_VISUAL: {
                void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                WOWGUID self = unit->m_obj->m_guid;
                effect->InitProceduralEffect(expireTime, static_cast<int32_t>(param1), spellId, kit, &self, flags);
                effect->Release();
                break;
            }

            default: {
                break;
            }
        }
    }
}

// Squared camera distances past which a footstep leaves no footprint (50 yards) or no
// liquid/terrain particles (25 yards).
static const float FOOTPRINT_MAX_DIST_SQ = 2500.0f;

static const float FOOTSTEP_PARTICLE_MAX_DIST_SQ = 625.0f;

void Units::FootstepAnimEventHit(Unit unit, const C3Vector* position, int32_t left) {
    if (unit.Fields().unitFieldPetnumber || (unit.State().m_movement->m_flags & MOVEMENTFLAG_HOVER) || (unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP) || unit->GetTransportGUID()) {
        return;
    }

    if ((unit->m_obj->m_type & TYPE_PLAYER) && (Player::From(unit).PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) {
        return;
    }

    const C3Vector& cameraPos = CGWorldFrame::GetActiveCamera()->m_position;
    float dx = position->x - cameraPos.x;
    float dy = position->y - cameraPos.y;
    float dz = position->z - cameraPos.z;
    float distanceSquared = dx * dx + (dy * dy + dz * dz);

    if (distanceSquared > FOOTPRINT_MAX_DIST_SQ) {
        return;
    }

    STORM_ASSERT(unit.State().m_appearance->m_modelData);

    if ((CWorld::enables & Enables::Enable_Footprints) && !(unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::NO_FOOTPRINT_TRAIL_TEXTURES)) {
        float size[2];
        size[0] = 0.0f;
        size[1] = 0.0f;
        int32_t textureId;
        Units::GetFootprintInfo(unit, &textureId, size);
        WOWGUID guid = unit->m_obj->m_guid;
        BOOL activePlayer = guid == ClntObjMgrGetActivePlayer();
        World::NewFootprint(textureId, size, position, unit->GetFacing(), left == 0, unit.State().m_steps.m_terrainTypeId, activePlayer);
    }

    const CreatureModelRow* stockModel = CreatureLooks::Stock(unit.State().m_appearance->m_displayInfo, unit.State().m_appearance->m_modelData);

    if (stockModel && stockModel->footstepShakeSize) {
        CGWorldFrame::GetActiveCamera()->AddShakeById(stockModel->footstepShakeSize, position);
    }

#if defined(WOWDECOMP_ASSERTIONS)
    if (distanceSquared <= FOOTSTEP_PARTICLE_MAX_DIST_SQ) {
        STORM_ASSERT(Units::s_showFootPrintParticles);
    }
#endif

    if (distanceSquared > FOOTSTEP_PARTICLE_MAX_DIST_SQ || (unit.State().m_movement->m_flags & MOVEMENTFLAG_BACKWARD) || (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::NO_FOOTPRINT_PARTICLES) || !Units::s_showFootPrintParticles->m_intValue) {
        return;
    }

    int32_t liquidType;
    float liquidHeight;
    int32_t liquidFlags;

    if (World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &liquidHeight, &liquidFlags)) {
        int32_t flag8;
        int32_t flag9;
        World::QueryObjectLiquidFlags(unit->m_worldObject, &flag8, &flag9);

        if (!flag9) {
            return;
        }

        float depth = liquidHeight - unit->GetPosition().z;

        if (unit.State().m_movement->m_collisionHeight * 0.5f <= depth) {
            return;
        }

        C3Vector splash;
        splash.x = position->x;
        splash.y = position->y;
        splash.z = depth + position->z;
        CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
        WOWGUID owner = unit->m_obj->m_guid;
        // The boolean selects water run (0) or water walk (1).
        effect->AddSpecialByPosition(!Units::IsRunning(unit), splash, &owner, (CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME | CEffect::EFFECT_FLAGS::EFFECT_SCALE_TO_TARGET), CGObject_C::EffectOnceHandler);
        effect->Release();
        return;
    }

    TerrainTypeRec* terrain = g_terrainTypeDB.GetRecord(unit.State().m_steps.m_terrainTypeId);

    if (!terrain) {
        return;
    }

    SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(Units::IsRunning(unit) ? terrain->m_FootstepSprayWalk : terrain->m_FootstepSprayRun);

    if (!effectName) {
        return;
    }

    C3Vector effectPosition = *position;

    if (unit->GetTransportGUID()) {
        C44Matrix transport;
        MovementGetTransportMtxX(WOWGUID{ unit->GetTransportGUID() }, &transport, unit->m_obj->m_guid, __FILE__, __LINE__);
        effectPosition *= transport.AffineInverse();
    }

    CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
    WOWGUID owner = unit->m_obj->m_guid;
    effect->InitFromUnit(effectPosition, OsGetAsyncTimeMs(), 0, nullptr, effectName, &owner, (CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME | CEffect::EFFECT_FLAGS::EFFECT_SCALE_TO_TARGET), CGObject_C::EffectOnceHandler, 0, nullptr, WOWGUID{ unit->GetTransportGUID() });
    effect->Release();
}

CVar* Units::s_showFootPrintParticles;
