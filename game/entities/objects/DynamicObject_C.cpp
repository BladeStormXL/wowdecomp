#include "game/entities/objects/DynamicObject_C.h"
#include "game/spells/NewerVisuals.h"
#include "engine/models/M2Model.h"
#include "engine/services/SysMessage.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/SpellEffectCameraShakesRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/spells/Spell_C.h"
#include "game/spells/SpellVisuals.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/camera/Camera.h"

static void AnimEventCallback(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param) {
    CGDynamicObject_C* object = static_cast<CGDynamicObject_C*>(ClntObjMgrObjectPtr(WOWGUID{ param }, TYPE_DYNAMICOBJECT, __FILE__, __LINE__));

    if (object) {
        object->HandleAnimEvent(eventId, data, position, time);
    }
}

static void AnimFinishedCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    if (interrupted) {
        return;
    }

    CGDynamicObject_C* object = static_cast<CGDynamicObject_C*>(ClntObjMgrObjectPtr(WOWGUID{ param }, TYPE_DYNAMICOBJECT, __FILE__, __LINE__));

    if (!object) {
        return;
    }

    if (object->m_stateFlags & CGDynamicObject_C::STATE_FLAGS::HAVE_HOLD_SEQUENCE) {
        object->GetObjectModel()->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_EFFECT_HOLD, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    } else {
        object->GetObjectModel()->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_EFFECT_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }
}

CGDynamicObject_C::CGDynamicObject_C(uint32_t time, const CClientObjCreate& create) : CGObject_C(time, create), m_passenger(create.move.status.transportGuid, create.move.status.transportPosition, this->m_obj->m_guid), m_scale(1.0f), m_blizzardVisual(nullptr) {
    this->m_stateFlags &= ~CGDynamicObject_C::STATE_FLAGS::STATE_BITS;
    this->m_passenger.SetRawFacing(create.move.status.transportFacing);
}

CGDynamicObject_C::~CGDynamicObject_C() {
    if (this->m_blizzardVisual) {
        SpellVisualsBlizzardStop(&this->m_blizzardVisual);
    }

    SI2::StopSound(&this->m_soundKit, 0, 3.0f, 1);
}

void CGDynamicObject_C::PostInit(uint32_t time, const CClientObjCreate& create, bool reenable) {
    this->m_passenger.PostInit(create.move.status.position);

    if (!this->GetTransportGUID()) {
        this->m_passenger.SetRawFacing(create.move.status.facing);
    }

    this->CGObject_C::PostInit(time, create, reenable);

    int32_t inTransit = Spell_C_IsSpellInTransit(this->m_dynamicObject->m_caster, this->m_dynamicObject->m_spellID, this->m_dynamicObject->m_castTime);
    this->m_stateFlags ^= (this->m_stateFlags ^ (inTransit * 2)) & CGDynamicObject_C::STATE_FLAGS::SPELL_IN_TRANSIT;

    if (this->GetObjectModel()) {
        this->GetObjectModel()->SetEventCallback(&AnimEventCallback, this->m_obj->m_guid.m_guid);
        this->GetObjectModel()->SetSequenceCallback(&AnimFinishedCallback, this->m_obj->m_guid.m_guid);

        if (this->m_stateFlags & CGDynamicObject_C::STATE_FLAGS::SPELL_IN_TRANSIT) {
            this->GetObjectModel()->SetEmittersEnabled(0);
            this->GetObjectModel()->SetRibbonsEnabled(0);
        }
    }

    this->ObjectVisKitProc();

    if (this->m_dynamicObject->m_bytes[0] != DYNAMIC_OBJECT_FARSIGHT_FOCUS || this->m_dynamicObject->m_caster != ClntObjMgrGetActivePlayer()) {
        return;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player && this->m_obj->m_guid.m_guid == player->GetFarSightGuid()) {
        player->SetFarSightFocus(this);
    }
}

uint64_t CGDynamicObject_C::GetTransportGUID() const {
    return this->m_passenger.GetTransportGUID().m_guid;
}

C44Matrix CGDynamicObject_C::GetMatrix() const {
    C44Matrix matrix;
    C3Vector position = this->GetRawPosition();
    matrix.d0 = position.x;
    matrix.d1 = position.y;
    matrix.d2 = position.z;
    matrix.RotateAroundZ(this->GetRawFacing());

    if (this->GetTransportGUID()) {
        CGObject_C* transport = ClntObjMgrObjectPtr(WOWGUID{ this->GetTransportGUID() }, TYPE_OBJECT, __FILE__, __LINE__);

        if (transport) {
            matrix *= transport->GetMatrix();
        }
    }

    return matrix;
}

C3Vector CGDynamicObject_C::GetRawPosition() const {
    return this->m_passenger.m_position;
}

void CGDynamicObject_C::ShouldRender(uint32_t flags, int32_t& render, int32_t& hidden) {
    CGObject_C::ShouldRender(flags, render, hidden);

    if (this->m_stateFlags & CGDynamicObject_C::STATE_FLAGS::SPELL_IN_TRANSIT) {
        hidden = 1;
    }
}

float CGDynamicObject_C::GetFacing() const {
    return this->m_passenger.GetFacing();
}

float CGDynamicObject_C::GetScale() const {
    return this->m_scale;
}

float CGDynamicObject_C::GetRawFacing() const {
    return this->m_passenger.GetRawFacing();
}

C3Vector CGDynamicObject_C::GetPosition() const {
    return this->m_passenger.GetPosition(this->m_passenger.m_position);
}

void CGDynamicObject_C::SetStorage(uint32_t* storage, uint32_t* saved) {
    this->CGObject_C::SetStorage(storage, saved);
    this->m_dynamicObject = reinterpret_cast<CGDynamicObjectData*>(storage + OBJECT_END);
    this->m_dynamicObjectMirror = saved + CGObject::TotalFieldsSaved();
}

void CGDynamicObject_C::Initialize() {
}

void CGDynamicObject_C::SetFrameOfReference(const C44Matrix* matrix) {
    CGObject_C::SetFrameOfReference(matrix);

    if (this->m_blizzardVisual) {
        SpellVisualsBlizzardSetFrameOfReference(this->m_blizzardVisual, matrix);
    }
}

void CGDynamicObject_C::Disable() {
    NewerVisuals::AreaEnd(this);
    CGObject_C::Disable();
    this->m_passenger.m_link.Unlink();

    if (this->m_blizzardVisual) {
        SpellVisualsBlizzardStop(&this->m_blizzardVisual);
    }

    SI2::StopSound(&this->m_soundKit, 0, 3.0f, 1);
}

void CGDynamicObject_C::Reenable() {
    CGObject_C::Reenable();
    int32_t inTransit = Spell_C_IsSpellInTransit(this->m_dynamicObject->m_caster, this->m_dynamicObject->m_spellID, this->m_dynamicObject->m_castTime);
    this->m_stateFlags ^= (this->m_stateFlags ^ (inTransit * 2)) & CGDynamicObject_C::STATE_FLAGS::SPELL_IN_TRANSIT;
}

static void DynamicObjectDecayHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    CGDynamicObject_C* object = reinterpret_cast<CGDynamicObject_C*>(static_cast<uintptr_t>(param));

    if (object) {
        ClntObjMgrUnlockObject(object->m_obj->m_guid, __FILE__, __LINE__);
    }
}

void CGDynamicObject_C::HandleOutOfRange(OUT_OF_RANGE_TYPE type) {
    if (type != OUT_OF_RANGE_DESTROYED) {
        return;
    }

    CM2Model* model = this->GetObjectModel();

    if (model && model->IsLoaded(0, 0) && model->HasSequence(ANIM_EFFECT_DECAY)) {
        ClntObjMgrLockObject(this->m_obj->m_guid);
        model->SetSequenceCallback(&DynamicObjectDecayHandler, reinterpret_cast<uintptr_t>(this));
        model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_EFFECT_DECAY, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }
}

SpellVisualEffectNameRec* CGDynamicObject_C::GetVisualEffectNameRec(const SpellRec* spell) const {
    if (!spell) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "NOSPELLIDFOUND|%d", this->m_dynamicObject->m_spellID);
        return nullptr;
    }

    const SpellVisualRec* visual = GetSpellVisual(spell);

    if (!visual) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "SPELLVISUALIDNOTFOUND|%d|%d", spell->m_spellVisualID[0], this->m_dynamicObject->m_spellID);
        return nullptr;
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_persistentAreaKit);

    if (!kit) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "SPELLVISUALKITIDNOTFOUND|%d", visual->m_persistentAreaKit);
        return nullptr;
    }

    SpellVisualEffectNameRec* effect = g_spellVisualEffectNameDB.GetRecord(kit->m_worldEffect);

    if (!effect) {
        effect = g_spellVisualEffectNameDB.GetRecord(kit->m_baseEffect);

        if (!effect) {
            SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "SPELLEFFECTIDNOTFOUND|%d", kit->m_worldEffect);
        }
    }

    return effect;
}

void CGDynamicObject_C::HandleAnimEvent(uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time) {
    SpellEffectCameraShakesRec* shakes = g_spellEffectCameraShakesDB.GetRecord(data);

    if (eventId == M2_EVENT_ID::PlaySoundKit_SND) {
        SI2::PlaySoundKit(data, position, nullptr, nullptr, 0, nullptr, 1, 0);
        return;
    }

    if (eventId == M2_EVENT_ID::CameraShake_SHK && shakes) {
        for (uint32_t i = 0; i < 3; i++) {
            CGWorldFrame::GetActiveCamera()->AddShakeById(shakes->m_CameraShake[i], position);
        }
    }
}

void CGDynamicObject_C::ModelLoaded(CM2Model* model) {
    CGObject_C::ModelLoaded(model);
    this->m_stateFlags ^= (this->GetObjectModel()->HasSequence(ANIM_EFFECT_HOLD) ^ this->m_stateFlags) & CGDynamicObject_C::STATE_FLAGS::HAVE_HOLD_SEQUENCE;
    SpellRec spell;
    g_spellDB.GetRecord(this->m_dynamicObject->m_spellID, &spell);
    SpellVisualEffectNameRec* effect = this->GetVisualEffectNameRec(&spell);

    if (spell.m_ID && (spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALWAYS_SHOW_GROUND_TEXTURE)) {
        model->m_runtimeFlags |= M2_FLAGS::M2_FORCE_PROJECTED_TEXTURES;
    }

    DYNAMIC_OBJECT_TYPE type = static_cast<DYNAMIC_OBJECT_TYPE>(this->m_dynamicObject->m_bytes[0]);

    if (type != DYNAMIC_OBJECT_FARSIGHT_FOCUS && type != DYNAMIC_OBJECT_AREA_SPELL) {
        CAaSphere sphere = this->GetObjectModel()->GetBoundingSphere();

        if (sphere.r > 0.001f) {
            this->m_scale = this->m_dynamicObject->m_radius / sphere.r;
        } else if (effect && effect->m_areaEffectSize > 0.0f) {
            this->m_scale = this->m_dynamicObject->m_radius / effect->m_areaEffectSize;
        }
    }

    if (effect && effect->m_scale > 0.0f) {
        this->m_scale = effect->m_scale * this->m_scale;
    }

    this->m_scaleModifier = this->m_scale * this->m_scaleModifier;

    if (effect) {
        this->DoFade(1.0f, 0);
    }

    if (this->GetObjectModel()->HasSequence(ANIM_BIRTH)) {
        this->GetObjectModel()->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_BIRTH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }
}

void CGDynamicObject_C::ObjectVisKitProc() {
    if (this->m_stateFlags & CGDynamicObject_C::STATE_FLAGS::SPELL_IN_TRANSIT) {
        return;
    }

    SpellRec spell;

    if (!g_spellDB.GetRecord(this->m_dynamicObject->m_spellID, &spell)) {
        return;
    }

    const SpellVisualRec* visual = GetSpellVisual(&spell);

    if (!visual) {
        NewerVisuals::AreaStart(this, &spell);
        return;
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_persistentAreaKit);

    if (!kit) {
        return;
    }

    for (uint32_t i = 0; i < NUM_SPELL_VISUAL_CHAR_PROCS; i++) {
        if (kit->m_charProc[i] == SPELL_VISUAL_CHAR_PROC_BLIZZARD) {
            uint8_t density = static_cast<uint8_t>(static_cast<int32_t>(kit->m_charParamZero[i]));
            C3Vector position = this->GetRawPosition();
            this->m_blizzardVisual = SpellVisualsBlizzardCreate(&position, this->m_dynamicObject->m_radius, this->m_dynamicObject->m_spellID, density, kit->m_charParamOne[i]);
            break;
        }
    }

    if (kit->m_soundID) {
        SI2::StopSound(&this->m_soundKit, 0, 3.0f, 1);
        C3Vector position = this->GetPosition();
        SE2SoundKitProperties properties;
        properties.ResetToDefaults();
        properties.m_fadeInTime = 2.0f;
        properties.m_loopMode = SE2_LOOP_MODE_LOOPING;
        SI2::PlaySoundKit(kit->m_soundID, &position, &this->m_soundKit, &properties, 0, nullptr, 1, 0);
    }
}

void CGDynamicObject_C::PostReenable() {
    this->ObjectVisKitProc();
    this->m_passenger.Reenable();
    CGObject_C::PostReenable();
}

int32_t CGDynamicObject_C::GetModelFileName(const char** name) const {
    SpellRec spell;

    if (!g_spellDB.GetRecord(this->m_dynamicObject->m_spellID, &spell)) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "NOSPELLIDFOUND|%d", this->m_dynamicObject->m_spellID);
        return 0;
    }

    // The models of a newer visual are effects (NewerVisuals::AreaStart): the object itself has none.
    if (NewerVisuals::Of(&spell)) {
        return 0;
    }

    SpellVisualEffectNameRec* effect = this->GetVisualEffectNameRec(&spell);

    if (!effect) {
        SysMsgPrintf(SYSMSG_FATAL, SYSMSG_FILTER_WORLD, "NOOBJECTFILENAME|%d|Dynamic", this->m_obj->m_entryID);
        return 0;
    }

    *name = effect->m_fileName;
    return *name != nullptr;
}

void CGDynamicObject_C::UpdateDisplay(uint32_t time) {
    if (!(this->m_stateFlags & CGDynamicObject_C::STATE_FLAGS::SPELL_IN_TRANSIT) || Spell_C_IsSpellInTransit(this->m_dynamicObject->m_caster, this->m_dynamicObject->m_spellID, this->m_dynamicObject->m_castTime)) {
        return;
    }

    this->m_stateFlags &= ~CGDynamicObject_C::STATE_FLAGS::SPELL_IN_TRANSIT;
    CM2Model* model = this->GetObjectModel();

    if (model) {
        model->SetEmittersEnabled(1);
        model->SetRibbonsEnabled(1);
        model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_BIRTH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }

    SpellRec spell;

    // An area of a newer visual has no model of its own, and starts here all the same.
    if (model || (g_spellDB.GetRecord(this->m_dynamicObject->m_spellID, &spell) && NewerVisuals::Of(&spell))) {
        this->ObjectVisKitProc();
    }
}
