#include "game/entities/objects/DynamicObjects.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/models/M2Model.h"
#include "engine/services/SysMessage.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/SpellEffectCameraShakesRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/ecs/Ecs.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitSound.h"
#include "game/spells/NewerVisuals.h"
#include "game/spells/SpellVisuals.h"
#include "game/spells/Spell_C.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/camera/Camera.h"

DynamicObject DynamicObject::Find(WOWGUID guid) {
    return DynamicObject::From(ClntObjMgrObjectPtr(guid, TYPE_DYNAMICOBJECT, __FILE__, __LINE__));
}

DynamicObject DynamicObject::From(CGObject_C* object) {
    return object && object->m_behaviour == &DynamicObjects::g_behaviour ? DynamicObject(object) : DynamicObject();
}

// What is only asked of the object.
static const CGDynamicObjectData& FieldsOf(const CGObject_C& object) {
    return static_cast<const DynamicObjectFields*>(object.m_obj)->m_dynamicObject;
}

static const DynamicObjectState& StateOf(const CGObject_C& object) {
    return static_cast<const DynamicObjectState&>(*object.m_state);
}

static void Play(CM2Model* model, uint32_t sequence) {
    model->SetBoneSequence(M2_KEY_BONE_NONE, sequence, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
}

// ---- What its model tells

static void AnimEventCallback(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param) {
    if (!DynamicObject::Find(WOWGUID{ param })) {
        return;
    }

    SpellEffectCameraShakesRec* shakes = g_spellEffectCameraShakesDB.GetRecord(data);

    if (eventId == M2_EVENT_ID::PlaySoundKit_SND) {
        SI2::PlaySoundKit(data, position, nullptr, nullptr, 0, nullptr, 1, 0);
        return;
    }

    if (eventId == M2_EVENT_ID::CameraShake_SHK && shakes) {
        for (int32_t shake : shakes->m_CameraShake) {
            CGWorldFrame::GetActiveCamera()->AddShakeById(shake, position);
        }
    }
}

static void AnimFinishedCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    if (interrupted) {
        return;
    }

    if (DynamicObject area = DynamicObject::Find(WOWGUID{ param })) {
        Play(area.Object()->GetObjectModel(), area.State().m_holds ? ANIM_EFFECT_HOLD : ANIM_EFFECT_STAND);
    }
}

// The area was destroyed and was kept until its model had played its end: it can go now.
static void DecayFinishedCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    ClntObjMgrUnlockObject(WOWGUID{ param }, __FILE__, __LINE__);
}

// ---- What its spell shows

static const SpellVisualEffectNameRec* FindEffect(const CGDynamicObjectData& fields, const SpellRec& spell) {
    const SpellVisualRec* visual = GetSpellVisual(&spell);

    if (!visual) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "SPELLVISUALIDNOTFOUND|%d|%d", spell.m_spellVisualID[0], fields.m_spellID);
        return nullptr;
    }

    const SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_persistentAreaKit);

    if (!kit) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "SPELLVISUALKITIDNOTFOUND|%d", visual->m_persistentAreaKit);
        return nullptr;
    }

    const SpellVisualEffectNameRec* effect = g_spellVisualEffectNameDB.GetRecord(kit->m_worldEffect);

    if (!effect) {
        effect = g_spellVisualEffectNameDB.GetRecord(kit->m_baseEffect);

        if (!effect) {
            SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "SPELLEFFECTIDNOTFOUND|%d", kit->m_worldEffect);
        }
    }

    return effect;
}

static bool IsInTransit(const CGDynamicObjectData& fields) {
    return Spell_C_IsSpellInTransit(fields.m_caster, fields.m_spellID, fields.m_castTime) != 0;
}

static void StopVisual(DynamicObjectState& state) {
    if (state.m_blizzard) {
        SpellVisualsBlizzardStop(&state.m_blizzard);
    }

    SI2::StopSound(&state.m_sound, 0, 3.0f, 1);
}

// Starts what falls on the area and its sound; for a newer visual, all it shows.
static void StartVisual(DynamicObject area) {
    CGObject_C* object = area.Object();
    DynamicObjectState& state = area.State();
    const CGDynamicObjectData& fields = area.Fields();
    SpellRec spell;

    if (state.m_inTransit || !g_spellDB.GetRecord(fields.m_spellID, &spell)) {
        return;
    }

    const SpellVisualRec* visual = GetSpellVisual(&spell);

    if (!visual) {
        NewerVisuals::AreaStart(object, &spell);
        return;
    }

    const SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_persistentAreaKit);

    if (!kit) {
        return;
    }

    for (uint32_t i = 0; i < NUM_SPELL_VISUAL_CHAR_PROCS; i++) {
        if (kit->m_charProc[i] == SPELL_VISUAL_CHAR_PROC_BLIZZARD) {
            uint8_t density = static_cast<uint8_t>(static_cast<int32_t>(kit->m_charParamZero[i]));
            C3Vector position = object->GetRawPosition();
            state.m_blizzard = SpellVisualsBlizzardCreate(&position, fields.m_radius, fields.m_spellID, density, kit->m_charParamOne[i]);
            break;
        }
    }

    if (kit->m_soundID) {
        SI2::StopSound(&state.m_sound, 0, 3.0f, 1);
        C3Vector position = object->GetPosition();
        SE2SoundKitProperties properties;
        properties.ResetToDefaults();
        properties.m_fadeInTime = 2.0f;
        properties.m_loopMode = SE2_LOOP_MODE_LOOPING;
        SI2::PlaySoundKit(kit->m_soundID, &position, &state.m_sound, &properties, 0, nullptr, 1, 0);
    }
}

// ---- Its life

void DynamicObjects::Born(CGObject_C* object, const CClientObjCreate& create) {
    const auto& status = create.move.status;
    DynamicObjectState* state = new DynamicObjectState(status.transportGuid, status.transportPosition, object->m_obj->m_guid);
    state->m_place.SetRawFacing(status.transportFacing);
    AttachObjectBox(*object, Ecs::BOX_DYNAMIC_OBJECT, state);
    object->m_state = state;
    object->m_place = &state->m_place;
    object->m_behaviour = &g_behaviour;
}

void DynamicObjects::Dying(DynamicObject area) {
    CGObject_C* object = area.Object();
    DynamicObjectState* state = &area.State();
    StopVisual(*state);
    state->m_place.m_link.Unlink();

    // From here on the object is a dynamic one for nobody, and it is nowhere.
    object->m_behaviour = &g_commonBehaviour;
    object->m_state = nullptr;
    object->m_place = nullptr;

    // The entity frees the box once the destructor of the object is done. An object without entity has none: it goes now.
    if (!object->m_entity) {
        delete state;
    }
}

void DynamicObjects::PostInit(DynamicObject area, uint32_t time, const CClientObjCreate& create, bool reenable) {
    CGObject_C* object = area.Object();
    DynamicObjectState& state = area.State();
    const CGDynamicObjectData& fields = area.Fields();
    state.m_place.PostInit(create.move.status.position);

    if (!state.m_place.GetTransportGUID()) {
        state.m_place.SetRawFacing(create.move.status.facing);
    }

    object->PostInit(time, create, reenable);
    state.m_inTransit = IsInTransit(fields);

    if (CM2Model* model = object->GetObjectModel()) {
        model->SetEventCallback(&AnimEventCallback, area.Guid().m_guid);
        model->SetSequenceCallback(&AnimFinishedCallback, area.Guid().m_guid);

        if (state.m_inTransit) {
            model->SetEmittersEnabled(0);
            model->SetRibbonsEnabled(0);
        }
    }

    StartVisual(area);

    if (fields.m_bytes[0] != DYNAMIC_OBJECT_FARSIGHT_FOCUS || fields.m_caster != ClntObjMgrGetActivePlayer()) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player && area.Guid().m_guid == Players::GetFarSightGuid(player)) {
        Players::SetFarSightFocus(player, object);
    }
}

static void Disable(CGObject_C& object) {
    NewerVisuals::AreaEnd(&object);
    ObjectBase::Disable(object);
    DynamicObjectState& state = DynamicObject::From(&object).State();
    state.m_place.m_link.Unlink();
    StopVisual(state);
}

static void Reenable(CGObject_C& object) {
    ObjectBase::Reenable(object);
    DynamicObject::From(&object).State().m_inTransit = IsInTransit(FieldsOf(object));
}

static void PostReenable(CGObject_C& object) {
    StartVisual(DynamicObject::From(&object));
    object.m_place->Reenable();
    ObjectBase::PostReenable(object);
}

static void HandleOutOfRange(CGObject_C& object, OUT_OF_RANGE_TYPE type) {
    if (type != OUT_OF_RANGE_DESTROYED) {
        return;
    }

    CM2Model* model = object.GetObjectModel();

    if (model && model->IsLoaded(0, 0) && model->HasSequence(ANIM_EFFECT_DECAY)) {
        ClntObjMgrLockObject(object.m_obj->m_guid);
        model->SetSequenceCallback(&DecayFinishedCallback, object.m_obj->m_guid.m_guid);
        Play(model, ANIM_EFFECT_DECAY);
    }
}

// ---- How it shows

void DynamicObjects::UpdateDisplay(DynamicObject area) {
    DynamicObjectState& state = area.State();

    if (!state.m_inTransit || IsInTransit(area.Fields())) {
        return;
    }

    state.m_inTransit = false;
    CM2Model* model = area.Object()->GetObjectModel();

    if (model) {
        model->SetEmittersEnabled(1);
        model->SetRibbonsEnabled(1);
        Play(model, ANIM_BIRTH);
    }

    SpellRec spell;

    // An area of a newer visual has no model of its own, and starts here all the same.
    if (model || (g_spellDB.GetRecord(area.Fields().m_spellID, &spell) && NewerVisuals::Of(&spell))) {
        StartVisual(area);
    }
}

static C44Matrix GetMatrix(const CGObject_C& object) {
    C44Matrix matrix;
    C3Vector position = object.GetRawPosition();
    matrix.d0 = position.x;
    matrix.d1 = position.y;
    matrix.d2 = position.z;
    matrix.RotateAroundZ(object.GetRawFacing());

    if (object.GetTransportGUID()) {
        CGObject_C* transport = ClntObjMgrObjectPtr(WOWGUID{ object.GetTransportGUID() }, TYPE_OBJECT, __FILE__, __LINE__);

        if (transport) {
            matrix *= transport->GetMatrix();
        }
    }

    return matrix;
}

static float GetScale(const CGObject_C& object) {
    return StateOf(object).m_scale;
}

static void SetFrameOfReference(CGObject_C& object, const C44Matrix* matrix) {
    ObjectBase::SetFrameOfReference(object, matrix);

    if (BlizzardObject* blizzard = StateOf(object).m_blizzard) {
        SpellVisualsBlizzardSetFrameOfReference(blizzard, matrix);
    }
}

static void ShouldRender(CGObject_C& object, uint32_t flags, int32_t& render, int32_t& hidden) {
    ObjectBase::ShouldRender(object, flags, render, hidden);

    if (StateOf(object).m_inTransit) {
        hidden = 1;
    }
}

static int32_t GetModelFileName(const CGObject_C& object, const char** name) {
    const CGDynamicObjectData& fields = FieldsOf(object);
    SpellRec spell;

    if (!g_spellDB.GetRecord(fields.m_spellID, &spell)) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "NOSPELLIDFOUND|%d", fields.m_spellID);
        return 0;
    }

    // The models of a newer visual are effects (NewerVisuals::AreaStart): the object itself has none.
    if (NewerVisuals::Of(&spell)) {
        return 0;
    }

    const SpellVisualEffectNameRec* effect = FindEffect(fields, spell);

    if (!effect) {
        SysMsgPrintf(SYSMSG_FATAL, SYSMSG_FILTER_WORLD, "NOOBJECTFILENAME|%d|Dynamic", object.m_obj->m_entryID);
        return 0;
    }

    *name = effect->m_fileName;
    return *name != nullptr;
}

static void ModelLoaded(CGObject_C& object, CM2Model* loaded) {
    ObjectBase::ModelLoaded(object, loaded);
    DynamicObjectState& state = DynamicObject::From(&object).State();
    const CGDynamicObjectData& fields = FieldsOf(object);
    CM2Model* model = object.GetObjectModel();
    state.m_holds = model->HasSequence(ANIM_EFFECT_HOLD) != 0;
    SpellRec spell;
    g_spellDB.GetRecord(fields.m_spellID, &spell);
    const SpellVisualEffectNameRec* effect = FindEffect(fields, spell);

    if (spell.m_ID && (spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALWAYS_SHOW_GROUND_TEXTURE)) {
        loaded->m_runtimeFlags |= M2_FLAGS::M2_FORCE_PROJECTED_TEXTURES;
    }

    if (fields.m_bytes[0] != DYNAMIC_OBJECT_FARSIGHT_FOCUS && fields.m_bytes[0] != DYNAMIC_OBJECT_AREA_SPELL) {
        CAaSphere sphere = model->GetBoundingSphere();

        if (sphere.r > 0.001f) {
            state.m_scale = fields.m_radius / sphere.r;
        } else if (effect && effect->m_areaEffectSize > 0.0f) {
            state.m_scale = fields.m_radius / effect->m_areaEffectSize;
        }
    }

    if (effect && effect->m_scale > 0.0f) {
        state.m_scale = effect->m_scale * state.m_scale;
    }

    object.m_scaleModifier = state.m_scale * object.m_scaleModifier;

    if (effect) {
        object.DoFade(1.0f, 0);
    }

    if (model->HasSequence(ANIM_BIRTH)) {
        Play(model, ANIM_BIRTH);
    }
}

constinit const ObjectBehaviour DynamicObjects::g_behaviour = {
    .m_disable = &Disable,
    .m_reenable = &Reenable,
    .m_postReenable = &PostReenable,
    .m_handleOutOfRange = &HandleOutOfRange,
    .m_getScale = &GetScale,
    .m_getMatrix = &GetMatrix,
    .m_setFrameOfReference = &SetFrameOfReference,
    .m_getModelFileName = &GetModelFileName,
    .m_modelLoaded = &ModelLoaded,
    .m_shouldRender = &ShouldRender,
};
