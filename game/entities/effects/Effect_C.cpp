#include "engine/platform/TimeManager.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/entities/effects/Effect_C.h"
#include "game/data/tables/SpellVisualRows.h"
#include "game/entities/objects/Types.h"
#include <bit>
#include <cstring>
#include <cmath>
#include "engine/storm/storm.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/graphics/particles/ParticleSystem2.h"
#include "game/data/db/DBClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/world/World.h"
#include "game/entities/units/Unit_C.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "engine/console/ConsoleVar.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/SpellVisuals.h"
#include "game/ui/framework/GameUI.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/world/time/FrameTime.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/CAaBox.h"
#include "game/entities/movement/Movement_C.h"
#include "game/world/map/CMap.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/SpellVisualKitModelAttachRec.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/data/records/SpellRec.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxVertexPC.h"
#include "engine/graphics/device/Gx.h"
#include "engine/models/M2Light.h"
#include "game/data/records/CreatureDisplayInfoRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/cache/CreatureStats.h"

static const char* s_specialUnitEffectNames[] = {
    "HARDCODED Footstep Water Run Spray",
    "HARDCODED Footstep Water Walk Spray",
    "HARDCODED Breath Underwater",
    "HARDCODED Breath Cold",
    "HARDCODED Loot Art",
    "HARDCODED Unit Level Up",
    "HARDCODED Mount Poof",
    "HARDCODED Inebriated Bubbles",
    "HARDCODED Meeting Stone Join",
    "HARDCODED Reputation",
    "HARDCODED Resist Spell",
    "HARDCODED Achievement Base",
};

static CEffect* s_orphanedEffects;

static CEffect* s_destroyedEffects;

static int32_t s_specialUnitEffectIDs[sizeof(s_specialUnitEffectNames) / sizeof(s_specialUnitEffectNames[0])];

static int32_t BuildSpecialUnitEffectTable() {
    memset(s_specialUnitEffectIDs, 0, sizeof(s_specialUnitEffectIDs));

    for (int32_t i = 0; i < g_spellVisualEffectNameDB.GetNumRecords(); i++) {
        SpellVisualEffectNameRec* rec = g_spellVisualEffectNameDB.GetRecordByIndex(i);

        for (uint32_t effect = 0; effect < sizeof(s_specialUnitEffectNames) / sizeof(s_specialUnitEffectNames[0]); effect++) {
            if (!SStrCmp(s_specialUnitEffectNames[effect], rec->m_name, STORM_MAX_STR)) {
                s_specialUnitEffectIDs[effect] = rec->m_ID;
                break;
            }
        }
    }

    return 1;
}

int32_t SpecialUnitEffectsInitialize() {
    return BuildSpecialUnitEffectTable();
}

void CEffect::Destroy() {
    while (s_destroyedEffects) {
        CEffect* effect = s_destroyedEffects;

        effect->Release();
    }

    while (s_orphanedEffects) {
        CEffect* effect = s_orphanedEffects;

        effect->Release();
    }
}

void CEffect::UnLinkSelf() {
    if (this->m_prevLink) {
        *this->m_prevLink = this->m_next;
    }

    if (this->m_next) {
        this->m_next->m_prevLink = this->m_prevLink;
    }

    this->m_prevLink = nullptr;
    this->m_next = nullptr;
}

const SpellVisualEffectNameRec* GetSpecialSpellVisualEffectNameRec(int32_t effect) {
    return g_spellVisualEffectNameDB.GetRecord(s_specialUnitEffectIDs[effect]);
}

void CEffect::SetEmissionRateIgnoresDistance(BOOL ignore) {
    if (!this->m_model || !this->m_model->IsLoaded(0, 0)) {
        return;
    }

    for (uint32_t i = 0; ; i++) {
        CM2Model* model = this->m_model;

        model->EnsureInitialized();

        if (i >= model->GetParticleEmitterCount()) {
            break;
        }

        CParticleEmitter2* emitter = this->m_model->GetParticleEmitter(i);

        if (ignore) {
            emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::IGNORE_DISTANCE;
        } else {
            emitter->m_flags &= ~CParticleEmitter2::RUNTIME_FLAGS::IGNORE_DISTANCE;
        }
    }
}

void CEffect::LinkTo(CEffect** head) {
    if (this->m_prevLink) {
        *this->m_prevLink = this->m_next;
    }

    if (this->m_next) {
        this->m_next->m_prevLink = this->m_prevLink;
    }

    this->m_next = nullptr;
    this->m_prevLink = head;
    this->m_next = *head;
    *head = this;

    if (this->m_next) {
        this->m_next->m_prevLink = &this->m_next;
    }
}

void CEffect::DetachFromParent() {
    if (this->m_model && this->m_model->m_attachParent) {
        this->m_model->DetachFromParent();
    }
}

void CEffect::SetEnabled(BOOL enabled) {
    if (!this->m_model) {
        return;
    }

    this->m_model->SetBaseAlpha(enabled ? 1.0f : 0.0f);
    this->m_model->SetEmittersEnabled(enabled);
    this->m_model->SetRibbonsEnabled(enabled);
}

void CEffect::InitLightningEndpoint() {
    STORM_ASSERT(m_flags & EFFECT_LIGHTNING_ENDPOINT);

    this->m_lightningState = 0;

    if (!this->m_model) {
        return;
    }

    uint32_t time = this->m_model->m_scene->m_time;

    if (!time) {
        time = 1;
    }

    this->m_model->m_lastAnimTime = time;
    this->SetEnabled(0);
}

void CEffect::ConnectToLightningThisFrame() {
    STORM_ASSERT(m_flags & EFFECT_LIGHTNING_ENDPOINT);

    if (!this->m_lightningState && this->m_model) {
        this->m_model->m_lastAnimTime = 0;
        this->SetEnabled(1);
    }

    this->m_lightningState = 2;
}

void CEffect::AddFishingLine(CGObject_C* object, const WOWGUID& target) {
    CM2Model* model = object->m_worldModel;

    if (!model) {
        return;
    }

    CM2Model* line = model->m_attachList;

    while (line && line->m_attachmentId != MODEL_ATTACHMENT_ID::ATTACH_HANDR) {
        line = line->m_attachNext;
    }

    this->m_fishingPoleModel = line;
    STORM_ASSERT(m_fishingPoleModel);
    line->m_refCount++;
    this->m_fishingPoleModel->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_20;
    this->m_fishingPoleModel->m_drawCallback = &CEffect::DrawFishingString;
    this->m_fishingPoleModel->m_drawArg = this;
    this->m_sourceGuid = object->m_obj->m_guid;
    this->m_targetGuid = target;
}

CEffect::CEffect() {
    this->m_attachmentId = MODEL_ATTACHMENT_ID::ATTACH_NONE;
    this->m_model = nullptr;
    this->m_fishingPoleModel = nullptr;
    this->m_sourceGuid = WOWGUID();
    this->m_targetGuid = WOWGUID();
    this->m_spellId = 0;
    this->m_kitRec = nullptr;
    this->m_effectRec = nullptr;
    this->m_flags = EFFECT_FLAGS::EFFECT_NONE;
    for (uint32_t i = 0; i < sizeof(this->m_lightning) / sizeof(this->m_lightning[0]); i++) {
        this->m_lightning[i] = nullptr;
    }

    this->unknown_0080 = 0;
    this->unknown_0084 = 0;
    this->m_facing = 0.0f;
    this->m_lightningAttachment = -1;
    this->m_mountTransition = nullptr;
    this->m_pendingCacheId = 0;
    this->m_displayId = 0;
    this->m_itemSlot = 12;
    this->m_fadeTime = 0;
    this->m_transportGuid = WOWGUID();
    this->m_startTime = 0;
    this->m_expireTime = 0;
    this->unk_00D0 = 0;
    this->m_attachToModel = 0;
    this->m_attachToMount = 0;
    this->unknown_00DC = 0;
    this->unknown_00E0 = 0.0f;
    this->unknown_00E4 = 0.0f;
    this->m_alpha = 0.0f;
    this->m_mapEntity = nullptr;
    this->m_refCount = 1;
    this->m_lightningRefs = 0;
    this->m_lightningState = 0;
    this->m_attachRec = nullptr;
    this->m_prevLink = nullptr;
    this->m_next = nullptr;
    this->m_newerEvent = nullptr;
    this->m_newerAttach = nullptr;
    this->m_newerName = nullptr;
    this->m_newerTag = 0;
    this->m_newerStarter = WOWGUID();
    this->m_newerCaster = WOWGUID();
    this->m_newerBorn = 0;
}

CEffect* CEffect::FirstOrphan() {
    return s_orphanedEffects;
}

void CEffect::AddNewerAttached(CGObject_C* object, const NewerModel& what, int32_t attachment) {
    for (CEffect* effect = object->m_effectList; effect;) {
        CEffect* next = effect->m_next;

        if (effect->m_newerAttach && effect->m_newerAttach == what.attach && effect->m_newerEvent == what.event && effect->m_spellId == what.spellId && effect->m_attachmentId == attachment && effect->m_newerCaster == what.caster) {
            effect->MoveToDestroyList();
        }

        effect = next;
    }

    this->m_attachmentId = attachment;
    this->m_sourceGuid = object->m_obj->m_guid;
    this->m_targetGuid = object->m_obj->m_guid;
    this->m_spellId = what.spellId;
    this->m_flags = what.flags;
    this->m_newerCaster = what.caster;
    this->m_newerBorn = OsGetAsyncTimeMs();
    this->m_newerEvent = what.event;
    this->m_newerAttach = what.attach;
    this->m_newerName = what.name;
    this->m_newerTag = what.tag;
    this->m_newerStarter = what.starter;
    this->m_model = World::s_m2Scene->CreateModel(what.file, 0);

    if (this->m_model) {
        this->m_refCount++;
        this->m_model->SetLoadedCallback(&CEffect::CreateModelFromEffect, this);
        this->m_model->SetSequenceCallback(what.callback, std::bit_cast<uintptr_t>(this));
        this->m_model->SetEventCallback(&CEffect::EffectEvent, std::bit_cast<uintptr_t>(this));
    }

    this->LinkTo(&object->m_effectList);
}

void CEffect::AddNewerInWorld(CGObject_C* object, const NewerModel& what, const C3Vector& position, float facing, WOWGUID transport) {
    this->m_sourceGuid = object->m_obj->m_guid;
    this->m_position = position;
    this->m_flags = what.flags | (EFFECT_FLAGS::EFFECT_WORLD_SPACE | EFFECT_FLAGS::EFFECT_FIXED_FACING);
    this->m_transportGuid = transport;
    this->m_spellId = what.spellId;
    // No start time: the model animates from its first frame, seen or not, and so reaches its end.
    this->m_startTime = 0;
    this->m_facing = facing;
    this->m_newerCaster = what.caster;
    this->m_newerBorn = OsGetAsyncTimeMs();
    this->m_newerEvent = what.event;
    this->m_newerAttach = what.attach;
    this->m_newerName = what.name;
    this->m_newerTag = what.tag;
    this->m_newerStarter = what.starter;
    this->m_model = World::s_m2Scene->CreateModel(what.file, 0);

    if (this->m_model) {
        this->m_refCount++;
        this->m_model->SetLoadedCallback(&CEffect::CreateModelFromEffect, this);
        this->m_model->SetSequenceCallback(what.callback, std::bit_cast<uintptr_t>(this));
        this->m_model->SetEventCallback(&CEffect::EffectEvent, std::bit_cast<uintptr_t>(this));
    }

    this->LinkTo(&object->m_effectList);
}

void CEffect::MoveInWorld(const C3Vector& position, float facing) {
    this->m_position = position;
    this->m_facing = facing;

    if (!this->m_mapEntity || !this->m_model) {
        return;
    }

    C44Matrix transform;
    this->TransformPosition(&transform, nullptr);
    CAaBox box;
    CAaSphere sphere;
    C3Vector light;

    if (this->m_model->IsLoaded(0, 0)) {
        box = this->m_model->GetBoundingBox();
        sphere = this->m_model->GetBoundingSphere();
        light = sphere.c;
    }

    light.z = 1.0f;
    this->m_model->SetWorldTransform(transform);
    C44Matrix world = this->m_model->m_worldTransform;
    CMap::ObjectUpdate(this->m_mapEntity, world, box, sphere, light, false, 0xFFFFFFFF);
}

float CEffect::NewerScale(float scale, float worldScale) const {
    // A size that is no size (not a number, without end, none or less) counts as 1.
    const auto sane = [](float size) { return std::isfinite(size) && size > 0.0f ? size : 1.0f; };
    scale *= sane(this->m_newerName->scale);

    if (this->m_newerAttach) {
        scale *= sane(this->m_newerAttach->scale);
    }

    // The two bounds are sizes in the world. A row that sets none has 0 in both.
    const float seen = scale * worldScale;

    if (seen > 0.000001f) {
        if (this->m_newerName->maxAllowedScale > 0.0f && this->m_newerName->maxAllowedScale < seen) {
            scale *= this->m_newerName->maxAllowedScale / seen;
        } else if (this->m_newerName->minAllowedScale > seen) {
            scale *= this->m_newerName->minAllowedScale / seen;
        }
    }

    return sane(scale);
}

void CEffect::MoveToOrphanList() {
    this->LinkTo(&s_orphanedEffects);
}

void CEffect::Release() {
    STORM_ASSERT(m_refCount > 0);

    if (this->m_refCount-- == 1) {
        delete this;
    }
}

void CEffect::InitFromUnit(C3Vector position, uint32_t time, int32_t spellId, const SpellVisualKitRec* kit, const SpellVisualEffectNameRec* effectName, const WOWGUID* guid, uint32_t flags, void (*callback)(CM2Model*, uint32_t, uint32_t, int32_t, uint32_t, uint64_t), uint32_t fadeTime, const SpellVisualKitModelAttachRec* attach, WOWGUID transport) {
    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*guid, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit) {
        return;
    }

    this->m_effectRec = effectName;
    STORM_ASSERT(m_effectRec);
    this->m_sourceGuid = *guid;
    this->m_position = position;
    this->m_flags = flags | (EFFECT_FLAGS::EFFECT_WORLD_SPACE | EFFECT_FLAGS::EFFECT_FIXED_FACING);
    this->m_transportGuid = transport;
    this->m_kitRec = kit;
    this->m_spellId = spellId;
    this->m_startTime = time;
    this->m_fadeTime = fadeTime;
    this->m_facing = unit->GetSmoothFacing();
    this->m_attachRec = attach;
    this->m_model = World::s_m2Scene->CreateModel(this->m_effectRec->m_fileName, 0);

    if (this->m_model) {
        this->m_refCount++;
        this->m_model->SetLoadedCallback(&CEffect::CreateModelFromEffect, this);
        this->m_model->SetSequenceCallback(callback, reinterpret_cast<uintptr_t>(this));
        this->m_model->SetEventCallback(&CEffect::EffectEvent, reinterpret_cast<uintptr_t>(this));

        if (this->m_flags & EFFECT_FLAGS::EFFECT_IGNORE_EMISSION_DISTANCE) {
            this->SetEmissionRateIgnoresDistance(1);
        }
    }

    this->LinkTo(&unit->m_effectList);
}

void CEffect::CreateModelFromEffect(CM2Model* model, void* arg) {
    CEffect* effect = static_cast<CEffect*>(arg);

    STORM_ASSERT(effect);
    STORM_ASSERT(model);

    if (effect->m_flags & EFFECT_FLAGS::EFFECT_IGNORE_EMISSION_DISTANCE) {
        effect->SetEmissionRateIgnoresDistance(1);
    }

    model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_EFFECT_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
}

void CEffect::EffectEvent(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param) {
    CEffect* effect = reinterpret_cast<CEffect*>(static_cast<uintptr_t>(param));
    CGUnit_C* object = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(effect->m_targetGuid, TYPE_OBJECT, __FILE__, __LINE__));

    if (!object) {
        return;
    }

    if (eventId == M2_EVENT_ID::PlaySoundKit_SND) {
        if ((object->m_obj->m_type & TYPE_UNIT) && object->IsActiveMover()) {
            SE2SoundKitProperties properties;
            properties.ResetToDefaults();

            static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");

            int32_t listenerAtCharacter = s_listenerAtCharacter->m_intValue;

            if (listenerAtCharacter) {
                properties.m_volumeScale = 0.65f;
            }

            properties.m_priority = SI2_PRIORITY_OBJECT;
            SI2::PlaySoundKit(data, listenerAtCharacter ? nullptr : position, &effect->m_soundKitObject, &properties, 0, nullptr, 1, 0);
        } else {
            SI2::PlaySoundKit(data, position, &effect->m_soundKitObject, nullptr, 0, nullptr, 1, 0);
        }

        if (!(effect->m_flags & EFFECT_FLAGS::EFFECT_DETACHED_SOUND)) {
            SI2::AttachToObject(&effect->m_soundKitObject, object->m_obj->m_guid);
        }
    } else if (eventId == M2_EVENT_ID::PlayWoundAnimKit_HIT && (object->m_obj->m_type & TYPE_UNIT)) {
        object->PlayWoundAnimKit(0);
    }
}

void CEffect::AddEffect(int32_t attachType, int32_t spellId, const SpellVisualKitRec* kit, const SpellVisualEffectNameRec* effectName, const WOWGUID* target, const WOWGUID* source, uint32_t flags, void (*callback)(CM2Model*, uint32_t, uint32_t, int32_t, uint32_t, uint64_t), const C3Vector* position, uint32_t fadeTime, const SpellVisualKitModelAttachRec* attach) {
    CGObject_C* object = static_cast<CGObject_C*>(ClntObjMgrObjectPtr(*source, TYPE_OBJECT, __FILE__, __LINE__));

    if (!object) {
        return;
    }

    this->m_effectRec = effectName;
    STORM_ASSERT(m_effectRec);
    CEffect::DestroyMatchingEffects(object, effectName, attachType, spellId, kit ? kit->m_ID : 0, attach);

    if (attachType == MODEL_ATTACHMENT_ID::ATTACH_NONE) {
        DebugLog("**** CEffect::AddEffect called with ATTACH_NONE\n");
    }

    this->m_attachmentId = attachType;
    this->m_sourceGuid = *target;
    this->m_targetGuid = *source;
    this->m_kitRec = kit;
    this->m_fadeTime = fadeTime;
    this->m_attachRec = attach;
    this->m_spellId = spellId;
    this->m_effectRec = effectName;
    this->m_flags = flags;

    if (position) {
        this->m_offset = *position;
        this->m_flags = flags | EFFECT_FLAGS::EFFECT_ATTACHMENT_OFFSET;
    }

    this->m_model = World::s_m2Scene->CreateModel(effectName->m_fileName, 0);

    if (this->m_model) {
        this->m_refCount++;
        this->m_model->SetLoadedCallback(&CEffect::CreateModelFromEffect, this);
        this->m_model->SetSequenceCallback(callback, reinterpret_cast<uintptr_t>(this));
        this->m_model->SetEventCallback(&CEffect::EffectEvent, reinterpret_cast<uintptr_t>(this));

        if (this->m_flags & EFFECT_FLAGS::EFFECT_IGNORE_EMISSION_DISTANCE) {
            this->SetEmissionRateIgnoresDistance(1);
        }
    }

    this->LinkTo(&object->m_effectList);
}

void __stdcall CEffect::DestroyMatchingEffects(CGObject_C* object, const SpellVisualEffectNameRec* effectName, int32_t attachType, int32_t spellId, int32_t kitId, const SpellVisualKitModelAttachRec* attach) {
    if (attachType == MODEL_ATTACHMENT_ID::ATTACH_NONE) {
        return;
    }

    CEffect* effect = object->m_effectList;

    while (effect) {
        CEffect* next = effect->m_next;

        if (effect->m_effectRec && effect->m_effectRec->m_ID == effectName->m_ID && (!effect->m_kitRec || effect->m_kitRec->m_ID == kitId) && (!effect->m_attachRec || effect->m_attachRec == attach) && (!spellId || effect->m_spellId == static_cast<uint32_t>(spellId)) && effect->m_attachmentId == attachType) {
            effect->MoveToDestroyList();
        }

        effect = next;
    }
}

void CEffect::AddSoundEffect(int32_t soundId, int32_t expireTime, int32_t spellId, const C3Vector* position, CGObject_C* object, uint32_t fadeTime) {
    if (!object) {
        return;
    }

    this->LinkTo(&object->m_effectList);
    this->m_refCount++;
    this->m_expireTime = expireTime;
    this->m_spellId = spellId;
    this->m_sourceGuid = object->m_obj->m_guid;
    this->m_fadeTime = fadeTime;

    const C3Vector* soundPosition = position;

    if (position) {
        this->m_position = *position;
    } else {
        this->m_position = object->GetPosition();
        soundPosition = &this->m_position;
    }

    SE2SoundKitProperties properties;
    properties.ResetToDefaults();

    if (this->m_flags & EFFECT_FLAGS::EFFECT_SOUND_LOOPING) {
        properties.m_loopMode = SE2_LOOP_MODE_LOOPING;
        properties.m_noRandomStart = 1;
    } else {
        properties.m_maxAudibleBehavior = SE2_MAX_AUDIBLE_MUTE;
        properties.m_loopMode = SE2_LOOP_MODE_NONLOOPING;

        if (CGUnit_C::s_activeMover == this->m_sourceGuid) {
            properties.m_priority = SI2_PRIORITY_OBJECT;
        }
    }

    SI2::PlaySoundKit(soundId, soundPosition, &this->m_soundKitObject, &properties, 0, nullptr, 1, 0);

    if (!(this->m_flags & EFFECT_FLAGS::EFFECT_DETACHED_SOUND)) {
        SI2::AttachToObject(&this->m_soundKitObject, object->m_obj->m_guid);
    }

    this->m_flags |= (EFFECT_FLAGS::EFFECT_POST_INITIALIZED | EFFECT_FLAGS::EFFECT_SOUND_ONLY);
}

void CEffect::AddAnimKitEffect(int32_t spellId, const SpellVisualKitRec* kit, const WOWGUID* guid, uint32_t flags, uint32_t fadeTime) {
    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*guid, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit) {
        return;
    }

    this->LinkTo(&unit->m_effectList);
    this->m_refCount++;
    this->m_spellId = spellId;
    this->m_sourceGuid = *guid;
    this->m_flags |= flags | EFFECT_FLAGS::EFFECT_POST_INITIALIZED;
    this->m_kitRec = kit;
    this->m_fadeTime = fadeTime;
}

static const int32_t s_specialUnitEffectAttachments[] = { MODEL_ATTACHMENT_ID::NUM_ATTACH_SLOTS, MODEL_ATTACHMENT_ID::NUM_ATTACH_SLOTS, MODEL_ATTACHMENT_ID::ATTACH_BREATH, MODEL_ATTACHMENT_ID::ATTACH_BREATH, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, MODEL_ATTACHMENT_ID::ATTACH_BREATH, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, MODEL_ATTACHMENT_ID::ATTACH_TORSOSPELL, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE };

void CEffect::ReleaseLightningRef() {
    STORM_ASSERT(m_lightningRefs > 0);

    if (--this->m_lightningRefs == 0) {
        this->MoveToDestroyList();
    }
}

void CEffect::AddSpecialEffect(int32_t type, const WOWGUID& target, void (*callback)(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param)) {
    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(target, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit || static_cast<uint32_t>(type) >= NUM_UNITEFFECTSPECIALS) {
        return;
    }

    int32_t attachment = s_specialUnitEffectAttachments[type];

    if (attachment == MODEL_ATTACHMENT_ID::NUM_ATTACH_SLOTS || !unit->m_worldModel) {
        return;
    }

    this->m_sourceGuid = target;
    this->m_targetGuid = target;
    this->m_flags = EFFECT_FLAGS::EFFECT_NONE;
    this->m_attachmentId = attachment;

    if (unit->m_worldModel->IsLoaded(0, 0) && !unit->m_worldModel->HasAttachment(this->m_attachmentId)) {
        this->m_attachmentId = MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE;
    }

    this->m_effectRec = GetSpecialSpellVisualEffectNameRec(type);
    STORM_ASSERT(m_effectRec);
    CEffect::DestroyMatchingEffects(unit, this->m_effectRec, attachment, 0, 0, nullptr);
    this->m_model = World::s_m2Scene->CreateModel(this->m_effectRec->m_fileName, 0);

    if (this->m_model) {
        this->m_refCount++;
        this->m_model->SetLoadedCallback(&CEffect::CreateModelFromEffect, this);
        this->m_model->SetSequenceCallback(callback, reinterpret_cast<uintptr_t>(this));
        this->m_model->SetEventCallback(&CEffect::EffectEvent, reinterpret_cast<uintptr_t>(this));
    }

    this->LinkTo(&unit->m_effectList);
}

void CEffect::AddSpecialByPosition(int32_t type, C3Vector position, const WOWGUID* guid, uint32_t flags, void (*callback)(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param)) {
    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*guid, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit) {
        return;
    }

    this->m_sourceGuid = *guid;
    this->m_position.x = position.x;
    this->m_flags = flags | EFFECT_FLAGS::EFFECT_WORLD_SPACE;
    this->m_position.y = position.y;
    this->m_position.z = position.z;
    this->m_transportGuid = WOWGUID();
    this->m_effectRec = GetSpecialSpellVisualEffectNameRec(type);
    STORM_ASSERT(m_effectRec);
    this->m_model = World::s_m2Scene->CreateModel(this->m_effectRec->m_fileName, 0);

    if (this->m_model) {
        this->m_refCount++;
        this->m_model->SetLoadedCallback(&CEffect::CreateModelFromEffect, this);
        this->m_model->SetSequenceCallback(callback, reinterpret_cast<uintptr_t>(this));
        this->m_model->SetEventCallback(&CEffect::EffectEvent, reinterpret_cast<uintptr_t>(this));

        if (this->m_flags & EFFECT_FLAGS::EFFECT_IGNORE_EMISSION_DISTANCE) {
            this->SetEmissionRateIgnoresDistance(1);
        }
    }

    this->LinkTo(&unit->m_effectList);
}

void CEffect::ClearLightning() {
    for (uint32_t i = 0; i < sizeof(this->m_lightning) / sizeof(this->m_lightning[0]); i++) {
        if (this->m_lightning[i]) {
            SpellVisualClearLightning(this->m_lightning[i]);
        }

        this->m_lightning[i] = nullptr;
    }
}

void CEffect::ApplyItemVisualByItemId(int32_t id, const WOWGUID& guid, void* arg, bool success) {
    STORM_ASSERT(arg);
    CEffect* effectPtr = static_cast<CEffect*>(arg);
    STORM_ASSERT(effectPtr);

    ItemRec* item = g_itemDB.GetRecord(id);

    if (!item) {
        return;
    }

    effectPtr->m_itemSlot = CCharacterComponent::GetItemSlotForInvType(static_cast<INVENTORY_TYPES>(item->m_inventoryType));
    effectPtr->m_displayId = item->m_displayInfoID;
    effectPtr->ApplyItemVisual();
}

void CEffect::ClearItemVisualEffect() {
    if (!(this->m_flags & EFFECT_FLAGS::EFFECT_ITEM_VISUAL)) {
        return;
    }

    if (this->m_itemSlot < 12) {
        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_UNIT, __FILE__, __LINE__));

        if (unit) {
            if (unit->State().m_appearance->m_characterComponent) {
                unit->State().m_appearance->m_characterComponent->RemoveItem(static_cast<ITEM_SLOT>(this->m_itemSlot));
                unit->RefreshComponentItem(this->m_itemSlot);
                CGGameUI::UnitModelUpdate(this->m_sourceGuid, UI_MODEL_UPDATE_ALL);
            }

            this->m_itemSlot = 12;
        }
    }

    if (this->m_pendingCacheId) {
        g_itemDBCache.CancelCallback(this->m_pendingCacheId, CEffect::ApplyItemVisualByItemId, nullptr);
        this->m_pendingCacheId = 0;
    }

    this->m_flags &= EFFECT_FLAGS::EFFECT_ITEM_VISUAL;
    this->m_itemSlot = 12;
}

void CEffect::MoveToDestroyList() {
    this->LinkTo(&s_destroyedEffects);
    this->m_flags |= (EFFECT_FLAGS::EFFECT_DESTROY_PENDING | EFFECT_FLAGS::EFFECT_POST_INITIALIZED);

    if (this->m_flags & EFFECT_FLAGS::EFFECT_FREEZE_ANIMATION) {
        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_UNIT, __FILE__, __LINE__));

        if (unit) {
            if (this->m_attachToMount && unit->Mount().m_model) {
                unit->Mount().m_model->m_lastAnimTime = 0;
                this->m_attachToMount = 0;
            }

            if (this->m_attachToModel && unit->m_worldModel) {
                unit->m_worldModel->m_lastAnimTime = 0;
                this->m_attachToModel = 0;
            }

            unit->UpdateBaseAnimation(ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
        }
    }

    if (SI2::IsLooping(&this->m_soundKitObject)) {
        SI2::StopSound(&this->m_soundKitObject, 0, 0.15f, 1);
    } else {
        SI2::Detach(&this->m_soundKitObject);
    }

    if (this->m_mountTransition) {
        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_UNIT, __FILE__, __LINE__));

        if (unit) {
            if (SpellVisualsIsMountTransitionFinished(this->m_mountTransition)) {
                unit->CompleteMountTransition();
            } else {
                unit->StopMountTransition();
            }

            unit->UpdateBaseAnimation(ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
        }

        SpellVisualsCancelMountTransition(this->m_mountTransition);
        this->m_mountTransition = nullptr;
    }

    if (this->m_model) {
        this->m_model->SetSequenceCallback(nullptr, 0);
        this->m_model->SetEventCallback(nullptr, 0);
        this->m_model->SetLoadedCallback(nullptr, nullptr);
        CM2Model* model = this->m_model;

        if (model->m_attachParent) {
            model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED;
        } else {
            model->m_runtimeFlags &= ~M2_FLAGS::M2_DRAW_ENABLED;
        }

        if (model->m_attachParent) {
            model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED;
        } else {
            model->m_runtimeFlags &= ~M2_FLAGS::M2_PARTICLES_ENABLED;
        }

        if (this->m_model->m_attachParent) {
            this->m_model->m_runtimeFlags |= M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED;
        } else {
            this->m_model->m_runtimeFlags |= M2_FLAGS::M2_PARTICLES_ENABLED;
        }

        this->m_model->SetEmittersEnabled(0);
    }

    this->ClearItemVisualEffect();
    this->ClearLightning();

    if (!this->m_prevLink) {
        this->m_refCount++;
    }
}

CEffect::~CEffect() {
    if (this->m_model) {
        if (this->m_model->m_attachParent) {
            this->m_model->DetachFromParent();
        }

        this->m_model->SetSequenceCallback(nullptr, 0);
        this->m_model->SetEventCallback(nullptr, 0);
        this->m_model->SetLoadedCallback(nullptr, nullptr);
        CM2Model* model = this->m_model;

        if (model->m_attachParent) {
            model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED;
        } else {
            model->m_runtimeFlags &= ~M2_FLAGS::M2_DRAW_ENABLED;
        }

        if (model->m_attachParent) {
            model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED;
        } else {
            model->m_runtimeFlags &= ~M2_FLAGS::M2_PARTICLES_ENABLED;
        }

        this->m_model->Release();
        this->m_model = nullptr;
    }

    if (this->m_fishingPoleModel) {
        this->m_fishingPoleModel->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_20;
        this->m_fishingPoleModel->m_drawCallback = nullptr;
        this->m_fishingPoleModel->m_drawArg = nullptr;
        this->m_fishingPoleModel->Release();
    }

    this->UnLinkSelf();

    if (this->m_mapEntity) {
        World::ObjectDestroy(this->m_mapEntity);
    }

    if (SI2::IsLooping(&this->m_soundKitObject)) {
        SI2::StopSound(&this->m_soundKitObject, 0, 0.15f, 1);
    } else {
        SI2::Detach(&this->m_soundKitObject);
    }

    if (this->m_mountTransition) {
        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_UNIT, __FILE__, __LINE__));

        if (unit) {
            unit->StopMountTransition();
            unit->UpdateBaseAnimation(ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
        }

        SpellVisualsCancelMountTransition(this->m_mountTransition);
        this->m_mountTransition = nullptr;

        if (this->m_pendingCacheId) {
            g_creatureDBCache.CancelCallback(this->m_pendingCacheId, CEffect::MountTransitionCacheCB, this);
            this->m_pendingCacheId = 0;
        }
    }

    this->ClearItemVisualEffect();
    this->ClearLightning();
}

void CEffect::CleanUpStaticLists() {
    uint32_t now = FrameTime::s_curTimeMs;
    CEffect* effect = s_orphanedEffects;

    while (effect) {
        CEffect* next = effect->m_next;

        if (!effect->m_startTime || static_cast<int32_t>(now - effect->m_startTime) > 0) {
            effect->EffectUpdate();
        }

        if (effect->m_expireTime && static_cast<int32_t>(now - effect->m_expireTime) > 0) {
            effect->UnLinkSelf();

            effect->Release();
        }

        effect = next;
    }

    effect = s_destroyedEffects;

    while (effect) {
        CEffect* next = effect->m_next;

        if (!effect->m_model || !(effect->m_model->m_runtimeFlags & M2_FLAGS::M2_HAS_ACTIVE_PARTICLES)) {
            effect->UnLinkSelf();

            effect->Release();
        }

        effect = next;
    }
}

void CEffect::AddLootEffect(CGUnit_C* unit, void (*callback)(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param)) {
    this->m_sourceGuid = unit->m_obj->m_guid;
    this->m_flags = EFFECT_FLAGS::EFFECT_LOOT_ART;
    this->m_attachmentId = MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE;
    const SpellVisualEffectNameRec* effectName = GetSpecialSpellVisualEffectNameRec(SPECIALEFFECT_LOOTART);
    this->m_effectRec = effectName;
    STORM_ASSERT(m_effectRec);
    this->m_model = World::s_m2Scene->CreateModel(effectName->m_fileName, 0);

    if (!this->m_model) {
        delete this;
        return;
    }

    if (this->m_flags & EFFECT_FLAGS::EFFECT_IGNORE_EMISSION_DISTANCE) {
        this->SetEmissionRateIgnoresDistance(1);
    }

    this->m_model->SetLoadedCallback(&CEffect::CreateModelFromEffect, this);
    this->m_model->SetSequenceCallback(callback, reinterpret_cast<uintptr_t>(this));
    this->m_model->SetEventCallback(&CEffect::EffectEvent, reinterpret_cast<uintptr_t>(this));
    this->LinkTo(&unit->m_effectList);
    this->m_refCount++;
}

C3Vector CEffect::TransformPositionByTransport() {
    if (!this->m_transportGuid) {
        return this->m_position;
    }

    C44Matrix transport;

    if (MovementGetTransportMtxSafe(this->m_transportGuid, &transport)) {
        this->m_worldPosition = this->m_position * transport;
        return this->m_worldPosition;
    }

    this->m_position = this->m_worldPosition;
    this->m_transportGuid = WOWGUID();
    return this->m_worldPosition;
}

float __stdcall CEffect::ComputeModelScaleFromTarget(CGObject_C* target) {
    STORM_ASSERT(target);

    CM2Model* model = target->GetObjectModel();

    if (model && !model->IsLoaded(0, 1)) {
        return 1.0f;
    }

    float scale = 1.0f;

    if (target->m_obj->m_type & TYPE_UNIT) {
        const CreatureModelRow* modelData = static_cast<CGUnit_C*>(target)->GetModelData();

        if (modelData) {
            scale = modelData->worldEffectScale;
        }
    }

    CAaBox box = model->GetBoundingBox();
    float size = box.t.x - box.b.x;
    float depth = box.t.y - box.b.y;

    if (depth <= size) {
        size = depth;
    }

    size *= 0.3f;

    if (size <= 1.0f) {
        return 1.0f * scale;
    }

    return size * scale;
}

void CEffect::AddLightning(int32_t expireTime, uint32_t spellId, const SpellVisualKitRec* kit, const WOWGUID* guid, uint32_t flags) {
    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*guid, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit) {
        return;
    }

    this->LinkTo(&unit->m_effectList);
    this->m_refCount++;
    this->m_kitRec = kit;
    this->m_expireTime = expireTime;
    this->m_spellId = spellId;
    this->m_sourceGuid = *guid;
    this->m_flags = flags;
}

void CEffect::ApplyModelAttachRecToMatrix(const SpellVisualKitModelAttachRec* attach, C44Matrix& matrix, float facing) {
    CEffect::ApplyAttachToMatrix(attach->m_offset, attach->m_yaw, attach->m_pitch, attach->m_roll, matrix, facing);
}

void CEffect::ApplyAttachToMatrix(const float* offset, float yaw, float pitch, float roll, C44Matrix& matrix, float facing) {
    float x = matrix.d0;
    float y = matrix.d1;
    float z = matrix.d2;
    matrix.d0 = 0.0f;
    matrix.d1 = 0.0f;
    matrix.d2 = 0.0f;

    if (0.0f != yaw) {
        matrix.RotateAroundZ(-yaw);
    }

    if (0.0f != pitch) {
        matrix.RotateAroundY(pitch);
    }

    if (0.0f != roll) {
        matrix.RotateAroundX(roll);
    }

    if (facing == 0.0f) {
        matrix.d0 = offset[0] + x;
        matrix.d1 = y - offset[1];
    } else {
        float s;
        float c;
        CMath::sincos_(facing - HALF_PI, &s, &c);
        matrix.d0 = c * offset[1] + x - offset[0] * s;
        matrix.d1 = c * offset[0] + s * offset[1] + y;
    }

    matrix.d2 = offset[2] + z;
}

C44Matrix* CEffect::TransformPosition(C44Matrix* matrix, CGObject_C* object) {
    *matrix = C44Matrix();
    C3Vector position = this->TransformPositionByTransport();
    matrix->d0 = position.x;
    matrix->d1 = position.y;
    matrix->d2 = position.z;
    float facing = 0.0f;

    if (object) {
        if (object->m_obj->m_type & TYPE_UNIT) {
            facing = static_cast<CGUnit_C*>(object)->GetSmoothFacing();
        } else {
            facing = object->GetFacing();
        }
    }

    if (this->m_flags & EFFECT_FLAGS::EFFECT_FIXED_FACING) {
        matrix->RotateAroundZ(this->m_facing);
    } else if (object) {
        matrix->RotateAroundZ(facing);
    }

    float scale = 1.0f;

    if ((this->m_flags & EFFECT_FLAGS::EFFECT_SCALE_TO_TARGET) && object) {
        float targetScale = CEffect::ComputeModelScaleFromTarget(object);
        scale = object->GetTrueScale() * targetScale;
    }

    if (this->m_effectRec) {
        float minScale = this->m_effectRec->m_minAllowedScale;
        float effectScale = scale * this->m_effectRec->m_scale;
        scale = this->m_effectRec->m_maxAllowedScale;

        if (effectScale < minScale) {
            scale = minScale;
        } else if (effectScale < scale) {
            scale = effectScale;
        }
    } else if (this->m_newerName) {
        scale = this->NewerScale(scale, 1.0f);
    }

    if (scale <= 0.0f) {
        scale = 1.0f;
    }

    matrix->Scale(scale);

    if (this->m_attachRec) {
        CEffect::ApplyModelAttachRecToMatrix(this->m_attachRec, *matrix, (this->m_flags & EFFECT_FLAGS::EFFECT_FIXED_FACING) ? this->m_facing : facing);
    } else if (this->m_newerAttach) {
        CEffect::ApplyAttachToMatrix(this->m_newerAttach->offset, this->m_newerAttach->yaw, this->m_newerAttach->pitch, this->m_newerAttach->roll, *matrix, (this->m_flags & EFFECT_FLAGS::EFFECT_FIXED_FACING) ? this->m_facing : facing);
    }

    return matrix;
}

int32_t CEffect::UpdateAttachment() {
    if (this->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_NONE) {
        this->DetachFromParent();

        return 1;
    }

    CGObject_C* object;

    if (this->m_targetGuid) {
        object = ClntObjMgrObjectPtr(this->m_targetGuid, TYPE_OBJECT, __FILE__, __LINE__);
    } else if (this->m_sourceGuid) {
        object = ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_OBJECT, __FILE__, __LINE__);
    } else {
        object = nullptr;
    }

    if (!object) {
        this->DetachFromParent();

        return 0;
    }

    CM2Model* parent = object->m_worldModel;

    if (parent && !parent->IsLoaded(0, 0)) {
        DebugLog("**** CEffect::UpdateAttachment() called before %s finished loading\n", parent->m_shared->m_fileNameWithoutPath);

        this->DetachFromParent();

        if (this->m_newerName) {
            // The model of the object comes later: the effect waits for it, and is placed again then.
            this->m_flags &= ~EFFECT_FLAGS::EFFECT_POST_INITIALIZED;
            return 0;
        }

        this->MoveToDestroyList();
        return 0;
    }

    const CreatureModelRow* modelData = (object->m_obj->m_type & TYPE_UNIT) ? static_cast<CGUnit_C*>(object)->GetModelData() : nullptr;

    if ((this->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_HANDL || this->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_HANDR) && modelData) {
        const CreatureModelRow* data = static_cast<CGUnit_C*>(object)->GetModelData();

        if (data && (data->flags & CreatureModelDataRec::MODEL_FLAGS::NO_ATTACHED_WEAPONS)) {
            this->DetachFromParent();
            return 0;
        }
    }

    if (!parent || !parent->HasAttachment(this->m_attachmentId)) {
        this->DetachFromParent();

        this->MoveToDestroyList();
        return 0;
    }

    float scale = 1.0f;

    if (modelData) {
        scale = modelData->attachedEffectScale;
    }

    if (this->m_effectRec) {
        scale *= this->m_effectRec->m_scale;
        float effectScale = scale;
        float worldScale = parent->GetAttachmentWorldScale(this->m_attachmentId) * scale;

        if (worldScale > 0.000001f) {
            if (this->m_effectRec->m_maxAllowedScale < worldScale) {
                scale = effectScale / worldScale * this->m_effectRec->m_maxAllowedScale;
            } else if (this->m_effectRec->m_minAllowedScale > worldScale) {
                scale = this->m_effectRec->m_minAllowedScale / worldScale * effectScale;
            }
        }
    } else if (this->m_newerName) {
        scale = this->NewerScale(scale, parent->GetAttachmentWorldScale(this->m_attachmentId));
    }

    if (this->m_model && (1.0f != scale || this->m_attachRec || this->m_newerAttach)) {
        C44Matrix transform;

        if (this->m_attachRec) {
            CEffect::ApplyModelAttachRecToMatrix(this->m_attachRec, transform, 0.0f);
        } else if (this->m_newerAttach) {
            CEffect::ApplyAttachToMatrix(this->m_newerAttach->offset, this->m_newerAttach->yaw, this->m_newerAttach->pitch, this->m_newerAttach->roll, transform, 0.0f);
        }

        transform.Scale(scale);
        this->m_model->SetWorldTransform(transform);
    }

    if (this->m_flags & EFFECT_FLAGS::EFFECT_ATTACHMENT_OFFSET) {
        if (this->m_model && (this->m_model->m_attachParent != parent || this->m_model->m_attachmentId != static_cast<uint32_t>(this->m_attachmentId))) {
            this->DetachFromParent();
            this->m_model->AttachToParent(parent, this->m_attachmentId, &this->m_offset, 0);
        }

        this->m_position = this->m_offset;
    } else {
        if (this->m_model && (this->m_model->m_attachParent != parent || this->m_model->m_attachmentId != static_cast<uint32_t>(this->m_attachmentId))) {
            this->DetachFromParent();
            this->m_model->AttachToParent(parent, this->m_attachmentId, nullptr, 0);
        }

        this->m_position = parent->GetAttachmentPosition(this->m_attachmentId);
    }

    this->m_transportGuid = WOWGUID();

    if (this->m_flags & EFFECT_FLAGS::EFFECT_IGNORE_PARENT_EFFECTIVE_ALPHA) {
        this->m_model->m_runtimeFlags |= M2_FLAGS::M2_IGNORE_PARENT_EFFECTIVE_ALPHA;
    }

    object->SetBoundsDirty();
    return 1;
}

void CEffect::EffectUpdate() {
    if (this->m_newerStarter && !(this->m_flags & EFFECT_FLAGS::EFFECT_DESTROY_PENDING) && !ClntObjMgrObjectPtr(this->m_newerStarter, TYPE_OBJECT, __FILE__, __LINE__)) {
        if (this->m_flags & EFFECT_FLAGS::EFFECT_SOUND_ONLY) {
            SI2::StopSound(&this->m_soundKitObject, 0, 0.3f, 1);
        }

        this->MoveToDestroyList();
        return;
    }

    // A model that plays once and whose file never comes would wait for ever: half a minute is its most.
    if (this->m_newerName && (this->m_flags & EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME) && !(this->m_flags & EFFECT_FLAGS::EFFECT_DESTROY_PENDING) && this->m_model && !this->m_model->IsLoaded(0, 0)
        && OsGetAsyncTimeMs() - this->m_newerBorn > 30000) {
        this->MoveToDestroyList();
        return;
    }

    if (!(this->m_flags & (EFFECT_FLAGS::EFFECT_DESTROY_PENDING | EFFECT_FLAGS::EFFECT_POST_INITIALIZED))) {
        this->PostInitialize();
    }

    if ((this->m_flags & EFFECT_FLAGS::EFFECT_LIGHTNING_ENDPOINT) && this->m_lightningState > 0 && !--this->m_lightningState && this->m_model) {
        this->m_model->SetBaseAlpha(0.0f);
        this->m_model->SetEmittersEnabled(0);
        this->m_model->SetRibbonsEnabled(0);
    }

    if ((this->m_flags & EFFECT_FLAGS::EFFECT_FOLLOW_SOURCE_POSITION) || ((this->m_flags & EFFECT_FLAGS::EFFECT_WORLD_SPACE) && this->m_transportGuid)) {
        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_UNIT, __FILE__, __LINE__));

        if (unit && this->m_mapEntity && this->m_model) {
            if (this->m_flags & EFFECT_FLAGS::EFFECT_FOLLOW_SOURCE_POSITION) {
                this->m_position = unit->GetRawPosition();

                if (unit->State().m_movement->m_flags & MOVEMENTFLAG_HOVER) {
                    this->m_position.z -= unit->Fields().unitFieldHoverheight;
                }

                this->m_transportGuid.m_guid = unit->GetTransportGUID();
            }

            C44Matrix transform;
            this->TransformPosition(&transform, unit);
            CAaBox box;
            CAaSphere sphere;
            C3Vector light;

            if (this->m_model->IsLoaded(0, 0)) {
                box = this->m_model->GetBoundingBox();
                sphere = this->m_model->GetBoundingSphere();
                light = sphere.c;
            }

            light.z = 1.0f;
            this->m_model->SetWorldTransform(transform);
            C44Matrix world = this->m_model->m_worldTransform;
            CMap::ObjectUpdate(this->m_mapEntity, world, box, sphere, light, false, 0xFFFFFFFF);
        }
    }

    if ((this->m_flags & EFFECT_FLAGS::EFFECT_FREEZE_ANIMATION) && this->m_expireTime && static_cast<int32_t>(FrameTime::s_curTimeMs - this->m_expireTime) > 0) {
        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_UNIT, __FILE__, __LINE__));

        if (!unit) {
            return;
        }

        if (this->m_attachToMount && unit->Mount().m_model) {
            unit->Mount().m_model->m_lastAnimTime = 0;
            this->m_attachToMount = 0;
        }

        if (this->m_attachToModel && unit->m_worldModel) {
            unit->m_worldModel->m_lastAnimTime = 0;
            this->m_attachToModel = 0;
        }

        unit->UpdateBaseAnimation(ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
        this->MoveToDestroyList();
    } else if (this->unk_00D0 && static_cast<int32_t>(FrameTime::s_curTimeMs - this->unk_00D0) > 0) {
        CGObject_C* object = ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_OBJECT, __FILE__, __LINE__);

        if (!object) {
            return;
        }

        object->m_scaleChangeTime = 0;
        object->m_scaleModifier = 1.0f;
        this->MoveToDestroyList();
    } else if (!(this->m_flags & EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME) && this->m_expireTime && static_cast<int32_t>(FrameTime::s_curTimeMs - this->m_expireTime) > 0) {
        this->MoveToDestroyList();
    }

    if ((this->m_flags & EFFECT_FLAGS::EFFECT_SOUND_ONLY) && !SI2::IsPlaying(&this->m_soundKitObject)) {
        this->MoveToDestroyList();
    }
}

void CEffect::UpdateWorldObject(float elapsed, uint32_t flags) {
    if ((!this->m_startTime || static_cast<int32_t>(FrameTime::s_curTimeMs - this->m_startTime) > 0) && this->m_model) {
        this->m_model->SetAnimating(1);

        if (!(this->m_flags & EFFECT_FLAGS::EFFECT_DESTROY_PENDING) && this->m_model->IsLoaded(0, 0)) {
            CM2Model* model = this->m_model;
            CM2Model* parent = model->m_attachParent;
            uint32_t visible = flags & MAP_OBJECT_FUNC_VISIBLE;

            if (parent) {
                model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED) | (visible << M2_BITS::M2_BIT_ATTACHED_DRAW_ENABLED);
            } else {
                model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_DRAW_ENABLED) | (visible << M2_BITS::M2_BIT_DRAW_ENABLED);
            }

            if (parent) {
                model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED) | (visible << M2_BITS::M2_BIT_ATTACHED_PARTICLES_ENABLED);
            } else {
                model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_PARTICLES_ENABLED) | (visible << M2_BITS::M2_BIT_PARTICLES_ENABLED);
            }

            this->m_startTime = 0;
        }
    }

    if (this->m_expireTime && static_cast<int32_t>(FrameTime::s_curTimeMs - this->m_expireTime) > 0) {
        this->MoveToDestroyList();
    }
}

void CEffect::PostInitialize() {
    if (this->m_model && !this->m_model->IsLoaded(0, 0)) {
        return;
    }

    this->m_flags |= EFFECT_FLAGS::EFFECT_POST_INITIALIZED;
    BOOL hasSound = !(this->m_flags & EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND) && this->m_kitRec && this->m_kitRec->m_soundID && this->m_kitRec->m_soundID != -1;

    if ((this->m_flags & EFFECT_FLAGS::EFFECT_WORLD_SPACE) && !this->m_mapEntity && this->m_model) {
        CGObject_C* source = ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_OBJECT, __FILE__, __LINE__);
        C44Matrix transform;
        C44Matrix* matrix = this->TransformPosition(&transform, source);
        this->m_model->SetWorldTransform(*matrix);
        C44Matrix world = this->m_model->m_worldTransform;
        this->m_mapEntity = CMap::ObjectCreateStatic(this->m_model, world, &CGWorldFrame::SpellEffectEnumProc, nullptr, reinterpret_cast<uintptr_t>(this));
        CAaBox box;
        CAaSphere sphere;
        C3Vector light;

        if (this->m_model->IsLoaded(0, 0)) {
            box = this->m_model->GetBoundingBox();
            sphere = this->m_model->GetBoundingSphere();
            light = sphere.c;
        }

        light.z = 1.0f;
        world = this->m_model->m_worldTransform;
        CMap::ObjectUpdate(this->m_mapEntity, world, box, sphere, light, false, 0xFFFFFFFF);
        int32_t animating = !this->m_startTime || static_cast<int32_t>(FrameTime::s_curTimeMs - this->m_startTime) > 0;
        this->m_model->SetAnimating(animating);
        CM2Model* model = this->m_model;
        CM2Model* parent = model->m_attachParent;
        uint32_t visible = animating & 1;

        if (parent) {
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED) | (visible << M2_BITS::M2_BIT_ATTACHED_DRAW_ENABLED);
        } else {
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_DRAW_ENABLED) | (visible << M2_BITS::M2_BIT_DRAW_ENABLED);
        }

        if (parent) {
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED) | (visible << M2_BITS::M2_BIT_ATTACHED_PARTICLES_ENABLED);
        } else {
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_PARTICLES_ENABLED) | (visible << M2_BITS::M2_BIT_PARTICLES_ENABLED);
        }
    }

    SpellRec spell;

    if (this->m_spellId && g_spellDB.GetRecord(this->m_spellId, &spell) && (spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALWAYS_SHOW_GROUND_TEXTURE)) {
        this->m_model->m_runtimeFlags |= M2_FLAGS::M2_FORCE_PROJECTED_TEXTURES;
    }

    if (!this->UpdateAttachment()) {
        return;
    }

    if ((this->m_flags & EFFECT_FLAGS::EFFECT_PLAY_CAMERA_SHAKE) && this->m_kitRec && this->m_kitRec->m_shakeID > 0) {
        C3Vector position = this->TransformPositionByTransport();
        SpellVisualsPlayCameraShakeID(this->m_kitRec->m_shakeID, &position);
    }

    if (!hasSound) {
        return;
    }

    CGObject_C* object = nullptr;

    if (this->m_targetGuid) {
        object = ClntObjMgrObjectPtr(this->m_targetGuid, TYPE_OBJECT, __FILE__, __LINE__);
    } else if (this->m_sourceGuid && !(this->m_flags & EFFECT_FLAGS::EFFECT_USE_SUPPLIED_POSITION)) {
        object = ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_OBJECT, __FILE__, __LINE__);
    }

    SE2SoundKitProperties properties;
    properties.ResetToDefaults();
    int32_t focus = CGObject_C::GetFocusObject() == object;
    static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");
    int32_t listenerAtCharacter = 0;

    if (focus && s_listenerAtCharacter->m_intValue && !(this->m_flags & EFFECT_FLAGS::EFFECT_DETACHED_SOUND)) {
        listenerAtCharacter = 1;
    }

    if (focus || this->m_sourceGuid == CGUnit_C::s_activeMover) {
        properties.m_priority = SI2_PRIORITY_OBJECT;
    }

    if (CGGameUI::SequenceMusicIsPlaying()) {
        return;
    }

    if (this->m_flags & EFFECT_FLAGS::EFFECT_SOUND_LOOPING) {
        if (!object) {
            C3Vector position = this->TransformPositionByTransport();
            SI2::PlaySoundKit(this->m_kitRec->m_soundID, &position, &this->m_soundKitObject, nullptr, 0, nullptr, 1, 0);
            return;
        }

        C3Vector position = object->GetPosition();

        if (this->m_flags & EFFECT_FLAGS::EFFECT_AURA_ANIMATION) {
            properties.m_streaming = true;
            properties.m_maxAudibleBehavior = SE2_MAX_AUDIBLE_MUTE;
        }

        properties.m_noRandomStart = 1;
        SI2::PlaySoundKit(this->m_kitRec->m_soundID, &position, &this->m_soundKitObject, &properties, 0, nullptr, 1, 0);

        if (!(this->m_flags & EFFECT_FLAGS::EFFECT_DETACHED_SOUND)) {
            SI2::AttachToObject(&this->m_soundKitObject, object->m_obj->m_guid);
        }

        return;
    }

    C3Vector position = C3Vector();
    const C3Vector* soundPosition = nullptr;
    properties.m_loopMode = SE2_LOOP_MODE_NONLOOPING;
    properties.m_maxAudibleBehavior = SE2_MAX_AUDIBLE_MUTE;

    if (listenerAtCharacter) {
        properties.m_volumeScale = 0.65f;
    } else {
        position = this->TransformPositionByTransport();
        soundPosition = &position;
    }

    SI2::PlaySoundKit(this->m_kitRec->m_soundID, soundPosition, &this->m_soundKitObject, &properties, 0, nullptr, 1, 0);

    if (!listenerAtCharacter && !(this->m_flags & EFFECT_FLAGS::EFFECT_DETACHED_SOUND) && object) {
        SI2::AttachToObject(&this->m_soundKitObject, object->m_obj->m_guid);
    }
}

static void MountTransitionSequenceCB(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    if (sequenceId != ANIM_BIRTH) {
        return;
    }

    CEffect* effect = reinterpret_cast<CEffect*>(static_cast<uintptr_t>(param));

    if (effect->m_mountTransition) {
        SpellVisualsFlagMountTransitionFinished(effect->m_mountTransition);
    }
}

void CEffect::InitAtPosition(int32_t spellId, const SpellVisualKitRec* kit, const SpellVisualEffectNameRec* effectName, uint32_t flags, void (*callback)(CM2Model*, uint32_t, uint32_t, int32_t, uint32_t, uint64_t), const C3Vector* position, uint32_t fadeTime, WOWGUID transport) {
    this->m_effectRec = effectName;
    STORM_ASSERT(m_effectRec);
    this->m_attachmentId = MODEL_ATTACHMENT_ID::ATTACH_NONE;
    this->m_sourceGuid = WOWGUID();
    this->m_targetGuid = WOWGUID();
    this->m_position = *position;
    this->m_transportGuid = transport;
    this->m_spellId = spellId;
    this->m_kitRec = kit;
    this->m_effectRec = effectName;
    this->m_flags = flags | EFFECT_FLAGS::EFFECT_WORLD_SPACE;
    this->m_fadeTime = fadeTime;
    this->m_model = World::s_m2Scene->CreateModel(effectName->m_fileName, 0);

    if (this->m_model) {
        this->m_refCount++;
        this->m_model->SetLoadedCallback(&CEffect::CreateModelFromEffect, this);
        this->m_model->SetSequenceCallback(callback, reinterpret_cast<uintptr_t>(this));
        this->m_model->SetEventCallback(&CEffect::EffectEvent, reinterpret_cast<uintptr_t>(this));

        if (this->m_flags & EFFECT_FLAGS::EFFECT_IGNORE_EMISSION_DISTANCE) {
            this->SetEmissionRateIgnoresDistance(1);
        }
    }

    this->LinkTo(&s_orphanedEffects);
}

void CEffect::CreateProceduralEffectImpl(int32_t expireTime, float param, uint32_t spellId, const SpellVisualKitRec* kit, const WOWGUID* guid, uint32_t flags) {
    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*guid, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit) {
        return;
    }

    this->LinkTo(&unit->m_effectList);
    this->m_refCount++;

    if (unit->Mount().m_model && unit->Mount().m_model->IsLoaded(0, 0)) {
        this->m_attachToMount = unit->Mount().m_model->m_lastAnimTime == 0;

        if (param > 0.0f) {
            uint32_t duration = static_cast<uint32_t>(param * TIME_MILLISECONDS_PER_SECOND_FLOAT);
            uint32_t animId = unit->GetCurrentTorsoAnimId();
            M2SequenceInfo info;
            info.Clear();
            unit->Mount().m_model->GetSequenceInfo(animId, 0, info);

            if (info.m_duration < duration) {
                duration = info.m_duration;
            }

            unit->SetBoneSequenceTimeRecursive(unit->Mount().m_model, M2_KEY_BONE_NONE, duration, FALSE);
        }

        unit->UpdateBoneSequenceFlags(unit->Mount().m_model, TRUE, FALSE);
    } else {
        this->m_attachToMount = 1;
    }

    if (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        this->m_attachToModel = unit->m_worldModel->m_lastAnimTime == 0;

        if (param > 0.0f) {
            uint32_t duration = static_cast<uint32_t>(param * TIME_MILLISECONDS_PER_SECOND_FLOAT);
            uint32_t animId = unit->GetCurrentTorsoAnimId();
            M2SequenceInfo info;
            info.Clear();
            unit->m_worldModel->GetSequenceInfo(animId, 0, info);

            if (info.m_duration < duration) {
                duration = info.m_duration;
            }

            unit->SetBoneSequenceTimeRecursive(unit->m_worldModel, M2_KEY_BONE_NONE, duration, FALSE);
        }

        unit->UpdateBoneSequenceFlags(unit->m_worldModel, TRUE, FALSE);
    } else {
        this->m_attachToModel = 1;
    }

    this->m_kitRec = kit;
    this->m_expireTime = expireTime;
    this->m_spellId = spellId;
    this->m_sourceGuid = *guid;
    this->m_flags |= flags | EFFECT_FLAGS::EFFECT_FREEZE_ANIMATION;
}

void CEffect::ApplyItemVisual() {
    if (!(this->m_flags & EFFECT_FLAGS::EFFECT_ITEM_VISUAL) || this->m_itemSlot >= 12 || !this->m_displayId) {
        return;
    }

    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit) {
        return;
    }

    ItemDisplayInfoRec rec;
    bool firstSlot = this->m_itemSlot == 0;
    bool canEquip = unit->CanEquipItemsInThisForm() && (unit->m_obj->m_type & TYPE_PLAYER);

    if ((firstSlot || canEquip) && g_itemDisplayInfoDB.GetRecord(this->m_displayId, &rec)) {
        CCharacterComponent* component = unit->State().m_appearance->m_characterComponent;

        if (component) {
            component->RemoveItem(static_cast<ITEM_SLOT>(this->m_itemSlot));
            component->AddItem(static_cast<ITEM_SLOT>(this->m_itemSlot), &rec, 0);
            CGGameUI::UnitModelUpdate(this->m_sourceGuid, UI_MODEL_UPDATE_ALL);
        }
    }
}

int32_t CEffect::LoadMountTransitionModel() {
    if (!this->m_displayId) {
        return 0;
    }

    const CreatureDisplayRow* display = CreatureLooks::FindDisplay(this->m_displayId);

    if (!display) {
        return 0;
    }

    const CreatureModelRow* modelData = CreatureLooks::ModelOf(*display);

    if (!modelData) {
        return 0;
    }

    this->m_model = World::s_m2Scene->CreateModel(modelData->modelName, 0);
    STORM_ASSERT(m_model);
    this->m_model->SetSequenceCallback(&MountTransitionSequenceCB, reinterpret_cast<uintptr_t>(this));
    this->m_model->SetEventCallback(&CEffect::EffectEvent, reinterpret_cast<uintptr_t>(this));
    CCharacterComponent::ReplaceMonsterSkin(this->m_model, display, modelData);
    this->m_model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_BIRTH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    CM2Model* model = this->m_model;

    if (model->m_attachParent) {
        model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED;
    } else {
        model->m_runtimeFlags &= ~M2_FLAGS::M2_DRAW_ENABLED;
    }

    if (model->m_attachParent) {
        model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED;
    } else {
        model->m_runtimeFlags &= ~M2_FLAGS::M2_PARTICLES_ENABLED;
    }

    this->m_model->SetAnimating(1);
    return 1;
}

void CEffect::InitProceduralEffect(int32_t expireTime, int32_t param, uint32_t spellId, const SpellVisualKitRec* kit, const WOWGUID* guid, uint32_t flags) {
    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*guid, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit) {
        return;
    }

    this->m_expireTime = expireTime;
    this->m_spellId = spellId;
    this->m_kitRec = kit;
    this->m_sourceGuid = *guid;
    this->m_flags |= flags | EFFECT_FLAGS::EFFECT_ITEM_VISUAL;
    this->m_pendingCacheId = param;
    this->LinkTo(&unit->m_effectList);
    this->m_refCount++;

    if (g_itemDBCache.GetRecord(this->m_pendingCacheId, *guid, &CEffect::ApplyItemVisualByItemId, this, false)) {
        CEffect::ApplyItemVisualByItemId(param, *guid, this, true);
    }
}

void CEffect::DrawFishingString(CM2Model* model, const CM2Lighting* lighting, void* arg) {
    if (!model->HasEvent(M2_EVENT_ID::FishingPole_CCH)) {
        return;
    }

    CEffect* effect = static_cast<CEffect*>(arg);
    CGObject_C* bobber = ClntObjMgrObjectPtr(effect->m_targetGuid, TYPE_GAMEOBJECT, __FILE__, __LINE__);

    if (!bobber) {
        return;
    }

    C3Vector start = model->GetEventPosition(M2_EVENT_ID::FishingPole_CCH);
    C3Vector end = bobber->GetPosition();
    end.z = bobber->GetScale() * bobber->m_height * 0.2f + end.z;
    float dx = end.x - start.x;
    float dy = end.y - start.y;
    float dz = end.z - start.z;
    CGxBuf* buf = g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, sizeof(CGxVertexPC), 65);
    CGxVertexPC* vertices = reinterpret_cast<CGxVertexPC*>(g_theGxDevicePtr->BufLock(buf));
    const C3Vector& ambient = lighting->m_sunAmbient;
    CImVector color;
    color.b = static_cast<uint8_t>(static_cast<int32_t>(ambient.z > 0.0f ? (ambient.z < 1.0f ? ambient.z * 255.0f + 0.5f : 255.0f) : 0.0f));
    color.g = static_cast<uint8_t>(static_cast<int32_t>(ambient.y > 0.0f ? (ambient.y < 1.0f ? ambient.y * 255.0f + 0.5f : 255.0f) : 0.0f));
    color.r = static_cast<uint8_t>(static_cast<int32_t>(ambient.x > 0.0f ? (ambient.x < 1.0f ? ambient.x * 255.0f + 0.5f : 255.0f) : 0.0f));
    color.a = 0xFF;
    GxFormatColor(color);

    for (int32_t i = 0; i < 65; i++) {
        float t = i * 0.015625f;
        vertices[i].p.x = dx * t + start.x;
        vertices[i].p.y = dy * t + start.y;
        vertices[i].p.z = dz * t + start.z;
        vertices[i].p.z = vertices[i].p.z - sinf(t * PI) * 0.5f;
        vertices[i].c = color;
    }

    GxBufUnlock(buf, 0);
    GxPrimVertexPtr(buf, GxVBF_PC);
    g_theGxDevicePtr->RsPush();
    GxRsSet(GxRs_Lighting, 0);
    GxRsSet(GxRs_Texture0, 0);
    CGxBatch batch;
    batch.m_primType = GxPrim_LineStrip;
    batch.m_start = 0;
    batch.m_count = 65;
    batch.m_minIndex = 0;
    batch.m_maxIndex = 64;
    g_theGxDevicePtr->Draw(&batch, 0);
    g_theGxDevicePtr->RsPop();
}

void CEffect::MountTransitionCacheCB(int32_t id, const WOWGUID& guid, void* arg, bool success) {
    STORM_ASSERT(arg);

    CEffect* effect = static_cast<CEffect*>(arg);
    WOWGUID key = { static_cast<uint64_t>(effect->m_spellId) | WOWGUID_SPELL_QUERY_TAG };
    CreatureStats_C* stats = g_creatureDBCache.GetRecord(id, key, nullptr, nullptr, false);

    if (stats) {
        effect->m_displayId = stats->m_displayId[0];
        effect->m_pendingCacheId = 0;
        effect->LoadMountTransitionModel();
        effect->UpdateAttachment();
    }
}

void CEffect::AddMountTransition(uint32_t spellId, const SpellVisualKitRec* kit, const WOWGUID* guid) {
    this->m_sourceGuid = *guid;
    this->m_spellId = spellId;
    this->m_kitRec = kit;
    this->m_attachmentId = MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE;
    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(this->m_sourceGuid, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit) {
        return;
    }

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return;
    }

    this->m_pendingCacheId = 0;
    this->m_displayId = 0;

    for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
        if (spell.m_effect[i] == SPELL_EFFECT_APPLY_AURA && spell.m_effectAura[i] == SPELL_AURA_MOUNTED) {
            int32_t creatureId = spell.m_effectMiscValue[i];
            this->m_pendingCacheId = creatureId;
            WOWGUID key = { static_cast<uint64_t>(spellId) | WOWGUID_SPELL_QUERY_TAG };
            CreatureStats_C* stats = g_creatureDBCache.GetRecord(creatureId, key, &CEffect::MountTransitionCacheCB, this, false);

            if (stats) {
                this->m_displayId = stats->m_displayId[0];
                this->m_pendingCacheId = 0;
                break;
            }
        }
    }

    if (this->m_displayId ? this->LoadMountTransitionModel() : this->m_pendingCacheId) {
        this->LinkTo(&unit->m_effectList);
        this->m_refCount++;
        this->m_mountTransition = SpellVisualsStartMountTransition(unit);
        unit->StartMountTransition(this->m_mountTransition, this);
    }
}
