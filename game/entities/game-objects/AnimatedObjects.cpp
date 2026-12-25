#include "engine/math/cmath.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/data/ModelData.h"
#include "game/entities/game-objects/GameObjectTypes.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/world/time/FrameTime.h"
#include <algorithm>
#include <array>

// The animation of the model for each of ANIMSTATE_*.
static constexpr std::array<uint32_t, NUM_GAMEOBJ_ANIMSTATES> s_animations = {
    ANIM_GAMEOBJ_SPAWN,
    ANIM_GAMEOBJ_CLOSED,
    ANIM_GAMEOBJ_OPEN,
    ANIM_GAMEOBJ_OPENED,
    ANIM_GAMEOBJ_CLOSE,
    ANIM_GAMEOBJ_DESTROY,
    ANIM_GAMEOBJ_DESTROYED,
    ANIM_GAMEOBJ_REBUILD,
    ANIM_GAMEOBJ_CUSTOM0,
    ANIM_GAMEOBJ_CUSTOM1,
    ANIM_GAMEOBJ_CUSTOM2,
    ANIM_GAMEOBJ_CUSTOM3,
    ANIM_GAMEOBJ_DESPAWN,
};

// What the field of the progress holds when the animation is over.
static constexpr uint16_t PROGRESS_DONE = 0xFFFF;

static void SetProgress(GameObject object, float progress) {
    object.Fields().m_pathProgress = static_cast<int32_t>(progress * 65535.0f);
}

// On the way from one state to another.
static bool IsChanging(int32_t state) {
    return state == ANIMSTATE_OPENING || state == ANIMSTATE_CLOSING || state == ANIMSTATE_DESTROYING || state == ANIMSTATE_REBUILDING;
}

// It stays: nobody waits for its end.
static bool IsLasting(int32_t state) {
    return state == ANIMSTATE_OPEN || state == ANIMSTATE_CLOSED || state == ANIMSTATE_DESTROYED;
}

static bool IsOpposite(int32_t from, int32_t to) {
    return (from == ANIMSTATE_OPENING && to == ANIMSTATE_CLOSING) || (from == ANIMSTATE_CLOSING && to == ANIMSTATE_OPENING) || (from == ANIMSTATE_DESTROYING && to == ANIMSTATE_REBUILDING) || (from == ANIMSTATE_REBUILDING && to == ANIMSTATE_DESTROYING);
}

static void StopSound(GameObject object) {
    SI2::StopSound(&object.Own<AnimatedState>().m_sound, 0, -1.0f, 1);
}

// The animation stands still while the server says so. 0: it runs.
static void HoldAnimation(CM2Model* model, bool hold) {
    uint32_t time = model->m_scene->m_time;
    model->m_lastAnimTime = hold ? std::max(time, 1u) : 0;
}

static void PlaySequence(GameObject object, CM2Model* model) {
    AnimatedState& own = object.Own<AnimatedState>();
    CGObject_C* self = object.Object();

    // The server gave a state that shows nothing.
    if (own.m_animState == ANIMSTATE_NONE) {
        return;
    }

    float speed = 1.0f;
    uint32_t sequence = s_animations[own.m_animState];

    if (model->IsLoaded(0, 0) && !model->HasSequence(sequence)) {
        switch (sequence) {
            case ANIM_GAMEOBJ_CLOSE:
                if (!model->HasSequence(ANIM_GAMEOBJ_OPEN)) {
                    sequence = ANIM_GAMEOBJ_CLOSED;
                }

                break;

            case ANIM_GAMEOBJ_CLOSED:
                if (!model->HasSequence(ANIM_GAMEOBJ_CLOSE)) {
                    if (!model->HasSequence(ANIM_GAMEOBJ_OPEN)) {
                        sequence = ANIM_GAMEOBJ_STAND;
                        goto effects;
                    }

                    sequence = ANIM_GAMEOBJ_OPEN;
                    speed = 0.0f;
                }

                break;

            case ANIM_GAMEOBJ_OPEN:
                if (!model->HasSequence(ANIM_GAMEOBJ_CLOSE)) {
                    sequence = model->HasSequence(ANIM_GAMEOBJ_DESTROY) ? ANIM_GAMEOBJ_DESTROY : ANIM_GAMEOBJ_OPENED;
                }

                break;

            case ANIM_GAMEOBJ_OPENED:
                if (!model->HasSequence(ANIM_GAMEOBJ_OPEN)) {
                    if (model->HasSequence(ANIM_GAMEOBJ_CLOSE)) {
                        sequence = ANIM_GAMEOBJ_CLOSE;
                        speed = 0.0f;
                    } else {
                        sequence = ANIM_GAMEOBJ_DESTROYED;
                    }
                }

                break;
        }

        if (sequence == model->GetBoneSequenceId(M2_KEY_BONE_NONE)) {
            return;
        }
    }

effects:
    if (self->m_effectManager) {
        uint32_t current = model->GetBoneSequenceId(M2_KEY_BONE_NONE);

        if (current != sequence) {
            OBJECT_EFFECT_STATE exitState = FindObjectEffectStateFromAnimID(current, 0);

            if (exitState) {
                self->m_effectManager->ExitState(exitState, 1);
            }

            OBJECT_EFFECT_STATE enterState = FindObjectEffectStateFromAnimID(sequence, 0);

            if (enterState) {
                self->m_effectManager->EnterState(enterState, 1, 0);
            }
        }
    }

    M2SequenceInfo info;
    info.m_radius = 0.0f;
    model->GetSequenceInfo(sequence, 0, info);

    int32_t startTime = 0;
    bool hold = false;

    if (IsChanging(own.m_animState)) {
        hold = (object.Fields().m_flags & CGGameObjectData::FLAG_KEEP_ANIMATION_TIME) != 0;
        uint16_t progress = object.Fields().m_pathProgress;

        if (progress != PROGRESS_DONE) {
            startTime = CMath::fint_(static_cast<float>(progress) * 1.5259022e-05f * static_cast<float>(info.m_duration));
            SetProgress(object, 1.0f);
        }
    }

    model->SetBoneSequence(M2_KEY_BONE_NONE, sequence, M2_RANDOM_VARIATION, startTime, speed, own.m_animState != ANIMSTATE_SPAWN, 1);

    HoldAnimation(model, hold);

    // An object that goes stays until such an animation is over.
    if (!IsLasting(own.m_animState)) {
        ClntObjMgrLockObject(object.Guid());
    }

    own.m_pendingAnimState = own.m_animState;

    if (speed > 0.0f) {
        own.m_nextAnimTime = FrameTime::s_curTimeMs + static_cast<uint32_t>(static_cast<float>(info.m_duration - startTime) / speed);
    } else {
        own.m_nextAnimTime = FrameTime::s_curTimeMs;
    }
}

// The state it shows and how far its change is, both from its fields.
static int32_t GetShownState(GameObject object) {
    bool done = object.Fields().m_pathProgress == PROGRESS_DONE;

    switch (object.State().m_displayState) {
        case GAMEOBJECT_DISPLAY_STATE_OPEN:
            return done ? ANIMSTATE_OPEN : ANIMSTATE_OPENING;
        case GAMEOBJECT_DISPLAY_STATE_CLOSED:
            return done ? ANIMSTATE_CLOSED : ANIMSTATE_CLOSING;
        case GAMEOBJECT_DISPLAY_STATE_DESTROYED:
            return done ? ANIMSTATE_DESTROYED : ANIMSTATE_DESTROYING;
        default:
            return ANIMSTATE_NONE;
    }
}

static void ForgetAnimation(GameObject object) {
    AnimatedState& own = object.Own<AnimatedState>();
    own.m_animState = ANIMSTATE_NONE;
    own.m_pendingAnimState = ANIMSTATE_NONE;
    own.m_nextAnimTime = -1;
}

// ---- Its life

void Animated::Born(GameObject object) {
    object.State().m_own.emplace<AnimatedState>();
    // What a type adds to a change, as a door does, is for the changes: not for the state it is born in.
    UpdateAnimState(object, GetShownState(object));
}

void Animated::Dying(GameObject object) {
    StopSound(object);
}

void Animated::PostInit(GameObject object, bool reenable) {
    if (reenable) {
        PlayAnimOrWait(object, ANIMSTATE_SPAWN);
    }
}

void Animated::Disable(GameObject object) {
    StopSound(object);
}

void Animated::ShowState(GameObject object) {
    ForgetAnimation(object);
    object.Type().m_updateAnimState(object, GetShownState(object));
}

void Animated::PostReenable(GameObject object) {
    CM2Model* model = object.Object()->m_worldModel;

    if (model && model->IsLoaded(0, 0)) {
        ShowState(object);
    }
}

bool Animated::ShouldFadeIn(GameObject object) {
    return object.Own<AnimatedState>().m_animState != ANIMSTATE_SPAWN;
}

void Animated::UpdateDisplay(GameObject object, uint32_t now) {
    C3Vector position = object.Type().m_getPosition(object);
    SI2::Set3DPosition(&object.Own<AnimatedState>().m_sound, &position);
}

// ---- What the server says

void Animated::OnUpdateFlags(GameObject object, uint32_t changed) {
    CM2Model* model = object.Object()->m_worldModel;

    if (!(changed & CGGameObjectData::FLAG_KEEP_ANIMATION_TIME) || !model || !model->IsLoaded(0, 0)) {
        return;
    }

    if (IsChanging(object.Own<AnimatedState>().m_animState)) {
        HoldAnimation(model, object.Fields().m_flags & CGGameObjectData::FLAG_KEEP_ANIMATION_TIME);
    }
}

void Animated::OnUpdateAnimProgress(GameObject object) {
    CGObject_C* self = object.Object();

    if (!(self->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_REENABLE_PENDING) && self->IsObjectModelLoaded() && self->m_worldModel) {
        PlaySequence(object, self->m_worldModel);
    }
}

void Animated::UpdateState(GameObject object, int32_t oldState, int32_t newState) {
    if (object.Object()->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_REENABLE_PENDING) {
        return;
    }

    StopSound(object);
    bool done = object.Fields().m_pathProgress == PROGRESS_DONE;
    // To open and to break take their time from closed, or when the server says they are not over.
    bool changes = oldState == GAMEOBJECT_DISPLAY_STATE_CLOSED || !done;
    int32_t state;

    switch (newState) {
        case GAMEOBJECT_DISPLAY_STATE_OPEN:
            state = changes ? ANIMSTATE_OPENING : ANIMSTATE_OPEN;
            break;

        case GAMEOBJECT_DISPLAY_STATE_CLOSED:
            if (!done || oldState == GAMEOBJECT_DISPLAY_STATE_OPEN) {
                state = ANIMSTATE_CLOSING;
            } else {
                state = oldState == GAMEOBJECT_DISPLAY_STATE_DESTROYED ? ANIMSTATE_REBUILDING : ANIMSTATE_CLOSED;
            }

            break;

        case GAMEOBJECT_DISPLAY_STATE_DESTROYED:
            state = changes ? ANIMSTATE_DESTROYING : ANIMSTATE_DESTROYED;
            break;

        default:
            return;
    }

    object.Type().m_updateAnimState(object, state);
}

// ---- Its animations

int32_t Animated::Animate(GameObject object, float elapsed) {
    CGObject_C* self = object.Object();

    if (self->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLE_PENDING) {
        CM2Model* model = self->m_worldModel;
        int32_t nextAnimTime = object.Own<AnimatedState>().m_nextAnimTime;

        if (model && model->IsLoaded(0, 0) && !model->m_animatePrev) {
            if (model->m_lastAnimTime || (nextAnimTime != -1 && static_cast<int32_t>(FrameTime::s_curTimeMs - nextAnimTime) >= 0)) {
                return object.Type().m_handleAnimInterrupted(object);
            }
        }
    }

    return 1;
}

void Animated::PlayAnim(GameObject object, uint32_t anim) {
    if (anim >= s_animations.size() || !object.Object()->m_worldModel->HasSequence(s_animations[anim])) {
        return;
    }

    object.Type().m_updateAnimState(object, anim);

    if (anim == ANIMSTATE_SPAWN) {
        object.Object()->DoFade(object.Object()->GetBaseAlpha(), 0);
    }
}

void Animated::UpdateAnimState(GameObject object, uint32_t newState) {
    AnimatedState& own = object.Own<AnimatedState>();

    if (static_cast<int32_t>(newState) == own.m_animState) {
        return;
    }

    STORM_ASSERT(newState < s_animations.size());

    CM2Model* model = nullptr;

    if (object.Object()->IsObjectModelLoaded()) {
        model = object.Object()->m_worldModel;

        if (model && object.Fields().m_pathProgress == PROGRESS_DONE) {
            int32_t current = own.m_animState;

            // It turns back: what is left to do is what was done.
            if (IsOpposite(current, newState)) {
                M2BoneSequenceInfo info;
                model->GetBoneSequenceInfo(M2_KEY_BONE_NONE, info);

                if (static_cast<int32_t>(info.m_endTime - info.m_startTime) > 0) {
                    uint32_t elapsed = model->m_scene->m_time - info.m_startTime;
                    float progress = static_cast<float>(elapsed) / static_cast<float>(info.m_endTime - info.m_startTime);

                    if (progress <= 1.0f) {
                        SetProgress(object, 1.0f - progress);
                    }
                }
            }
        }
    }

    own.m_animState = newState;

    if (model) {
        PlaySequence(object, model);
    }
}

void Animated::ShowOpening(GameObject object) {
    CM2Model* model = object.Object()->m_worldModel;

    if (!model || !model->IsLoaded(0, 0)) {
        return;
    }

    uint32_t anim = s_animations[ANIMSTATE_OPENING];

    if (!model->HasSequence(anim)) {
        M2SequenceInfo info;
        info.Clear();
        model->GetSequenceInfo(anim, 0, info);
        anim = info.m_animId;
    }

    if (model->GetBoneSequenceId(M2_KEY_BONE_NONE) != anim) {
        object.Type().m_updateAnimState(object, ANIMSTATE_OPENING);
    }
}

void Animated::HandleAnimEvent(GameObject object, uint32_t eventId, uint32_t data, const C3Vector& position) {
    ProcessAnimEvent(eventId, object.Fields().m_displayID, data, position, &object.Own<AnimatedState>().m_sound);
}

bool Animated::HandleAnimInterrupted(GameObject object) {
    int32_t& pending = object.Own<AnimatedState>().m_pendingAnimState;

    if (pending == ANIMSTATE_NONE || IsLasting(pending)) {
        pending = ANIMSTATE_NONE;
        return true;
    }

    ClntObjMgrUnlockObject(object.Guid(), __FILE__, __LINE__);
    return false;
}

void Animated::HandleAnimFinished(GameObject object) {
    AnimatedState& own = object.Own<AnimatedState>();
    int32_t state = own.m_animState;
    int32_t pending = own.m_pendingAnimState;
    own.m_pendingAnimState = ANIMSTATE_NONE;

    switch (state) {
        case ANIMSTATE_SPAWN:
        case ANIMSTATE_CUSTOM0:
        case ANIMSTATE_CUSTOM1:
        case ANIMSTATE_CUSTOM2:
        case ANIMSTATE_CUSTOM3:
            if (!(object.Object()->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLE_PENDING)) {
                object.Type().m_updateState(object, object.State().m_displayState, object.State().m_displayState);
            }

            break;

        case ANIMSTATE_CLOSED:
        case ANIMSTATE_OPEN:
        case ANIMSTATE_DESTROYED:
            PlaySequence(object, object.Object()->m_worldModel);
            break;

        case ANIMSTATE_OPENING:
            object.Type().m_updateAnimState(object, ANIMSTATE_OPEN);
            break;

        case ANIMSTATE_CLOSING:
        case ANIMSTATE_REBUILDING:
            object.Type().m_updateAnimState(object, ANIMSTATE_CLOSED);
            break;

        case ANIMSTATE_DESTROYING:
            object.Type().m_updateAnimState(object, ANIMSTATE_DESTROYED);
            break;
    }

    if (pending != ANIMSTATE_NONE && !IsLasting(pending)) {
        ClntObjMgrUnlockObject(object.Guid(), __FILE__, __LINE__);
    }
}
