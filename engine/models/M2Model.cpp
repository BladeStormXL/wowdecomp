#include <algorithm>
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <span>
#include <type_traits>
#include <vector>
#include <xmmintrin.h>
#include <malloc.h>
#include "engine/base/Jobs.h"
#include "engine/models/M2Model.h"
#include "engine/base/Handle.h"
#include "engine/base/ObjectAlloc.h"
#include "engine/base/Profile.h"
#include "engine/base/SIMD.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/models/M2ModelGroup.h"
#include "engine/graphics/device/gpu-resources/CGxPool.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2ModelLight.h"
#include "engine/models/M2Scene.h"
#include "engine/models/ModelMaterials.h"
#include "engine/models/data/ModelTracks.h"
#include "engine/services/AsyncFile.h"
#include "engine/graphics/camera/Camera.h"
#include "engine/graphics/particles/ParticleSystem2.h"
#include "engine/graphics/particles/RibbonEmitter.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/storm/storm.h"
#include "engine/math/C33Matrix.h"
#include "engine/math/geometry/CAaRect.h"
#include "engine/math/geometry/CFacet.h"
#include "engine/math/CImVector.h"
#include "engine/math/cmath.h"
#include "game/data/db/DBClient.h"
#include "game/entities/units/Types.h"

static const uint32_t s_ribbonBlendModes[] = { 0, 1, 2, 10, 3, 4, 5 };

namespace {

/// What a track is worth while one sequence goes into another: `factor` is 1 where the one that goes out plays alone.
C3Vector Blend(float factor, const C3Vector& in, const C3Vector& out) {
    return ModelTrackValues::Between(in, out, factor);
}

float Blend(float factor, float in, float out) {
    return ModelTrackValues::Between(in, out, factor);
}

C4Quaternion Blend(float factor, const C4Quaternion& in, const C4Quaternion& out) {
    return C4Quaternion::Slerp(factor, in, out);
}

/**
 * Reads the tracks of a model where its sequences are: those of the file of the model, or those of its skeleton. Each has
 * the keys that came later of its own.
 */
class TrackReader {
    public:
    using LateKeys = std::vector<std::unique_ptr<const ModelSequenceKeys>>;

    /// @param wasDrawn    whether the values were read once: those that never change are then not read again
    TrackReader(const LateKeys& late, const uint32_t* loopTimes, size_t loops, bool wasDrawn)
        : m_late(late), m_first(late.empty() ? nullptr : late.front().get()), m_loopTimes(loopTimes, loops), m_keysOfStill(wasDrawn) {
    }

    /// Whether the value of a track has to be read.
    template <class T>
    bool Moves(const ModelTrack<T>& track) const {
        const size_t count = track.sequences.size();

        if (count != 1) {
            return count > 1;
        }

        const ModelSequenceKeys* const late = track.loop == ModelTrackBase::NO_LOOP ? m_first : nullptr;
        return (late ? late->Keys(track) : track.sequences[0]).times.size() > m_keysOfStill;
    }

    template <class T, class V>
    void Read(const ModelTrack<T>& track, const M2ModelBone& bone, M2ModelTrack<V>& value, const V& none) const {
        value.m_currentValue = ModelSampleTrack(track, this->At(bone.sequence), value.m_currentKey, none);

        if constexpr (!std::is_integral_v<V>) {
            if (bone.blendFactor != 0.0f && track.interpolation != ModelTrackBase::STEP && track.loop == ModelTrackBase::NO_LOOP) {
                ModelTrackTime before = this->At(bone.secondarySequence);
                before.outgoing = true;
                value.m_currentValue = Blend(bone.blendFactor, value.m_currentValue, ModelSampleTrack(track, before, value.m_secondaryKey, none));
            }
        }
    }

    /// Reads a track that has to be.
    template <class T, class V>
    void Follow(const ModelTrack<T>& track, const M2ModelBone& bone, M2ModelTrack<V>& value, const V& none) const {
        if (this->Moves(track)) {
            this->Read(track, bone, value, none);
        }
    }

    private:
    const ModelSequenceKeys* Late(uint32_t sequence) const {
        return sequence < m_late.size() ? m_late[sequence].get() : nullptr;
    }

    ModelTrackTime At(const M2ModelBoneSeq& sequence) const {
        return { sequence.m_animIndex, sequence.m_currentTime, m_loopTimes, this->Late(sequence.m_animIndex), m_first };
    }

    const LateKeys& m_late;
    /// The keys of the first sequence.
    const ModelSequenceKeys* const m_first;
    const std::span<const uint32_t> m_loopTimes;
    const size_t m_keysOfStill;
};

/// The moments of an event in a sequence.
std::span<const uint32_t> TimesOf(const CM2Shared& shared, const ModelEvent& event, uint32_t sequence) {
    const ModelTimeTrack& track = event.enabled;
    const uint32_t list = track.loop == ModelTrackBase::NO_LOOP ? sequence : 0;

    if (const ModelSequenceKeys* const late = shared.GetSequenceKeys(list); late && track.loop == ModelTrackBase::NO_LOOP) {
        return track.slot < late->times.size() ? late->times[track.slot] : std::span<const uint32_t>();
    }

    return list < track.sequences.size() ? track.sequences[list] : std::span<const uint32_t>();
}

/// The time a sequence of a bone is at. One that does not loop stays at its end.
uint32_t TimeIn(const ModelSequence& sequence, const M2ModelBoneSeq& state, uint32_t now, bool loops) {
    if (!loops) {
        if (static_cast<int32_t>(state.m_endTime - now) <= 0) {
            const int32_t elapsed = state.m_endTime - state.m_startTime;
            const int32_t current = static_cast<int32_t>(elapsed * state.m_speed) + state.m_startOffset;
            return current < 0 ? 0 : std::min(static_cast<uint32_t>(current), sequence.duration);
        }

        if (static_cast<int32_t>(state.m_startTime - now) > 0) {
            now = state.m_startTime;
        }
    }

    if (!sequence.duration) {
        return 0;
    }

    const int32_t elapsed = now - state.m_startTime;
    return static_cast<uint32_t>(static_cast<int32_t>(elapsed * state.m_speed) + state.m_startOffset) % sequence.duration;
}

/// The bone a light is on: the first one for a light on none.
uint16_t BoneOf(const ModelLight& light) {
    return light.bone == 0xFFFF ? 0 : light.bone;
}

CAaSphere SphereOf(const CAaBox& box, float radius) {
    CAaSphere sphere;
    sphere.c = C3Vector((box.b.x + box.t.x) * 0.5f, (box.b.y + box.t.y) * 0.5f, (box.b.z + box.t.z) * 0.5f);
    sphere.r = radius;
    return sphere;
}

} // namespace

/// By the count of bones of a vertex.
void (*const CM2Model::s_transformVertices[5])(CM2Model*, M2SkinSection*, uint8_t*, int32_t) = {
    CM2Model::TransformVertices_sse, CM2Model::TransformVerticesOneBone_sse, CM2Model::TransformVertices_sse, CM2Model::TransformVertices_sse, CM2Model::TransformVertices_sse
};

TSGrowableArray<C3Vector> CM2Model::s_collisionPositions;

TSGrowableArray<uint32_t> CM2Model::s_collisionCodes;

TSGrowableArray<M2ModelCallback> CM2Model::s_callbacks;

CM2ModelCall::CM2ModelCall() {
    this->m_type = EModelModQ::MODEL_COMMAND_NOT_QUEUED;
}

void CModelBatchList::Add(CM2Model* model, uint32_t batchIndex) {
    if (this->m_count < this->m_maxCount) {
        this->m_batches[this->m_count].m_model = model;
        this->m_batches[this->m_count].m_batchIndex = batchIndex;
        this->m_batches[this->m_count++].m_count = 1;
    }
}

void CM2Model::DetachFromScene() {
    if (this->m_scenePrev) {
        *this->m_scenePrev = this->m_sceneNext;
    }

    if (this->m_sceneNext) {
        this->m_sceneNext->m_scenePrev = this->m_scenePrev;
    }

    this->m_scenePrev = nullptr;
    this->m_sceneNext = nullptr;

    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        for (CM2ModelCall* call = this->m_modelCallList; call; call = call->m_next) {
            call->m_time -= this->m_scene->m_time;
        }
    } else {
        const size_t lights = this->m_shared->Model().lights.size();

        for (size_t i = 0; i < lights; i++) {
            CM2Light* light = &this->m_lights[i].m_light;
            light->Unlink();
            light->m_scene = nullptr;
        }
    }

    this->m_scene = nullptr;
}

uint32_t CM2Model::LackedLevels() const {
    uint32_t levels = 0;

    for (uint32_t i = 0; this->m_textures && i < this->m_shared->m_textureCount; i++) {
        levels += TextureLackedLevels(this->m_textures[i]);
    }

    for (const CM2Model* model = this->m_attachList; model; model = model->m_attachNext) {
        levels += model->LackedLevels();
    }

    return levels;
}

BOOL CM2Model::CanUpdateNonReadyTextures() {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return 0;
    }

    for (uint32_t i = 0; i < this->m_shared->m_textureCount; i++) {
        HTEXTURE texture = this->m_textures[i];

        if (texture && !TextureCanUpdate(texture) && !TextureIsReadyNow(this->m_textures[i])) {
            return 0;
        }
    }

    for (CM2Model* model = this->m_attachList; model; model = model->m_attachNext) {
        if (!model->CanUpdateNonReadyTextures()) {
            return 0;
        }
    }

    return 1;
}

void CM2Model::WaitForLoad(const char* reason) {
    // The file of the model, then its skin.
    if (this->m_shared->m_asyncObject) {
        AsyncFileReadWait(this->m_shared->m_asyncObject);
    }

    if (this->m_shared->m_asyncObject) {
        AsyncFileReadWait(this->m_shared->m_asyncObject);
    }

    STORM_ASSERT(this->m_shared->GetLoadState() != ModelLoadState::Loading);
    constexpr uint32_t LOADED = CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED | CM2Shared::SHARED_FLAGS::FLAG_SKIN_LOADED;

    if ((this->m_shared->m_flags & LOADED) != LOADED) {
        return;
    }

    if (this->m_creationFlags & INSTANCE_FLAGS::INSTANCE_INITIALIZE_ON_DEMAND) {
        STORM_ASSERT(!(m_runtimeFlags & M2_FLAGS::M2_INITIALIZED));
        this->InitializeLoaded();
    } else {
        STORM_ASSERT(m_runtimeFlags & M2_FLAGS::M2_INITIALIZED);
    }
}

void CM2Model::SetAnimating(int32_t animating) {
    STORM_ASSERT(m_scenePrev);
    STORM_ASSERT(*m_scenePrev == this);

    if (this->m_creationFlags & INSTANCE_FLAGS::INSTANCE_INITIALIZE_ON_DEMAND) {
        if (!animating) {
            goto unlink;
        }

        this->EnsureInitialized();
    }

    if (animating) {
        if (!this->m_animatePrev) {
            CM2Model** head = &this->m_scene->m_animateList;
            this->m_animatePrev = head;
            this->m_animateNext = *head;
            *head = this;

            if (this->m_animateNext) {
                this->m_animateNext->m_animatePrev = &this->m_animateNext;
            }
        }

        return;
    }

unlink:
    if (this->m_animatePrev) {
        *this->m_animatePrev = this->m_animateNext;

        if (this->m_animateNext) {
            this->m_animateNext->m_animatePrev = this->m_animatePrev;
        }

        this->m_animatePrev = nullptr;
        this->m_animateNext = nullptr;
    }
}

static int32_t BatchesMatch(const M2Batch* a, const M2Batch* b, const M2SkinSection* sectionA, const M2SkinSection* sectionB) {
    return a->m_colorIndex == b->m_colorIndex && a->m_materialIndex == b->m_materialIndex && a->m_textureComboIndex == b->m_textureComboIndex && a->m_textureWeightComboIndex == b->m_textureWeightComboIndex && a->m_textureTransformComboIndex == b->m_textureTransformComboIndex && sectionA->boneComboIndex == sectionB->boneComboIndex;
}

void CM2Model::SetSequenceCallback(M2SequenceCallback callback, uint64_t param) {
    if (this->m_sequenceCallback == callback && this->m_sequenceCallbackParam == param) {
        return;
    }

    this->m_sequenceCallbackParam = param;
    this->m_sequenceCallback = callback;

    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return;
    }

    const ModelData& data = this->m_shared->Model();

    if (callback) {
        this->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_400000;
    } else if (data.skeleton->sequences.size() <= 1 && (!this->m_eventCallback || data.events.empty())) {
        this->m_runtimeFlags &= ~M2_FLAGS::M2_UNKNOWN_400000;
    }
}

void CM2Model::SetEventCallback(M2EventCallback callback, uint64_t param) {
    if (this->m_eventCallback == callback && this->m_eventCallbackParam == param) {
        return;
    }

    this->m_eventCallbackParam = param;
    this->m_eventCallback = callback;

    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return;
    }

    const ModelData& data = this->m_shared->Model();

    if (!callback || data.events.empty()) {
        if (!this->m_sequenceCallback && data.skeleton->sequences.size() <= 1) {
            this->m_runtimeFlags &= ~M2_FLAGS::M2_UNKNOWN_400000;
        }
    } else {
        this->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_400000;
    }
}

void CM2Model::SetLightEnabled(uint32_t lightIndex, uint32_t enabled) {
    if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        STORM_ASSERT(lightIndex < this->m_shared->Model().lights.size());
        this->m_lights[lightIndex].m_enabled = enabled;
        return;
    }

    CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

    if (call) {
        call->m_type = EModelModQ::MODEL_SET_LIGHT_ENABLED;
        call->m_next = nullptr;
        call->m_time = this->m_scene->m_time;
        call->m_args[0] = lightIndex;
        call->m_args[1] = enabled;
        *this->m_modelCallTail = call;
        this->m_modelCallTail = &call->m_next;
    }
}

HCAMERA CM2Model::GetCameraByIndex(uint32_t cameraIndex) {
    if (!this->EnsureInitialized()) {
        return nullptr;
    }

    STORM_ASSERT(cameraIndex < this->m_shared->Model().cameras.size());
    return this->m_cameras[cameraIndex].m_camera;
}

BOOL CM2Model::HasLiveRibbons() {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return 0;
    }

    int32_t count = this->m_shared->m_data->ribbons.count;

    for (int32_t i = 0; i < count; i++) {
        if (!this->m_ribbonEmitters[i]->IsDead()) {
            return 1;
        }
    }

    return 0;
}

void CM2Model::SetRibbonsEnabled(uint32_t enabled) {
    if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        int32_t count = this->m_shared->m_data->ribbons.count;

        for (int32_t i = 0; i < count; i++) {
            this->m_ribbonEmitters[i]->SetUserEnabled(enabled);
        }

        return;
    }

    CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

    if (call) {
        call->m_type = EModelModQ::MODEL_SET_RIBBONS_ENABLED;
        call->m_next = nullptr;
        call->m_time = this->m_scene->m_time;
        call->m_args[0] = enabled;
        *this->m_modelCallTail = call;
        this->m_modelCallTail = &call->m_next;
    }
}

uint32_t CM2Model::GetParticleEmitterCount() const {
    return this->m_particleEmitters ? this->m_shared->m_data->particles.count : 0;
}

BOOL CM2Model::HasLiveParticles() {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return 0;
    }

    uint32_t count = this->m_shared->m_data->particles.count;

    for (uint32_t i = 0; i < count; i++) {
        if (this->m_particleEmitters[i]->HasLiveParticles()) {
            return 1;
        }
    }

    return 0;
}

uint32_t CM2Model::GetInstanceCountMax() {
    if (!this->EnsureInitialized()) {
        return 1;
    }

    return this->m_shared->DrawsInGroups() ? 0xFFFFFFFF : 1;
}

uint32_t CM2Model::GetCurrentLightCount() {
    this->EnsureInitialized();

    CM2Lighting* lighting = this->m_currentLighting;

    return lighting ? lighting->m_lightCount : 0;
}

void CM2Model::ChangeEmittersFrameOfReference(const C44Matrix* matrix) {
    M2Data* data = this->m_shared->m_data;

    for (uint32_t i = 0; i < data->particles.count; i++) {
        this->m_particleEmitters[i]->ChangeFrameOfReference(matrix);
    }

    for (uint32_t i = 0; i < data->ribbons.count; i++) {
        this->m_ribbonEmitters[i]->ChangeFrameOfReference(matrix);
    }
}

void CM2Model::ChangeFrameOfReference(const C44Matrix* matrix) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return;
    }

    if (matrix) {
        const C44Matrix* previous = this->m_frameOfReference;
        this->m_frameOfReference = matrix;

        if (!previous) {
            C44Matrix inverse = matrix->AffineInverse();
            this->ChangeEmittersFrameOfReference(&inverse);
        }
    } else {
        if (this->m_frameOfReference) {
            this->ChangeEmittersFrameOfReference(this->m_frameOfReference);
        }

        this->m_frameOfReference = nullptr;
    }

    for (CM2Model* model = this->m_attachList; model; model = model->m_attachNext) {
        if (model->m_attachmentIndex != 0xFFFF) {
            model->ChangeFrameOfReference(matrix);
        }
    }
}

void CM2Model::LinkToCallbackListTail() {
    CM2Shared* shared = this->m_shared;
    this->m_callbackPrev = shared->m_callbackListTail;
    this->m_callbackNext = nullptr;
    *shared->m_callbackListTail = this;
    this->m_shared->m_callbackListTail = &this->m_callbackNext;
}

void CM2Model::UnlinkFromCallbackList() {
    if (!this->m_callbackPrev) {
        return;
    }

    *this->m_callbackPrev = this->m_callbackNext;

    if (this->m_callbackNext) {
        this->m_callbackNext->m_callbackPrev = this->m_callbackPrev;
    } else {
        this->m_shared->m_callbackListTail = this->m_callbackPrev;
    }

    this->m_callbackPrev = nullptr;
    this->m_callbackNext = nullptr;
}

bool CM2Model::CanGroupBatches() const {
    if (!(M2GetCacheFlags() & CM2Cache::CACHE_FLAGS::CACHE_BATCH_DOODADS) || !(this->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_10)) {
        return false;
    }

    const CM2Lighting* lighting = this->m_currentLighting;
    return !lighting || !lighting->m_lightCount;
}

BOOL CM2Model::IsBatchDoodadCompatible(M2Batch* batch) {
    return (batch->m_flags & M2Batch::FLAGS::DOODAD_BATCHABLE) && this->CanGroupBatches();
}

void CM2Model::ComputeLoadProgress(int64_t& loaded, int64_t& total) {
    SFile::FileGetIsLocalAmount(this->m_shared->m_fileName, loaded, total);
    total++;

    if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        loaded++;

        for (uint32_t i = 0; i < this->m_shared->m_textureCount; i++) {
            if (this->m_textures[i]) {
                TextureComputeLoadProgress(this->m_textures[i], loaded, total);
            }
        }
    }

    for (CM2Model* model = this->m_attachList; model; model = model->m_attachNext) {
        model->ComputeLoadProgress(loaded, total);
    }
}

CM2Lighting::CM2Lighting() {
    this->m_sphere4.c.x = 0.0f;
    this->m_sphere4.r = 0.0f;
    this->m_sphere4.c.y = 0.0f;
    this->m_sphere4.c.z = 0.0f;
    this->m_redDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_greenDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_blueDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_luminanceDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_diffuseColorSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunAmbient = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunDiffuse = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunSpecular = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunDir = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_fogColor = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_liquidPlane.n.x = 0.0f;
    this->m_liquidPlane.n.y = 0.0f;
    this->m_liquidPlane.n.z = 1.0f;
    this->m_liquidPlane.d = 0.0f;
}

M2ModelLight::M2ModelLight() {
    this->m_enabled = 1;
}

M2ModelParticle::M2ModelParticle() {
    this->m_emitting = 1;
    this->m_active = 1;
    this->m_burstFired = 0;
    this->m_serialUpdate = 0;
}

static void __fastcall ComputeWorldTransformBasis(C44Matrix* matrix, const C3Vector& up) {
    float bx = matrix->a2 * up.y - matrix->a1 * up.z;
    float by = matrix->a0 * up.z - matrix->a2 * up.x;
    float bz = matrix->a1 * up.x - up.y * matrix->a0;
    matrix->b0 = bx;
    matrix->b1 = by;
    matrix->b2 = bz;

    float length = matrix->b2 * matrix->b2 + matrix->b1 * matrix->b1 + matrix->b0 * matrix->b0;

    if (length > 0.00000023841858f) {
        float scale = 1.0f / CMath::sqrt_(length);
        matrix->b0 = matrix->b0 * scale;
        matrix->b1 = scale * matrix->b1;
        matrix->b2 = scale * matrix->b2;
    }

    float ax = matrix->b1 * up.z - up.y * matrix->b2;
    float ay = up.x * matrix->b2 - matrix->b0 * up.z;
    float az = matrix->b0 * up.y - up.x * matrix->b1;
    matrix->a0 = ax;
    matrix->a1 = ay;
    matrix->a2 = az;
    matrix->c0 = up.x;
    matrix->c1 = up.y;
    matrix->c2 = up.z;
}

void CM2Model::FreeExternalResources() {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return;
    }

    M2Data* data = this->m_shared->m_data;
    const ModelData& model = this->m_shared->Model();
    this->ReleaseMaterials();

    if (this->m_bones) {
        for (uint32_t i = 0; i < this->GetBoneCount(); i++) {
            SIMD::FreeA16(this->m_bones[i].proceduralTransform);
        }
    }

    if (this->m_textures) {
        for (uint32_t i = 0; i < model.textures.size(); i++) {
            if (this->m_textures[i]) {
                HandleClose(reinterpret_cast<HOBJECT>(this->m_textures[i]));
            }
        }
    }

    if (this->m_lights) {
        for (uint32_t i = 0; i < model.lights.size(); i++) {
            this->m_lights[i].m_light.SetVisible(0);
        }
    }

    if (this->m_cameras) {
        for (uint32_t i = 0; i < model.cameras.size(); i++) {
            M2ModelCamera* camera = &this->m_cameras[i];

            if (camera->m_camera) {
                HandleClose(reinterpret_cast<HOBJECT>(camera->m_camera));
            }
        }
    }

    for (uint32_t i = 0; i < data->ribbons.count; i++) {
        this->m_ribbonEmitters[i]->~CRibbonEmitter();
        this->m_ribbonEmitters[i] = nullptr;
    }

    for (uint32_t i = 0; i < data->particles.count; i++) {
        this->m_particleEmitters[i]->~CParticleEmitter2();
        this->m_particleEmitters[i] = nullptr;
    }
}

int32_t CM2Model::Release() {
    STORM_ASSERT((int) m_refCount > 0);

    if (this->m_refCount-- == 1) {
        STORM_ASSERT(g_modelPool);
        g_modelPool->Delete(this);
        return 0;
    }

    return this->m_refCount;
}

uint32_t CM2Model::IsLoaded(BOOL wait, int32_t attachments) {
    if (this->m_creationFlags & INSTANCE_FLAGS::INSTANCE_INITIALIZE_ON_DEMAND) {
        STORM_ASSERT(attachments == 0);

        if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
            return 1;
        }

        if (wait) {
            this->WaitForLoad(nullptr);
        }

        uint32_t sharedFlags = this->m_shared->m_flags;

        return (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) | (((sharedFlags & (2 * sharedFlags)) >> 1) & 1);
    }

    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) && wait) {
        this->WaitForLoad(nullptr);
    }

    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return 0;
    }

    if (!attachments || (this->m_runtimeFlags & M2_FLAGS::M2_ATTACHMENTS_LOADED)) {
        return 1;
    }

    for (CM2Model* model = this->m_attachList; model; model = model->m_attachNext) {
        if (!model->IsLoaded(wait, 1)) {
            return 0;
        }
    }

    this->m_runtimeFlags |= M2_FLAGS::M2_ATTACHMENTS_LOADED;

    return 1;
}

BOOL CM2Model::IsDrawable(BOOL wait, int32_t recursive) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) && wait) {
        this->WaitForLoad(nullptr);
    }

    if (!(this->m_runtimeFlags & M2_FLAGS::M2_DRAWABLE)) {
        if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
            return 0;
        }

        for (uint32_t i = 0; i < this->m_shared->m_textureCount; i++) {
            if (this->m_textures[i] && !TextureGetGxTex(this->m_textures[i], wait, nullptr)) {
                return 0;
            }
        }

        this->m_runtimeFlags |= M2_FLAGS::M2_DRAWABLE;
    }

    if (recursive && !(this->m_runtimeFlags & M2_FLAGS::M2_ATTACHMENTS_DRAWABLE)) {
        for (CM2Model* model = this->m_attachList; model; model = model->m_attachNext) {
            if (!model->IsDrawable(wait, 1)) {
                return 0;
            }
        }

        this->m_runtimeFlags |= M2_FLAGS::M2_ATTACHMENTS_DRAWABLE;
    }

    return 1;
}

void CM2Model::LinkToAsyncHeadRecursive(int32_t textures) {
    CAsyncObject* object = this->m_shared->m_asyncObject;

    if (object && !object->isCurrent && !object->isRead && !object->isProcessed) {
        AsyncFileReadLinkObject(object, 1);
    }

    if ((this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) && textures) {
        for (uint32_t i = 0; i < this->m_shared->m_textureCount; i++) {
            if (this->m_textures[i]) {
                TextureIncreasePriority(this->m_textures[i]);
            }
        }
    }

    for (CM2Model* model = this->m_attachList; model; model = model->m_attachNext) {
        model->LinkToAsyncHeadRecursive(textures);
    }
}

void CM2Model::LinkToAsyncHead(int32_t textures) {
    AsyncFile::EnterQueueLock();
    this->LinkToAsyncHeadRecursive(textures);
    AsyncFile::LeaveQueueLock();
}

void CM2Model::UpdateLoaded() {
    CM2Model* model = this;

    do {
        if (!model->IsLoaded(0, !(model->m_creationFlags & INSTANCE_FLAGS::INSTANCE_INITIALIZE_ON_DEMAND))) {
            break;
        }

        if (model->m_loadedCallback) {
            model->m_loadedCallback(model, model->m_loadedArg);
            model->m_loadedCallback = nullptr;
        }

        model = model->m_attachParent;
    } while (model);
}

void CM2Model::SetLoadedCallback(void (*callback)(CM2Model*, void*), void* arg) {
    this->m_loadedCallback = callback;
    this->m_loadedArg = arg;
    this->UpdateLoaded();
}

void CM2Model::SetWorldTransform(const C3Vector& position, float rotation, float scale) {
    C44Matrix& matrix = this->m_worldTransform;
    matrix.Identity();
    matrix.RotateAroundZ(rotation);
    matrix.Scale(scale);
    matrix.d0 = position.x;
    matrix.d1 = position.y;
    this->m_runtimeFlags |= M2_FLAGS::M2_WORLD_TRANSFORM_VALID;
    matrix.d2 = position.z;
}

void CM2Model::ReplaceTexture(uint32_t type, HTEXTURE texture) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_REPLACE_TEXTURE;
            call->m_next = nullptr;
            call->m_time = this->m_scene->m_time;
            call->m_args[0] = type;
            call->m_args[1] = texture ? reinterpret_cast<uintptr_t>(HandleDuplicate(reinterpret_cast<HOBJECT>(texture))) : 0;
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }

        return;
    }

    M2Data* data = this->m_shared->m_data;
    const std::span<const ModelTexture> textures = this->m_shared->Model().textures;
    this->ReleaseMaterials();

    for (uint32_t i = 0; i < textures.size(); i++) {
        if (textures[i].kind != type) {
            continue;
        }

        if (this->m_textures[i]) {
            HandleClose(reinterpret_cast<HOBJECT>(this->m_textures[i]));
        }

        if (texture) {
            this->m_textures[i] = reinterpret_cast<HTEXTURE>(HandleDuplicate(reinterpret_cast<HOBJECT>(texture)));

            if (!TextureGetGxTex(this->m_textures[i], 0, nullptr)) {
                this->m_runtimeFlags &= ~M2_FLAGS::M2_DRAWABLE;
            }
        } else {
            this->m_textures[i] = nullptr;
        }
    }

    for (uint32_t i = 0; i < data->ribbons.count; i++) {
        this->m_ribbonEmitters[i]->ReplaceTexture(type, texture);
    }

    for (uint32_t i = 0; i < data->particles.count; i++) {
        if (data->textures[data->particles[i].m_textureIndex].m_type == type) {
            this->m_particleEmitters[i]->SetTexture(texture);
        }
    }

    this->m_runtimeFlags &= ~M2_FLAGS::M2_UNKNOWN_10;
}

float CM2Model::GetBatchAlpha(const M2Batch& batch) const {
    const M2Data& data = *this->m_shared->m_data;
    float alpha = this->m_alpha;

    if (batch.m_colorIndex < data.colors.count) {
        alpha *= this->m_colors[batch.m_colorIndex].m_alphaTrack.m_currentValue;
    }

    if (batch.m_textureCount) {
        alpha *= this->m_textureWeights[data.textureWeightCombos[batch.m_textureWeightComboIndex]].m_currentValue;
    }

    return alpha;
}

bool CM2Model::IsBatchTransparent(const M2Data& data, const M2Batch& batch, float alpha) {
    return data.materials[batch.m_materialIndex - batch.m_materialLayer].m_blendMode > M2BLEND_ALPHA_KEY || alpha < 0.99999f;
}

void CM2Model::UpdateMaterials(WorldRenderer& renderer) {
    JOBS_ASSERT_SERIAL();
    STORM_ASSERT(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED);
    const uint32_t replacements = TextureReplacements();
    const int32_t frame = g_theGxDevicePtr->m_frameCount;

    if (this->m_materials && this->m_materialsFixed && this->m_materialReplacements == replacements) {
        this->m_materialsFrame = frame;
        return;
    }

    ModelMaterials& materials = this->m_shared->GetMaterials();
    const M2Array<M2Texture>& textures = this->m_shared->m_data->textures;
    this->m_materialsFrame = -1;

    if (!this->m_materials || this->m_materialReplacements != replacements) {
        static std::vector<uint32_t> s_words;
        s_words.clear();

        for (const uint32_t place : materials.Textures()) {
            uint32_t& word = s_words.emplace_back(0);

            if (!this->m_textures[place]) {
                continue;
            }

            CGxTex* const texture = TextureGetGxTex(this->m_textures[place], 0, nullptr);
            word = texture ? renderer.TextureWord(texture) : 0;

            // It is on its way, or there is no number left for it: 0 would be black.
            if (!(word & GXVK_TEXTURE_NUMBER_MASK)) {
                return;
            }

            // Models of other files may share the texture and repeat it otherwise.
            word = WrapTextureWord(word, textures[place].m_flags & 1, textures[place].m_flags & 2);
        }

        if (!this->m_materials || !ModelMaterials::Matches(*this->m_materials, s_words)) {
            this->ReleaseMaterials();
            this->m_materials = materials.Acquire(renderer, s_words);

            if (!this->m_materials) {
                return;
            }
        }

        this->m_materialReplacements = replacements;
        this->m_materialsFixed = std::ranges::none_of(materials.Textures(), [&](uint32_t place) { return textures[place].m_type && this->m_textures[place]; });
    }

    const bool settled = std::ranges::all_of(materials.Textures(), [&](uint32_t place) {
        // Those the file names are written once.
        if (!textures[place].m_type || !this->m_textures[place]) {
            return true;
        }

        const CGxTex* const texture = TextureGetGxTex(this->m_textures[place], 0, nullptr);
        return texture && !texture->m_needsUpdate && texture->m_writtenFrame != frame;
    });
    this->m_materialsFrame = settled ? frame : -1;
}

ModelMaterial CM2Model::GetMaterial(uint32_t batch, const M2SkinSection& section) const {
    if (this->m_materialsFrame != g_theGxDevicePtr->m_frameCount) {
        return {};
    }

    // One made of several has what they share.
    const uint32_t inSkin = this->m_optGeo ? this->m_optGeo->m_batchRanges[batch].m_first : batch;
    return this->m_shared->m_materials->Find(*this->m_materials, inSkin, section.boneInfluences);
}

static uint32_t s_materialReleases;

uint32_t CM2Model::MaterialReleases() {
    return s_materialReleases;
}

void CM2Model::ReleaseMaterials() {
    if (!this->m_materials) {
        return;
    }

    JOBS_ASSERT_SERIAL();
    s_materialReleases++;
    this->m_shared->m_materials->Release(g_theGxDevicePtr ? g_theGxDevicePtr->World() : nullptr, this->m_materials);
    this->m_materials = nullptr;
    this->m_materialsFrame = -1;
}

void CM2Model::ReplaceParticleColor(uint32_t id, CImVector color0, CImVector color1, CImVector color2) {
    if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        M2Data* data = this->m_shared->m_data;

        for (uint32_t i = 0; i < data->particles.count; i++) {
            if (data->particles[i].m_colorIndex == id) {
                this->m_particleEmitters[i]->SetParticleColors(color0, color1, color2);
            }
        }

        return;
    }

    CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

    if (call) {
        call->m_type = EModelModQ::MODEL_REPLACE_PARTICLE_COLOR;
        call->m_next = nullptr;
        call->m_time = this->m_scene->m_time;
        call->m_args[0] = id;
        call->m_args[1] = *reinterpret_cast<uint32_t*>(&color0);
        call->m_args[2] = *reinterpret_cast<uint32_t*>(&color1);
        call->m_args[3] = *reinterpret_cast<uint32_t*>(&color2);
        *this->m_modelCallTail = call;
        this->m_modelCallTail = &call->m_next;
    }
}

CAaBox CM2Model::GetMaxBoundingBoxPlusAttachments() {
    this->EnsureInitialized();

    CAaBox box = this->m_shared->Model().bounds;

    for (CM2Model* model = this->m_attachList; model; model = model->m_attachNext) {
        CAaBox child = model->GetMaxBoundingBoxPlusAttachments();

        if (child.t.x < child.b.x && child.b.y > child.t.y && child.t.z < child.b.z) {
            continue;
        }

        const CAaBox& extent = this->m_shared->Model().bounds;
        float sizeX = child.t.x - child.b.x;
        float sizeY = child.t.y - child.b.y;
        float sizeZ = child.t.z - child.b.z;
        CAaBox grown;
        grown.b.x = extent.b.x - sizeX;
        grown.b.y = extent.b.y - sizeY;
        grown.b.z = extent.b.z - sizeZ;
        grown.t.x = sizeX + extent.t.x;
        grown.t.y = sizeY + extent.t.y;
        grown.t.z = sizeZ + extent.t.z;
        box |= grown;
    }

    return box;
}

CAaSphere CM2Model::GetMaxBoundingSpherePlusAttachments() {
    this->EnsureInitialized();

    CAaSphere sphere = SphereOf(this->m_shared->Model().bounds, this->m_shared->Model().radius);

    float radius = 0.0f;

    for (CM2Model* model = this->m_attachList; model; model = model->m_attachNext) {
        CAaSphere child = model->GetMaxBoundingSpherePlusAttachments();

        if (child.r > radius) {
            radius = child.r;
        }
    }

    sphere.r = radius + sphere.r;

    return sphere;
}

CAaBox CM2Model::GetCurrentBoundingBox() {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) || !(this->m_runtimeFlags & M2_FLAGS::M2_WORLD_TRANSFORM_VALID)) {
        CAaBox result;
        result.b.x = FLT_MAX;
        result.b.y = FLT_MAX;
        result.b.z = FLT_MAX;
        result.t.x = -FLT_MAX;
        result.t.y = -FLT_MAX;
        result.t.z = -FLT_MAX;
        return result;
    }

    const ModelData& data = this->m_shared->Model();
    C44Matrix matrix;

    const uint16_t sequence = this->m_bones->sequence.m_sequenceIndex;

    if (!data.emitters.empty() || sequence >= data.skeleton->sequences.size()) {
        const C44Matrix* world = &this->m_worldTransform;

        if (this->m_attachParent) {
            matrix = this->m_matrixF4 * this->m_scene->m_viewInv;
            world = &matrix;
        }

        return CAaBox::Transform(data.bounds, *world);
    }

    const CAaBox& extent = data.skeleton->sequences[sequence].bounds;
    CAaBox box;

    if (extent.IsInverted()) {
        box = extent;
    } else {
        const C44Matrix* world = &this->m_worldTransform;

        if (this->m_attachParent) {
            matrix = this->m_matrixF4 * this->m_scene->m_viewInv;
            world = &matrix;
        }

        box = CAaBox::Transform(extent, *world);
    }

    for (uint32_t i = 0; this->m_ribbonEmitters && i < data.ribbons.size(); i++) {
        box = box | this->m_ribbonEmitters[i]->GetWorldBounds();
    }

    return box;
}

CAaBox CM2Model::GetSplitBodyBoundingBox(uint32_t boneId) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) || !(this->m_runtimeFlags & M2_FLAGS::M2_WORLD_TRANSFORM_VALID)) {
        CAaBox result;
        result.b.x = FLT_MAX;
        result.b.y = FLT_MAX;
        result.t.x = -FLT_MAX;
        result.b.z = FLT_MAX;
        result.t.y = -FLT_MAX;
        result.t.z = -FLT_MAX;
        return result;
    }

    const ModelData& data = this->m_shared->Model();
    const SkeletonData& skeleton = *data.skeleton;
    C44Matrix matrix;

    if (!data.emitters.empty()) {
        const C44Matrix* world = &this->m_worldTransform;

        if (this->m_attachParent) {
            matrix = this->m_matrixF4 * this->m_scene->m_viewInv;
            world = &matrix;
        }

        return CAaBox::Transform(data.bounds, *world);
    }

    const size_t count = skeleton.sequences.size();
    const uint16_t boneIndex = this->FindBone(boneId);

    if (count <= 1 || !boneIndex || boneIndex == SkeletonData::NONE || this->m_bones[boneIndex].sequence.m_sequenceIndex >= count || this->m_bones->sequence.m_sequenceIndex >= count) {
        return this->GetCurrentBoundingBox();
    }

    CAaBox box = skeleton.sequences[this->m_bones->sequence.m_sequenceIndex].bounds;
    box |= skeleton.sequences[this->m_bones[boneIndex].sequence.m_sequenceIndex].bounds;

    if (box.IsValid()) {
        const C44Matrix* world = &this->m_worldTransform;

        if (this->m_attachParent) {
            matrix = this->m_matrixF4 * this->m_scene->m_viewInv;
            world = &matrix;
        }

        box = CAaBox::Transform(box, *world);
    }

    for (uint32_t i = 0; this->m_ribbonEmitters && i < data.ribbons.size(); i++) {
        box |= this->m_ribbonEmitters[i]->GetWorldBounds();
    }

    return box;
}

void CM2Model::UnoptimizeVisibleGeometry() {
    M2ModelOptGeo* optGeo = this->m_optGeo;

    if (!optGeo) {
        return;
    }

    if (optGeo->m_indexBuf) {
        CGxBuf* buf = optGeo->m_indexBuf;

        if (buf != g_theGxDevicePtr->BufStream(buf->m_pool->m_target, 0, 0)) {
            g_theGxDevicePtr->BufDestroy(buf);
        }
    }

    if (this->m_optGeo->m_indexPool) {
        g_theGxDevicePtr->PoolDestroy(this->m_optGeo->m_indexPool);
    }

    SMemFree(this->m_optGeo, __FILE__, __LINE__, 0);
    this->m_optGeo = nullptr;
}

BOOL CM2Model::HasSequence(uint32_t id) {
    this->EnsureInitialized();

    return this->m_shared->Model().skeleton->FindSequence(id) != SkeletonData::NONE;
}

uint32_t CM2Model::ResolveSequenceFallback(uint32_t id) {
    if (id >= ANIM_COUNT) {
        return INVALID_ANIMATION;
    }

    this->EnsureInitialized();

    int32_t visited[ANIM_COUNT];
    memset(visited, 0, sizeof(visited));

    if (this->HasSequence(id)) {
        return id;
    }

    while (id < ANIM_COUNT) {
        AnimationDataRec* rec = g_animationDataDB.GetRecord(id);

        if (visited[id] || !rec) {
            break;
        }

        uint32_t fallback = rec->m_fallback;

        if (id == fallback) {
            break;
        }

        visited[id] = 1;
        id = fallback;

        if (this->HasSequence(fallback)) {
            return id;
        }
    }

    return INVALID_ANIMATION;
}

BOOL CM2Model::IsSequenceLoaded(uint32_t id) {
    if (id >= ANIM_COUNT) {
        return 0;
    }

    this->EnsureInitialized();

    return this->ResolveSequenceFallback(id) != 0xFFFFFFFF;
}

uint16_t CM2Model::FindSequenceIndex(uint32_t id, int32_t variation) const {
    const SkeletonData& skeleton = *this->m_shared->Model().skeleton;
    uint16_t index = skeleton.FindSequence(id);

    while (index < skeleton.sequences.size() && variation) {
        index = skeleton.sequences[index].variationNext;
        variation--;
    }

    return index < skeleton.sequences.size() ? index : SkeletonData::NONE;
}

uint32_t CM2Model::FindSequenceVariationCount(uint32_t id) const {
    const SkeletonData& skeleton = *this->m_shared->Model().skeleton;
    uint32_t count = 0;

    // No more than there are sequences: the variations of a file may come back to the first.
    for (uint16_t index = skeleton.FindSequence(id); index < skeleton.sequences.size() && count < skeleton.sequences.size(); index = skeleton.sequences[index].variationNext) {
        count++;
    }

    return count;
}

uint32_t CM2Model::GetSequenceVariationCount(uint32_t id) {
    this->EnsureInitialized();

    return this->FindSequenceVariationCount(id);
}

M2SequenceFallback* CM2Model::SequenceFallbackById(M2SequenceFallback* result, uint32_t id) {
    STORM_ASSERT(m_runtimeFlags & M2_FLAGS::M2_INITIALIZED);

    const SkeletonData& skeleton = *this->m_shared->Model().skeleton;
    uint32_t defaultId;

    if (this->HasSequence(ANIM_STAND)) {
        defaultId = ANIM_STAND;
    } else if (this->HasSequence(ANIM_CLOSED)) {
        defaultId = ANIM_CLOSED;
    } else {
        defaultId = skeleton.sequences.empty() ? INVALID_ANIMATION : skeleton.sequences[0].id;
    }

    int32_t visited[ANIM_COUNT];
    memset(visited, 0, sizeof(visited));

    int32_t direction = 1;
    int32_t reversals = 0;

    if (!this->HasSequence(id)) {
        uint32_t fallback;

        do {
            AnimationDataRec* rec = g_animationDataDB.GetRecord(id);

            if (id >= ANIM_COUNT || visited[id] || !rec || id == (fallback = rec->m_fallback)) {
                result->m_id = defaultId;
                result->m_mode = M2SequenceFallback::MODE_NORMAL;
                return result;
            }

            int32_t flags = rec->m_flags;
            visited[id] = 1;
            id = fallback;

            if (flags & AnimationDataRec::ANIM_FLAG_REVERSE_FALLBACK) {
                reversals += direction;
                direction = -direction;
            }

            if (flags & AnimationDataRec::ANIM_FLAG_FREEZE_FALLBACK) {
                reversals += direction;
                direction = 0;
            }
        } while (!this->HasSequence(fallback));

        if (direction <= 0) {
            result->m_id = id;

            if (direction >= 0) {
                result->m_mode = reversals > 0 ? M2SequenceFallback::MODE_REVERSE_FREEZE : M2SequenceFallback::MODE_FREEZE;
            } else {
                result->m_mode = M2SequenceFallback::MODE_REVERSE;
            }

            return result;
        }
    }

    result->m_id = id;
    result->m_mode = M2SequenceFallback::MODE_NORMAL;
    return result;
}

uint32_t CM2Model::GetBoneCount() const {
    // A model without bones moves as one.
    return std::max(this->m_shared->Model().skeleton->bones.Count(), 1u);
}

uint16_t CM2Model::FindBone(uint32_t boneId) const {
    const std::span<const uint16_t> keyBones = this->m_shared->Model().skeleton->keyBones;

    if (boneId == M2_KEY_BONE_NONE) {
        return 0;
    }

    return boneId < keyBones.size() ? keyBones[boneId] : SkeletonData::NONE;
}

BOOL CM2Model::HasBone(uint32_t boneId) {
    this->EnsureInitialized();

    return this->m_shared->Model().skeleton->bones.Count() && this->FindBone(boneId) != SkeletonData::NONE;
}

C3Vector CM2Model::GetBonePivot(uint32_t boneId) {
    if (!this->EnsureInitialized()) {
        return C3Vector(0.0f, 0.0f, 0.0f);
    }

    const std::span<const C3Vector> pivots = this->m_shared->Model().skeleton->bones.pivot;
    const uint16_t boneIndex = this->FindBone(boneId);

    STORM_ASSERT(boneIndex < this->GetBoneCount());

    if (boneIndex < pivots.size()) {
        return pivots[boneIndex];
    }

    return C3Vector(0.0f, 0.0f, 0.0f);
}

void CM2Model::SetBoneFlags(uint32_t boneId, uint32_t flags, uint32_t mask) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_SET_BONE_FLAGS;
            call->m_next = nullptr;
            call->m_time = this->m_scene->m_time;
            call->m_args[0] = boneId;
            call->m_args[1] = flags;
            call->m_args[2] = mask;
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }

        return;
    }

    const uint16_t index = this->FindBone(boneId);

    if (index < this->GetBoneCount()) {
        this->m_bones[index].flags = (mask & flags) | (static_cast<uint16_t>(this->m_bones[index].flags) & ~mask);
    }
}

int32_t CM2Model::GetBoneSequenceInfo(uint32_t boneId, M2BoneSequenceInfo& info) {
    if (!this->EnsureInitialized()) {
        return 0;
    }

    const uint16_t boneIndex = this->FindBone(boneId);

    STORM_ASSERT(boneIndex < this->GetBoneCount());

    if (boneIndex >= this->GetBoneCount()) {
        return 0;
    }

    M2ModelBone* bone = &this->m_bones[boneIndex];
    info.m_sequenceId = bone->sequenceId;
    info.m_variationIndex = bone->variationIndex;
    info.m_time = bone->sequence.m_startOffset + static_cast<uint32_t>((this->m_scene->m_time - bone->sequence.m_startTime) * bone->sequence.m_speed);
    info.m_speed = bone->sequence.m_speed;
    info.m_startTime = bone->sequence.m_startTime;
    info.m_endTime = bone->sequence.m_endTime;
    info.m_finished = bone->sequence.m_finished;

    uint16_t sequenceIndex = bone->sequence.m_sequenceIndex;

    if (sequenceIndex == 0xFFFF || info.m_time < this->m_shared->Model().skeleton->sequences[sequenceIndex].duration) {
        info.m_complete = 0;
    } else {
        info.m_complete = 1;
    }

    return 1;
}

uint32_t CM2Model::GetBoneSequenceId(uint32_t boneId) {
    if (!this->EnsureInitialized()) {
        return 0;
    }

    const uint16_t boneIndex = this->FindBone(boneId);

    STORM_ASSERT(boneIndex < this->GetBoneCount());

    if (boneIndex < this->GetBoneCount()) {
        return this->m_bones[boneIndex].sequenceId;
    }

    return 0;
}

uint32_t CM2Model::GetBoneSequenceAnimId(uint32_t boneId, uint32_t* variation) {
    if (variation) {
        *variation = 0;
    }

    if (!this->EnsureInitialized()) {
        return INVALID_ANIMATION;
    }

    const std::span<const ModelSequence> sequences = this->m_shared->Model().skeleton->sequences;
    const uint16_t boneIndex = this->FindBone(boneId);

    STORM_ASSERT(boneIndex < this->GetBoneCount());

    if (boneIndex >= this->GetBoneCount()) {
        return INVALID_ANIMATION;
    }

    uint16_t sequenceIndex = this->m_bones[boneIndex].sequence.m_sequenceIndex;

    if (sequenceIndex >= sequences.size()) {
        return INVALID_ANIMATION;
    }

    if (variation) {
        *variation = sequences[sequenceIndex].variation;
    }

    return sequences[sequenceIndex].id;
}

float CM2Model::GetBoneSequenceSpeed(uint32_t boneId) {
    if (!this->EnsureInitialized()) {
        return 1.0f;
    }

    const uint16_t boneIndex = this->FindBone(boneId);

    STORM_ASSERT(boneIndex < this->GetBoneCount());

    if (boneIndex < this->GetBoneCount()) {
        return this->m_bones[boneIndex].sequence.m_speed;
    }

    return 1.0f;
}

int32_t CM2Model::OnSequenceInterrupted(uint32_t boneId, uint16_t boneIndex) {
    M2SequenceCallback callback = this->m_sequenceCallback;
    M2ModelBone* bone = &this->m_bones[boneIndex];

    if (!callback || bone->sequence.m_sequenceIndex == 0xFFFF || bone->sequence.m_finished) {
        return 1;
    }

    const ModelBones& bones = this->m_shared->Model().skeleton->bones;

    if (boneIndex && bones.keyBone[boneIndex] == -1) {
        return 1;
    }

    uint32_t id = boneIndex >= bones.Count() || bones.parent[boneIndex] == ModelBones::NO_PARENT ? 0xFFFFFFFF : boneId;
    this->m_refCount++;
    callback(this, id, bone->sequenceId, 1, 0, this->m_sequenceCallbackParam);

    int32_t result = this->Release();

    return result ? 1 : result;
}

int32_t CM2Model::BoneHasParent(uint32_t boneId) {
    this->EnsureInitialized();

    const std::span<const uint16_t> parents = this->m_shared->Model().skeleton->bones.parent;
    const uint16_t boneIndex = this->FindBone(boneId);

    return boneIndex && boneIndex < parents.size() && parents[boneIndex] != ModelBones::NO_PARENT;
}

void CM2Model::SetupBoneSequence(uint16_t sequenceIndex, M2SequenceFallback fallback, uint32_t time, float speed, M2ModelBoneSeq* boneSequence) {
    const ModelSequence* const sequence = &this->m_shared->Model().skeleton->sequences[sequenceIndex];
    const int32_t minRepeat = static_cast<int32_t>(sequence->replayMin);
    int32_t random = rand();
    uint32_t startOffset = 0;
    uint32_t repeats = minRepeat + (static_cast<int32_t>(sequence->replayMax) - minRepeat) * random / 0x8000;
    repeats += repeats == 0;
    uint32_t duration = repeats * sequence->duration;

    if (fallback.m_mode == M2SequenceFallback::MODE_REVERSE || fallback.m_mode == M2SequenceFallback::MODE_REVERSE_FREEZE) {
        speed = -speed;
    }

    float invSpeed = 0.0f;

    if (speed < 0.0f) {
        startOffset = duration;
    }

    if (fallback.m_mode == M2SequenceFallback::MODE_FREEZE || fallback.m_mode == M2SequenceFallback::MODE_REVERSE_FREEZE) {
        speed = 0.0f;
    }

    if (fabsf(speed) > 0.0000099999997f) {
        invSpeed = 1.0f / speed;
    }

    CM2Scene* scene = this->m_scene;
    float absInvSpeed = fabsf(invSpeed);
    uint32_t startTime = scene->m_time - static_cast<uint32_t>(time * absInvSpeed);

    if (!((scene->m_flags & CM2Scene::SCENE_FLAGS::PROCESSING_CALLBACKS) != 0)) {
        startTime++;
    }

    boneSequence->m_sequenceIndex = sequenceIndex;
    boneSequence->m_startTime = startTime;
    boneSequence->m_repeatCount = repeats;
    boneSequence->m_finished = 0;
    boneSequence->m_endTime = static_cast<uint32_t>(absInvSpeed * duration) + startTime;
    boneSequence->m_startOffset = startOffset;
    boneSequence->m_speed = speed;
    boneSequence->m_invSpeed = invSpeed;
}

void CM2Model::SetPrimaryBoneSequence(uint16_t sequenceIndex, uint16_t boneIndex, M2SequenceFallback fallback, uint32_t time, float speed, int32_t blend) {
    M2ModelBone* bone = &this->m_bones[boneIndex];
    const ModelSequence* const sequence = &this->m_shared->Model().skeleton->sequences[sequenceIndex];

    if (blend) {
        if (!bone->sequence.m_finished || sequenceIndex != bone->sequence.m_sequenceIndex) {
            float weight = 0.0f;

            if (bone->secondarySequence.m_sequenceIndex != 0xFFFF) {
                float t = (bone->blendEndTime - this->m_scene->m_time) * bone->invBlendDuration;

                if (t >= 0.0f) {
                    weight = t <= 1.0f ? t * ((3.0f - (t + t)) * t) : 1.0f;
                }
            }

            if (bone->secondarySequence.m_sequenceIndex == 0xFFFF || weight * bone->blendWeightMax <= 0.5f) {
                bone->secondarySequence = bone->sequence;
                bone->blendEndTime = sequence->blendTimeIn + this->m_scene->m_time;
                bone->invBlendDuration = sequence->blendTimeIn ? 1.0f / sequence->blendTimeIn : 1.0f;
                bone->blendWeightMax = 1.0f;
            }
        }
    } else {
        bone->secondarySequence.m_sequenceIndex = 0xFFFF;
    }

    this->SetupBoneSequence(sequenceIndex, fallback, time, speed, &bone->sequence);

    if (bone->sequence.m_startTime == bone->sequence.m_endTime || ((sequence->flags & ModelSequence::F_NOT_LOOPING) && static_cast<int32_t>(bone->sequence.m_endTime - this->m_scene->m_time) <= 0)) {
        bone->sequence.m_finished = 1;
    }

    if (!bone->animListPrev) {
        bone->animListPrev = &this->m_animListHead;
        bone->activeNext = this->m_animListHead;

        if (this->m_animListHead != 0xFFFF) {
            this->m_bones[this->m_animListHead].animListPrev = &bone->activeNext;
        }

        this->m_animListHead = boneIndex;
    }
}

void CM2Model::SetSecondaryBoneSequence(uint16_t sequenceIndex, uint16_t boneIndex, M2SequenceFallback fallback, uint32_t time, float speed) {
    M2ModelBone* bone = &this->m_bones[boneIndex];
    uint32_t duration = this->m_shared->Model().skeleton->sequences[sequenceIndex].duration;

    bone->blendEndTime = duration + this->m_scene->m_time;
    bone->invBlendDuration = duration ? 1.0f / duration : 1.0f;
    bone->blendWeightMax = 0.75f;
    this->SetupBoneSequence(sequenceIndex, fallback, time, speed, &bone->secondarySequence);
}

void CM2Model::PickRandomSequenceVariation(uint32_t* variation, uint16_t* sequenceIndex) {
    *variation = 0;

    uint32_t count = 0;
    int32_t random = rand();
    uint16_t index = *sequenceIndex;

    const std::span<const ModelSequence> sequences = this->m_shared->Model().skeleton->sequences;

    while (index < sequences.size() && count < sequences.size()) {
        const ModelSequence* const sequence = &sequences[index];

        if (static_cast<uint32_t>(random) < sequence->frequency) {
            *sequenceIndex = index;
            *variation = count;
            return;
        }

        index = sequence->variationNext;
        random -= sequence->frequency;
        count++;
    }
}

void CM2Model::SetBoneSequenceTime(uint32_t boneId, uint32_t time) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_SET_BONE_SEQUENCE_TIME;
            call->m_next = nullptr;
            call->m_time = this->m_scene->m_time;
            call->m_args[0] = boneId;
            call->m_args[1] = time;
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }

        return;
    }

    const uint16_t index = this->FindBone(boneId);

    if (index >= this->GetBoneCount()) {
        return;
    }

    M2ModelBone* bone = &this->m_bones[index];
    uint16_t sequenceIndex = bone->sequence.m_sequenceIndex;

    if (sequenceIndex == 0xFFFF) {
        return;
    }

    float absInvSpeed = fabsf(bone->sequence.m_invSpeed);
    uint32_t duration = bone->sequence.m_repeatCount * this->m_shared->Model().skeleton->sequences[sequenceIndex].duration;
    uint32_t startTime = this->m_scene->m_time - static_cast<uint32_t>(time * absInvSpeed);
    bone->sequence.m_startTime = startTime;
    bone->sequence.m_endTime = startTime + static_cast<uint32_t>(absInvSpeed * duration);
}

void CM2Model::SetBoneSequenceSpeed(uint32_t boneId, float speed) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_SET_BONE_SEQUENCE_SPEED;
            call->m_next = nullptr;
            *reinterpret_cast<float*>(&call->m_args[1]) = speed;
            call->m_time = this->m_scene->m_time;
            call->m_args[0] = boneId;
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }

        return;
    }

    const uint16_t index = this->FindBone(boneId);

    if (index >= this->GetBoneCount()) {
        return;
    }

    M2ModelBone* bone = &this->m_bones[index];
    uint16_t sequenceIndex = bone->sequence.m_sequenceIndex;

    if (sequenceIndex == 0xFFFF) {
        return;
    }

    uint32_t now = this->m_scene->m_time;
    uint32_t duration = bone->sequence.m_repeatCount * this->m_shared->Model().skeleton->sequences[sequenceIndex].duration;
    float invSpeed = fabsf(speed) <= 0.0000099999997f ? 0.0f : 1.0f / speed;
    float absInvSpeed = fabsf(invSpeed);
    uint32_t startTime = static_cast<uint32_t>(now - (bone->sequence.m_startOffset + (now - bone->sequence.m_startTime) * bone->sequence.m_speed) * absInvSpeed);
    bone->sequence.m_startTime = startTime;
    bone->sequence.m_endTime = static_cast<uint32_t>(startTime + absInvSpeed * duration);
    bone->sequence.m_speed = speed;
    bone->sequence.m_invSpeed = invSpeed;
}

void CM2Model::LoadSequence(uint32_t id) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_LOAD_SEQUENCE;
            call->m_next = nullptr;
            call->m_time = this->m_scene->m_time;
            call->m_args[0] = id;
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }

        return;
    }

    M2SequenceFallback fallback;
    this->SequenceFallbackById(&fallback, id);

    uint32_t key = fallback.m_id | (fallback.m_mode << M2SequenceFallback::MODE_KEY_SHIFT);
    const std::span<const ModelSequence> sequences = this->m_shared->Model().skeleton->sequences;

    size_t steps = 0;

    for (uint16_t index = this->m_shared->Model().skeleton->FindSequence(key); index < sequences.size() && steps < sequences.size(); index = sequences[index].variationNext, steps++) {
        if (this->m_shared->GetKeysState(index) == ModelKeysState::Apart) {
            this->m_shared->LoadLowPrioritySequence(index);
        }
    }
}

void CM2Model::SetBoneProceduralTransform(uint32_t boneId, const C44Matrix& matrix) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_SET_BONE_PROCEDURAL_TRANSFORM;
            call->m_next = nullptr;
            call->m_time = this->m_scene->m_time;
            call->m_args[0] = boneId;
            memcpy(&call->m_args[1], &matrix, sizeof(C44Matrix));
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }

        return;
    }

    const uint16_t index = this->FindBone(boneId);

    if (index >= this->GetBoneCount()) {
        return;
    }

    M2ModelBone* bone = &this->m_bones[index];

    if (!bone->proceduralTransform) {
        bone->proceduralTransform = static_cast<C44Matrix*>(SIMD::AllocA16(sizeof(C44Matrix), __FILE__, __LINE__));
    }

    *bone->proceduralTransform = matrix;
}

BOOL CM2Model::HasAttachment(uint32_t id) {
    this->EnsureInitialized();

    return this->m_shared->Model().skeleton->FindAttachment(id) != SkeletonData::NONE;
}

C3Vector CM2Model::GetAttachmentPivot(uint32_t id) {
    this->EnsureInitialized();

    const SkeletonData& skeleton = *this->m_shared->Model().skeleton;
    const uint16_t index = skeleton.FindAttachment(id);

    return index != SkeletonData::NONE ? skeleton.attachments[index].position : C3Vector(0.0f, 0.0f, 0.0f);
}

void CM2Model::DetachFromParent() {
    STORM_ASSERT(m_attachParent);

    if (this->m_attachPrev) {
        *this->m_attachPrev = this->m_attachNext;
    }

    if (this->m_attachNext) {
        this->m_attachNext->m_attachPrev = this->m_attachPrev;
    }

    this->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_TO_ROOT;

    STORM_ASSERT((int) m_refCount > 0);
    bool release = this->m_refCount-- == 1;
    this->m_attachPrev = nullptr;
    this->m_attachNext = nullptr;
    this->m_attachParent = nullptr;
    this->m_attachmentId = MODEL_ATTACHMENT_ID::ATTACH_NONE;
    this->m_frameOfReference = nullptr;

    if (release) {
        STORM_ASSERT(g_modelPool);
        g_modelPool->Delete(this);
    }
}

void CM2Model::DetachAllChildrenById(uint32_t id) {
    CM2Model* model = this->m_attachList;

    while (model) {
        CM2Model* next = model->m_attachNext;

        if (model->m_attachmentId == id) {
            STORM_ASSERT(model->m_attachParent);

            if (model->m_attachPrev) {
                *model->m_attachPrev = model->m_attachNext;
            }

            if (model->m_attachNext) {
                model->m_attachNext->m_attachPrev = model->m_attachPrev;
            }

            model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_TO_ROOT;

            STORM_ASSERT((int) model->m_refCount > 0);
            bool release = model->m_refCount-- == 1;
            model->m_attachPrev = nullptr;
            model->m_attachNext = nullptr;
            model->m_attachParent = nullptr;
            model->m_attachmentId = MODEL_ATTACHMENT_ID::ATTACH_NONE;
            model->m_frameOfReference = nullptr;

            if (release) {
                STORM_ASSERT(g_modelPool);
                g_modelPool->Delete(model);
            }
        }

        model = next;
    }
}

BOOL CM2Model::HasEvent(uint32_t id) {
    this->EnsureInitialized();

    return this->m_shared->Model().FindEvent(id) != nullptr;
}

C3Vector CM2Model::GetEventPivot(uint32_t id) {
    this->EnsureInitialized();

    const ModelEvent* const event = this->m_shared->Model().FindEvent(id);

    return event ? event->position : C3Vector(0.0f, 0.0f, 0.0f);
}

uint32_t CM2Model::GetEventSequenceTime(uint32_t sequenceId, uint32_t eventId) {
    this->EnsureInitialized();

    const ModelData& data = this->m_shared->Model();
    const uint16_t index = data.skeleton->FindSequence(sequenceId);
    const ModelEvent* const event = data.FindEvent(eventId);

    if (index == SkeletonData::NONE || !event) {
        return 0;
    }

    const std::span<const uint32_t> times = TimesOf(*this->m_shared, *event, index);

    return times.empty() ? 0 : times[0];
}

BOOL CM2Model::HasCamera(uint32_t id) {
    this->EnsureInitialized();

    const std::span<const uint16_t> lookup = this->m_shared->Model().cameraLookup;

    return id < lookup.size() && lookup[id] != 0xFFFF;
}

HCAMERA CM2Model::GetCameraById(uint32_t id) {
    if (!this->HasCamera(id)) {
        return nullptr;
    }

    return this->m_cameras[this->m_shared->Model().cameraLookup[id]].m_camera;
}

void CM2Model::SetEmittersEnabled(BOOL enabled) {
    if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        uint32_t count = this->m_shared->m_data->particles.count;

        for (uint32_t i = 0; i < count; i++) {
            CParticleEmitter2* emitter = this->m_particleEmitters[i];

            if (enabled) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::USER_ENABLED;
            } else {
                emitter->m_flags &= ~CParticleEmitter2::RUNTIME_FLAGS::USER_ENABLED;
            }
        }
    } else {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_SET_EMITTERS_ENABLED;
            call->m_next = nullptr;
            call->m_time = this->m_scene->m_time;
            call->m_args[0] = enabled;
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }
    }
}

uint32_t CM2Model::GetNumGeometryBatches() {
    this->EnsureInitialized();

    M2ModelOptGeo* optGeo = this->m_optGeo;
    uint32_t visible = 0;
    M2SkinProfile* skin = this->m_shared->m_skinData;
    bool optimized = optGeo != nullptr;
    uint32_t count = optimized ? optGeo->m_batchCount : skin->batches.count;

    for (uint32_t i = 0; i < count; i++) {
        M2Batch* batch;

        if (optimized) {
            batch = &this->m_optGeo->m_batches[i];
        } else {
            batch = &skin->batches[i];

            if (!this->m_skinSections[batch->m_skinSectionIndex]) {
                continue;
            }
        }

        if (batch->m_shader == M2Batch::SHADER_ID::SPECIAL_COMBINED) {
            continue;
        }

        float alpha = this->m_alpha;
        M2Data* data = this->m_shared->m_data;

        if (batch->m_colorIndex < data->colors.count) {
            alpha *= this->m_colors[batch->m_colorIndex].m_alphaTrack.m_currentValue;
        }

        if (batch->m_textureCount) {
            alpha *= this->m_textureWeights[data->textureWeightCombos[batch->m_textureWeightComboIndex]].m_currentValue;
        }

        if (alpha >= 0.0001f) {
            visible++;
        }
    }

    return visible;
}

uint32_t CM2Model::GetNumCombinableDoodadBatches() {
    this->EnsureInitialized();

    M2ModelOptGeo* optGeo = this->m_optGeo;
    M2SkinProfile* skin = this->m_shared->m_skinData;
    uint32_t combinable = 0;
    bool optimized = optGeo != nullptr;
    uint32_t count = optimized ? optGeo->m_batchCount : skin->batches.count;

    if (!count) {
        return 0;
    }

    for (uint32_t i = 0; i < count; i++) {
        M2Batch* batch;

        if (optimized) {
            batch = &this->m_optGeo->m_batches[i];
        } else {
            batch = &skin->batches[i];

            if (!this->m_skinSections[batch->m_skinSectionIndex]) {
                continue;
            }
        }

        if (batch->m_shader == M2Batch::SHADER_ID::SPECIAL_COMBINED) {
            continue;
        }

        float alpha = this->m_alpha;
        M2Data* data = this->m_shared->m_data;

        if (batch->m_colorIndex < data->colors.count) {
            alpha *= this->m_colors[batch->m_colorIndex].m_alphaTrack.m_currentValue;
        }

        if (batch->m_textureCount) {
            alpha *= this->m_textureWeights[data->textureWeightCombos[batch->m_textureWeightComboIndex]].m_currentValue;
        }

        if (alpha >= 0.0001f && this->IsBatchDoodadCompatible(batch)) {
            combinable++;
        }
    }

    return combinable;
}

uint32_t CM2Model::GetNumPrimitives() {
    this->EnsureInitialized();

    M2ModelOptGeo* optGeo = this->m_optGeo;
    M2SkinProfile* skin = this->m_shared->m_skinData;
    uint32_t primitives = 0;
    bool optimized = optGeo != nullptr;
    uint32_t count = optimized ? optGeo->m_batchCount : skin->batches.count;

    for (uint32_t i = 0; i < count; i++) {
        M2Batch* batch;
        M2SkinSection* section;

        if (optimized) {
            batch = &this->m_optGeo->m_batches[i];
            section = &this->m_optGeo->m_skinSections[batch->m_skinSectionIndex];
        } else {
            batch = &skin->batches[i];
            section = &this->m_shared->m_skinSections[batch->m_skinSectionIndex];

            if (!this->m_skinSections[batch->m_skinSectionIndex]) {
                continue;
            }
        }

        if (batch->m_shader == M2Batch::SHADER_ID::SPECIAL_COMBINED) {
            continue;
        }

        float alpha = this->m_alpha;
        M2Data* data = this->m_shared->m_data;

        if (batch->m_colorIndex < data->colors.count) {
            alpha *= this->m_colors[batch->m_colorIndex].m_alphaTrack.m_currentValue;
        }

        if (batch->m_textureCount) {
            alpha *= this->m_textureWeights[this->m_shared->m_data->textureWeightCombos[batch->m_textureWeightComboIndex]].m_currentValue;
        }

        if (alpha >= 0.0001f) {
            primitives += section->indexCount / 3;
        }
    }

    for (uint32_t i = 0; i < this->m_shared->m_data->ribbons.count; i++) {
        if (this->m_ribbons[i].m_visibilityTrack.m_currentValue) {
            primitives += this->m_ribbonEmitters[i]->GetNumPrimitives();
        }
    }

    for (uint32_t i = 0; i < this->m_shared->m_data->particles.count; i++) {
        if (this->m_particles[i].m_active && this->m_effectiveAlpha >= 0.0001f) {
            primitives += this->m_particleEmitters[i]->GetNumPrimitives();
        }
    }

    return primitives;
}

/**
 * What the original's AnimateST does for a model alone, and for the attached models too: gives the emitters of ribbons and
 * particles their new values and moves them, and places the cameras. Runs inside a loop of Jobs after AnimateMT, one
 * model with all that is attached to it at a time, so it only writes the model, its cameras and its emitters. The
 * emitters that need the game, a new model or memory are left to AnimateST.
 */
void CM2Model::AnimateParts() {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return;
    }

    const ModelData& data = this->m_shared->Model();
    const TrackReader tracks(this->m_shared->m_sequenceKeys, this->m_loops, data.skeleton->globalLoops.size(), this->m_uint90 != 0);
    CM2Model* parent = this->m_attachParent;

    if (parent) {
        this->m_runtimeFlags ^= (this->m_runtimeFlags ^ parent->m_runtimeFlags) & M2_FLAGS::M2_WORLD_TRANSFORM_VALID;
    }

    uint32_t time = this->m_scene->m_time;
    uint32_t elapsed = time - this->m_lastEmitterTime;
    float deltaTime = elapsed * 0.001f;
    this->m_emitterDelta = deltaTime;
    this->m_lastEmitterTime = time;

    for (uint32_t i = 0; this->m_ribbonEmitters && i < data.ribbons.size(); i++) {
        const ModelRibbon& ribbonData = data.ribbons[i];
        CRibbonEmitter* emitter = this->m_ribbonEmitters[i];
        M2ModelRibbon* ribbon = &this->m_ribbons[i];

        if (tracks.Moves(ribbonData.color)) {
            emitter->SetColor(ribbon->m_colorTrack.m_currentValue.x, ribbon->m_colorTrack.m_currentValue.y, ribbon->m_colorTrack.m_currentValue.z);
        }

        emitter->SetAlpha(ribbon->m_alphaTrack.m_currentValue * this->m_effectiveAlpha);

        if (tracks.Moves(ribbonData.heightAbove)) {
            emitter->SetAbove(ribbon->m_heightAboveTrack.m_currentValue);
        }

        if (tracks.Moves(ribbonData.heightBelow)) {
            emitter->SetBelow(ribbon->m_heightBelowTrack.m_currentValue);
        }

        if (tracks.Moves(ribbonData.textureSlot)) {
            emitter->SetTexSlot(ribbon->m_textureSlotTrack.m_currentValue);
        }

        C44Matrix transform = this->m_boneMatrices[ribbonData.bone];
        transform.Translate(ribbonData.position);
        transform *= this->m_scene->m_viewInv;

        emitter->SetDataEnabled(ribbon->m_visibilityTrack.m_currentValue != 0);

        if (this->m_runtimeFlags & M2_FLAGS::M2_WORLD_TRANSFORM_VALID) {
            emitter->SetPos(transform, C3Vector(0.0f, 0.0f, 0.0f), this->m_frameOfReference);
            emitter->Update(deltaTime, ribbon->m_visibilityTrack.m_currentValue == 0);
        }
    }

    for (uint32_t i = 0; i < data.cameras.size(); i++) {
        M2ModelCamera* camera = &this->m_cameras[i];
        const ModelCamera& cameraData = data.cameras[i];

        if (!camera->m_camera) {
            continue;
        }

        C3Vector position;
        position.x = camera->m_positionTrack.m_currentValue.x + cameraData.positionBase.x;
        position.y = cameraData.positionBase.y + camera->m_positionTrack.m_currentValue.y;
        position.z = cameraData.positionBase.z + camera->m_positionTrack.m_currentValue.z;
        DataMgrSetCoord(std::bit_cast<HDATAMGR>(camera->m_camera), 7, position * this->m_matrixF4 * this->m_scene->m_viewInv);

        C3Vector target;
        target.x = cameraData.targetPositionBase.x + camera->m_targetTrack.m_currentValue.x;
        target.y = camera->m_targetTrack.m_currentValue.y + cameraData.targetPositionBase.y;
        target.z = camera->m_targetTrack.m_currentValue.z + cameraData.targetPositionBase.z;
        DataMgrSetCoord(std::bit_cast<HDATAMGR>(camera->m_camera), 8, target * this->m_matrixF4 * this->m_scene->m_viewInv);

        DataMgrSetFloat(std::bit_cast<HDATAMGR>(camera->m_camera), 5, camera->m_rollTrack.m_currentValue);

        if (tracks.Moves(cameraData.fieldOfViewTrack)) {
            DataMgrSetFloat(std::bit_cast<HDATAMGR>(camera->m_camera), 4, camera->m_fieldOfViewTrack.m_currentValue);
        }
    }

    for (uint32_t i = 0; this->m_particleEmitters && i < data.emitters.size(); i++) {
        this->AnimateParticleEmitter(i);
    }

    for (CM2Model* child = this->m_attachList; child; child = child->m_attachNext) {
        if (!this->IsAttachmentHidden(child)) {
            child->AnimateParts();
        }
    }
}

void CM2Model::AnimateST() {
    JOBS_ASSERT_SERIAL();

    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return;
    }

    const ModelData& data = this->m_shared->Model();
    CM2Model* parent = this->m_attachParent;

    if (!parent || (this->m_runtimeFlags ^= (this->m_runtimeFlags ^ parent->m_runtimeFlags) & M2_FLAGS::M2_WORLD_TRANSFORM_VALID, parent->m_creationFlags & INSTANCE_FLAGS::INSTANCE_DISABLE_DEPTH_SORT_AND_CHILD_INHERITANCE)) {
        this->m_currentLighting = &this->m_lighting;
    } else {
        this->m_currentLighting = parent->m_currentLighting;
    }

    if (!this->m_currentLighting) {
        this->m_currentLighting = &this->m_lighting;
    }

    for (uint32_t i = 0; i < data.lights.size(); i++) {
        M2ModelLight* light = &this->m_lights[i];
        const ModelLight& lightData = data.lights[i];
        const C44Matrix& boneMatrix = this->m_boneMatrices[BoneOf(lightData)];
        BOOL visible;

        if (light->m_enabled && light->m_visibilityTrack.m_currentValue) {
            visible = 1;

            if (lightData.type == M2LIGHT_POINT) {
                light->m_light.SetPosition(lightData.position * boneMatrix * this->m_scene->m_viewInv);
            } else {
                float x = -boneMatrix.c0;
                float y = -boneMatrix.c1;
                float z = -boneMatrix.c2;
                C44Matrix& view = this->m_scene->m_viewInv;
                float dy = view.c1 * z + view.b1 * y + view.a1 * x;
                float dz = view.c2 * z + view.b2 * y + view.a2 * x;
                float dx = x * view.a0 + (y * view.b0 + z * view.c0);
                light->m_light.SetDirection(C3Vector(dx, dy, dz));
            }
        } else {
            visible = 0;
        }

        light->m_light.SetVisible(visible);
        light->m_light.m_stamp = this->m_scene->m_frameStamp;
    }

    for (uint32_t i = 0; this->m_particleEmitters && i < data.emitters.size(); i++) {
        if (this->m_particles[i].m_serialUpdate) {
            this->UpdateParticles(i);
        }
    }

    if (this->m_runtimeFlags & M2_FLAGS::M2_DRAW_ENABLED) {
        CM2Model** head = &this->m_scene->m_drawList;
        this->m_drawPrev = head;
        this->m_drawNext = *head;
        *head = this;

        if (this->m_drawNext) {
            this->m_drawNext->m_drawPrev = &this->m_drawNext;
        }
    }

    if ((this->m_runtimeFlags & M2_FLAGS::M2_HAS_ACTIVE_PARTICLES) && (this->m_runtimeFlags & M2_FLAGS::M2_PARTICLES_ENABLED)) {
        CM2Model** head = &this->m_scene->m_particleList;
        this->m_particlePrev = head;
        this->m_particleNext = *head;
        *head = this;

        if (this->m_particleNext) {
            this->m_particleNext->m_particlePrev = &this->m_particleNext;
        }
    }

    for (CM2Model* child = this->m_attachList; child; child = child->m_attachNext) {
        if (!this->IsAttachmentHidden(child)) {
            child->AnimateST();
        }
    }

    if (this->m_effectiveAlpha == 1.0f) {
        this->m_uint90 = 1;
    }
}

int32_t CM2Model::SetIndices() {
    CGxBuf* buf = this->m_optGeo->m_indexBuf;

    if (!buf->m_hasData || !buf->m_valid) {
        uint16_t* indices = reinterpret_cast<uint16_t*>(g_theGxDevicePtr->BufLock(buf));

        if (!indices) {
            return 0;
        }

        CM2Shared* shared = this->m_shared;
        M2SkinProfile* skin = shared->m_skinData;
        uint32_t copyIndices = shared->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS;

        for (uint32_t i = 0; i < this->m_optGeo->m_skinSectionCount; i++) {
            M2BatchRange* range = &this->m_optGeo->m_batchRanges[this->m_optGeo->m_skinSections[i].skinSectionId];
            uint16_t vertexBase = 0;

            for (uint32_t b = range->m_first; b <= range->m_last; b++) {
                uint16_t sectionIndex = skin->batches[b].m_skinSectionIndex;

                if (!this->m_skinSections[sectionIndex]) {
                    continue;
                }

                M2SkinSection* section = &skin->skinSections[sectionIndex];

                if (copyIndices) {
                    memcpy(indices, &skin->indices[section->indexStart], section->indexCount * sizeof(uint16_t));
                } else {
                    for (uint32_t j = 0; j < section->indexCount; j++) {
                        indices[j] = vertexBase + skin->indices[j + section->indexStart] - section->vertexStart;
                    }
                }

                vertexBase += section->vertexCount;
                indices += section->indexCount;
            }
        }

        buf = this->m_optGeo->m_indexBuf;
        g_theGxDevicePtr->BufUnlock(buf, 0);
        buf->m_hasData = 1;
    }

    g_theGxDevicePtr->PrimIndexPtr(this->m_optGeo->m_indexBuf);
    return 1;
}

int32_t CM2Model::SetVertices(int32_t optimized, M2SkinSection* skinSection, int32_t texCoord) {
    STORM_ASSERT(m_runtimeFlags & M2_FLAGS::M2_INITIALIZED);

    CGxBuf* buf = g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, sizeof(CGxVertexPNT0), skinSection->vertexCount);
    uint8_t* vertices = reinterpret_cast<uint8_t*>(g_theGxDevicePtr->BufLock(buf));

    if (!vertices) {
        return 0;
    }

    if (optimized) {
        M2SkinProfile* skin = this->m_shared->m_skinData;
        M2BatchRange* range = &this->m_optGeo->m_batchRanges[skinSection->skinSectionId];

        for (uint32_t b = range->m_first; b <= range->m_last; b++) {
            uint16_t sectionIndex = skin->batches[b].m_skinSectionIndex;

            if (this->m_skinSections[sectionIndex]) {
                M2SkinSection* subRegion = &skin->skinSections[sectionIndex];
                STORM_ASSERT(subRegion->boneInfluences <= 4);
                CM2Model::s_transformVertices[subRegion->boneInfluences](this, subRegion, vertices, texCoord);
                vertices += static_cast<int32_t>(sizeof(CGxVertexPNT0)) * subRegion->vertexCount;
            }
        }
    } else {
        STORM_ASSERT(skinSection->boneInfluences <= 4);
        CM2Model::s_transformVertices[skinSection->boneInfluences](this, skinSection, vertices, texCoord);
    }

    g_theGxDevicePtr->BufUnlock(buf, 0);
    buf->m_hasData = 1;
    GxPrimVertexPtr(buf, GxVBF_PNT);
    return 1;
}

int32_t CM2Model::GetRegionBounds(M2SkinSection* section, CAaBox& box, C44Matrix& matrix) {
    if (section->vertexCount < 4) {
        return 0;
    }

    M2Data* data = this->m_shared->m_data;
    M2SkinProfile* skin = this->m_shared->m_skinData;
    C44Matrix transform;
    uint32_t weights = 0;
    uint32_t indices = 0;
    C3Vector positions[4];
    C2Vector texCoords[4];

    box.b = C3Vector(FLT_MAX, FLT_MAX, FLT_MAX);
    box.t = C3Vector(-FLT_MAX, -FLT_MAX, -FLT_MAX);

    for (uint32_t i = 0; i < section->vertexCount; i++) {
        M2Vertex* vertex = &data->vertices[skin->vertices[i + section->vertexStart]];

        if (*reinterpret_cast<uint32_t*>(&vertex->m_weights) != weights || *reinterpret_cast<uint32_t*>(&vertex->m_indices) != indices) {
            weights = *reinterpret_cast<uint32_t*>(&vertex->m_weights);
            indices = *reinterpret_cast<uint32_t*>(&vertex->m_indices);

            M2BlendBoneMatrices(this->m_boneMatrices, vertex->m_weights, vertex->m_indices, &transform);

            transform *= this->m_scene->m_viewInv;
        }

        C3Vector position = vertex->m_position * transform;

        if (position.x < box.b.x) {
            box.b.x = position.x;
        }

        if (position.y < box.b.y) {
            box.b.y = position.y;
        }

        if (position.z < box.b.z) {
            box.b.z = position.z;
        }

        if (box.t.x < position.x) {
            box.t.x = position.x;
        }

        if (box.t.y < position.y) {
            box.t.y = position.y;
        }

        if (position.z > box.t.z) {
            box.t.z = position.z;
        }

        if (i < 3) {
            C44Matrix& view = this->m_scene->m_viewInv;
            positions[i].x = position.x - view.d0;
            positions[i].y = position.y - view.d1;
            positions[i].z = position.z - view.d2;
            texCoords[i] = vertex->m_texcoord[0];
        }
    }

    uint32_t low = positions[0].y < positions[1].y ? 0 : 1;

    if (positions[2].y <= positions[low].y) {
        low = 2;
    }

    uint32_t high = positions[1].y >= positions[0].y ? 1 : 0;

    if (positions[2].y >= positions[high].y) {
        high = 2;
    }

    uint32_t mid = 3 - high - low;

    if (fabsf(positions[low].y - positions[high].y) < 0.00000023841858f) {
        return 0;
    }

    float t = (positions[mid].y - positions[low].y) / (positions[high].y - positions[low].y);
    positions[3].x = (positions[high].x - positions[low].x) * t + positions[low].x;
    positions[3].y = (positions[high].y - positions[low].y) * t + positions[low].y;
    positions[3].z = (positions[high].z - positions[low].z) * t + positions[low].z;
    texCoords[3].x = (texCoords[high].x - texCoords[low].x) * t + texCoords[low].x;
    texCoords[3].y = (texCoords[high].y - texCoords[low].y) * t + texCoords[low].y;

    float scale = 1.0f / (positions[3].x - positions[mid].x);
    matrix.a0 = (texCoords[3].x - texCoords[mid].x) * scale;
    matrix.a1 = (texCoords[3].y - texCoords[mid].y) * scale;
    matrix.a2 = 0.0f;
    matrix.a3 = 0.0f;

    low = positions[1].x <= positions[0].x ? 1 : 0;

    if (positions[2].x <= positions[low].x) {
        low = 2;
    }

    high = positions[1].x >= positions[0].x ? 1 : 0;

    if (positions[2].x >= positions[high].x) {
        high = 2;
    }

    mid = 3 - high - low;

    if (fabsf(positions[low].x - positions[high].x) < 0.00000023841858f) {
        return 0;
    }

    t = (positions[mid].x - positions[low].x) / (positions[high].x - positions[low].x);
    positions[3].x = (positions[high].x - positions[low].x) * t + positions[low].x;
    positions[3].y = (positions[high].y - positions[low].y) * t + positions[low].y;
    positions[3].z = (positions[high].z - positions[low].z) * t + positions[low].z;
    texCoords[3].x = (texCoords[high].x - texCoords[low].x) * t + texCoords[low].x;
    texCoords[3].y = (texCoords[high].y - texCoords[low].y) * t + texCoords[low].y;

    scale = 1.0f / (positions[3].y - positions[mid].y);
    matrix.b0 = (texCoords[3].x - texCoords[mid].x) * scale;
    matrix.b1 = (texCoords[3].y - texCoords[mid].y) * scale;
    matrix.b2 = 0.0f;
    matrix.b3 = 0.0f;
    matrix.c0 = 0.0f;
    matrix.c1 = 0.0f;
    matrix.c2 = 0.0f;
    matrix.c3 = 0.0f;
    matrix.d0 = texCoords[0].x - matrix.a0 * positions[0].x - matrix.b0 * positions[0].y;
    matrix.d1 = texCoords[0].y - positions[0].x * matrix.a1 - positions[0].y * matrix.b1;
    matrix.d2 = 0.0f;
    matrix.d3 = 1.0f;

    return 1;
}

void CM2Model::RenderModelBatchesForProjectedTexture() {
    if (!this->EnsureInitialized()) {
        return;
    }

    CM2Shared* shared = this->m_shared;
    uint32_t count = shared->m_skinData->batches.count;
    M2SkinProfile* skin = shared->m_skinData;

    // A newer file has no batch here, and no buffers of this kind.
    if (!count || !shared->SetIndices() || !this->m_shared->SetVertices(0)) {
        return;
    }

    for (uint32_t i = 0; i < count; i++) {
        M2Batch* batch = &skin->batches[i];

        if (!batch->m_materialLayer && !(batch->m_flags & M2Batch::FLAGS::NO_PROJECTED_TEXTURE_RECEIVE)) {
            M2SkinSection* section = &this->m_shared->m_skinSections[batch->m_skinSectionIndex];

            CGxBatch gxBatch;
            gxBatch.m_primType = GxPrim_Triangles;
            gxBatch.m_start = section->indexStart;
            gxBatch.m_count = section->indexCount;
            gxBatch.m_minIndex = 0;
            gxBatch.m_maxIndex = this->m_shared->m_skinData->vertices.count - 1;
            g_theGxDevicePtr->Draw(&gxBatch, 1);
        }
    }
}

void CM2Model::PlaceBonesEarly() {
    if (this->m_runtimeFlags & M2_FLAGS::M2_DRAW_ENABLED) {
        g_theGxDevicePtr->PlaceBonesEarly(this->m_bonePlace, this->m_boneMatrices, this->m_shared->m_data->bones.count);
    }
}

bool CM2Model::PlaceBones(const M2SkinSection* section, uint32_t& firstBone) {
    const M2Data* data = this->m_shared->m_data;

    if (!g_theGxDevicePtr->PlaceBones(this->m_bonePlace, this->m_boneMatrices, data->bones.count)) {
        return false;
    }

    // The program of a section whose vertices name no bone reads the first of its palette.
    firstBone = this->m_bonePlace.first + (section->boneInfluences ? 0 : data->boneCombos[section->boneComboIndex]);
    return true;
}

void CM2Model::RenderBatchShadowMap(int32_t untextured, M2Batch* batch, const CModelBatchList& list, uint32_t index, M2SkinSection* section, M2SkinSection* prevSection) {
    if (!untextured) {
        M2Data* data = this->m_shared->m_data;
        uint16_t textureIndex = data->textureCombos[batch->m_textureComboIndex];

        if (textureIndex >= data->textures.count) {
            return;
        }

        HTEXTURE texture = this->m_textures[textureIndex];

        if (!texture) {
            return;
        }

        CGxTex* gxTex = TextureGetGxTex(texture, 0, nullptr);

        if (!gxTex) {
            return;
        }

        g_theGxDevicePtr->RsSet(GxRs_Texture0, gxTex);
    }

    uint32_t total = list.m_batches[index].m_count;

    if (total > 1) {
        this->m_shared->SetIndices();
        this->m_shared->SetVertices(0);
    }

    if (!prevSection || section->boneInfluences != prevSection->boneInfluences) {
        CShaderEffect::SetDefaultShaders(section->boneInfluences);
    }

    CGxBatch gxBatch;
    gxBatch.m_primType = GxPrim_Triangles;
    gxBatch.m_start = section->indexStart;
    gxBatch.m_count = section->indexCount;
    gxBatch.m_minIndex = 0;
    gxBatch.m_maxIndex = static_cast<uint16_t>(this->m_shared->m_skinData->vertices.count - 1);

    DrawModelGroup(gxBatch, section, total, [&](uint32_t i) { return list.m_batches[index + i].m_model; });
}

void CM2Model::RenderModelBatchListShadowMap(int32_t untextured, const CModelBatchList& list) {
    M2SkinSection* prevSection = nullptr;
    CM2Model* prevModel = nullptr;
    uint32_t i = 0;

    while (i < list.m_count) {
        CModelBatch* entry = &list.m_batches[i];
        CM2Model* model = entry->m_model;
        CM2Shared* shared = model->m_shared;

        if (model != prevModel) {
            prevSection = nullptr;
            prevModel = model;

            if (entry->m_count == 1) {
                int32_t indexed = model->m_optGeo ? model->SetIndices() : shared->SetIndices();

                if (!indexed || !shared->SetVertices(0)) {
                    continue;
                }
            }
        }

        M2Batch* batch;
        M2SkinSection* section;

        if (model->m_optGeo) {
            M2ModelOptGeo* optGeo = model->m_optGeo;
            batch = &optGeo->m_batches[entry->m_batchIndex];
            section = &optGeo->m_skinSections[batch->m_skinSectionIndex];
        } else {
            batch = &shared->m_skinData->batches[entry->m_batchIndex];
            section = &shared->m_skinSections[batch->m_skinSectionIndex];
        }

        model->RenderBatchShadowMap(untextured, batch, list, i, section, prevSection);
        i += entry->m_count;
        prevSection = section;
    }
}

void CM2Model::TransformVerticesNoUVSelect_cpp(const CM2Model* model, const M2SkinSection* section, M2VertexPNT2* out) {
    STORM_ASSERT(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED);

    C44Matrix matrix;
    uint32_t weights = 0;
    uint32_t indices = 0;
    const C44Matrix* bones = model->m_boneMatrices;
    M2Vertex* vertex = &model->m_shared->m_data->vertices[section->vertexStart];
    M2Vertex* end = vertex + section->vertexCount;

    for (; vertex < end; vertex++, out++) {
        if (*reinterpret_cast<uint32_t*>(&vertex->m_weights) != weights || *reinterpret_cast<uint32_t*>(&vertex->m_indices) != indices) {
            weights = *reinterpret_cast<uint32_t*>(&vertex->m_weights);
            indices = *reinterpret_cast<uint32_t*>(&vertex->m_indices);

            const C44Matrix& bone = bones[vertex->m_indices.b[0]];
            float weight = vertex->m_weights.b[0] * ONE_OVER_255;
            matrix.a0 = bone.a0 * weight;
            matrix.a1 = bone.a1 * weight;
            matrix.a2 = bone.a2 * weight;
            matrix.b0 = bone.b0 * weight;
            matrix.b1 = bone.b1 * weight;
            matrix.b2 = bone.b2 * weight;
            matrix.c0 = bone.c0 * weight;
            matrix.c1 = bone.c1 * weight;
            matrix.c2 = bone.c2 * weight;
            matrix.d0 = bone.d0 * weight;
            matrix.d1 = bone.d1 * weight;
            matrix.d2 = bone.d2 * weight;

            for (uint32_t k = 1; k < 4 && vertex->m_weights.b[k]; k++) {
                const C44Matrix& next = bones[vertex->m_indices.b[k]];
                weight = vertex->m_weights.b[k] * ONE_OVER_255;
                matrix.a0 += next.a0 * weight;
                matrix.a1 += next.a1 * weight;
                matrix.a2 += next.a2 * weight;
                matrix.b0 += next.b0 * weight;
                matrix.b1 += next.b1 * weight;
                matrix.b2 += next.b2 * weight;
                matrix.c0 += next.c0 * weight;
                matrix.c1 += next.c1 * weight;
                matrix.c2 += next.c2 * weight;
                matrix.d0 += next.d0 * weight;
                matrix.d1 += next.d1 * weight;
                matrix.d2 += next.d2 * weight;
            }
        }

        out->m_position = vertex->m_position * matrix;
        out->m_normal.x = vertex->m_normal.z * matrix.c0 + vertex->m_normal.x * matrix.a0 + matrix.b0 * vertex->m_normal.y;
        out->m_normal.y = vertex->m_normal.z * matrix.c1 + vertex->m_normal.x * matrix.a1 + matrix.b1 * vertex->m_normal.y;
        out->m_normal.z = vertex->m_normal.z * matrix.c2 + vertex->m_normal.x * matrix.a2 + matrix.b2 * vertex->m_normal.y;
        out->m_texcoord[0] = vertex->m_texcoord[0];
        out->m_texcoord[1] = vertex->m_texcoord[1];
    }
}

void CM2Model::TransformVertices_cpp(CM2Model* model, M2SkinSection* section, uint8_t* vertices, int32_t texCoord) {
    STORM_ASSERT(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED);

    C44Matrix matrix;
    uint32_t weights = 0;
    uint32_t indices = 0;
    const C44Matrix* bones = model->m_boneMatrices;
    M2Vertex* vertex = &model->m_shared->m_data->vertices[section->vertexStart];
    M2Vertex* end = vertex + section->vertexCount;
    CGxVertexPNT0* out = reinterpret_cast<CGxVertexPNT0*>(vertices);

    for (; vertex < end; vertex++, out++) {
        if (*reinterpret_cast<uint32_t*>(&vertex->m_weights) != weights || *reinterpret_cast<uint32_t*>(&vertex->m_indices) != indices) {
            weights = *reinterpret_cast<uint32_t*>(&vertex->m_weights);
            indices = *reinterpret_cast<uint32_t*>(&vertex->m_indices);

            const C44Matrix& bone = bones[vertex->m_indices.b[0]];
            float weight = vertex->m_weights.b[0] * ONE_OVER_255;
            matrix.a0 = bone.a0 * weight;
            matrix.a1 = bone.a1 * weight;
            matrix.a2 = bone.a2 * weight;
            matrix.b0 = bone.b0 * weight;
            matrix.b1 = bone.b1 * weight;
            matrix.b2 = bone.b2 * weight;
            matrix.c0 = bone.c0 * weight;
            matrix.c1 = bone.c1 * weight;
            matrix.c2 = bone.c2 * weight;
            matrix.d0 = bone.d0 * weight;
            matrix.d1 = bone.d1 * weight;
            matrix.d2 = bone.d2 * weight;

            for (uint32_t k = 1; k < 4 && vertex->m_weights.b[k]; k++) {
                const C44Matrix& next = bones[vertex->m_indices.b[k]];
                weight = vertex->m_weights.b[k] * ONE_OVER_255;
                matrix.a0 += next.a0 * weight;
                matrix.a1 += next.a1 * weight;
                matrix.a2 += next.a2 * weight;
                matrix.b0 += next.b0 * weight;
                matrix.b1 += next.b1 * weight;
                matrix.b2 += next.b2 * weight;
                matrix.c0 += next.c0 * weight;
                matrix.c1 += next.c1 * weight;
                matrix.c2 += next.c2 * weight;
                matrix.d0 += next.d0 * weight;
                matrix.d1 += next.d1 * weight;
                matrix.d2 += next.d2 * weight;
            }
        }

        C3Vector position = vertex->m_position * matrix;
        out->p.x = position.x;
        out->p.y = position.y;
        out->p.z = position.z;
        out->n.x = vertex->m_normal.y * matrix.b0 + matrix.c0 * vertex->m_normal.z + matrix.a0 * vertex->m_normal.x;
        out->n.y = vertex->m_normal.y * matrix.b1 + matrix.c1 * vertex->m_normal.z + matrix.a1 * vertex->m_normal.x;
        out->n.z = vertex->m_normal.y * matrix.b2 + matrix.c2 * vertex->m_normal.z + matrix.a2 * vertex->m_normal.x;
        out->tc[0].x = vertex->m_texcoord[texCoord].x;
        out->tc[0].y = vertex->m_texcoord[texCoord].y;
    }
}

void CM2Model::TransformVerticesOneBone_cpp(CM2Model* model, M2SkinSection* section, uint8_t* vertices, int32_t texCoord) {
    STORM_ASSERT(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED);

    const C44Matrix* bones = model->m_boneMatrices;
    M2Vertex* vertex = &model->m_shared->m_data->vertices[section->vertexStart];
    M2Vertex* end = vertex + section->vertexCount;
    CGxVertexPNT0* out = reinterpret_cast<CGxVertexPNT0*>(vertices);

    for (; vertex < end; vertex++, out++) {
        const C44Matrix& bone = bones[vertex->m_indices.b[0]];
        out->p.x = bone.c0 * vertex->m_position.z + vertex->m_position.y * bone.b0 + vertex->m_position.x * bone.a0 + bone.d0;
        out->p.y = vertex->m_position.x * bone.a1 + vertex->m_position.y * bone.b1 + bone.c1 * vertex->m_position.z + bone.d1;
        out->p.z = vertex->m_position.x * bone.a2 + vertex->m_position.y * bone.b2 + bone.c2 * vertex->m_position.z + bone.d2;
        out->n.x = vertex->m_normal.x * bone.a0 + bone.c0 * vertex->m_normal.z + bone.b0 * vertex->m_normal.y;
        out->n.y = bone.c1 * vertex->m_normal.z + bone.b1 * vertex->m_normal.y + bone.a1 * vertex->m_normal.x;
        out->n.z = bone.c2 * vertex->m_normal.z + bone.b2 * vertex->m_normal.y + bone.a2 * vertex->m_normal.x;
        out->tc[0].x = vertex->m_texcoord[texCoord].x;
        out->tc[0].y = vertex->m_texcoord[texCoord].y;
    }
}

void CM2Model::TransformVertices_sse(CM2Model* model, M2SkinSection* section, uint8_t* vertices, int32_t texCoord) {
    STORM_ASSERT(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED);

    if (reinterpret_cast<uintptr_t>(vertices) & 0xF) {
        CM2Model::TransformVertices_cpp(model, section, vertices, texCoord);
        return;
    }

    uint32_t weights = 0;
    uint32_t indices = 0;
    const C44Matrix* boneMatrices = model->m_boneMatrices;
    STORM_ASSERT(!(reinterpret_cast<uintptr_t>(boneMatrices) & 0xf));
    M2Vertex* vertex = &model->m_shared->m_data->vertices[section->vertexStart];
    M2Vertex* end = vertex + section->vertexCount;
    CGxVertexPNT0* out = reinterpret_cast<CGxVertexPNT0*>(vertices);
    __m128 row0;
    __m128 row1;
    __m128 row2;
    __m128 row3;

    while (vertex != end) {
        if (static_cast<uint32_t>(vertex->m_weights) != weights || static_cast<uint32_t>(vertex->m_indices) != indices) {
            weights = static_cast<uint32_t>(vertex->m_weights);
            indices = static_cast<uint32_t>(vertex->m_indices);

            __m128 weight = _mm_set1_ps(vertex->m_weights[0] * ONE_OVER_255);
            const float* bone = reinterpret_cast<const float*>(&boneMatrices[vertex->m_indices[0]]);
            row0 = _mm_mul_ps(_mm_load_ps(&bone[0]), weight);
            row1 = _mm_mul_ps(_mm_load_ps(&bone[4]), weight);
            row2 = _mm_mul_ps(_mm_load_ps(&bone[8]), weight);
            row3 = _mm_mul_ps(_mm_load_ps(&bone[12]), weight);

            for (uint32_t i = 1; i < 4 && vertex->m_weights[i]; i++) {
                weight = _mm_set1_ps(vertex->m_weights[i] * ONE_OVER_255);
                bone = reinterpret_cast<const float*>(&boneMatrices[vertex->m_indices[i]]);
                row0 = _mm_add_ps(row0, _mm_mul_ps(_mm_load_ps(&bone[0]), weight));
                row1 = _mm_add_ps(row1, _mm_mul_ps(_mm_load_ps(&bone[4]), weight));
                row2 = _mm_add_ps(row2, _mm_mul_ps(_mm_load_ps(&bone[8]), weight));
                row3 = _mm_add_ps(row3, _mm_mul_ps(_mm_load_ps(&bone[12]), weight));
            }
        }

        __m128 normal = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_set1_ps(vertex->m_normal.x), row0), _mm_mul_ps(_mm_set1_ps(vertex->m_normal.y), row1)), _mm_mul_ps(_mm_set1_ps(vertex->m_normal.z), row2));
        __m128 position = _mm_add_ps(_mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_set1_ps(vertex->m_position.x), row0), _mm_mul_ps(_mm_set1_ps(vertex->m_position.y), row1)), _mm_mul_ps(_mm_set1_ps(vertex->m_position.z), row2)), row3);
        _mm_store_ps(&out->p.x, position);
        _mm_storeu_ps(&out->n.x, normal);
        out->tc[0].x = vertex->m_texcoord[texCoord].x;
        out->tc[0].y = vertex->m_texcoord[texCoord].y;
        vertex++;
        out++;
    }
}

void CM2Model::TransformVerticesOneBone_sse(CM2Model* model, M2SkinSection* section, uint8_t* vertices, int32_t texCoord) {
    STORM_ASSERT(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED);

    if (reinterpret_cast<uintptr_t>(vertices) & 0xF) {
        CM2Model::TransformVerticesOneBone_cpp(model, section, vertices, texCoord);
        return;
    }

    STORM_ASSERT(!(reinterpret_cast<uintptr_t>(model->m_boneMatrices) & 0xf));
    const C44Matrix* bones = model->m_boneMatrices;
    M2Vertex* vertex = &model->m_shared->m_data->vertices[section->vertexStart];
    M2Vertex* end = vertex + section->vertexCount;
    CGxVertexPNT0* out = reinterpret_cast<CGxVertexPNT0*>(vertices);

    for (; vertex < end; vertex++, out++) {
        const float* bone = reinterpret_cast<const float*>(&bones[vertex->m_indices.b[0]]);
        __m128 row0 = _mm_load_ps(&bone[0]);
        __m128 row1 = _mm_load_ps(&bone[4]);
        __m128 row2 = _mm_load_ps(&bone[8]);
        __m128 position = _mm_add_ps(_mm_add_ps(_mm_mul_ps(row2, _mm_set1_ps(vertex->m_position.z)), _mm_add_ps(_mm_mul_ps(row1, _mm_set1_ps(vertex->m_position.y)), _mm_mul_ps(row0, _mm_set1_ps(vertex->m_position.x)))), _mm_load_ps(&bone[12]));
        __m128 normal = _mm_add_ps(_mm_add_ps(_mm_mul_ps(row0, _mm_set1_ps(vertex->m_normal.x)), _mm_mul_ps(row1, _mm_set1_ps(vertex->m_normal.y))), _mm_mul_ps(_mm_set1_ps(vertex->m_normal.z), row2));
        _mm_store_ps(&out->p.x, position);
        _mm_storeu_ps(&out->n.x, normal);
        out->tc[0].x = vertex->m_texcoord[texCoord].x;
        out->tc[0].y = vertex->m_texcoord[texCoord].y;
    }
}

M2ModelBoneSeq::M2ModelBoneSeq() {
    this->m_speed = 0.0f;
    this->m_repeatCount = 1;
    this->m_invSpeed = 0.0f;
    this->m_finished = 1;
    this->m_pickRandomVariation = 1;
    this->m_currentTime = 0;
    this->m_animIndex = 0xFFFF;
    this->m_sourceBoneIndex = 0xFFFF;
    this->m_sequenceIndex = 0xFFFF;
    this->m_startTime = 0;
    this->m_endTime = 0;
    this->m_startOffset = 0;
}

M2ModelBone::M2ModelBone() {
    this->invBlendDuration = 0.0f;
    this->blendFactor = 0.0f;
    this->proceduralTransform = nullptr;
    this->flags = M2CompBone::FLAGS::NONE;
    this->blendWeightMax = 1.0f;
    this->sequenceId = INVALID_ANIMATION;
    this->variationIndex = 0;
    this->blendEndTime = 0;
    this->animListPrev = nullptr;
    this->activeNext = 0xFFFF;
}

M2BatchRange::M2BatchRange() {
    this->m_first = 0;
    this->m_last = 0;
}

CM2Model::CM2Model() {
    this->m_scaleSq = 0.0f;
    this->m_refCount = 1;
    this->m_runtimeFlags = (this->m_runtimeFlags & M2_FLAGS::M2_CONSTRUCTOR_KEEP_MASK) | M2_FLAGS::M2_CONSTRUCTOR_SET_MASK;
    this->m_creationFlags = 0;
    this->m_scenePrev = nullptr;
    this->m_sceneNext = nullptr;
    this->m_callbackPrev = nullptr;
    this->m_callbackNext = nullptr;
    this->m_loadedCallback = nullptr;
    this->m_loadedArg = nullptr;
    this->m_scene = nullptr;
    this->m_shared = nullptr;
    this->m_model30 = nullptr;
    this->m_modelCallList = nullptr;
    this->m_modelCallTail = nullptr;
    this->m_animatePrev = nullptr;
    this->m_animateNext = nullptr;
    this->m_attachParent = nullptr;
    this->m_attachments = nullptr;
    this->m_attachList = nullptr;
    this->m_attachPrev = nullptr;
    this->m_attachNext = nullptr;
    this->m_lastAnimTime = 0;
    this->m_drawPrev = nullptr;
    this->m_drawNext = nullptr;
    this->m_loops = nullptr;
    this->m_loopOrigin = 0;
    this->m_sequenceCallback = nullptr;
    this->m_sequenceCallbackParam = 0;
    this->m_lastEmitterTime = 0;
    this->m_uint90 = 0;
    this->m_bones = nullptr;
    this->m_boneMatrices = nullptr;
    this->m_skinSections = nullptr;
    this->m_colors = nullptr;
    this->m_textures = nullptr;
    this->m_textureWeights = nullptr;
    this->m_textureTransforms = nullptr;
    this->m_textureMatrices = nullptr;
    this->m_animListHead = 0xFFFF;
    this->m_attachmentIndex = 0xFFFF;
    this->m_frameStamp = 0xFFFFFFFF;
    this->m_attachmentId = MODEL_ATTACHMENT_ID::ATTACH_NONE;
    this->m_worldTransform.a0 = 1.0f;
    this->m_worldTransform.b1 = 1.0f;
    this->m_worldTransform.c2 = 1.0f;
    this->m_worldTransform.d3 = 1.0f;
    this->m_worldTransform.a1 = 0.0f;
    this->m_worldTransform.a2 = 0.0f;
    this->m_worldTransform.a3 = 0.0f;
    this->m_worldTransform.b0 = 0.0f;
    this->m_worldTransform.b2 = 0.0f;
    this->m_worldTransform.b3 = 0.0f;
    this->m_worldTransform.c0 = 0.0f;
    this->m_worldTransform.c1 = 0.0f;
    this->m_worldTransform.c3 = 0.0f;
    this->m_worldTransform.d0 = 0.0f;
    this->m_worldTransform.d1 = 0.0f;
    this->m_worldTransform.d2 = 0.0f;
    this->m_matrixF4.a0 = 1.0f;
    this->m_matrixF4.b1 = 1.0f;
    this->m_matrixF4.c2 = 1.0f;
    this->m_matrixF4.d3 = 1.0f;
    this->m_matrixF4.a1 = 0.0f;
    this->m_matrixF4.a2 = 0.0f;
    this->m_matrixF4.a3 = 0.0f;
    this->m_matrixF4.b0 = 0.0f;
    this->m_matrixF4.b2 = 0.0f;
    this->m_matrixF4.b3 = 0.0f;
    this->m_matrixF4.c0 = 0.0f;
    this->m_matrixF4.c1 = 0.0f;
    this->m_matrixF4.c3 = 0.0f;
    this->m_matrixF4.d0 = 0.0f;
    this->m_matrixF4.d1 = 0.0f;
    this->m_matrixF4.d2 = 0.0f;
    this->m_frameOfReferenceMatrix.a0 = 1.0f;
    this->m_frameOfReferenceMatrix.b1 = 1.0f;
    this->m_frameOfReferenceMatrix.c2 = 1.0f;
    this->m_frameOfReferenceMatrix.d3 = 1.0f;
    this->m_frameOfReferenceMatrix.a1 = 0.0f;
    this->m_frameOfReferenceMatrix.a2 = 0.0f;
    this->m_frameOfReferenceMatrix.a3 = 0.0f;
    this->m_frameOfReferenceMatrix.b0 = 0.0f;
    this->m_frameOfReferenceMatrix.b2 = 0.0f;
    this->m_frameOfReferenceMatrix.b3 = 0.0f;
    this->m_frameOfReferenceMatrix.c0 = 0.0f;
    this->m_frameOfReferenceMatrix.c1 = 0.0f;
    this->m_frameOfReferenceMatrix.c3 = 0.0f;
    this->m_frameOfReferenceMatrix.d0 = 0.0f;
    this->m_frameOfReferenceMatrix.d1 = 0.0f;
    this->m_frameOfReferenceMatrix.d2 = 0.0f;
    this->m_frameOfReference = nullptr;
    this->m_fadeAlpha = 1.0f;
    this->m_baseAlpha = 1.0f;
    this->m_diffuseTintR = 1.0f;
    this->m_diffuseTintG = 1.0f;
    this->m_diffuseTintB = 1.0f;
    this->m_emissiveTintR = 0.0f;
    this->m_emissiveTintG = 0.0f;
    this->m_emissiveTintB = 0.0f;
    this->m_effectiveAlpha = 1.0f;
    this->m_alpha = 1.0f;
    this->m_diffuseColor.x = 1.0f;
    this->m_diffuseColor.y = 1.0f;
    this->m_diffuseColor.z = 1.0f;
    this->m_emissiveColor.x = 0.0f;
    this->m_emissiveColor.y = 0.0f;
    this->m_emissiveColor.z = 0.0f;
    this->m_drawCallback = nullptr;
    this->m_drawArg = nullptr;
    this->unk_01B8 = 1.0f;
    this->m_eventCallback = nullptr;
    this->m_eventCallbackParam = 0;
    this->m_lights = nullptr;
    this->m_currentLighting = nullptr;
    this->m_lightingCallback = nullptr;
    this->m_lightingArg = nullptr;
    this->m_cameras = nullptr;
    this->m_ribbons = nullptr;
    this->m_ribbonEmitters = nullptr;
    this->m_particles = nullptr;
    this->m_particleEmitters = nullptr;
    this->m_particlePrev = nullptr;
    this->m_particleNext = nullptr;
    this->m_optGeo = nullptr;
    this->m_materials = nullptr;
    this->m_materialReplacements = 0;
    this->m_materialsFrame = -1;
    this->m_materialsFixed = false;
    this->m_groupPass = 0;
    this->m_groupNumber = 0;
    this->m_hitTestMode = HIT_TEST_RENDER;
    this->m_hitTestPrev = nullptr;
    this->m_hitTestNext = nullptr;
    this->m_hitTestOwner = nullptr;
    this->m_hitTestGroup = 0;

#ifdef WOWDECOMP_DEBUG_FEATURES
    this->m_debugBounds = DEBUG_BOUNDS_NONE;
    this->m_debugCollision = 0;
    this->m_debugUnselectableColor = 0;
#endif
}

void CM2Model::FreeInternalResources() {
    M2ModelBone* bones = this->m_bones;

    if (!bones) {
        return;
    }

    this->m_bones = nullptr;

    if (this->m_loops) {
        this->m_loops = nullptr;
    }

    if (this->m_skinSections) {
        this->m_skinSections = nullptr;
    }

    if (this->m_colors) {
        this->m_colors = nullptr;
    }

    if (this->m_textureWeights) {
        this->m_textureWeights = nullptr;
    }

    if (this->m_textureTransforms) {
        this->m_textureTransforms = nullptr;
    }

    if (this->m_attachments) {
        this->m_attachments = nullptr;
    }

    if (this->m_lights) {
        for (uint32_t i = 0; i < this->m_shared->Model().lights.size(); i++) {
            this->m_lights[i].m_light.Unlink();
        }

        this->m_lights = nullptr;
    }

    if (this->m_cameras) {
        this->m_cameras = nullptr;
    }

    if (this->m_ribbons) {
        this->m_ribbons = nullptr;
    }

    if (this->m_particles) {
        this->m_particles = nullptr;
    }

    SMemFree(bones, __FILE__, __LINE__, 0);
}

CAaSphere CM2Model::GetCurrentBoundingSphere() {
    CAaSphere result;

    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) || !(this->m_runtimeFlags & M2_FLAGS::M2_WORLD_TRANSFORM_VALID)) {
        result.c = C3Vector(0.0f, 0.0f, 0.0f);
        result.r = 0.0f;
        return result;
    }

    const ModelData& data = this->m_shared->Model();
    const uint16_t sequence = this->m_bones->sequence.m_sequenceIndex;

    if (!data.emitters.empty() || sequence >= data.skeleton->sequences.size()) {
        C44Matrix matrix = this->m_attachParent ? this->m_matrixF4 * this->m_scene->m_viewInv : this->m_worldTransform;
        const CAaBox& extent = data.bounds;
        C3Vector center((extent.b.x + extent.t.x) * 0.5f, (extent.t.y + extent.b.y) * 0.5f, 0.5f * (extent.t.z + extent.b.z));
        float radius = CMath::sqrt_(matrix.a2 * matrix.a2 + matrix.a1 * matrix.a1 + matrix.a0 * matrix.a0) * data.radius;
        result.c = center * matrix;
        result.r = radius;
        return result;
    }

    const CAaBox& bounds = data.skeleton->sequences[sequence].bounds;
    const float radius = data.skeleton->sequences[sequence].radius;
    CAaSphere spheres[2];
    spheres[0].r = 0.0f;
    spheres[1].r = 0.0f;

    C44Matrix matrix = this->m_attachParent ? this->m_matrixF4 * this->m_scene->m_viewInv : this->m_worldTransform;

    if (fnotequal(radius, 0.0f)) {
        C3Vector center((bounds.t.x + bounds.b.x) * 0.5f, (bounds.t.y + bounds.b.y) * 0.5f, 0.5f * (bounds.t.z + bounds.b.z));
        spheres[0].c = center * matrix;
    }

    spheres[0].r = CMath::sqrt_(matrix.a1 * matrix.a1 + matrix.a2 * matrix.a2 + matrix.a0 * matrix.a0) * radius;

    if (!this->m_ribbonEmitters) {
        return spheres[0];
    }

    CAaBox box;
    box.b = C3Vector(FLT_MAX, FLT_MAX, FLT_MAX);
    box.t = C3Vector(-FLT_MAX, -FLT_MAX, -FLT_MAX);

    const uint32_t ribbonCount = static_cast<uint32_t>(data.ribbons.size());

    for (uint32_t i = 0; i < ribbonCount; i++) {
        const CAaBox& ribbonBox = this->m_ribbonEmitters[i]->GetWorldBounds();
        C3Vector top;
        top.x = box.t.x > ribbonBox.t.x ? box.t.x : ribbonBox.t.x;
        top.y = box.t.y > ribbonBox.t.y ? box.t.y : ribbonBox.t.y;
        top.z = box.t.z > ribbonBox.t.z ? box.t.z : ribbonBox.t.z;
        C3Vector bottom;
        bottom.x = box.b.x < ribbonBox.b.x ? box.b.x : ribbonBox.b.x;
        bottom.y = box.b.y < ribbonBox.b.y ? box.b.y : ribbonBox.b.y;
        bottom.z = box.b.z < ribbonBox.b.z ? box.b.z : ribbonBox.b.z;
        box.t = top;
        box.b = bottom;
    }

    if (box.t.x < box.b.x && box.b.y > box.t.y && box.t.z < box.b.z) {
        return spheres[0];
    }

    spheres[1].c.x = (box.t.x + box.b.x) * 0.5f;
    spheres[1].c.y = (box.t.y + box.b.y) * 0.5f;
    spheres[1].c.z = (box.t.z + box.b.z) * 0.5f;
    spheres[1].r = 0.5f * CMath::sqrt_((box.t.x - box.b.x) * (box.t.x - box.b.x) + (box.t.z - box.b.z) * (box.t.z - box.b.z) + (box.t.y - box.b.y) * (box.t.y - box.b.y));

    if (fabsf(spheres[0].r) >= 0.00000023841858f) {
        return CAaSphere::BoundingAccurate(spheres, 2);
    }

    return spheres[1];
}

void CM2Model::SetGeometryVisible(uint32_t first, uint32_t last, BOOL visible) {
    if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        M2SkinProfile* skin = this->m_shared->m_skinData;
        BOOL changed = 0;

        for (uint32_t i = 0; i < skin->skinSections.count; i++) {
            uint32_t id = skin->skinSections[i].skinSectionId;

            if (first <= id && id <= last) {
                uint32_t* section = &this->m_skinSections[i];

                if ((*section == 0) != (visible == 0)) {
                    *section = visible;
                    changed = 1;
                }
            }
        }

        if (changed) {
            this->UnoptimizeVisibleGeometry();
        }
    } else {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_SET_GEOMETRY_VISIBLE;
            call->m_next = nullptr;
            call->m_time = this->m_scene->m_time;
            call->m_args[0] = first;
            call->m_args[1] = last;
            call->m_args[2] = visible;
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }
    }
}

void CM2Model::SetGeosetVisibilityRange(uint32_t first, uint32_t last, BOOL visible) {
    if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        M2SkinProfile* skin = this->m_shared->m_skinData;
        BOOL changed = 0;

        for (uint32_t i = 0; i < skin->skinSections.count; i++) {
            if (first <= i && i <= last) {
                uint32_t* section = &this->m_skinSections[i];

                if ((*section == 0) != (visible == 0)) {
                    *section = visible;
                    changed = 1;
                }
            }
        }

        if (changed) {
            this->UnoptimizeVisibleGeometry();
        }
    } else {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_SET_GEOSET_VISIBILITY_RANGE;
            call->m_next = nullptr;
            call->m_time = this->m_scene->m_time;
            call->m_args[0] = first;
            call->m_args[1] = last;
            call->m_args[2] = visible;
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }
    }
}

void CM2Model::OptimizeVisibleGeometry() {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_OPTIMIZE_VISIBLE_GEOSETS;
            call->m_next = nullptr;
            call->m_time = this->m_scene->m_time;
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }

        return;
    }

    this->UnoptimizeVisibleGeometry();
    this->m_runtimeFlags &= ~M2_FLAGS::M2_UNKNOWN_10;

    CM2Shared* shared = this->m_shared;
    uint32_t cacheFlags = shared->m_cache->m_flags;
    M2SkinProfile* skin = shared->m_skinData;
    M2Batch* prevBatch = nullptr;
    M2SkinSection* prevSection = nullptr;
    uint32_t batchCount = 0;
    uint32_t sectionCount = 0;
    uint32_t visibleCount = 0;
    BOOL keepVertices = cacheFlags & CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS;

    for (uint32_t i = 0; i < skin->batches.count; i++) {
        M2Batch* batch = &skin->batches[i];
        uint16_t sectionIndex = batch->m_skinSectionIndex;

        if (this->m_skinSections[sectionIndex]) {
            visibleCount++;
            M2SkinSection* skinSectionA = &skin->skinSections[sectionIndex];

            if (!prevBatch || !BatchesMatch(batch, prevBatch, skinSectionA, prevSection)) {
                batchCount++;
                sectionCount++;
                prevBatch = batch;
                prevSection = skinSectionA;
            }
        }
    }

    if (visibleCount <= batchCount) {
        return;
    }

    M2ModelOptGeo* optGeo = static_cast<M2ModelOptGeo*>(SMemAlloc((sizeof(M2Batch) + sizeof(CShaderEffect*)) * batchCount + (sizeof(M2SkinSection) + sizeof(M2BatchRange)) * sectionCount + sizeof(M2ModelOptGeo), __FILE__, __LINE__, 0));

    if (!optGeo) {
        return;
    }

    optGeo->m_batches = reinterpret_cast<M2Batch*>(optGeo + 1);
    optGeo->m_skinSections = reinterpret_cast<M2SkinSection*>(optGeo->m_batches + batchCount);
    optGeo->m_batchRanges = nullptr;
    optGeo->m_indexBuf = nullptr;
    optGeo->m_indexPool = nullptr;

    M2BatchRange* ranges = reinterpret_cast<M2BatchRange*>(optGeo->m_skinSections + sectionCount);

    for (uint32_t i = 0; i < sectionCount; i++) {
        new (&optGeo->m_skinSections[i]) M2SkinSection();
    }

    optGeo->m_batchRanges = ranges;
    CShaderEffect** effects = reinterpret_cast<CShaderEffect**>(ranges + sectionCount);

    for (uint32_t i = 0; i < sectionCount; i++) {
        new (&optGeo->m_batchRanges[i]) M2BatchRange();
    }

    optGeo->m_effects = effects;
    this->m_optGeo = optGeo;

    M2Batch* lastBatch = nullptr;
    M2SkinSection* lastSection = nullptr;
    M2SkinSection* optRegion = nullptr;
    M2BatchRange* range = nullptr;
    uint32_t indexCount = 0;
    batchCount = 0;
    sectionCount = 0;

    int32_t* indexStarts = static_cast<int32_t*>(alloca(sizeof(int32_t) * skin->skinSections.count));

    if (skin->skinSections.count) {
        memset(indexStarts, 0xFF, sizeof(int32_t) * skin->skinSections.count);
    }

    for (uint32_t i = 0; i < skin->batches.count; i++) {
        M2Batch* batch = &skin->batches[i];
        uint16_t sectionIndex = batch->m_skinSectionIndex;

        if (!this->m_skinSections[sectionIndex]) {
            continue;
        }

        M2SkinSection* skinSectionA = &skin->skinSections[sectionIndex];

        if (lastBatch && BatchesMatch(batch, lastBatch, skinSectionA, lastSection)) {
            if (keepVertices) {
                if (optRegion->vertexStart > skinSectionA->vertexStart) {
                    optRegion->vertexCount += optRegion->vertexStart - skinSectionA->vertexStart;
                    optRegion->vertexStart = skinSectionA->vertexStart;
                }

                if (optRegion->vertexCount + optRegion->vertexStart < skinSectionA->vertexStart + skinSectionA->vertexCount) {
                    optRegion->vertexCount = skinSectionA->vertexStart + skinSectionA->vertexCount - optRegion->vertexStart;
                }
                STORM_ASSERT(optRegion->vertexStart <= skinSectionA->vertexStart);
                STORM_ASSERT(optRegion->vertexStart + optRegion->vertexCount >= skinSectionA->vertexStart + skinSectionA->vertexCount);
            } else {
                optRegion->vertexCount += skinSectionA->vertexCount;
            }

            optRegion->indexCount += skinSectionA->indexCount;

            if (optRegion->boneCount < skinSectionA->boneCount) {
                optRegion->boneCount = skinSectionA->boneCount;
            }

            if (optRegion->boneInfluences < skinSectionA->boneInfluences) {
                optRegion->boneInfluences = skinSectionA->boneInfluences;
            }

            range->m_last = i;
        } else {
            M2Batch* newBatch = &optGeo->m_batches[batchCount];
            optRegion = &optGeo->m_skinSections[sectionCount];
            range = &optGeo->m_batchRanges[sectionCount];
            *newBatch = *batch;
            newBatch->m_skinSectionIndex = sectionCount;
            lastSection = skinSectionA;
            *optRegion = *skinSectionA;
            optRegion->skinSectionId = sectionCount;
            lastBatch = batch;

            int32_t indexStart = indexStarts[batch->m_skinSectionIndex];

            if (indexStart < 0) {
                indexStart = static_cast<uint16_t>(indexCount);
                indexStarts[batch->m_skinSectionIndex] = indexCount;
            }

            optRegion->indexStart = indexStart;

            if (!keepVertices) {
                optRegion->vertexStart = 0;
            }

            range->m_last = i;
            range->m_first = i;
            batchCount++;
            sectionCount++;
        }

        indexCount += skinSectionA->indexCount;
    }

    optGeo->m_batchCount = batchCount;
    optGeo->m_skinSectionCount = sectionCount;

    for (uint32_t i = 0; i < batchCount; i++) {
        optGeo->m_effects[i] = this->m_shared->GetEffect(&optGeo->m_batches[i]);
    }

    optGeo->m_indexPool = g_theGxDevicePtr->PoolCreate(GxPoolTarget_Index, GxPoolUsage_Static, sizeof(uint16_t) * indexCount, GxPoolHintBit_Unk0, this->m_shared->m_fileNameWithoutPath);
    optGeo->m_indexBuf = g_theGxDevicePtr->BufCreate(optGeo->m_indexPool, sizeof(uint16_t), indexCount, 0);

    if (!optGeo->m_indexPool || !optGeo->m_indexBuf) {
        this->UnoptimizeVisibleGeometry();
    }
}

void CM2Model::GetSequenceInfo(uint32_t id, uint32_t variation, M2SequenceInfo& info) {
    M2SequenceFallback fallback;
    fallback.m_id = INVALID_ANIMATION;
    fallback.m_mode = M2SequenceFallback::MODE_NORMAL;

    if (this->EnsureInitialized()) {
        this->SequenceFallbackById(&fallback, id);
    }

    info.m_fallbackMode = fallback.m_mode;
    info.m_animId = fallback.m_id;

    const uint16_t index = this->FindSequenceIndex(fallback.m_id, variation);

    if (index == 0xFFFF) {
        info.m_moveSpeed = 0.0f;
        info.m_flags = M2Sequence::FLAGS::NONE;
        info.m_duration = 0;
        info.m_bounds.b = C3Vector(0.0f, 0.0f, 0.0f);
        info.m_bounds.t = C3Vector(0.0f, 0.0f, 0.0f);
        info.m_center = C3Vector(0.0f, 0.0f, 0.0f);
        info.m_radius = 0.0f;
        return;
    }

    const ModelSequence* const sequence = &this->m_shared->Model().skeleton->sequences[index];
    info.m_flags = sequence->flags;
    info.m_duration = sequence->duration;
    float moveSpeed = sequence->moveSpeed;
    info.m_moveSpeed = moveSpeed;

    if (this->m_runtimeFlags & M2_FLAGS::M2_WORLD_TRANSFORM_VALID) {
        if (this->m_attachParent) {
            const C44Matrix& m = this->m_matrixF4;
            const C44Matrix& v = this->m_scene->m_viewInv;
            float z = v.a2 * m.a0 + (v.b2 * m.a1 + v.d2 * m.a3 + v.c2 * m.a2);
            float y = v.c1 * m.a2 + m.a3 * v.d1 + m.a1 * v.b1 + v.a1 * m.a0;
            float x = v.c0 * m.a2 + v.d0 * m.a3 + m.a1 * v.b0 + v.a0 * m.a0;
            info.m_moveSpeed = CMath::sqrt_(x * x + y * y + z * z) * moveSpeed;
        } else {
            const C44Matrix& m = this->m_worldTransform;
            info.m_moveSpeed = moveSpeed * CMath::sqrt_(m.a2 * m.a2 + m.a1 * m.a1 + m.a0 * m.a0);
        }
    }

    info.m_bounds = sequence->bounds;
    info.m_center.x = (sequence->bounds.b.x + sequence->bounds.t.x) * 0.5f;
    info.m_center.y = (sequence->bounds.t.y + sequence->bounds.b.y) * 0.5f;
    info.m_center.z = 0.5f * (sequence->bounds.t.z + sequence->bounds.b.z);
    info.m_radius = sequence->radius;
}

uint32_t CM2Model::GetNumBatches() {
    this->EnsureInitialized();

    uint32_t batches = this->GetNumGeometryBatches();
    M2Data* data = this->m_shared->m_data;

    for (uint32_t i = 0; i < data->ribbons.count; i++) {
        M2ModelRibbon* ribbon = &this->m_ribbons[i];

        if (ribbon->m_visibilityTrack.m_currentValue) {
            float alpha = this->m_effectiveAlpha;

            if (data->ribbons[i].m_alphaTrack.m_sequenceTimes.count) {
                alpha *= ribbon->m_alphaTrack.m_currentValue;
            }

            if (alpha >= 0.0001f) {
                batches += this->m_ribbonEmitters[i]->GetNumBatches();
            }
        }

        data = this->m_shared->m_data;
    }

    for (uint32_t i = 0; i < this->m_shared->m_data->particles.count; i++) {
        if (this->m_particles[i].m_active && this->m_effectiveAlpha >= 0.0001f) {
            batches += this->m_particleEmitters[i]->GetNumBatches();
        }
    }

    return batches;
}

void CM2Model::AnimateParticlesMT() {
    const ModelData& data = this->m_shared->Model();
    const TrackReader tracks(this->m_shared->m_sequenceKeys, this->m_loops, data.skeleton->globalLoops.size(), this->m_uint90 != 0);

    for (uint32_t i = 0; this->m_particleEmitters && i < data.emitters.size(); i++) {
        const ModelEmitter& emitterData = data.emitters[i];
        const M2ModelBone& bone = this->m_bones[emitterData.bone];
        CParticleEmitter2* emitter = this->m_particleEmitters[i];
        M2ModelParticle* particle = &this->m_particles[i];

        tracks.Follow(emitterData.visible, bone, particle->m_visibilityTrack, uint8_t{ 1 });

        particle->m_emitting = particle->m_visibilityTrack.m_currentValue && (emitter->m_flags & CParticleEmitter2::RUNTIME_FLAGS::USER_ENABLED);
        particle->m_active = particle->m_emitting || emitter->HasLiveParticles();
        this->m_runtimeFlags |= static_cast<uint32_t>(particle->m_active) << M2_BITS::M2_BIT_HAS_ACTIVE_PARTICLES;

        if (!particle->m_visibilityTrack.m_currentValue && this->m_uint90) {
            continue;
        }

        tracks.Follow(emitterData.speed, bone, particle->m_speedTrack, 0.0f);
        tracks.Follow(emitterData.variation, bone, particle->m_variationTrack, 0.0f);
        tracks.Follow(emitterData.latitude, bone, particle->m_latitudeTrack, 0.0f);
        tracks.Follow(emitterData.longitude, bone, particle->m_longitudeTrack, 0.0f);
        tracks.Follow(emitterData.gravity, bone, particle->m_gravityTrack, 0.0f);
        tracks.Follow(emitterData.life, bone, particle->m_lifeTrack, 0.0f);
        tracks.Follow(emitterData.emissionRate, bone, particle->m_emissionRateTrack, 0.0f);
        tracks.Follow(emitterData.width, bone, particle->m_widthTrack, 0.0f);
        tracks.Follow(emitterData.length, bone, particle->m_lengthTrack, 0.0f);
        tracks.Follow(emitterData.zSource, bone, particle->m_zsourceTrack, 0.0f);
    }
}

void CM2Model::AnimateTextureTransformsMT() {
    static const C3Vector center(0.5f, 0.5f, 0.0f);
    const ModelData& data = this->m_shared->Model();
    const TrackReader tracks(this->m_shared->m_sequenceKeys, this->m_loops, data.skeleton->globalLoops.size(), this->m_uint90 != 0);

    for (uint32_t i = 0; i < data.textureTransforms.size(); i++) {
        C44Matrix* matrix = &this->m_textureMatrices[i];
        const ModelTextureTransform& transformData = data.textureTransforms[i];
        M2ModelTextureTransform* transform = &this->m_textureTransforms[i];

        matrix->Identity();

        if (!transformData.rotation.sequences.empty()) {
            C4Quaternion rotation;
            rotation.x = 0.0f;
            rotation.y = 0.0f;
            rotation.z = 0.0f;
            rotation.w = 1.0f;
            tracks.Read(transformData.rotation, *this->m_bones, transform->m_rotation, rotation);
            matrix->Translate(center);
            matrix->Rotate(transform->m_rotation.m_currentValue);
            matrix->Translate(C3Vector(-center.x, -center.y, -center.z));
        }

        if (!transformData.scale.sequences.empty()) {
            tracks.Read(transformData.scale, *this->m_bones, transform->m_scaling, C3Vector(1.0f, 1.0f, 1.0f));
            matrix->Translate(center);
            matrix->Scale(transform->m_scaling.m_currentValue);
            matrix->Translate(C3Vector(-center.x, -center.y, -center.z));
        }

        if (!transformData.translation.sequences.empty()) {
            tracks.Read(transformData.translation, *this->m_bones, transform->m_translation, C3Vector(0.0f, 0.0f, 0.0f));
            matrix->Translate(transform->m_translation.m_currentValue);
        }
    }
}

int32_t CM2Model::SetVerticesMultiSample(int32_t optimized, M2SkinSection* skinSection) {
    STORM_ASSERT(m_runtimeFlags & M2_FLAGS::M2_INITIALIZED);

    CGxBuf* buf = g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, sizeof(M2VertexPNT2), skinSection->vertexCount);
    M2VertexPNT2* vertices = reinterpret_cast<M2VertexPNT2*>(g_theGxDevicePtr->BufLock(buf));

    if (!vertices) {
        return 0;
    }

    if (optimized) {
        M2SkinProfile* skin = this->m_shared->m_skinData;
        M2BatchRange* range = &this->m_optGeo->m_batchRanges[skinSection->skinSectionId];

        for (uint32_t b = range->m_first; b <= range->m_last; b++) {
            uint16_t sectionIndex = skin->batches[b].m_skinSectionIndex;

            if (this->m_skinSections[sectionIndex]) {
                M2SkinSection* subRegion = &skin->skinSections[sectionIndex];
                STORM_ASSERT(subRegion->boneInfluences <= 4);
                CM2Model::TransformVerticesNoUVSelect_cpp(this, subRegion, vertices);
                vertices += subRegion->vertexCount;
            }
        }
    } else {
        STORM_ASSERT(skinSection->boneInfluences <= 4);
        CM2Model::TransformVerticesNoUVSelect_cpp(this, skinSection, vertices);
    }

    g_theGxDevicePtr->BufUnlock(buf, 0);
    buf->m_hasData = 1;
    GxPrimVertexPtr(buf, GxVBF_PNT2);
    return 1;
}

void CM2Model::RenderModelBatchesShadowMap(const CModelBatchList& untextured, const CModelBatchList& textured) {
    PROFILE_ZONE_N("Shadow model draws");
    GxRsSet(GxRs_BlendingMode, GxBlend_Opaque);
    CShaderEffect::SetAlphaRef(0.0f);
    CShaderEffect::SetDefaultShaders(0);
    CM2Model::RenderModelBatchListShadowMap(1, untextured);
    CShaderEffect::SetAlphaRef(0.50196081f);
    CShaderEffect::SetDefaultShaders(0);
    CM2Model::RenderModelBatchListShadowMap(0, textured);
}

void CM2Model::SetWorldTransform(const C3Vector& position, float rotation, float scale, const C3Vector& up, uint32_t modelFlags) {
    C44Matrix& transform = this->m_worldTransform;
    transform.Identity();
    transform.RotateAroundZ(rotation);
    transform.d0 = position.x;
    transform.d1 = position.y;
    transform.d2 = position.z;

    C44Matrix original = transform;

    if (modelFlags == CM2Model::USE_MODEL_ALIGNMENT) {
        modelFlags = this->m_shared->Model().flags;
    }

    C3Vector& rowA = *reinterpret_cast<C3Vector*>(&transform.a0);
    C3Vector& rowB = *reinterpret_cast<C3Vector*>(&transform.b0);
    C3Vector& rowC = *reinterpret_cast<C3Vector*>(&transform.c0);

    switch (modelFlags & M2Data::FLAGS::UP_ALIGNMENT_MASK) {
        case M2Data::FLAGS::ALIGN_UP_KEEP_Y_HORIZONTAL: {
            float x = rowA.x;
            rowB.x = -rowA.y;
            rowB.y = x;
            rowB.z = 0.0f;
            rowB.NormalizeSafe();
            float ax = rowB.y * up.z - up.y * rowB.z;
            float ay = up.x * rowB.z - rowB.x * up.z;
            rowA.x = ax;
            rowA.y = ay;
            rowA.z = up.y * rowB.x - up.x * rowB.y;
            rowA.NormalizeSafe();
            float cx = rowA.y * rowB.z - rowB.y * rowA.z;
            float cy = rowB.x * rowA.z - rowB.z * rowA.x;
            rowC.x = cx;
            rowC.y = cy;
            rowC.z = rowB.y * rowA.x - rowA.y * rowB.x;
            break;
        }

        case M2Data::FLAGS::UP_ALIGNMENT_MASK: {
            ComputeWorldTransformBasis(&transform, up);
            break;
        }
    }

    if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        M2BoneSequenceInfo state;
        this->GetBoneSequenceInfo(M2_KEY_BONE_NONE, state);

        if (state.m_sequenceId != INVALID_ANIMATION) {
            M2SequenceInfo info;
            info.m_bounds.b = C3Vector(0.0f, 0.0f, 0.0f);
            info.m_bounds.t = C3Vector(0.0f, 0.0f, 0.0f);
            info.m_center = C3Vector(0.0f, 0.0f, 0.0f);
            info.m_radius = 0.0f;
            this->GetSequenceInfo(state.m_sequenceId, state.m_variationIndex, info);

            float blend = 0.0f;
            uint32_t alignmentFlags = info.m_flags & M2Sequence::FLAGS::UP_VECTOR_MASK;
            BOOL apply = FALSE;

            if (alignmentFlags == M2Sequence::FLAGS::BLEND_TO_UP || alignmentFlags == M2Sequence::FLAGS::BLEND_FROM_UP) {
                float speed = state.m_speed;

                if (speed == 0.0f) {
                    blend = 1.0f;
                } else if (speed > 0.0f) {
                    int32_t halfDuration = (state.m_endTime - state.m_startTime) >> 1;
                    float t = FloatToInt64(state.m_time / speed) / static_cast<float>(halfDuration);

                    if (t >= 0.0f && t >= 1.0f) {
                        t = 1.0f;
                    } else if (t < 0.0f) {
                        t = 0.0f;
                    }

                    blend = t;
                }

                if (info.m_flags & M2Sequence::FLAGS::BLEND_FROM_UP) {
                    blend = 1.0f - blend;
                }

                apply = blend > 0.0f;
            } else if (alignmentFlags == M2Sequence::FLAGS::ALIGN_TO_UP) {
                blend = 1.0f;
                apply = TRUE;
            }

            if (apply) {
                ComputeWorldTransformBasis(&original, up);
                transform = original * blend + transform * (1.0f - blend);
            }
        }
    }

    transform.Scale(scale);
    this->m_runtimeFlags |= M2_FLAGS::M2_WORLD_TRANSFORM_VALID;
}

BOOL CM2Model::HasDeferredSequence(uint16_t boneIndex, bool primary) {
    TSList<CM2SequenceLoad>& loads = this->m_shared->m_sequenceLoads;

    for (CM2SequenceLoad* load = loads.Head(); !loads.IsEnd(load); load = loads.RawNext(load)) {
        for (CM2SequencePlayBack* playback = load->m_playbacks.Head(); !load->m_playbacks.IsEnd(playback); playback = load->m_playbacks.RawNext(playback)) {
            if (playback->m_model == this && playback->m_boneIndex == boneIndex && ((playback->m_flags & CM2SequencePlayBack::FLAGS::PRIMARY) != 0) == primary) {
                return 1;
            }
        }
    }

    return 0;
}

/// Moves the only matrix of a model whose bones do not, and the time of its sequence, which its tracks may follow.
void CM2Model::AnimateRoot(uint32_t delta) {
    M2ModelBone* bone = this->m_bones;
    const uint16_t sequenceIndex = bone->sequence.m_sequenceIndex;

    if (sequenceIndex != 0xFFFF) {
        if (this->m_lastAnimTime) {
            bone->sequence.m_startTime += delta;
            bone->sequence.m_endTime += delta;
        }

        const ModelSequence& sequence = this->m_shared->Model().skeleton->sequences[sequenceIndex];
        bone->sequence.m_currentTime = TimeIn(sequence, bone->sequence, this->m_scene->m_time, !(sequence.flags & ModelSequence::F_NOT_LOOPING));
        bone->sequence.m_animIndex = bone->sequence.m_sequenceIndex;
        bone->sequence.m_sourceBoneIndex = 0;
    }

    *this->m_boneMatrices = this->m_matrixF4;
}

void CM2Model::AnimateMTSimple(const C44Matrix* view, const C3Vector& diffuse, const C3Vector& emissive, float parentEffectiveAlpha, float parentAlpha) {
    uint32_t flags = this->m_runtimeFlags;

    if (!(flags & M2_FLAGS::M2_INITIALIZED) || this->m_frameStamp == this->m_scene->m_frameStamp) {
        return;
    }

    const ModelData& data = this->m_shared->Model();
    const SkeletonData& skeleton = *data.skeleton;
    const TrackReader tracks(this->m_shared->m_sequenceKeys, this->m_loops, skeleton.globalLoops.size(), this->m_uint90 != 0);
    CM2Model* parent = this->m_attachParent;

    if (parent) {
        uint32_t drawn = (parent->m_runtimeFlags & M2_FLAGS::M2_DRAW_ENABLED) && (flags & M2_FLAGS::M2_ATTACHED_DRAW_ENABLED);
        this->m_runtimeFlags = (this->m_runtimeFlags & ~M2_FLAGS::M2_DRAW_ENABLED) | (drawn << M2_BITS::M2_BIT_DRAW_ENABLED);
        uint32_t particles = (parent->m_runtimeFlags & M2_FLAGS::M2_PARTICLES_ENABLED) && (this->m_runtimeFlags & M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED);
        this->m_runtimeFlags = (this->m_runtimeFlags & ~M2_FLAGS::M2_PARTICLES_ENABLED) | (particles << M2_BITS::M2_BIT_PARTICLES_ENABLED);
        this->m_frameOfReference = parent->m_frameOfReference;
    }

    if (data.flags & M2Data::FLAGS::LOCAL_TINT_ONLY) {
        this->m_effectiveAlpha = this->m_fadeAlpha;
        this->m_diffuseColor.x = this->m_diffuseTintR;
        this->m_diffuseColor.y = this->m_diffuseTintG;
        this->m_diffuseColor.z = this->m_diffuseTintB;
        this->m_alpha = this->m_baseAlpha * this->m_fadeAlpha;
        this->m_emissiveColor.x = this->m_emissiveTintR;
        this->m_emissiveColor.y = this->m_emissiveTintG;
        this->m_emissiveColor.z = this->m_emissiveTintB;
    } else {
        this->m_diffuseColor.x = diffuse.x * this->m_diffuseTintR;
        this->m_diffuseColor.y = this->m_diffuseTintG * diffuse.y;
        this->m_diffuseColor.z = this->m_diffuseTintB * diffuse.z;
        this->m_emissiveColor.x = this->m_emissiveTintR;
        this->m_emissiveColor.y = this->m_emissiveTintG;
        this->m_emissiveColor.z = this->m_emissiveTintB;

        uint32_t current = this->m_runtimeFlags;

        if (current & M2_FLAGS::M2_IGNORE_PARENT_EFFECTIVE_ALPHA) {
            this->m_effectiveAlpha = this->m_fadeAlpha;
        } else {
            this->m_effectiveAlpha = parentEffectiveAlpha * this->m_fadeAlpha;
        }

        this->m_alpha = this->m_baseAlpha * parentAlpha * this->m_fadeAlpha;

        if (!(current & M2_FLAGS::M2_IGNORE_PARENT_EMISSIVE)) {
            this->m_emissiveColor.x = this->m_emissiveColor.x + emissive.x;
            this->m_emissiveColor.y = emissive.y + this->m_emissiveColor.y;
            this->m_emissiveColor.z = emissive.z + this->m_emissiveColor.z;
        }
    }

    for (uint32_t i = 0; i < skeleton.globalLoops.size(); i++) {
        const uint32_t length = skeleton.globalLoops[i];
        uint32_t time = 0;

        if (length) {
            time = (this->m_scene->m_time - this->m_loopOrigin) % length;
        }

        this->m_loops[i] = time;
    }

    this->m_matrixF4 = this->m_worldTransform * *view;

    CM2Model* attachParent = this->m_attachParent;

    if (!attachParent || (attachParent->m_creationFlags & INSTANCE_FLAGS::INSTANCE_DISABLE_DEPTH_SORT_AND_CHILD_INHERITANCE)) {
        this->m_scaleSq = this->m_matrixF4.d2 * this->m_matrixF4.d2 + this->m_matrixF4.d1 * this->m_matrixF4.d1 + this->m_matrixF4.d0 * this->m_matrixF4.d0;
    } else {
        this->m_scaleSq = attachParent->m_scaleSq;
    }

    uint32_t delta = 0;

    if (this->m_lastAnimTime && this->m_scene->m_time) {
        uint32_t time = this->m_scene->m_time;
        delta = time - this->m_lastAnimTime;
        this->m_lastAnimTime = time;
    }

    this->AnimateRoot(delta);
    this->BonesChanged();
    this->PlaceBonesEarly();

    for (uint32_t i = 0; i < data.textureWeights.size(); i++) {
        tracks.Follow(data.textureWeights[i], *this->m_bones, this->m_textureWeights[i], 1.0f);
    }

    this->AnimateTextureTransformsMT();

    this->m_runtimeFlags &= ~M2_FLAGS::M2_HAS_ACTIVE_PARTICLES;

    if (this->m_attachments || this->m_attachList) {
        this->AnimateAttachmentsMT();
    }

    this->m_frameStamp = this->m_scene->m_frameStamp;
}

void CM2Model::AnimateAttachmentsMT() {
    const SkeletonData& skeleton = *this->m_shared->Model().skeleton;
    const TrackReader tracks(*this->m_shared->m_skeletonKeys, this->m_loops, skeleton.globalLoops.size(), this->m_uint90 != 0);

    for (uint32_t i = 0; i < skeleton.attachments.size(); i++) {
        const ModelAttachment& attachment = skeleton.attachments[i];
        tracks.Follow(attachment.visible, this->m_bones[attachment.bone], this->m_attachments[i], uint8_t{ 1 });
    }

    for (CM2Model* child = this->m_attachList; child; child = child->m_attachNext) {
        C44Matrix matrix;

        if (child->m_attachmentIndex == 0xFFFF) {
            if (!(child->m_runtimeFlags & M2_FLAGS::M2_ATTACHED_TO_ROOT)) {
                continue;
            }

            matrix = *this->m_boneMatrices;
        } else {
            if (!this->m_attachments[child->m_attachmentIndex].m_currentValue) {
                continue;
            }

            const ModelAttachment& attachment = skeleton.attachments[child->m_attachmentIndex];
            matrix = this->m_boneMatrices[attachment.bone];
            matrix.Translate(attachment.position);
        }

        if (child->m_runtimeFlags & M2_FLAGS::M2_STATIC_SINGLE_BONE_OPTIMIZED) {
            child->AnimateMTSimple(&matrix, this->m_diffuseColor, this->m_emissiveColor, this->m_effectiveAlpha, this->m_alpha);
        } else {
            child->AnimateMT(&matrix, this->m_diffuseColor, this->m_emissiveColor, this->m_effectiveAlpha, this->m_alpha);
        }
    }
}

int32_t __stdcall CM2Model::SequenceCallback(M2SequenceCallback callback, CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint32_t sequenceIndex, uint32_t startTime, uint64_t param) {
    if (CM2Model::s_callbacks.Count() >= 0x10000) {
        STORM_ASSERT(0);
        return 0;
    }

    M2ModelCallback* entry = CM2Model::s_callbacks.New();

    if (!entry) {
        return 0;
    }

    STORM_ASSERT(sequenceId != static_cast<uint32_t>(0xffffffff));

    entry->m_callback = reinterpret_cast<void*>(callback);
    entry->m_model = model;
    entry->m_boneId = boneId;
    entry->m_id = sequenceId;
    entry->m_value = interrupted;
    entry->m_time = time;
    entry->m_args[0] = sequenceIndex;
    entry->m_args[1] = startTime;
    entry->m_type = M2ModelCallback::SEQUENCE;
    entry->m_param = param;
    return 1;
}

uint32_t CM2Model::ProcessSequenceCallback(uint32_t boneIndex, uint32_t frame, uint32_t time, uint32_t lastFrame) {
    const ModelBones& bones = this->m_shared->Model().skeleton->bones;
    M2ModelBone* bone = &this->m_bones[boneIndex];

    if (!boneIndex || bones.keyBone[boneIndex] != -1) {
        if (frame - time != lastFrame) {
            CM2Model::s_callbacks.SetCount(0);
            lastFrame = frame - time;
        }

        const bool isRoot = boneIndex >= bones.Count() || bones.parent[boneIndex] == ModelBones::NO_PARENT;
        const uint32_t boneId = isRoot ? M2_KEY_BONE_NONE : static_cast<uint32_t>(bones.keyBone[boneIndex]);
        CM2Model::SequenceCallback(this->m_sequenceCallback, this, boneId, bone->sequenceId, 0, time, bone->sequence.m_sequenceIndex, bone->sequence.m_startTime, this->m_sequenceCallbackParam);
    }

    return lastFrame;
}

void CM2Model::GetCollisionFacets(const CAaBox& box, const C44Matrix& transform, TSGrowableArray<CFacet>& facets) {
    if (!this->EnsureInitialized()) {
        return;
    }

    const ModelData& data = this->m_shared->Model();
    const std::span<const C3Vector> sourcePositions = data.collisionPositions;
    const uint32_t positionCount = static_cast<uint32_t>(sourcePositions.size());

    if (CM2Model::s_collisionPositions.Count() < positionCount) {
        CM2Model::s_collisionPositions.SetCount(positionCount);
    }

    if (CM2Model::s_collisionCodes.Count() < positionCount) {
        CM2Model::s_collisionCodes.SetCount(positionCount);
    }

    for (uint32_t i = 0; i < positionCount; i++) {
        C3Vector* position = &CM2Model::s_collisionPositions.m_data[i];
        *position = sourcePositions[i] * transform;
        uint32_t* code = &CM2Model::s_collisionCodes.m_data[i];
        *code = 0;

        if (box.b.x <= position->x) {
            if (box.t.x < position->x) {
                *code = 2;
            }
        } else {
            *code = 1;
        }

        if (box.b.y <= position->y) {
            if (box.t.y < position->y) {
                *code |= 8;
            }
        } else {
            *code |= 4;
        }

        if (box.b.z <= position->z) {
            if (box.t.z < position->z) {
                *code |= 0x20;
            }
        } else {
            *code |= 0x10;
        }
    }

    C33Matrix rotation(transform);
    float length = rotation.a1 * rotation.a1 + rotation.a2 * rotation.a2 + rotation.a0 * rotation.a0;

    if (length > 0.00000023841858f) {
        float scale = CMath::sqrtinv_(length);
        rotation.a0 = rotation.a0 * scale;
        rotation.a1 = rotation.a1 * scale;
        rotation.a2 = rotation.a2 * scale;
    }

    length = rotation.b2 * rotation.b2 + rotation.b1 * rotation.b1 + rotation.b0 * rotation.b0;

    if (length > 0.00000023841858f) {
        float scale = CMath::sqrtinv_(length);
        rotation.b0 = rotation.b0 * scale;
        rotation.b1 = rotation.b1 * scale;
        rotation.b2 = rotation.b2 * scale;
    }

    length = rotation.c2 * rotation.c2 + rotation.c1 * rotation.c1 + rotation.c0 * rotation.c0;

    if (0.00000023841858f < length) {
        float scale = CMath::sqrtinv_(length);
        rotation.c0 = rotation.c0 * scale;
        rotation.c1 = rotation.c1 * scale;
        rotation.c2 = rotation.c2 * scale;
    }

    uint32_t* codes = CM2Model::s_collisionCodes.m_data;
    uint32_t count = facets.Count();

    for (uint32_t i = 0; i < data.collisionNormals.size(); i++) {
        const uint16_t* const indices = &data.collisionIndices[i * 3];

        if (!(codes[indices[1]] & codes[indices[2]] & codes[indices[0]])) {
            count++;
        }
    }

    facets.Reserve(count, 0);
    codes = CM2Model::s_collisionCodes.m_data;

    for (uint32_t i = 0; i < data.collisionNormals.size(); i++) {
        const uint16_t* const indices = &data.collisionIndices[i * 3];

        if (codes[indices[1]] & codes[indices[2]] & codes[indices[0]]) {
            continue;
        }

        CFacet* facet = facets.New();
        facet->vertices[0] = CM2Model::s_collisionPositions.m_data[indices[0]];
        facet->vertices[1] = CM2Model::s_collisionPositions.m_data[indices[1]];
        facet->vertices[2] = CM2Model::s_collisionPositions.m_data[indices[2]];

#if defined(WOWDECOMP_ASSERTIONS)
        // Assertion builds only (12213 M2Model.cpp:5153-5155).
        for (uint32_t v = 0; v < 3; v++) {
            const C3Vector& vertex = facet->vertices[v];

            if (!CMath::finite_(vertex.x) || !CMath::finite_(vertex.y) || !CMath::finite_(vertex.z)) {
                SErrPrepareAppFatal(__FILE__, __LINE__);
                SErrDisplayAppFatal("GetCollisionFacets: bad vertex (%f,%f,%f)", vertex.x, vertex.y, vertex.z);
            }
        }
#endif

        const C3Vector& normal = data.collisionNormals[i];
        facet->plane.n.x = normal.y * rotation.b0 + normal.z * rotation.c0 + normal.x * rotation.a0;
        facet->plane.n.y = normal.z * rotation.c1 + normal.x * rotation.a1 + normal.y * rotation.b1;
        facet->plane.n.z = normal.x * rotation.a2 + normal.y * rotation.b2 + normal.z * rotation.c2;

#if defined(WOWDECOMP_ASSERTIONS)
        // Assertion builds only: 12213 checks the rotated normal with the vertex message (M2Model.cpp:5158).
        if (!CMath::finite_(facet->plane.n.x) || !CMath::finite_(facet->plane.n.y) || !CMath::finite_(facet->plane.n.z)) {
            SErrPrepareAppFatal(__FILE__, __LINE__);
            SErrDisplayAppFatal("GetCollisionFacets: bad vertex (%f,%f,%f)", facet->plane.n.x, facet->plane.n.y, facet->plane.n.z);
        }
#endif

        facet->plane.d = -(facet->vertices[0].z * facet->plane.n.z + facet->vertices[0].y * facet->plane.n.y + facet->vertices[0].x * facet->plane.n.x);

#if defined(WOWDECOMP_ASSERTIONS)
        // Assertion builds only (12213 M2Model.cpp:5163).
        if (!CMath::finite_(facet->plane.d)) {
            SErrPrepareAppFatal(__FILE__, __LINE__);
            SErrDisplayAppFatal("GetCollisionFacets: bad plane eq (%f,%f,%f,%f)", facet->plane.n.x, facet->plane.n.y, facet->plane.n.z, facet->plane.d);
        }
#endif
        codes = CM2Model::s_collisionCodes.m_data;
    }
}

void CM2Model::AnimateMT(const C44Matrix* view, const C3Vector& diffuse, const C3Vector& emissive, float parentEffectiveAlpha, float parentAlpha) {
    uint32_t flags = this->m_runtimeFlags;

    if (!(flags & M2_FLAGS::M2_INITIALIZED) || this->m_frameStamp == this->m_scene->m_frameStamp) {
        return;
    }

    const ModelData& data = this->m_shared->Model();
    const SkeletonData& skeleton = *data.skeleton;
    const TrackReader tracks(this->m_shared->m_sequenceKeys, this->m_loops, skeleton.globalLoops.size(), this->m_uint90 != 0);
    const TrackReader skeletonTracks(*this->m_shared->m_skeletonKeys, this->m_loops, skeleton.globalLoops.size(), this->m_uint90 != 0);
    const ModelBones& bones = skeleton.bones;
    const uint32_t boneCount = bones.Count();
    CM2Model* parent = this->m_attachParent;

    if (parent) {
        uint32_t drawn = (parent->m_runtimeFlags & M2_FLAGS::M2_DRAW_ENABLED) && (flags & M2_FLAGS::M2_ATTACHED_DRAW_ENABLED);
        this->m_runtimeFlags = (this->m_runtimeFlags & ~M2_FLAGS::M2_DRAW_ENABLED) | (drawn << M2_BITS::M2_BIT_DRAW_ENABLED);
        uint32_t particles = (parent->m_runtimeFlags & M2_FLAGS::M2_PARTICLES_ENABLED) && (this->m_runtimeFlags & M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED);
        this->m_runtimeFlags = (this->m_runtimeFlags & ~M2_FLAGS::M2_PARTICLES_ENABLED) | (particles << M2_BITS::M2_BIT_PARTICLES_ENABLED);
        this->m_frameOfReference = parent->m_frameOfReference;
    }

    if (data.flags & M2Data::FLAGS::LOCAL_TINT_ONLY) {
        this->m_effectiveAlpha = this->m_fadeAlpha;
        this->m_diffuseColor.x = this->m_diffuseTintR;
        this->m_diffuseColor.y = this->m_diffuseTintG;
        this->m_diffuseColor.z = this->m_diffuseTintB;
        this->m_alpha = this->m_baseAlpha * this->m_fadeAlpha;
        this->m_emissiveColor.x = this->m_emissiveTintR;
        this->m_emissiveColor.y = this->m_emissiveTintG;
        this->m_emissiveColor.z = this->m_emissiveTintB;
    } else {
        this->m_diffuseColor.x = diffuse.x * this->m_diffuseTintR;
        this->m_diffuseColor.y = this->m_diffuseTintG * diffuse.y;
        this->m_diffuseColor.z = this->m_diffuseTintB * diffuse.z;
        this->m_emissiveColor.x = this->m_emissiveTintR;
        this->m_emissiveColor.y = this->m_emissiveTintG;
        this->m_emissiveColor.z = this->m_emissiveTintB;

        uint32_t current = this->m_runtimeFlags;

        if (current & M2_FLAGS::M2_IGNORE_PARENT_EFFECTIVE_ALPHA) {
            this->m_effectiveAlpha = this->m_fadeAlpha;
        } else {
            this->m_effectiveAlpha = parentEffectiveAlpha * this->m_fadeAlpha;
        }

        this->m_alpha = this->m_baseAlpha * parentAlpha * this->m_fadeAlpha;

        if (!(current & M2_FLAGS::M2_IGNORE_PARENT_EMISSIVE)) {
            this->m_emissiveColor.x = emissive.x + this->m_emissiveColor.x;
            this->m_emissiveColor.y = emissive.y + this->m_emissiveColor.y;
            this->m_emissiveColor.z = emissive.z + this->m_emissiveColor.z;
        }
    }

    for (uint32_t i = 0; i < skeleton.globalLoops.size(); i++) {
        const uint32_t length = skeleton.globalLoops[i];
        uint32_t time = 0;

        if (length) {
            time = (this->m_scene->m_time - this->m_loopOrigin) % length;
        }

        this->m_loops[i] = time;
    }

    this->m_matrixF4 = this->m_worldTransform * *view;

    CM2Model* attachParent = this->m_attachParent;

    if (!attachParent || (attachParent->m_creationFlags & INSTANCE_FLAGS::INSTANCE_DISABLE_DEPTH_SORT_AND_CHILD_INHERITANCE)) {
        this->m_scaleSq = this->m_matrixF4.d2 * this->m_matrixF4.d2 + this->m_matrixF4.d1 * this->m_matrixF4.d1 + this->m_matrixF4.d0 * this->m_matrixF4.d0;
    } else {
        this->m_scaleSq = attachParent->m_scaleSq;
    }

    C44Matrix parentTransform;
    C44Matrix local;
    C3Vector scale;
    uint32_t delta = 0;

    if (this->m_lastAnimTime && this->m_scene->m_time) {
        uint32_t time = this->m_scene->m_time;
        delta = time - this->m_lastAnimTime;
        this->m_lastAnimTime = time;
    }

    this->BonesChanged();

    if (!boneCount) {
        this->AnimateRoot(delta);
    }

    for (uint32_t boneIndex = 0; boneIndex < boneCount; boneIndex++) {
        M2ModelBone* bone = &this->m_bones[boneIndex];
        const uint16_t parentIndex = bones.parent[boneIndex];
        const C3Vector& pivot = bones.pivot[boneIndex];

        if (bone->sequence.m_sequenceIndex != 0xFFFF) {
            if (this->m_lastAnimTime) {
                bone->sequence.m_startTime += delta;
                bone->sequence.m_endTime += delta;
            }

            const ModelSequence& sequence = skeleton.sequences[bone->sequence.m_sequenceIndex];
            bone->sequence.m_currentTime = TimeIn(sequence, bone->sequence, this->m_scene->m_time, !(sequence.flags & ModelSequence::F_NOT_LOOPING));
            bone->sequence.m_animIndex = bone->sequence.m_sequenceIndex;
            bone->sequence.m_sourceBoneIndex = boneIndex;
        } else {
            if (parentIndex >= boneCount) {
                if (boneIndex) {
                    bone->sequence.m_currentTime = this->m_bones->sequence.m_currentTime;
                    bone->sequence.m_animIndex = this->m_bones->sequence.m_animIndex;
                    bone->sequence.m_sourceBoneIndex = this->m_bones->sequence.m_sourceBoneIndex;
                } else {
                    // The first bone always plays something, unless the skeleton has no sequence.
                    STORM_ASSERT(skeleton.sequences.empty());
                }
            } else {
                M2ModelBone* parentBone = &this->m_bones[parentIndex];
                bone->sequence.m_currentTime = parentBone->sequence.m_currentTime;
                bone->sequence.m_animIndex = parentBone->sequence.m_animIndex;
                bone->sequence.m_sourceBoneIndex = parentBone->sequence.m_sourceBoneIndex;
            }
        }

        if (bone->secondarySequence.m_sequenceIndex == 0xFFFF) {
            if (parentIndex >= boneCount) {
                if (!boneIndex) {
                    bone->secondarySequence.m_currentTime = bone->sequence.m_currentTime;
                    bone->secondarySequence.m_animIndex = bone->sequence.m_animIndex;
                } else {
                    bone->secondarySequence.m_currentTime = this->m_bones->secondarySequence.m_currentTime;
                    bone->secondarySequence.m_animIndex = this->m_bones->secondarySequence.m_animIndex;
                }
            } else {
                M2ModelBone* parentBone = &this->m_bones[parentIndex];
                bone->secondarySequence.m_currentTime = parentBone->secondarySequence.m_currentTime;
                bone->secondarySequence.m_animIndex = parentBone->secondarySequence.m_animIndex;
            }
        } else {
            if (this->m_lastAnimTime) {
                bone->secondarySequence.m_startTime += delta;
                bone->secondarySequence.m_endTime += delta;
            }

            const ModelSequence& sequence = skeleton.sequences[bone->secondarySequence.m_sequenceIndex];
            bone->secondarySequence.m_currentTime = TimeIn(sequence, bone->secondarySequence, this->m_scene->m_time, !(sequence.flags & ModelSequence::F_SECOND_NOT_LOOPING));
            bone->secondarySequence.m_animIndex = bone->secondarySequence.m_sequenceIndex;

            if (static_cast<int32_t>(this->m_scene->m_time - bone->blendEndTime) >= 0) {
                bone->secondarySequence.m_sequenceIndex = 0xFFFF;
            }
        }

        if (bone->sequence.m_sequenceIndex == 0xFFFF && bone->secondarySequence.m_sequenceIndex == 0xFFFF) {
            if (parentIndex < boneCount) {
                bone->blendFactor = this->m_bones[parentIndex].blendFactor;
            } else if (boneIndex) {
                bone->blendFactor = this->m_bones->blendFactor;
            } else {
                bone->blendFactor = 0.0f;
            }
        } else {
            int32_t remaining = bone->blendEndTime - this->m_scene->m_time;

            if (remaining <= 0 || (bone->sequence.m_currentTime == bone->secondarySequence.m_currentTime && bone->sequence.m_animIndex == bone->secondarySequence.m_animIndex)) {
                bone->blendFactor = 0.0f;
            } else {
                float t = remaining * bone->invBlendDuration;

                if (t < 0.0f) {
                    bone->blendFactor = 0.0f * bone->blendWeightMax;
                } else if (t <= 1.0f) {
                    bone->blendFactor = t * ((3.0f - (t + t)) * t) * bone->blendWeightMax;
                } else {
                    bone->blendFactor = 1.0f * bone->blendWeightMax;
                }
            }
        }

        const uint32_t boneFlags = bones.flags[boneIndex] | bone->flags;
        const C44Matrix* parentMatrix;

        if (parentIndex == ModelBones::NO_PARENT) {
            parentMatrix = &this->m_matrixF4;
        } else {
            STORM_ASSERT(parentIndex < boneIndex);
            parentMatrix = &this->m_boneMatrices[parentIndex];

            if (boneFlags & ModelBones::F_IGNORE_PARENT_PARTS) {
                parentTransform = this->m_boneMatrices[parentIndex];
                parentMatrix = &parentTransform;
                const C3Vector place = pivot * parentTransform;
                C3Vector& rowA = *reinterpret_cast<C3Vector*>(&parentTransform.a0);
                C3Vector& rowB = *reinterpret_cast<C3Vector*>(&parentTransform.b0);
                C3Vector& rowC = *reinterpret_cast<C3Vector*>(&parentTransform.c0);
                const C44Matrix& world = this->m_matrixF4;

                switch (boneFlags & ModelBones::F_IGNORE_PARENT_ROTATION_SCALE) {
                    case ModelBones::F_IGNORE_PARENT_SCALE: {
                        rowA.NormalizeSafe();
                        rowB.NormalizeSafe();
                        rowC.NormalizeSafe();
                        float lengthA = CMath::sqrt_(world.a2 * world.a2 + world.a1 * world.a1 + world.a0 * world.a0);
                        parentTransform.a0 = parentTransform.a0 * lengthA;
                        parentTransform.a1 = parentTransform.a1 * lengthA;
                        parentTransform.a2 = lengthA * parentTransform.a2;
                        float lengthB = CMath::sqrt_(world.b2 * world.b2 + world.b1 * world.b1 + world.b0 * world.b0);
                        parentTransform.b0 = parentTransform.b0 * lengthB;
                        parentTransform.b1 = parentTransform.b1 * lengthB;
                        parentTransform.b2 = lengthB * parentTransform.b2;
                        float lengthC = CMath::sqrt_(world.c2 * world.c2 + world.c1 * world.c1 + world.c0 * world.c0);
                        parentTransform.c0 = parentTransform.c0 * lengthC;
                        parentTransform.c1 = parentTransform.c1 * lengthC;
                        parentTransform.c2 = lengthC * parentTransform.c2;
                        break;
                    }

                    case ModelBones::F_IGNORE_PARENT_ROTATION: {
                        float lengthA = world.a2 * world.a2 + world.a1 * world.a1 + world.a0 * world.a0;
                        float scaleA = lengthA <= 0.0000099999997f ? 1.0f : CMath::sqrt_((parentTransform.a0 * parentTransform.a0 + parentTransform.a2 * parentTransform.a2 + parentTransform.a1 * parentTransform.a1) / lengthA);
                        parentTransform.a0 = world.a0 * scaleA;
                        parentTransform.a1 = world.a1 * scaleA;
                        parentTransform.a2 = scaleA * world.a2;
                        float lengthB = world.b2 * world.b2 + world.b1 * world.b1 + world.b0 * world.b0;
                        float scaleB = lengthB <= 0.0000099999997f ? 1.0f : CMath::sqrt_((parentTransform.b2 * parentTransform.b2 + parentTransform.b1 * parentTransform.b1 + parentTransform.b0 * parentTransform.b0) / lengthB);
                        parentTransform.b0 = world.b0 * scaleB;
                        parentTransform.b1 = world.b1 * scaleB;
                        parentTransform.b2 = scaleB * world.b2;
                        float lengthC = world.c2 * world.c2 + world.c1 * world.c1 + world.c0 * world.c0;
                        float scaleC = lengthC <= 0.0000099999997f ? 1.0f : CMath::sqrt_((parentTransform.c2 * parentTransform.c2 + parentTransform.c1 * parentTransform.c1 + parentTransform.c0 * parentTransform.c0) / lengthC);
                        parentTransform.c0 = world.c0 * scaleC;
                        parentTransform.c1 = world.c1 * scaleC;
                        parentTransform.c2 = scaleC * world.c2;
                        break;
                    }

                    case ModelBones::F_IGNORE_PARENT_ROTATION_SCALE: {
                        parentTransform.a0 = world.a0;
                        parentTransform.a1 = world.a1;
                        parentTransform.a2 = world.a2;
                        parentTransform.b0 = world.b0;
                        parentTransform.b1 = world.b1;
                        parentTransform.b2 = world.b2;
                        parentTransform.c0 = world.c0;
                        parentTransform.c1 = world.c1;
                        parentTransform.c2 = world.c2;
                        break;
                    }
                }

                if (boneFlags & ModelBones::F_IGNORE_PARENT_TRANSLATION) {
                    parentTransform.d0 = world.d0;
                    parentTransform.d1 = world.d1;
                    parentTransform.d2 = world.d2;
                } else {
                    const C3Vector& p = pivot;
                    float y = p.y * parentTransform.b1 + p.x * parentTransform.a1 + p.z * parentTransform.c1;
                    float z = p.y * parentTransform.b2 + p.x * parentTransform.a2 + p.z * parentTransform.c2;
                    parentTransform.d0 = place.x - (p.y * parentTransform.b0 + p.z * parentTransform.c0 + parentTransform.a0 * p.x);
                    parentTransform.d1 = place.y - y;
                    parentTransform.d2 = place.z - z;
                }
            }
        }

        int32_t animated = boneFlags & ModelBones::F_MOVES;
        C44Matrix& boneMatrix = this->m_boneMatrices[boneIndex];

        if (animated) {
            if (!bones.rotation[boneIndex].sequences.empty()) {
                C4Quaternion none;
                none.x = 0.0f;
                none.y = 0.0f;
                none.z = 0.0f;
                none.w = 1.0f;
                skeletonTracks.Follow(bones.rotation[boneIndex], *bone, bone->rotation, none);
                local = C44Matrix(bone->rotation.m_currentValue);
            } else {
                local.Identity();
            }

            if (!bones.scale[boneIndex].sequences.empty()) {
                skeletonTracks.Follow(bones.scale[boneIndex], *bone, bone->scale, C3Vector(1.0f, 1.0f, 1.0f));
                local.Scale(bone->scale.m_currentValue);
            }

            if ((boneFlags & ModelBones::F_PROCEDURAL) && bone->proceduralTransform) {
                local *= *bone->proceduralTransform;
            }

            C3Vector offset = pivot;

            if (!bones.translation[boneIndex].sequences.empty()) {
                skeletonTracks.Follow(bones.translation[boneIndex], *bone, bone->translation, C3Vector(0.0f, 0.0f, 0.0f));
                offset.x = offset.x + bone->translation.m_currentValue.x;
                offset.y = bone->translation.m_currentValue.y + offset.y;
                offset.z = bone->translation.m_currentValue.z + offset.z;
            }

            local.d0 = offset.x + local.d0;
            local.d1 = offset.y + local.d1;
            local.d2 = offset.z + local.d2;
            local.Translate(C3Vector(-pivot.x, -pivot.y, -pivot.z));
            boneMatrix = local * *parentMatrix;
        } else {
            boneMatrix = *parentMatrix;
        }

        uint32_t billboard = boneFlags & ModelBones::F_BILLBOARDS;

        if (billboard) {
            C3Vector& rowA = *reinterpret_cast<C3Vector*>(&boneMatrix.a0);
            C3Vector& rowB = *reinterpret_cast<C3Vector*>(&boneMatrix.b0);
            C3Vector& rowC = *reinterpret_cast<C3Vector*>(&boneMatrix.c0);
            scale.x = CMath::sqrt_(boneMatrix.a0 * boneMatrix.a0 + boneMatrix.a1 * boneMatrix.a1 + boneMatrix.a2 * boneMatrix.a2);
            scale.y = CMath::sqrt_(boneMatrix.b2 * boneMatrix.b2 + boneMatrix.b1 * boneMatrix.b1 + boneMatrix.b0 * boneMatrix.b0);
            scale.z = CMath::sqrt_(boneMatrix.c2 * boneMatrix.c2 + boneMatrix.c1 * boneMatrix.c1 + boneMatrix.c0 * boneMatrix.c0);
            const C3Vector& p = pivot;
            const C3Vector place = p * boneMatrix;

            switch (billboard) {
                case ModelBones::F_BILLBOARD: {
                    if (animated) {
                        rowA.x = local.a1;
                        rowA.y = local.a2;
                        rowA.z = -local.a0;
                        rowA.NormalizeSafe();
                        rowB.x = local.b1;
                        rowB.y = local.b2;
                        rowB.z = -local.b0;
                        rowB.NormalizeSafe();
                        rowC.x = local.c1;
                        rowC.y = local.c2;
                        rowC.z = -local.c0;
                        rowC.NormalizeSafe();
                    } else {
                        rowA.x = 0.0f;
                        rowA.y = 0.0f;
                        rowA.z = -1.0f;
                        rowB.x = 1.0f;
                        rowB.y = 0.0f;
                        rowB.z = 0.0f;
                        rowC.x = 0.0f;
                        rowC.y = 1.0f;
                        rowC.z = 0.0f;
                    }

                    break;
                }

                case ModelBones::F_BILLBOARD_LOCK_X: {
                    rowA.NormalizeSafe();
                    float x = rowA.x;
                    rowB.x = rowA.y;
                    rowB.y = -x;
                    rowB.z = 0.0f;
                    rowB.NormalizeSafe();
                    float cx = rowA.z * rowB.y - rowB.z * rowA.y;
                    float cy = rowA.x * rowB.z - rowB.x * rowA.z;
                    rowC.x = cx;
                    rowC.y = cy;
                    rowC.z = rowB.x * rowA.y - rowA.x * rowB.y;
                    break;
                }

                case ModelBones::F_BILLBOARD_LOCK_Y: {
                    rowB.NormalizeSafe();
                    float x = rowB.x;
                    rowA.x = -rowB.y;
                    rowA.y = x;
                    rowA.z = 0.0f;
                    rowA.NormalizeSafe();
                    float cx = rowA.z * rowB.y - rowB.z * rowA.y;
                    float cy = rowA.x * rowB.z - rowB.x * rowA.z;
                    rowC.x = cx;
                    rowC.y = cy;
                    rowC.z = rowB.x * rowA.y - rowA.x * rowB.y;
                    break;
                }

                case ModelBones::F_BILLBOARD_LOCK_Z: {
                    rowC.NormalizeSafe();
                    float x = rowC.x;
                    rowB.x = rowC.y;
                    rowB.y = -x;
                    rowB.z = 0.0f;
                    rowB.NormalizeSafe();
                    float ax = rowC.y * rowB.z - rowC.z * rowB.y;
                    float ay = rowB.x * rowC.z - rowB.z * rowC.x;
                    rowA.x = ax;
                    rowA.y = ay;
                    rowA.z = rowB.y * rowC.x - rowB.x * rowC.y;
                    break;
                }
            }

            boneMatrix.Scale(scale);
            float y = boneMatrix.c1 * p.z + boneMatrix.b1 * p.y + boneMatrix.a1 * p.x;
            float z = boneMatrix.c2 * p.z + boneMatrix.b2 * p.y + boneMatrix.a2 * p.x;
            boneMatrix.d0 = place.x - (boneMatrix.a0 * p.x + boneMatrix.c0 * p.z + p.y * boneMatrix.b0);
            boneMatrix.d1 = place.y - y;
            boneMatrix.d2 = place.z - z;
            boneMatrix.a3 = 0.0f;
            boneMatrix.b3 = 0.0f;
            boneMatrix.c3 = 0.0f;
            boneMatrix.d3 = 1.0f;
        }
    }

    for (uint32_t i = 0; i < data.colors.size(); i++) {
        tracks.Follow(data.colors[i].color, *this->m_bones, this->m_colors[i].m_colorTrack, C3Vector(0.0f, 0.0f, 0.0f));
        tracks.Follow(data.colors[i].alpha, *this->m_bones, this->m_colors[i].m_alphaTrack, 1.0f);
    }

    for (uint32_t i = 0; i < data.textureWeights.size(); i++) {
        tracks.Follow(data.textureWeights[i], *this->m_bones, this->m_textureWeights[i], 1.0f);
    }

    this->AnimateTextureTransformsMT();

    for (uint32_t i = 0; i < data.lights.size(); i++) {
        M2ModelLight* light = &this->m_lights[i];
        const ModelLight& lightData = data.lights[i];
        const M2ModelBone& bone = this->m_bones[BoneOf(lightData)];

        if (light->m_enabled && !lightData.visible.sequences.empty()) {
            tracks.Read(lightData.visible, bone, light->m_visibilityTrack, uint8_t{ 1 });
        }

        if ((!light->m_enabled || !light->m_visibilityTrack.m_currentValue) && this->m_uint90) {
            continue;
        }

        tracks.Follow(lightData.ambientIntensity, bone, light->m_ambientIntensityTrack, 0.0f);

        if (tracks.Moves(lightData.ambientColor)) {
            tracks.Read(lightData.ambientColor, bone, light->m_ambientColorTrack, C3Vector(0.0f, 0.0f, 0.0f));
            float intensity = light->m_ambientIntensityTrack.m_currentValue * this->m_effectiveAlpha;
            light->m_light.m_ambColor.x = light->m_ambientColorTrack.m_currentValue.x * intensity;
            light->m_light.m_ambColor.y = light->m_ambientColorTrack.m_currentValue.y * intensity;
            light->m_light.m_ambColor.z = intensity * light->m_ambientColorTrack.m_currentValue.z;
        }

        tracks.Follow(lightData.diffuseIntensity, bone, light->m_diffuseIntensityTrack, 0.0f);

        if (tracks.Moves(lightData.diffuseColor)) {
            tracks.Read(lightData.diffuseColor, bone, light->m_diffuseColorTrack, C3Vector(0.0f, 0.0f, 0.0f));
            float intensity = light->m_diffuseIntensityTrack.m_currentValue * this->m_effectiveAlpha;
            light->m_light.m_dirColor.x = intensity * light->m_diffuseColorTrack.m_currentValue.x;
            light->m_light.m_dirColor.y = light->m_diffuseColorTrack.m_currentValue.y * intensity;
            light->m_light.m_dirColor.z = intensity * light->m_diffuseColorTrack.m_currentValue.z;
        }
    }

    for (uint32_t i = 0; i < data.cameras.size(); i++) {
        M2ModelCamera* camera = &this->m_cameras[i];
        tracks.Follow(data.cameras[i].positions, *this->m_bones, camera->m_positionTrack, C3Vector(0.0f, 0.0f, 0.0f));
        tracks.Follow(data.cameras[i].targetPositions, *this->m_bones, camera->m_targetTrack, C3Vector(0.0f, 0.0f, 0.0f));
        tracks.Follow(data.cameras[i].roll, *this->m_bones, camera->m_rollTrack, 0.0f);
        tracks.Follow(data.cameras[i].fieldOfViewTrack, *this->m_bones, camera->m_fieldOfViewTrack, data.cameras[i].fieldOfView);
    }

    for (uint32_t i = 0; i < data.ribbons.size(); i++) {
        const ModelRibbon& ribbonData = data.ribbons[i];
        const M2ModelBone& bone = this->m_bones[ribbonData.bone];
        M2ModelRibbon* ribbon = &this->m_ribbons[i];
        tracks.Follow(ribbonData.visible, bone, ribbon->m_visibilityTrack, uint8_t{ 1 });
        tracks.Follow(ribbonData.color, bone, ribbon->m_colorTrack, C3Vector(0.0f, 0.0f, 0.0f));
        tracks.Follow(ribbonData.alpha, bone, ribbon->m_alphaTrack, 1.0f);
        tracks.Follow(ribbonData.heightAbove, bone, ribbon->m_heightAboveTrack, 0.0f);
        tracks.Follow(ribbonData.heightBelow, bone, ribbon->m_heightBelowTrack, 0.0f);
        tracks.Follow(ribbonData.textureSlot, bone, ribbon->m_textureSlotTrack, uint16_t{ 0 });
    }

    this->PlaceBonesEarly();
    this->m_runtimeFlags &= ~M2_FLAGS::M2_HAS_ACTIVE_PARTICLES;

    this->AnimateParticlesMT();

    if (this->m_attachments || this->m_attachList) {
        this->AnimateAttachmentsMT();
    }

    this->m_frameStamp = this->m_scene->m_frameStamp;
}

void CM2Model::AnimateParticleEmitter(uint32_t index) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return;
    }

    float rate = 0.0f;
    const ModelData& data = this->m_shared->Model();
    const TrackReader tracks(this->m_shared->m_sequenceKeys, this->m_loops, data.skeleton->globalLoops.size(), this->m_uint90 != 0);
    const ModelEmitter& emitterData = data.emitters[index];
    CParticleEmitter2* emitter = this->m_particleEmitters[index];
    M2ModelParticle* particle = &this->m_particles[index];

    if (!(emitterData.flags & M2Particle::FLAGS::BURST)) {
        if (particle->m_emitting) {
            emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::DATA_EMITTING;
        } else {
            emitter->m_flags &= ~CParticleEmitter2::RUNTIME_FLAGS::DATA_EMITTING;
        }
    } else if (particle->m_visibilityTrack.m_currentValue && particle->m_emissionRateTrack.m_currentValue > 0.0f) {
        if (!particle->m_burstFired) {
            emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::BURST_PENDING;
        }

        particle->m_burstFired = 1;
    } else {
        particle->m_burstFired = 0;
    }

    if (particle->m_emitting) {
        rate = particle->m_emissionRateTrack.m_currentValue;
    }

    emitter->SetEmissionRate(rate);

    if (particle->m_visibilityTrack.m_currentValue || !this->m_uint90) {
        if (tracks.Moves(emitterData.speed)) {
            emitter->m_particle.speed = particle->m_speedTrack.m_currentValue;
        }

        if (tracks.Moves(emitterData.variation)) {
            emitter->m_particle.variation = particle->m_variationTrack.m_currentValue;
        }

        if (tracks.Moves(emitterData.latitude)) {
            emitter->SetLatitude(particle->m_latitudeTrack.m_currentValue);
        }

        if (tracks.Moves(emitterData.longitude)) {
            emitter->SetLongitude(particle->m_longitudeTrack.m_currentValue);
        }

        if (tracks.Moves(emitterData.gravity)) {
            emitter->m_particle.gravity = particle->m_gravityTrack.m_currentValue;
        }

        if (tracks.Moves(emitterData.life)) {
            emitter->m_particle.life = particle->m_lifeTrack.m_currentValue;
        }

        if (tracks.Moves(emitterData.width)) {
            emitter->SetWidth(particle->m_widthTrack.m_currentValue);
        }

        if (tracks.Moves(emitterData.length)) {
            emitter->SetHeight(particle->m_lengthTrack.m_currentValue);
        }

        if (tracks.Moves(emitterData.zSource)) {
            emitter->SetZsource(particle->m_zsourceTrack.m_currentValue);
        }

        float alpha = this->m_effectiveAlpha;

        if (alpha < 0.0f) {
            alpha = 0.0f;
        } else if (alpha >= 1.0f) {
            alpha = 1.0f;
        }

        emitter->m_alphaScale = alpha;
    }

    particle->m_serialUpdate = 0;

    if (!particle->m_active) {
        return;
    }

    if (emitter->NeedsSerialUpdate()) {
        particle->m_serialUpdate = 1;
    } else {
        this->UpdateParticles(index);
    }
}

/** The end of AnimateParticleST in the original: moves the particles of an emitter, and draws those that are models. */
void CM2Model::UpdateParticles(uint32_t index) {
    const ModelEmitter& emitterData = this->m_shared->Model().emitters[index];
    CParticleEmitter2* emitter = this->m_particleEmitters[index];
    C44Matrix transform = this->m_boneMatrices[emitterData.bone];
#if defined(WOWDECOMP_ASSERTIONS)
    // Assertion builds only: 12213 inlines this into AnimateST, hence the labels.
    CMath::checkfloats(reinterpret_cast<const float*>(&transform), 16, "AnimateST: m_boneMatrices[shared->boneIndex]", -9.9999996e24f, 9.9999996e24f);
    CMath::checkfloats(&emitterData.position.x, 3, "AnimateST: shared->position", -9.9999996e24f, 9.9999996e24f);
#endif
    transform.Translate(emitterData.position);
    transform *= this->m_scene->m_viewInv;

    static C44Matrix s_emitterRotation(0.0f, 1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);

    transform = s_emitterRotation * transform;
#if defined(WOWDECOMP_ASSERTIONS)
    CMath::checkfloats(reinterpret_cast<const float*>(&transform), 16, "AnimateST: rotated matrix", -9.9999996e24f, 9.9999996e24f);
#endif
    emitter->Update(this->m_emitterDelta, transform, *reinterpret_cast<const C3Vector*>(&this->m_scene->m_viewInv.d0), this->m_frameOfReference);

    uint32_t modelCount = emitter->GetNumParticleModels();

    for (uint32_t i = 0; i < modelCount; i++) {
        uint32_t modelIndex = i;
        CM2Model* model = emitter->GetParticleModelInternal(modelIndex);
#if defined(WOWDECOMP_ASSERTIONS)
        CMath::checkfloats(reinterpret_cast<const float*>(&this->m_scene->m_view), 16, "CM2Model::AnimateST: m_scene->m_view", -9.9999996e24f, 9.9999996e24f);
        CMath::checkfloats(reinterpret_cast<const float*>(&this->m_diffuseColor), 3, "CM2Model::AnimateST: m_currentDiffuse", -9.9999996e24f, 9.9999996e24f);
        CMath::checkfloats(reinterpret_cast<const float*>(&this->m_emissiveColor), 3, "CM2Model::AnimateST: m_currentEmissive", -9.9999996e24f, 9.9999996e24f);
#endif
        model->AnimateMT(&this->m_scene->m_view, this->m_diffuseColor, this->m_emissiveColor, this->m_effectiveAlpha, this->m_alpha);
        model->AnimateParts();
        model->AnimateST();
        model->m_currentLighting = this->m_currentLighting;
    }
}

C3Vector CM2Model::GetWorldPosition() {
    this->Animate();
    return *reinterpret_cast<const C3Vector*>(&this->m_matrixF4.d0) * this->m_scene->m_viewInv;
}

void CM2Model::Animate() {
    CM2Scene* scene = this->m_scene;

    if (this->m_frameStamp == scene->m_frameStamp) {
        return;
    }

    if (this->m_attachParent) {
        this->m_attachParent->Animate();
    } else if (this->m_runtimeFlags & M2_FLAGS::M2_STATIC_SINGLE_BONE_OPTIMIZED) {
        C3Vector emissive(0.0f, 0.0f, 0.0f);
        C3Vector diffuse(1.0f, 1.0f, 1.0f);
        this->AnimateMTSimple(&scene->m_view, diffuse, emissive, 1.0f, 1.0f);
    } else {
        C3Vector emissive(0.0f, 0.0f, 0.0f);
        C3Vector diffuse(1.0f, 1.0f, 1.0f);
        this->AnimateMT(&scene->m_view, diffuse, emissive, 1.0f, 1.0f);
    }

    scene = this->m_scene;

    if (this->m_frameStamp == scene->m_frameStamp) {
        return;
    }

    CM2Model* parent = this->m_attachParent;

    if (parent && (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        C44Matrix matrix;
        const C44Matrix* transform = &parent->m_matrixF4;

        if ((parent->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) && parent->m_frameStamp == scene->m_frameStamp && this->m_attachmentIndex != 0xFFFF) {
            const ModelAttachment& attachment = parent->m_shared->Model().skeleton->attachments[this->m_attachmentIndex];
            matrix = parent->m_boneMatrices[attachment.bone];
            C3Vector position = attachment.position;
#if defined(WOWDECOMP_ASSERTIONS)
            CMath::checkfloats(&position.x, 3, "CM2Model::Animate: position", -9.9999996e24f, 9.9999996e24f); // 12213
#endif
            matrix.Translate(position);
#if defined(WOWDECOMP_ASSERTIONS)
            CMath::checkfloats(reinterpret_cast<const float*>(&matrix), 16, "CM2Model::Animate: matrix", -9.9999996e24f, 9.9999996e24f);
#endif
            transform = &matrix;
        }

        parent = this->m_attachParent;

        if (this->m_runtimeFlags & M2_FLAGS::M2_STATIC_SINGLE_BONE_OPTIMIZED) {
            this->AnimateMTSimple(transform, parent->m_diffuseColor, parent->m_emissiveColor, parent->m_effectiveAlpha, parent->m_alpha);
        } else {
            this->AnimateMT(transform, parent->m_diffuseColor, parent->m_emissiveColor, parent->m_effectiveAlpha, parent->m_alpha);
        }

        scene = this->m_scene;

        if (this->m_frameStamp == scene->m_frameStamp) {
            return;
        }
    }

    if (this->m_attachParent) {
        this->m_matrixF4 = this->m_attachParent->m_matrixF4;
    } else {
        this->m_matrixF4 = this->m_worldTransform * scene->m_view;
    }
}

void CM2Model::ForceAnimate() {
    if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        this->m_frameStamp = this->m_scene->m_frameStamp - 1;
        this->Animate();
    }
}

uint32_t CM2Model::ProcessEventCallbacks(uint32_t boneIndex, uint32_t sequenceIndex, uint32_t timeOffset, uint32_t period, uint32_t startTime, uint32_t endTime, uint32_t callbackTime) {
    if (!this->m_eventCallback) {
        return endTime;
    }

    const ModelData& data = this->m_shared->Model();
    const ModelBones& bones = data.skeleton->bones;
    M2ModelBone* bone = &this->m_bones[boneIndex];

    if (data.skeleton->sequences[sequenceIndex].flags & ModelSequence::F_NOT_LOOPING) {
        period = 0;
    }

    for (const ModelEvent& event : data.events) {
        const std::span<const uint32_t> times = TimesOf(*this->m_shared, event, sequenceIndex);

        if (times.empty()) {
            continue;
        }

        if (boneIndex) {
            uint16_t parentIndex = bones.parent[event.bone];

            if (parentIndex != 0xFFFF && parentIndex != boneIndex) {
                while (parentIndex != 0xFFFF) {
                    parentIndex = bones.parent[parentIndex];

                    if (parentIndex == boneIndex) {
                        break;
                    }
                }

                if (parentIndex == 0xFFFF) {
                    continue;
                }
            }
        }

        uint32_t offset = timeOffset;

        do {
            for (const uint32_t moment : times) {
                int32_t key = moment - bone->sequence.m_startOffset;
                uint32_t time = offset + bone->sequence.m_startTime + static_cast<int32_t>(key * bone->sequence.m_invSpeed);

                if (static_cast<int32_t>(time - startTime) > 0 && static_cast<int32_t>(time - endTime) <= 0) {
                    if (time != endTime) {
                        CM2Model::s_callbacks.SetCount(0);
                        endTime = time;
                    }

                    this->Animate();

                    C3Vector position = event.position * this->m_boneMatrices[event.bone] * this->m_scene->m_viewInv;

                    if (CM2Model::s_callbacks.Count() < 0x10000) {
                        M2ModelCallback* entry = CM2Model::s_callbacks.New();

                        if (entry) {
                            STORM_ASSERT(event.id != static_cast<uint32_t>(0xffffffff));
                            entry->m_boneId = bones.keyBone[event.bone];
                            entry->m_callback = reinterpret_cast<void*>(this->m_eventCallback);
                            entry->m_value = event.data;
                            entry->m_id = event.id;
                            entry->m_type = M2ModelCallback::EVENT;
                            entry->m_model = this;
                            *reinterpret_cast<C3Vector*>(entry->m_args) = position;
                            entry->m_time = callbackTime - time;
                            entry->m_param = this->m_eventCallbackParam;
                        }
                    } else {
                        STORM_ASSERT(0);
                    }
                }
            }

            offset += period;
        } while (period && static_cast<int32_t>(offset + bone->sequence.m_startTime - endTime) <= 0);
    }

    return endTime;
}

C3Vector CM2Model::GetAttachmentPosition(uint32_t id) {
    if (!this->EnsureInitialized()) {
        return this->GetWorldPosition();
    }

    const SkeletonData& skeleton = *this->m_shared->Model().skeleton;
    const uint16_t index = skeleton.FindAttachment(id);
    STORM_ASSERT(index != SkeletonData::NONE);

    if (index == SkeletonData::NONE) {
        return this->GetWorldPosition();
    }

    this->Animate();
    STORM_ASSERT(m_scene);

    return skeleton.attachments[index].position * this->m_boneMatrices[skeleton.attachments[index].bone] * this->m_scene->m_viewInv;
}

C44Matrix CM2Model::GetAttachmentWorldTransform(uint32_t id) {
    if (!this->EnsureInitialized()) {
        return this->GetAnimatedWorldTransform();
    }

    const SkeletonData& skeleton = *this->m_shared->Model().skeleton;
    const uint16_t index = skeleton.FindAttachment(id);

    this->Animate();

    C44Matrix transform;

    if (index == SkeletonData::NONE) {
        transform = *this->m_boneMatrices;
    } else {
        transform = this->m_boneMatrices[skeleton.attachments[index].bone];
        transform.Translate(skeleton.attachments[index].position);
    }

    transform *= this->m_scene->m_viewInv;
    return transform;
}

float CM2Model::GetAttachmentWorldScale(uint32_t id) {
    if (!this->EnsureInitialized()) {
        return 1.0f;
    }

    const SkeletonData& skeleton = *this->m_shared->Model().skeleton;
    const uint16_t index = skeleton.FindAttachment(id);

    this->Animate();

    const C44Matrix& transform = this->m_boneMatrices[index == SkeletonData::NONE ? 0 : skeleton.attachments[index].bone];

    return CMath::sqrt_(transform.a2 * transform.a2 + transform.a1 * transform.a1 + transform.a0 * transform.a0);
}

void CM2Model::AttachToParent(CM2Model* parent, uint32_t id, const C3Vector* position, int32_t attachToRoot) {
    STORM_ASSERT(parent);

    if (this->m_attachParent) {
        this->DetachFromParent();
    }

    if (this->m_animatePrev) {
        *this->m_animatePrev = this->m_animateNext;

        if (this->m_animateNext) {
            this->m_animateNext->m_animatePrev = this->m_animatePrev;
        }

        this->m_animatePrev = nullptr;
        this->m_animateNext = nullptr;
    }

    uint32_t index;

    if (parent->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        index = parent->m_shared->Model().skeleton->FindAttachment(id);

        if (index == 0xFFFF && !attachToRoot) {
            return;
        }
    } else {
        index = 0xFFFF;
    }

    this->m_attachmentIndex = index;
    this->m_attachmentId = id;
    this->m_attachParent = parent;
    this->m_runtimeFlags = ((this->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_TO_ROOT) | ((attachToRoot != 0) << M2_BITS::M2_BIT_ATTACHED_TO_ROOT)) | M2_FLAGS::M2_ATTACHED_DRAW_AND_PARTICLES_MASK;

    this->m_attachPrev = &parent->m_attachList;
    this->m_attachNext = parent->m_attachList;

    if (parent->m_attachList) {
        parent->m_attachList->m_attachPrev = &this->m_attachNext;
    }

    parent->m_attachList = this;

    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) || !(this->m_runtimeFlags & M2_FLAGS::M2_ATTACHMENTS_LOADED)) {
        for (CM2Model* model = parent; model; model = model->m_attachParent) {
            model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHMENTS_LOADED;
        }
    }

    if (!(this->m_runtimeFlags & M2_FLAGS::M2_DRAWABLE)) {
        for (CM2Model* model = parent; model; model = model->m_attachParent) {
            model->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHMENTS_DRAWABLE;
        }
    }

    if (position && (this->m_attachParent->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) && this->m_attachmentIndex != 0xFFFF) {
        C44Matrix transform = parent->GetAttachmentWorldTransform(id);
        float scale = CMath::sqrt_(transform.a1 * transform.a1 + transform.a2 * transform.a2 + transform.a0 * transform.a0);
        transform = transform.AffineInverse(scale);

        if (!(this->m_runtimeFlags & M2_FLAGS::M2_WORLD_TRANSFORM_VALID)) {
            this->m_worldTransform.Identity();
        }

        C3Vector local = *position * transform;
        this->m_worldTransform.d0 = local.x;
        this->m_worldTransform.d1 = local.y;
        this->m_runtimeFlags |= M2_FLAGS::M2_WORLD_TRANSFORM_VALID;
        this->m_worldTransform.d2 = local.z;
    }

    this->m_refCount++;
}

C3Vector CM2Model::GetEventPosition(uint32_t id) {
    if (!this->EnsureInitialized()) {
        return C3Vector(0.0f, 0.0f, 0.0f);
    }

    const ModelEvent* const event = this->m_shared->Model().FindEvent(id);

    if (!event) {
        return C3Vector(0.0f, 0.0f, 0.0f);
    }

    this->Animate();
    return event->position * this->m_boneMatrices[event->bone] * this->m_scene->m_viewInv;
}

C44Matrix CM2Model::GetEventWorldTransform(uint32_t id) {
    if (!this->EnsureInitialized()) {
        return C44Matrix();
    }

    const ModelEvent* const event = this->m_shared->Model().FindEvent(id);

    if (!event) {
        return C44Matrix();
    }

    this->Animate();

    C44Matrix transform = this->m_boneMatrices[event->bone];
    transform.Translate(event->position);
    transform *= this->m_scene->m_viewInv;
    return transform;
}

void CM2Model::AnimateSM() {
    CM2Scene* scene = this->m_scene;

    if (this->m_frameStamp == scene->m_frameStamp) {
        return;
    }

    if (this->m_attachParent || this->m_shared->m_billboardBoneCount) {
        this->Animate();
        return;
    }

    // Often called again for the same frame: the bones already copied stay good when nothing moved.
    const C44Matrix matrix = this->m_worldTransform * scene->m_view;

    if (memcmp(this->m_boneMatrices, &matrix, sizeof(matrix)) != 0) {
        *this->m_boneMatrices = matrix;
        this->BonesChanged();
    }

    this->m_alpha = this->m_baseAlpha * this->m_fadeAlpha;

    const ModelData& data = this->m_shared->Model();
    const TrackReader tracks(this->m_shared->m_sequenceKeys, this->m_loops, data.skeleton->globalLoops.size(), this->m_uint90 != 0);

    for (uint32_t i = 0; i < data.colors.size(); i++) {
        tracks.Follow(data.colors[i].alpha, *this->m_bones, this->m_colors[i].m_alphaTrack, 1.0f);
    }

    for (uint32_t i = 0; i < data.textureWeights.size(); i++) {
        tracks.Follow(data.textureWeights[i], *this->m_bones, this->m_textureWeights[i], 1.0f);
    }
}

void CM2Model::SetupLighting() {
    CM2Model* parent = this->m_attachParent;

    if (!parent || (parent->m_creationFlags & INSTANCE_FLAGS::INSTANCE_DISABLE_DEPTH_SORT_AND_CHILD_INHERITANCE)) {
        this->Animate();

        C3Vector center = *reinterpret_cast<const C3Vector*>(&this->m_matrixF4.d0) * this->m_scene->m_viewInv;
        CAaSphere sphere;
        sphere.r = 0.0f;
        sphere.c = center;

        this->m_lighting.Initialize(this->m_scene, sphere);
        this->m_scene->SelectLights(&this->m_lighting);

        if (this->m_lightingCallback) {
            this->m_lightingCallback(this, &this->m_lighting, this->m_lightingArg);
        }

        this->m_lighting.SetupSunlight();
        this->m_lighting.CameraSpace();
    }

    for (CM2Model* child = this->m_attachList; child; child = child->m_attachNext) {
        child->SetupLighting();
    }
}

void CM2Model::SetBoneSequenceDeferred(uint16_t sequenceIndex, uint16_t boneIndex, uint32_t time, float speed, M2SequenceFallback fallback, int32_t blend, int32_t primary, int32_t pickRandom) {
    CM2SequencePlayBack* playback;
    const ModelKeysState state = this->m_shared->GetKeysState(sequenceIndex);

    if (state == ModelKeysState::Refused) {
        return;
    }

    if (state == ModelKeysState::Loading) {
        uint16_t index = sequenceIndex;

        while (true) {
            TSList<CM2SequenceLoad>& loads = this->m_shared->m_sequenceLoads;

            for (CM2SequenceLoad* load = loads.Head(); !loads.IsEnd(load); load = loads.RawNext(load)) {
                if (load->m_sequenceIndex != index) {
                    continue;
                }

                for (playback = load->m_playbacks.Head(); !load->m_playbacks.IsEnd(playback); playback = load->m_playbacks.RawNext(playback)) {
                    if (playback->m_model == this) {
                        goto found;
                    }
                }

                playback = load->m_playbacks.NewNode(TSLIST_LINK_BEFORE, 0, 0);
                playback->m_model = this;
                goto found;
            }

            index = this->m_shared->Model().skeleton->sequences[index].aliasNext;

            if (index == sequenceIndex) {
                return;
            }
        }
    } else {
        CM2SequenceLoad* load = this->m_shared->LoadLowPrioritySequence(sequenceIndex);

        if (!load) {
            return;
        }

        playback = load->m_playbacks.NewNode(TSLIST_LINK_BEFORE, 0, 0);
        playback->m_model = this;
    }

found:
    playback->m_speed = speed;
    playback->m_boneIndex = boneIndex;
    playback->m_time = time;
    playback->m_fallback = fallback;
    playback->m_flags = CM2SequencePlayBack::FLAGS::NONE;

    if (blend) {
        playback->m_flags = CM2SequencePlayBack::FLAGS::BLEND;
    }

    if (primary) {
        playback->m_flags |= CM2SequencePlayBack::FLAGS::PRIMARY;
    }

    if (pickRandom) {
        playback->m_flags |= CM2SequencePlayBack::FLAGS::PICK_RANDOM_VARIATION;
    }
}

void CM2Model::CancelAllDeferredSequences() {
    TSList<CM2SequenceLoad>& loads = this->m_shared->m_sequenceLoads;

    if (!(this->m_shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_SEQUENCE_CALLBACK)) {
        for (CM2SequenceLoad* load = loads.Head(); !loads.IsEnd(load); load = loads.RawNext(load)) {
            CM2SequencePlayBack* playback = load->m_playbacks.Head();

            while (!load->m_playbacks.IsEnd(playback)) {
                if (playback->m_model == this) {
                    playback = load->m_playbacks.DeleteNode(playback);
                } else {
                    playback = load->m_playbacks.RawNext(playback);
                }
            }
        }
    } else {
        for (CM2SequenceLoad* load = loads.Head(); !loads.IsEnd(load); load = loads.RawNext(load)) {
            for (CM2SequencePlayBack* playback = load->m_playbacks.Head(); !load->m_playbacks.IsEnd(playback); playback = load->m_playbacks.RawNext(playback)) {
                if (playback->m_model == this) {
                    playback->m_flags |= CM2SequencePlayBack::FLAGS::CANCELED;
                }
            }
        }
    }
}

void CM2Model::CancelDeferredSequences(uint16_t boneIndex, bool primary) {
    TSList<CM2SequenceLoad>& loads = this->m_shared->m_sequenceLoads;

    if (!(this->m_shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_SEQUENCE_CALLBACK)) {
        for (CM2SequenceLoad* load = loads.Head(); !loads.IsEnd(load); load = loads.RawNext(load)) {
            CM2SequencePlayBack* playback = load->m_playbacks.Head();

            while (!load->m_playbacks.IsEnd(playback)) {
                if (playback->m_model == this && playback->m_boneIndex == boneIndex && ((playback->m_flags & CM2SequencePlayBack::FLAGS::PRIMARY) != 0) == primary) {
                    playback = load->m_playbacks.DeleteNode(playback);
                } else {
                    playback = load->m_playbacks.RawNext(playback);
                }
            }
        }
    } else {
        for (CM2SequenceLoad* load = loads.Head(); !loads.IsEnd(load); load = loads.RawNext(load)) {
            for (CM2SequencePlayBack* playback = load->m_playbacks.Head(); !load->m_playbacks.IsEnd(playback); playback = load->m_playbacks.RawNext(playback)) {
                if (playback->m_model == this && playback->m_boneIndex == boneIndex && ((playback->m_flags & CM2SequencePlayBack::FLAGS::PRIMARY) != 0) == primary) {
                    playback->m_flags |= CM2SequencePlayBack::FLAGS::CANCELED;
                }
            }
        }
    }
}

void CM2Model::CallSequenceCallback(M2ModelCallback* entry) {
    const std::span<const ModelSequence> sequences = this->m_shared->Model().skeleton->sequences;
    const uint32_t boneId = entry->m_boneId;
    const uint16_t boneIndex = this->FindBone(boneId);

    M2ModelBone* bone = &this->m_bones[boneIndex];
    uint16_t sequenceIdx = bone->sequence.m_sequenceIndex;
    uint32_t startTime = bone->sequence.m_startTime;

    if (entry->m_args[1] != startTime || entry->m_args[0] != sequenceIdx) {
        return;
    }

    STORM_ASSERT(sequenceIdx != static_cast<uint16_t>(0xffff));

    if (sequenceIdx == 0xFFFF) {
        return;
    }

    const ModelSequence* const sequence = &sequences[sequenceIdx];

    if (sequence->flags & ModelSequence::F_NOT_LOOPING) {
        bone->sequence.m_finished = 1;
    }

    M2SequenceCallback callback = reinterpret_cast<M2SequenceCallback>(entry->m_callback);

    if (callback) {
        callback(entry->m_model, entry->m_boneId, entry->m_id, entry->m_value, entry->m_time, entry->m_param);

        if (startTime != bone->sequence.m_startTime || sequenceIdx != bone->sequence.m_sequenceIndex) {
            return;
        }
    }

    if ((sequence->flags & ModelSequence::F_NOT_LOOPING) || !bone->sequence.m_pickRandomVariation || (!sequence->variation && sequence->variationNext == 0xFFFF)) {
        return;
    }

    float speed = bone->sequence.m_speed;
    M2SequenceFallback fallback;
    this->SequenceFallbackById(&fallback, entry->m_id);
    uint16_t sequenceIndex = this->FindSequenceIndex(fallback.m_id, 0);
    uint32_t variation;
    this->PickRandomSequenceVariation(&variation, &sequenceIndex);

    STORM_ASSERT(sequenceIndex != static_cast<uint16_t>(0xffff));

    uint32_t time;

    if (fequal(speed, 1.0f)) {
        time = entry->m_time;
    } else {
        time = static_cast<uint32_t>(entry->m_time * bone->sequence.m_invSpeed);
    }

    if (this->m_shared->GetKeysState(sequenceIndex) == ModelKeysState::Here) {
        float currentSpeed = bone->sequence.m_speed;
        bone->sequenceId = entry->m_id;
        bone->variationIndex = variation;
        this->SetPrimaryBoneSequence(sequenceIndex, boneIndex, fallback, time, currentSpeed, 1);
    } else if (!this->HasDeferredSequence(boneIndex, true)) {
        this->SetBoneSequenceDeferred(sequenceIndex, boneIndex, time, bone->sequence.m_speed, fallback, 1, 1, 1);
    }
}

void CM2Model::CallCallbacks() {
    uint32_t count = CM2Model::s_callbacks.Count();

    for (uint32_t i = 0; i < count; i++) {
        M2ModelCallback* entry = &CM2Model::s_callbacks.m_data[i];

        if (entry->m_type == M2ModelCallback::SEQUENCE) {
            this->CallSequenceCallback(entry);
        } else if (entry->m_type == M2ModelCallback::EVENT) {
            M2EventCallback callback = reinterpret_cast<M2EventCallback>(entry->m_callback);
            callback(entry->m_model, entry->m_boneId, entry->m_id, entry->m_value, reinterpret_cast<const C3Vector*>(entry->m_args), entry->m_time, entry->m_param);
        }
    }

    CM2Model::s_callbacks.SetCount(0);
}

int32_t CM2Model::ProcessCallbacks() {
    if (this->m_lastAnimTime || !(this->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_400000)) {
        return 1;
    }

    CM2Scene* scene = this->m_scene;
    uint32_t now = scene->m_time;
    uint32_t start = now - scene->m_timeDelta;
    const std::span<const ModelSequence> sequences = this->m_shared->Model().skeleton->sequences;

    if (!scene->m_timeDelta) {
        return 1;
    }

    uint32_t current;

    do {
        STORM_ASSERT(s_callbacks.Count() == 0);

        uint16_t boneIndex = this->m_animListHead;
        current = now;

        while (boneIndex != 0xFFFF) {
            M2ModelBone* bone = &this->m_bones[boneIndex];

            if (!bone->sequence.m_finished) {
                float speed = fabsf(bone->sequence.m_invSpeed);
                uint16_t sequenceIndex = bone->sequence.m_sequenceIndex;
                STORM_ASSERT(static_cast<uint16_t>(0xffff) != sequenceIndex);
                const ModelSequence* const sequence = &sequences[sequenceIndex];
                uint32_t duration;

                if (fabsf(speed - 1.0f) >= 0.00000023841858f) {
                    duration = static_cast<uint32_t>(speed * sequence->duration);
                } else {
                    duration = sequence->duration;
                }

                if (duration) {
                    uint32_t loopStart;
                    uint32_t loopEnd;
                    int32_t finished;

                    if (sequence->flags & ModelSequence::F_NOT_LOOPING) {
                        loopEnd = bone->sequence.m_endTime;
                        loopStart = 0;
                        finished = static_cast<int32_t>(loopEnd - current) <= 0;
                    } else {
                        uint32_t from = bone->sequence.m_startTime;

                        if (static_cast<int32_t>(start - from) >= 0) {
                            from = start;
                        }

                        uint32_t loops = (from - bone->sequence.m_startTime) / duration;
                        loopStart = duration * loops;
                        loopEnd = duration * (loops + 1) + bone->sequence.m_startTime - 1;
                        finished = static_cast<int32_t>(loopEnd - start) > 0 && static_cast<int32_t>(loopEnd - current) <= 0;
                    }

                    current = this->ProcessEventCallbacks(boneIndex, sequenceIndex, loopStart, duration, start, current, now);

                    if (finished) {
                        current = this->ProcessSequenceCallback(boneIndex, now, now - loopEnd, current);
                    }
                }
            }

            boneIndex = this->m_bones[boneIndex].activeNext;
        }

        if (!CM2Model::s_callbacks.Count()) {
            break;
        }

        this->CallCallbacks();

        if (this->m_refCount == 1) {
            return 0;
        }

        start = current;
    } while (static_cast<int32_t>(current - now) < 0);

    return 1;
}

void CM2Model::ProcessCallbacksRecursive() {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return;
    }

    this->m_refCount++;

    if (this->ProcessCallbacks()) {
        for (CM2Model* child = this->m_attachList; child; child = child->m_attachNext) {
            bool hidden;

            if (child->m_attachmentIndex == 0xFFFF) {
                hidden = !(child->m_runtimeFlags & M2_FLAGS::M2_ATTACHED_TO_ROOT);
            } else {
                hidden = this->m_attachments[child->m_attachmentIndex].m_currentValue == 0;
            }

            if (!hidden) {
                child->ProcessCallbacksRecursive();
            }
        }
    }

    STORM_ASSERT((int) m_refCount > 0);
    if (this->m_refCount-- == 1) {
        STORM_ASSERT(g_modelPool);
        g_modelPool->Delete(this);
    }
}

CM2Model::~CM2Model() {
    CM2Model* model30 = this->m_model30;

    STORM_ASSERT(!model30 || (int) model30->m_refCount > 0);

    if (model30 && model30->m_refCount-- == 1) {
        STORM_ASSERT(g_modelPool);
        g_modelPool->Delete(model30);
    }

    this->CancelAllDeferredSequences();

    if (this->m_callbackPrev) {
        *this->m_callbackPrev = this->m_callbackNext;

        if (this->m_callbackNext) {
            this->m_callbackNext->m_callbackPrev = this->m_callbackPrev;
        } else {
            this->m_shared->m_callbackListTail = this->m_callbackPrev;
        }

        this->m_callbackPrev = nullptr;
        this->m_callbackNext = nullptr;
    }

    STORM_ASSERT(m_scene);

    if (this->m_animatePrev) {
        *this->m_animatePrev = this->m_animateNext;
    }

    if (this->m_animateNext) {
        this->m_animateNext->m_animatePrev = this->m_animatePrev;
    }

    if (this->m_drawPrev) {
        *this->m_drawPrev = this->m_drawNext;
    }

    if (this->m_drawNext) {
        this->m_drawNext->m_drawPrev = this->m_drawPrev;
    }

    if (this->m_particlePrev) {
        *this->m_particlePrev = this->m_particleNext;
    }

    if (this->m_particleNext) {
        this->m_particleNext->m_particlePrev = this->m_particlePrev;
    }

    if (this->m_hitTestPrev) {
        *this->m_hitTestPrev = this->m_hitTestNext;
    }

    if (this->m_hitTestNext) {
        this->m_hitTestNext->m_hitTestPrev = this->m_hitTestPrev;
    }

    this->DetachFromScene();

    if (this->m_shared) {
        this->FreeExternalResources();
        this->FreeInternalResources();
        this->m_shared->Release();
        this->m_shared = nullptr;
    }

    while (this->m_attachList) {
        CM2Model* child = this->m_attachList;

        STORM_ASSERT(child->m_attachParent);

        if (child->m_attachPrev) {
            *child->m_attachPrev = child->m_attachNext;
        }

        if (child->m_attachNext) {
            child->m_attachNext->m_attachPrev = child->m_attachPrev;
        }

        child->m_runtimeFlags &= ~M2_FLAGS::M2_ATTACHED_TO_ROOT;
        STORM_ASSERT((int) child->m_refCount > 0);
        bool release = child->m_refCount-- == 1;
        child->m_attachPrev = nullptr;
        child->m_attachNext = nullptr;
        child->m_attachParent = nullptr;
        child->m_attachmentId = MODEL_ATTACHMENT_ID::ATTACH_NONE;
        child->m_frameOfReference = nullptr;

        if (release) {
            STORM_ASSERT(g_modelPool);
            g_modelPool->Delete(child);
        }
    }

    if (this->m_attachPrev) {
        *this->m_attachPrev = this->m_attachNext;
    }

    if (this->m_attachNext) {
        this->m_attachNext->m_attachPrev = this->m_attachPrev;
    }

    while (this->m_modelCallList) {
        CM2ModelCall* call = this->m_modelCallList;
        this->m_modelCallList = call->m_next;

        if (!call->m_type && call->m_args[1]) {
            HandleClose(reinterpret_cast<HOBJECT>(call->m_args[1]));
        }

        delete call;
    }

    this->UnoptimizeVisibleGeometry();
    SIMD::FreeA16(this->m_boneMatrices);
    SIMD::FreeA16(this->m_textureMatrices);
    this->m_attachParent = nullptr;
    this->m_currentLighting = nullptr;
}

void CM2Model::UnsetBoneSequence(uint32_t boneId, int32_t blend, int32_t primary) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_UNSET_BONE_SEQUENCE;
            call->m_next = nullptr;
            call->m_time = this->m_scene->m_time;
            call->m_args[0] = boneId;
            call->m_args[1] = blend;
            call->m_args[2] = primary;
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }

        return;
    }

    if (this->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_800) {
        blend = 0;
    }

    const std::span<const uint16_t> parents = this->m_shared->Model().skeleton->bones.parent;
    const uint16_t boneIndex = this->FindBone(boneId);

    if (boneIndex >= parents.size() || !boneIndex || parents[boneIndex] == ModelBones::NO_PARENT || !this->OnSequenceInterrupted(boneId, boneIndex)) {
        return;
    }

    this->CancelDeferredSequences(boneIndex, primary != 0);
    M2ModelBone* bone = &this->m_bones[boneIndex];

    if (primary) {
        if (bone->animListPrev) {
            *bone->animListPrev = bone->activeNext;
        }

        if (bone->activeNext != 0xFFFF) {
            STORM_ASSERT(bone->activeNext < parents.size());
            this->m_bones[bone->activeNext].animListPrev = bone->animListPrev;
        }

        bone->animListPrev = nullptr;
        bone->activeNext = 0xFFFF;

        if (blend) {
            float weight;

            if (bone->secondarySequence.m_sequenceIndex != 0xFFFF) {
                float t = (bone->blendEndTime - this->m_scene->m_time) * bone->invBlendDuration;

                if (t < 0.0f) {
                    weight = 0.0f;
                } else if (t <= 1.0f) {
                    weight = t * ((3.0f - (t + t)) * t);
                } else {
                    weight = 1.0f;
                }
            }

            if (bone->secondarySequence.m_sequenceIndex == 0xFFFF || weight * bone->blendWeightMax <= 0.5f) {
                bone->secondarySequence = bone->sequence;
                bone->invBlendDuration = 0.0066666668f;
                bone->blendEndTime = this->m_scene->m_time + 150;
                bone->blendWeightMax = 1.0f;
            }
        } else {
            bone->secondarySequence.m_sequenceIndex = 0xFFFF;
        }

        bone->sequence.m_speed = 0.0f;
        bone->sequence.m_sequenceIndex = 0xFFFF;
        bone->sequence.m_invSpeed = 0.0f;
        bone->sequenceId = INVALID_ANIMATION;
        bone->variationIndex = 0;
        bone->sequence.m_startTime = 0;
        bone->sequence.m_endTime = 0;
        bone->sequence.m_startOffset = 0;
    } else {
        bone->secondarySequence.m_sequenceIndex = 0xFFFF;
        bone->secondarySequence.m_speed = 0.0f;
        bone->secondarySequence.m_startTime = 0;
        bone->secondarySequence.m_invSpeed = 0.0f;
        bone->secondarySequence.m_endTime = 0;
        bone->secondarySequence.m_startOffset = 0;
    }
}

void CM2Model::SetBoneSequence(uint32_t boneId, uint32_t sequenceId, uint32_t variation, uint32_t time, float speed, int32_t blend, int32_t primary) {
    if (sequenceId == INVALID_ANIMATION) {
        this->UnsetBoneSequence(boneId, blend, primary);
        return;
    }

    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        CM2ModelCall* call = new (__FILE__, __LINE__) CM2ModelCall();

        if (call) {
            call->m_type = EModelModQ::MODEL_SET_BONE_SEQUENCE;
            call->m_next = nullptr;
            call->m_time = this->m_scene->m_time;
            *reinterpret_cast<float*>(&call->m_args[4]) = speed;
            call->m_args[0] = boneId;
            call->m_args[2] = variation;
            call->m_args[3] = time;
            call->m_args[5] = blend;
            call->m_args[1] = sequenceId;
            call->m_args[6] = primary;
            *this->m_modelCallTail = call;
            this->m_modelCallTail = &call->m_next;
        }

        return;
    }

    if (this->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_800) {
        blend = 0;
    }

    const uint16_t boneIndex = this->FindBone(boneId);

    if (boneIndex >= this->GetBoneCount()) {
        return;
    }

    M2SequenceFallback fallback;
    this->SequenceFallbackById(&fallback, sequenceId);

#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature: the anim debug log (see s_debugSequenceCallback).
    if (CM2Model::s_debugSequenceCallback) {
        CM2Model::s_debugSequenceCallback(this, boneId, sequenceId, fallback.m_id);
    }
#endif

    int32_t pickRandom = variation == M2_RANDOM_VARIATION;
    uint16_t index = this->FindSequenceIndex(fallback.m_id, variation != M2_RANDOM_VARIATION ? variation : 0);

    if (index == 0xFFFF) {
        pickRandom = 1;
        index = this->m_shared->Model().skeleton->FindSequence(fallback.m_id);

        if (index == SkeletonData::NONE) {
            // The skeleton has no sequence at all.
            return;
        }

        this->PickRandomSequenceVariation(&variation, &index);
    } else if (pickRandom) {
        this->PickRandomSequenceVariation(&variation, &index);
    }

    if (this->m_shared->GetKeysState(index) != ModelKeysState::Here) {
        this->SetBoneSequenceDeferred(index, boneIndex, time, speed, fallback, blend, primary, pickRandom);
        return;
    }

    if (!this->OnSequenceInterrupted(boneId, boneIndex)) {
        return;
    }

    this->CancelDeferredSequences(boneIndex, primary != 0);
    M2ModelBone* bone = &this->m_bones[boneIndex];

    if (primary) {
        bone->sequenceId = sequenceId;
        bone->variationIndex = variation;
        this->SetPrimaryBoneSequence(index, boneIndex, fallback, time, speed, blend);
        bone->sequence.m_pickRandomVariation = pickRandom;
    } else {
        this->SetSecondaryBoneSequence(index, boneIndex, fallback, time, speed);
        bone->secondarySequence.m_pickRandomVariation = pickRandom;
    }
}

bool SModelBatchLessThan::operator()(const CModelBatch& a, const CModelBatch& b) const {
    CM2Model* modelA = a.m_model;
    M2ModelOptGeo* optGeoA = modelA->m_optGeo;
    uint32_t batchA = a.m_batchIndex;
    M2SkinSection* sectionA;

    if (optGeoA) {
        sectionA = &optGeoA->m_skinSections[optGeoA->m_batches[batchA].m_skinSectionIndex];
    } else {
        sectionA = &modelA->m_shared->m_skinSections[modelA->m_shared->m_skinData->batches[batchA].m_skinSectionIndex];
    }

    CM2Model* modelB = b.m_model;
    uint32_t batchB = b.m_batchIndex;
    M2SkinSection* sectionB;

    if (modelB->m_optGeo) {
        sectionB = &modelB->m_optGeo->m_skinSections[modelB->m_optGeo->m_batches[batchB].m_skinSectionIndex];
    } else {
        sectionB = &modelB->m_shared->m_skinSections[modelB->m_shared->m_skinData->batches[batchB].m_skinSectionIndex];
    }

    uint16_t influencesA = sectionA->boneInfluences;
    uint16_t influencesB = sectionB->boneInfluences;

    if (influencesA < influencesB) {
        return true;
    }

    if (influencesA > influencesB) {
        return false;
    }

    // A model with its own geometry shares it with no other.
    uint32_t geoA = modelA->m_optGeo ? modelA->m_number : 0;
    uint32_t geoB = modelB->m_optGeo ? modelB->m_number : 0;

    if (geoA < geoB) {
        return true;
    }

    if (geoA > geoB) {
        return false;
    }

    uint64_t sharedA = modelA->m_shared->GetSortKey();
    uint64_t sharedB = modelB->m_shared->GetSortKey();

    if (sharedA < sharedB) {
        return true;
    }

    if (sharedA > sharedB) {
        return false;
    }

    if (batchA != batchB) {
        return batchA < batchB;
    }

    return modelA->m_number < modelB->m_number;
}

/**
 * A batch with what SModelBatchLessThan reads through its model, for the sort not to follow the pointers again.
 */
struct ModelBatchKey {
    uint64_t m_influencesAndGeo; // The bones of a vertex, then the number of the model when it has its own geometry.
    uint64_t m_shared;
    uint64_t m_batchAndModel; // The batch, then the number of the model: no two are equal.
    CModelBatch m_batch;

    // CanCombineBatches() of the original.
    bool Matches(const ModelBatchKey& other) const {
        return this->m_influencesAndGeo == other.m_influencesAndGeo && this->m_shared == other.m_shared && this->m_batch.m_batchIndex == other.m_batch.m_batchIndex;
    }

    bool operator<(const ModelBatchKey& other) const {
        if (this->m_influencesAndGeo != other.m_influencesAndGeo) {
            return this->m_influencesAndGeo < other.m_influencesAndGeo;
        }

        if (this->m_shared != other.m_shared) {
            return this->m_shared < other.m_shared;
        }

        return this->m_batchAndModel < other.m_batchAndModel;
    }
};

static TSGrowableArray<ModelBatchKey> s_batchKeys;

void CModelBatchList::Optimize() {
    PROFILE_ZONE_N("Shadow sort");
    s_batchKeys.SetCount(this->m_count);
    ModelBatchKey* keys = s_batchKeys.m_data;

    for (uint32_t i = 0; i < this->m_count; i++) {
        const CModelBatch& batch = this->m_batches[i];
        const CM2Model* model = batch.m_model;
        const M2ModelOptGeo* optGeo = model->m_optGeo;
        const M2SkinSection* section;

        if (optGeo) {
            section = &optGeo->m_skinSections[optGeo->m_batches[batch.m_batchIndex].m_skinSectionIndex];
        } else {
            section = &model->m_shared->m_skinSections[model->m_shared->m_skinData->batches[batch.m_batchIndex].m_skinSectionIndex];
        }

        keys[i].m_influencesAndGeo = static_cast<uint64_t>(section->boneInfluences) << 32 | (optGeo ? model->m_number : 0);
        keys[i].m_shared = model->m_shared->GetSortKey();
        keys[i].m_batchAndModel = static_cast<uint64_t>(batch.m_batchIndex) << 32 | model->m_number;
        keys[i].m_batch = batch;
    }

#if defined(WOWDECOMP_ASSERTIONS)
    std::sort(this->m_batches, this->m_batches + this->m_count, SModelBatchLessThan());
#endif

    std::sort(keys, keys + this->m_count);

    for (uint32_t i = 0; i < this->m_count;) {
        uint32_t j = i + 1;

        if (!keys[i].m_batch.m_model->m_optGeo) {
            while (j < this->m_count && keys[i].Matches(keys[j])) {
                j++;
            }
        }

        keys[i].m_batch.m_count = j - i;
        i = j;
    }

    for (uint32_t i = 0; i < this->m_count; i++) {
        STORM_ASSERT(this->m_batches[i].m_model == keys[i].m_batch.m_model && this->m_batches[i].m_batchIndex == keys[i].m_batch.m_batchIndex);
        this->m_batches[i] = keys[i].m_batch;
    }
}

int32_t CM2Model::InitializeLoaded() {
    STORM_ASSERT(m_shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED);
    STORM_ASSERT(m_shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_SKIN_LOADED);

    CM2Shared* shared = this->m_shared;

    if (!(shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED) || !(shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_SKIN_LOADED)) {
        return 1;
    }

    STORM_ASSERT((m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) == 0);

    M2Data* data = shared->m_data;
    // The emitters are made from the original's structures: a newer model has the values of its tracks, and no emitter yet.
    const ModelData& model = shared->Model();
    const SkeletonData& skeleton = *model.skeleton;
    const uint32_t boneCount = this->GetBoneCount();
    const uint32_t loopCount = static_cast<uint32_t>(skeleton.globalLoops.size());
    const uint32_t sectionCount = static_cast<uint32_t>(shared->GetSkin()->sections.size());
    uint32_t emitterBytes = 0;

    for (uint32_t i = 0; i < data->particles.count; i++) {
        switch (data->particles[i].m_emitterType) {
            case M2Particle::EMITTER_TYPE::PET_PLANE:
                emitterBytes += sizeof(CPlaneParticleEmitter);
                break;

            case M2Particle::EMITTER_TYPE::PET_SPHERE:
                emitterBytes += sizeof(CSphereParticleEmitter);
                break;

            case M2Particle::EMITTER_TYPE::PET_SPLINE:
                emitterBytes += sizeof(CSplineParticleEmitter);
                break;
        }
    }

    const uint32_t ribbonCount = data->ribbons.count;
    const uint32_t ribbonOffset = static_cast<uint32_t>(sectionCount * sizeof(uint32_t)
        + model.textures.size() * sizeof(HTEXTURE)
        + loopCount * sizeof(uint32_t)
        + boneCount * sizeof(M2ModelBone)
        + model.emitters.size() * sizeof(M2ModelParticle)
        + data->particles.count * sizeof(CParticleEmitter2*)
        + model.lights.size() * sizeof(M2ModelLight)
        + model.textureWeights.size() * sizeof(M2ModelTrack<float>)
        + skeleton.attachments.size() * sizeof(M2ModelTrack<uint8_t>)
        + model.ribbons.size() * sizeof(M2ModelRibbon)
        + ribbonCount * sizeof(CRibbonEmitter*)
        + model.colors.size() * sizeof(M2ModelColor)
        + model.textureTransforms.size() * sizeof(M2ModelTextureTransform)
        + model.cameras.size() * sizeof(M2ModelCamera));
    uint32_t emitterOffset = ribbonOffset + ribbonCount * sizeof(CRibbonEmitter);

    uint8_t* memory = static_cast<uint8_t*>(SMemAlloc(emitterBytes + emitterOffset, __FILE__, __LINE__, 0));

    if (!memory) {
        return 0;
    }

    uint8_t* cursor = memory;

    {
        this->m_bones = reinterpret_cast<M2ModelBone*>(cursor);
        cursor += boneCount * sizeof(M2ModelBone);

        for (uint32_t i = 0; i < boneCount; i++) {
            new (&this->m_bones[i]) M2ModelBone();
        }

        for (uint32_t i = 0; i < boneCount; i++) {
            this->m_bones[i].flags = i < skeleton.bones.Count() ? skeleton.bones.flags[i] : 0;
        }

        this->m_boneMatrices = static_cast<C44Matrix*>(SIMD::AllocA16(boneCount * sizeof(C44Matrix), __FILE__, __LINE__));

        if (!this->m_boneMatrices) {
            return 0;
        }

        for (uint32_t i = 0; i < boneCount; i++) {
            this->m_boneMatrices[i].Identity();
        }

        this->BonesChanged();
    }

    if (loopCount) {
        this->m_loops = static_cast<uint32_t*>(static_cast<void*>(cursor));
        cursor += loopCount * sizeof(uint32_t);

        for (uint32_t i = 0; i < loopCount; i++) {
            new (&this->m_loops[i]) uint32_t(0);
        }
    }

    if (sectionCount) {
        CM2Model* source = this->m_model30;
        this->m_skinSections = reinterpret_cast<uint32_t*>(cursor);
        cursor += sectionCount * sizeof(uint32_t);

        if (source) {
            memcpy(this->m_skinSections, source->m_skinSections, sectionCount * sizeof(uint32_t));
        } else {
            for (uint32_t i = 0; i < sectionCount; i++) {
                new (&this->m_skinSections[i]) uint32_t(1);
            }
        }
    }

    if (!model.colors.empty()) {
        this->m_colors = reinterpret_cast<M2ModelColor*>(cursor);
        cursor += model.colors.size() * sizeof(M2ModelColor);

        for (uint32_t i = 0; i < model.colors.size(); i++) {
            new (&this->m_colors[i]) M2ModelColor();
        }
    }

    if (!model.textures.empty()) {
        this->m_textures = reinterpret_cast<HTEXTURE*>(cursor);
        cursor += model.textures.size() * sizeof(HTEXTURE);

        for (uint32_t i = 0; i < model.textures.size(); i++) {
            HTEXTURE texture = this->m_model30 ? this->m_model30->m_textures[i] : this->m_shared->m_textures[i];
            this->m_textures[i] = texture ? reinterpret_cast<HTEXTURE>(HandleDuplicate(reinterpret_cast<HOBJECT>(texture))) : nullptr;
        }
    }

    if (!model.textureWeights.empty()) {
        this->m_textureWeights = reinterpret_cast<M2ModelTrack<float>*>(cursor);
        cursor += model.textureWeights.size() * sizeof(M2ModelTrack<float>);

        for (uint32_t i = 0; i < model.textureWeights.size(); i++) {
            new (&this->m_textureWeights[i]) M2ModelTrack<float>();
        }
    }

    if (!model.textureTransforms.empty()) {
        this->m_textureTransforms = reinterpret_cast<M2ModelTextureTransform*>(cursor);
        cursor += model.textureTransforms.size() * sizeof(M2ModelTextureTransform);

        for (uint32_t i = 0; i < model.textureTransforms.size(); i++) {
            new (&this->m_textureTransforms[i]) M2ModelTextureTransform();
        }

        this->m_textureMatrices = static_cast<C44Matrix*>(SIMD::AllocA16(model.textureTransforms.size() * sizeof(C44Matrix), __FILE__, __LINE__));

        if (!this->m_textureMatrices) {
            return 0;
        }
    }

    if (!skeleton.attachments.empty()) {
        this->m_attachments = reinterpret_cast<M2ModelTrack<uint8_t>*>(cursor);
        cursor += skeleton.attachments.size() * sizeof(M2ModelTrack<uint8_t>);

        for (uint32_t i = 0; i < skeleton.attachments.size(); i++) {
            new (&this->m_attachments[i]) M2ModelTrack<uint8_t>();
        }

        for (uint32_t i = 0; i < skeleton.attachments.size(); i++) {
            this->m_attachments[i].m_currentValue = 1;
        }
    }

    if (!model.lights.empty()) {
        this->m_lights = reinterpret_cast<M2ModelLight*>(cursor);
        cursor += model.lights.size() * sizeof(M2ModelLight);

        for (uint32_t i = 0; i < model.lights.size(); i++) {
            const ModelLight& lightData = model.lights[i];
            M2ModelLight* light = new (&this->m_lights[i]) M2ModelLight();
            light->m_light.Initialize(this->m_scene);
            light->m_light.SetLightType(static_cast<M2LIGHTTYPE>(lightData.type));
            light->m_ambientIntensityTrack.m_currentValue = 1.0f;
            light->m_diffuseIntensityTrack.m_currentValue = 1.0f;
            light->m_visibilityTrack.m_currentValue = 1;
        }
    }

    if (!model.cameras.empty()) {
        this->m_cameras = reinterpret_cast<M2ModelCamera*>(cursor);
        cursor += model.cameras.size() * sizeof(M2ModelCamera);

        for (uint32_t i = 0; i < model.cameras.size(); i++) {
            new (&this->m_cameras[i]) M2ModelCamera();
        }

        for (uint32_t i = 0; i < model.cameras.size(); i++) {
            const ModelCamera& cameraData = model.cameras[i];
            HCAMERA camera = CameraCreate();

            if (!(cameraData.fieldOfView > 0.0f) || cameraData.fieldOfView >= PI) {
                DebugLog("\"%s\", %s = %g", "shared->fieldOfView > 0.0f && shared->fieldOfView < PI", "shared->fieldOfView", static_cast<double>(cameraData.fieldOfView));
                break;
            }

            if (cameraData.farClip <= cameraData.nearClip) {
                DebugLog("\"%s\", %s = %g, %s = %g", "shared->nearClip < shared->farClip", "shared->nearClip", static_cast<double>(cameraData.nearClip), "shared->farClip", static_cast<double>(cameraData.farClip));
                break;
            }

            DataMgrSetFloat(std::bit_cast<HDATAMGR>(camera), 4, cameraData.fieldOfView);
            DataMgrSetFloat(std::bit_cast<HDATAMGR>(camera), 3, cameraData.nearClip);
            DataMgrSetFloat(std::bit_cast<HDATAMGR>(camera), 2, cameraData.farClip);
            this->m_cameras[i].m_camera = camera;
        }
    }

    if (!model.ribbons.empty()) {
        this->m_ribbons = reinterpret_cast<M2ModelRibbon*>(cursor);
        cursor += model.ribbons.size() * sizeof(M2ModelRibbon);

        for (uint32_t i = 0; i < model.ribbons.size(); i++) {
            new (&this->m_ribbons[i]) M2ModelRibbon();
            this->m_ribbons[i].m_visibilityTrack.m_currentValue = 1;
            this->m_ribbons[i].m_alphaTrack.m_currentValue = 1.0f;
        }
    }

    if (data->ribbons.count) {
        this->m_ribbonEmitters = reinterpret_cast<CRibbonEmitter**>(cursor);
        cursor += data->ribbons.count * sizeof(CRibbonEmitter*);
        memset(this->m_ribbonEmitters, 0, data->ribbons.count * sizeof(CRibbonEmitter*));

        uint8_t* emitterMemory = memory + ribbonOffset;

        for (uint32_t i = 0; i < data->ribbons.count; i++) {
            M2Ribbon* ribbonData = &data->ribbons[i];
            CRibbonEmitter* emitter = new (emitterMemory) CRibbonEmitter();
            emitterMemory += sizeof(CRibbonEmitter);
            this->m_ribbonEmitters[i] = emitter;

            static TSGrowableArray<HTEXTURE> s_ribbonTextures;
            static TSGrowableArray<CRibbonMat> s_ribbonMaterials;
            static TSGrowableArray<uint32_t> s_ribbonTextureTypes;

            s_ribbonTextures.SetCount(ribbonData->m_textureIndices.count);
            s_ribbonMaterials.SetCount(ribbonData->m_textureIndices.count);
            s_ribbonTextureTypes.SetCount(ribbonData->m_textureIndices.count);

            for (uint32_t j = 0; j < ribbonData->m_textureIndices.count; j++) {
                uint16_t textureIndex = ribbonData->m_textureIndices[j];
                s_ribbonTextures.m_data[j] = this->m_shared->m_textures[textureIndex];
                s_ribbonTextureTypes.m_data[j] = this->m_shared->m_data->textures[textureIndex].m_type;

                M2Material* material = &this->m_shared->m_data->materials[ribbonData->m_materialIndices[j]];
                CRibbonMat* ribbonMaterial = &s_ribbonMaterials.m_data[j];
                ribbonMaterial->lit = !(material->m_flags & M2Material::FLAGS::UNLIT);
                ribbonMaterial->m_fogged = !(material->m_flags & M2Material::FLAGS::UNFOGGED);
                ribbonMaterial->m_depthTest = !(material->m_flags & M2Material::FLAGS::NO_DEPTH_TEST);
                ribbonMaterial->m_depthWrite = !(material->m_flags & M2Material::FLAGS::NO_DEPTH_WRITE);
                ribbonMaterial->m_cull = !(material->m_flags & M2Material::FLAGS::TWO_SIDED);
                ribbonMaterial->blendMode = s_ribbonBlendModes[material->m_blendMode];
            }

            CAaRect texCoords;
            texCoords.minX = 0.0f;
            texCoords.minY = 0.0f;
            texCoords.maxX = 1.0f;
            texCoords.maxY = 1.0f;

            CImVector color;
            color.b = 0xFF;
            color.g = 0xFF;
            color.r = 0xFF;
            color.a = 0xFF;

            this->m_ribbonEmitters[i]->Initialize(ribbonData->m_edgesPerSecond, ribbonData->m_edgeLifetime, color, s_ribbonTextures, s_ribbonMaterials, s_ribbonTextureTypes, texCoords, ribbonData->m_textureRows, ribbonData->m_textureCols);
            this->m_ribbonEmitters[i]->SetGravity(ribbonData->m_gravity);
            this->m_ribbonEmitters[i]->SetDataEnabled(0);
        }
    }

    if (!model.emitters.empty()) {
        this->m_particles = reinterpret_cast<M2ModelParticle*>(cursor);
        cursor += model.emitters.size() * sizeof(M2ModelParticle);

        for (uint32_t i = 0; i < model.emitters.size(); i++) {
            new (&this->m_particles[i]) M2ModelParticle();
            this->m_particles[i].m_visibilityTrack.m_currentValue = 1;
        }
    }

    if (data->particles.count) {
        this->m_particleEmitters = reinterpret_cast<CParticleEmitter2**>(cursor);
        memset(this->m_particleEmitters, 0, data->particles.count * sizeof(CParticleEmitter2*));

        uint8_t* emitterMemory = memory + emitterOffset;

        for (uint32_t i = 0; i < data->particles.count; i++) {
            M2Particle* particleData = &data->particles[i];

            if (particleData->m_emitterType == M2Particle::EMITTER_TYPE::PET_PLANE) {
                this->m_particleEmitters[i] = new (emitterMemory) CPlaneParticleEmitter();
                emitterMemory += sizeof(CPlaneParticleEmitter);
            } else if (particleData->m_emitterType == M2Particle::EMITTER_TYPE::PET_SPHERE) {
                this->m_particleEmitters[i] = new (emitterMemory) CSphereParticleEmitter();
                emitterMemory += sizeof(CSphereParticleEmitter);
            } else if (particleData->m_emitterType == M2Particle::EMITTER_TYPE::PET_SPLINE) {
                this->m_particleEmitters[i] = new (emitterMemory) CSplineParticleEmitter();
                emitterMemory += sizeof(CSplineParticleEmitter);
            }

            CParticleEmitter2* emitter = this->m_particleEmitters[i];
            emitter->m_flags &= ~CParticleEmitter2::RUNTIME_FLAGS::DATA_EMITTING;

            if (particleData->m_emissionRateTrack.m_sequenceKeys[0].count) {
                emitter->SetEmissionRate(particleData->m_emissionRateTrack.m_sequenceKeys[0][0]);
            }

            emitter->m_particle.emissionRateVariation = particleData->m_emissionRateVariation;

            if (particleData->m_speedTrack.m_sequenceKeys[0].count) {
                emitter->m_particle.speed = particleData->m_speedTrack.m_sequenceKeys[0][0];
            }

            if (particleData->m_variationTrack.m_sequenceKeys[0].count) {
                emitter->m_particle.variation = particleData->m_variationTrack.m_sequenceKeys[0][0];
            }

            if (particleData->m_latitudeTrack.m_sequenceKeys[0].count) {
                emitter->SetLatitude(particleData->m_latitudeTrack.m_sequenceKeys[0][0]);
            }

            if (particleData->m_longitudeTrack.m_sequenceKeys[0].count) {
                emitter->SetLongitude(particleData->m_longitudeTrack.m_sequenceKeys[0][0]);
            }

            if (particleData->m_gravityTrack.m_sequenceKeys[0].count) {
                emitter->m_particle.gravity = particleData->m_gravityTrack.m_sequenceKeys[0][0];
            }

            if (particleData->m_lifeTrack.m_sequenceKeys[0].count) {
                emitter->m_particle.life = particleData->m_lifeTrack.m_sequenceKeys[0][0];
            }

            emitter->m_particle.lifeVariation = particleData->m_lifeVariation;

            if (particleData->m_widthTrack.m_sequenceKeys[0].count) {
                emitter->SetWidth(particleData->m_widthTrack.m_sequenceKeys[0][0]);
            }

            if (particleData->m_lengthTrack.m_sequenceKeys[0].count) {
                emitter->SetHeight(particleData->m_lengthTrack.m_sequenceKeys[0][0]);
            }

            if (particleData->m_zsourceTrack.m_sequenceKeys[0].count) {
                emitter->SetZsource(particleData->m_zsourceTrack.m_sequenceKeys[0][0]);
            }

            M2Particle::FLAGS particleFlags = particleData->m_flags;

            if (particleFlags & M2Particle::FLAGS::LOCAL_SPACE) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::LOCAL_SPACE;
            } else {
                emitter->m_flags &= ~CParticleEmitter2::RUNTIME_FLAGS::LOCAL_SPACE;
            }

            if (particleFlags & M2Particle::FLAGS::INHERIT_VELOCITY) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::INHERIT_VELOCITY;
            }

            if (particleFlags & M2Particle::FLAGS::TRANSFORM_SCALE) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::TRANSFORM_SCALE;
            }

            if (particleFlags & M2Particle::FLAGS::EMIT_ALONG_MOTION) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::EMIT_ALONG_MOTION;
            }

            if (particleFlags & M2Particle::FLAGS::USE_BILLBOARD_AXIS) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::USE_BILLBOARD_AXIS;
            }

            if (particleData->m_emitterType == M2Particle::EMITTER_TYPE::PET_SPHERE) {
                if (particleFlags & M2Particle::FLAGS::KILL_OUTWARD_PARTICLES) {
                    emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::KILL_OUTWARD_PARTICLES;
                }

                if (particleFlags & M2Particle::FLAGS::SPHERE_Z_VELOCITY) {
                    emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::SPHERE_Z_VELOCITY;
                }
            }

            if (particleFlags & M2Particle::FLAGS::RANDOM_SPIN_DIRECTION) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::RANDOM_SPIN_DIRECTION;
            }

            if (particleFlags & M2Particle::FLAGS::PROJECT) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::PROJECT;
            }

            if (particleFlags & M2Particle::FLAGS::FOLLOW) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::FOLLOW;
            }

            if (particleFlags & M2Particle::FLAGS::BURST) {
                emitter->m_flags &= ~CParticleEmitter2::RUNTIME_FLAGS::DATA_EMITTING;
            }

            if (particleFlags & M2Particle::FLAGS::SCALE_VARIATION) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::SCALE_VARIATION;
            }

            emitter->SetParticleStyle(particleFlags & M2Particle::FLAGS::HEAD, particleFlags & M2Particle::FLAGS::TAIL, particleData->m_tailLength, particleFlags & M2Particle::FLAGS::CLAMP_TAIL);

            CParticleMat material;
            material.flags = CParticleMat::FLAGS::DEFAULT;
            material.blendMode = GxBlend_Opaque;

            switch (particleData->m_blendMode) {
                case M2PARTICLEBLEND_OPAQUE:
                    material.blendMode = GxBlend_Opaque;
                    material.flags |= CParticleMat::FLAGS::DEPTH_WRITE;
                    break;

                case M2PARTICLEBLEND_ALPHA_KEY:
                    material.blendMode = GxBlend_AlphaKey;
                    material.flags |= CParticleMat::FLAGS::DEPTH_WRITE;
                    break;

                case M2PARTICLEBLEND_ALPHA:
                    material.blendMode = GxBlend_Alpha;
                    material.flags &= ~CParticleMat::FLAGS::DEPTH_WRITE;
                    break;

                case M2PARTICLEBLEND_NO_ALPHA_ADD:
                    material.blendMode = GxBlend_NoAlphaAdd;
                    material.flags &= ~CParticleMat::FLAGS::DEPTH_WRITE;
                    break;

                case M2PARTICLEBLEND_ADD:
                    material.blendMode = GxBlend_Add;
                    material.flags &= ~CParticleMat::FLAGS::DEPTH_WRITE;
                    break;

                case M2PARTICLEBLEND_MOD:
                    material.blendMode = GxBlend_Mod;
                    material.flags &= ~CParticleMat::FLAGS::DEPTH_WRITE;
                    break;

                case M2PARTICLEBLEND_MOD2X:
                    material.blendMode = GxBlend_Mod2x;
                    material.flags &= ~CParticleMat::FLAGS::DEPTH_WRITE;
                    break;
            }

            material.flags = (material.flags & ~CParticleMat::FLAGS::LIT) | ((particleFlags & M2Particle::FLAGS::UNLIT) ? CParticleMat::FLAGS::NONE : CParticleMat::FLAGS::LIT);
            material.flags = (material.flags & ~CParticleMat::FLAGS::FOGGED) | ((particleFlags & M2Particle::FLAGS::UNFOGGED) ? CParticleMat::FLAGS::NONE : CParticleMat::FLAGS::FOGGED);

            if (particleFlags & M2Particle::FLAGS::SORT_PARTICLES) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::SORT_PARTICLES;
            }

            if (particleFlags & M2Particle::FLAGS::VELOCITY_ALIGNED_HEAD) {
                emitter->m_flags |= CParticleEmitter2::RUNTIME_FLAGS::VELOCITY_ALIGNED_HEAD;
            }

            emitter->SetTextureDimensions(particleData->m_rows, particleData->m_cols);

            if (particleFlags & M2Particle::FLAGS::RANDOM_TEXTURE) {
                emitter->SetChooseRandomTexture(TRUE);
            }

            emitter->SetMaterial(material, this->m_shared->m_textures[particleData->m_textureIndex]);
            emitter->m_particle.colorTrack = &particleData->m_colorTrack;
            emitter->m_particle.scaleTrack = &particleData->m_scaleTrack;
            emitter->m_particle.alphaTrack = &particleData->m_alphaTrack;
            emitter->m_particle.scaleVariationX = particleData->m_scaleVariation.x;
            emitter->m_particle.scaleVariationY = particleData->m_scaleVariation.y;
            emitter->m_particle.headCellTrack = &particleData->m_headCellTrack;
            emitter->m_particle.tailCellTrack = &particleData->m_tailCellTrack;

            CM2Model* source = this->m_model30;

            if (source && (source->m_particleEmitters[i]->m_flags & CParticleEmitter2::RUNTIME_FLAGS::PROP_PARTICLE_COLOR_SET)) {
                CImVector color0;
                CImVector color1;
                CImVector color2;
                source->m_particleEmitters[i]->GetReplacementColors(color0, color1, color2);
                emitter->SetParticleColors(color0, color1, color2);
            }

            emitter->m_twinkleFPS = particleData->m_twinkleFPS;
            emitter->m_twinkleOnOff = particleData->m_twinkleOnOff;
            emitter->SetTwinkleScale(particleData->m_twinkleScale);
            emitter->m_ivelScale = particleData->m_ivelScale;
            emitter->m_tumbleBaseX = particleData->m_tumble.b.x;
            emitter->m_tumbleSpanX = particleData->m_tumble.t.x - particleData->m_tumble.b.x;
            emitter->m_tumbleBaseY = particleData->m_tumble.b.y;
            emitter->m_tumbleSpanY = particleData->m_tumble.t.y - particleData->m_tumble.b.y;
            emitter->m_tumbleBaseZ = particleData->m_tumble.b.z;
            emitter->m_tumbleSpanZ = particleData->m_tumble.t.z - particleData->m_tumble.b.z;
            emitter->m_drag = particleData->m_drag;
            emitter->m_particle.initialSpin = particleData->m_initialSpin;
            emitter->m_particle.initialSpinVariation = particleData->m_initialSpinVariation;
            emitter->m_particle.spin = particleData->m_spinVariation;
            emitter->m_particle.spinVariation = particleData->m_spin;
            emitter->m_windVectorX = particleData->m_windVector.x;
            emitter->m_windVectorY = particleData->m_windVector.y;
            emitter->m_windTime = particleData->m_windTime;
            emitter->m_windVectorZ = particleData->m_windVector.z;
            emitter->SetFollowParams(particleData->m_followSpeed1, particleData->m_followScale1, particleData->m_followSpeed2, particleData->m_followScale2);
            emitter->m_priorityPlane = particleData->m_priorityPlane;

            if (particleData->m_emitterType == M2Particle::EMITTER_TYPE::PET_SPLINE) {
                static_cast<CSplineParticleEmitter*>(emitter)->SetSpline(particleData->m_spline.Data(), particleData->m_spline.count);
            }

            if (particleData->m_geometryMdl.offset && *particleData->m_geometryMdl.Data()) {
                emitter->SetModel(this->m_scene, particleData->m_geometryMdl.Data());
            }

            if (particleData->m_recursionMdl.offset && *particleData->m_recursionMdl.Data()) {
                emitter->CreateChildEmittersFromModel(this->m_scene, particleData->m_recursionMdl.Data());
            }

            emitter->DetermineIfSimple();
        }
    }

    uint32_t optimize = 0;

    if (this->m_shared->DrawsInGroups() && (!this->m_model30 || (this->m_model30->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_10))) {
        optimize = 1;
    }

    CM2Model* source = this->m_model30;
    this->m_runtimeFlags = (this->m_runtimeFlags & ~M2_FLAGS::M2_UNKNOWN_10) | (optimize << M2_BITS::M2_BIT_UNKNOWN_10);

    if (source) {
        STORM_ASSERT((int) source->m_refCount > 0);
        if (source->m_refCount-- == 1) {
            STORM_ASSERT(g_modelPool);
            g_modelPool->Delete(source);
        }

        this->m_model30 = nullptr;
    }

    CM2Model** link = &this->m_attachList;

    while (*link) {
        CM2Model* child = *link;
        uint32_t id = child->m_attachmentId;
        const uint16_t index = skeleton.FindAttachment(id);

        if (index != 0xFFFF || (child->m_runtimeFlags & M2_FLAGS::M2_ATTACHED_TO_ROOT)) {
            child->m_attachmentIndex = index;
            link = &(*link)->m_attachNext;
        } else {
            child->DetachFromParent();
        }
    }

    if (boneCount == 1 && skeleton.sequences.size() <= 1 && model.lights.empty() && model.cameras.empty() && model.ribbons.empty() && model.emitters.empty() && model.colors.empty()) {
        const uint32_t boneFlags = skeleton.bones.Count() ? skeleton.bones.flags[0] : 0;

        if (!(boneFlags & (ModelBones::F_MOVES | ModelBones::F_BILLBOARDS))) {
            this->m_runtimeFlags |= M2_FLAGS::M2_STATIC_SINGLE_BONE_OPTIMIZED;
        }
    }

    this->m_runtimeFlags = (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZE_KEEP_MASK) | M2_FLAGS::M2_INITIALIZE_SET_MASK;

    M2SequenceFallback fallback;
    STORM_ASSERT(m_scene);
    uint16_t standId = this->SequenceFallbackById(&fallback, ANIM_STAND)->m_id;

    this->EnsureInitialized();


    if (!skeleton.sequences.empty()) {
        const uint32_t sequenceId = this->HasSequence(standId) ? ANIM_STAND : skeleton.sequences[0].id;
        this->SetBoneSequence(M2_KEY_BONE_NONE, sequenceId, M2_RANDOM_VARIATION, 0, 1.0f, 0, 1);
    }

    if (this->m_sequenceCallback || skeleton.sequences.size() > 1 || (this->m_eventCallback && !model.events.empty())) {
        this->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_400000;
    }

    uint32_t time = this->m_scene->m_time;

    while (this->m_modelCallList) {
        CM2ModelCall* call = this->m_modelCallList;
        this->m_scene->m_time = call->m_time;

        switch (call->m_type) {
            case EModelModQ::MODEL_REPLACE_TEXTURE:
                this->ReplaceTexture(call->m_args[0], reinterpret_cast<HTEXTURE>(call->m_args[1]));
                break;

            case EModelModQ::MODEL_SET_GEOMETRY_VISIBLE:
                this->SetGeometryVisible(call->m_args[0], call->m_args[1], call->m_args[2]);
                break;

            case EModelModQ::MODEL_SET_GEOSET_VISIBILITY_RANGE:
                this->SetGeosetVisibilityRange(call->m_args[0], call->m_args[1], call->m_args[2]);
                break;

            case EModelModQ::MODEL_OPTIMIZE_VISIBLE_GEOSETS:
                this->OptimizeVisibleGeometry();
                break;

            case EModelModQ::MODEL_SET_BONE_FLAGS:
                this->SetBoneFlags(call->m_args[0], call->m_args[1], call->m_args[2]);
                break;

            case EModelModQ::MODEL_SET_BONE_SEQUENCE:
                this->SetBoneSequence(call->m_args[0], call->m_args[1], call->m_args[2], call->m_args[3], *reinterpret_cast<float*>(&call->m_args[4]), call->m_args[5], call->m_args[6]);
                break;

            case EModelModQ::MODEL_UNSET_BONE_SEQUENCE:
                this->UnsetBoneSequence(call->m_args[0], call->m_args[1], call->m_args[2]);
                break;

            case EModelModQ::MODEL_SET_BONE_SEQUENCE_TIME:
                this->SetBoneSequenceTime(call->m_args[0], call->m_args[1]);
                break;

            case EModelModQ::MODEL_SET_BONE_SEQUENCE_SPEED:
                this->SetBoneSequenceSpeed(call->m_args[0], *reinterpret_cast<float*>(&call->m_args[1]));
                break;

            case EModelModQ::MODEL_SET_BONE_PROCEDURAL_TRANSFORM:
                this->SetBoneProceduralTransform(call->m_args[0], *reinterpret_cast<C44Matrix*>(&call->m_args[1]));
                break;

            case EModelModQ::MODEL_SET_LIGHT_ENABLED:
                this->SetLightEnabled(call->m_args[0], call->m_args[1]);
                break;

            case EModelModQ::MODEL_REPLACE_PARTICLE_COLOR:
                this->ReplaceParticleColor(call->m_args[0], *reinterpret_cast<CImVector*>(&call->m_args[1]), *reinterpret_cast<CImVector*>(&call->m_args[2]), *reinterpret_cast<CImVector*>(&call->m_args[3]));
                break;

            case EModelModQ::MODEL_SET_EMITTERS_ENABLED:
                this->SetEmittersEnabled(call->m_args[0]);
                break;

            case EModelModQ::MODEL_SET_RIBBONS_ENABLED:
                this->SetRibbonsEnabled(call->m_args[0]);
                break;

            case EModelModQ::MODEL_LOAD_SEQUENCE:
                this->LoadSequence(call->m_args[0]);
                break;
        }

        this->m_modelCallList = call->m_next;

        if (!call->m_type && call->m_args[1]) {
            HandleClose(reinterpret_cast<HOBJECT>(call->m_args[1]));
        }

        delete call;
    }

    this->m_scene->m_time = time;
    this->UpdateLoaded();
    this->m_runtimeFlags &= ~M2_FLAGS::M2_UNKNOWN_800;
    return 1;
}

void CM2Model::AttachToScene(CM2Scene* scene) {
    STORM_ASSERT(scene);

    this->DetachFromScene();

    this->m_scenePrev = &scene->m_modelList;
    this->m_scene = scene;
    this->m_sceneNext = scene->m_modelList;
    scene->m_modelList = this;

    if (this->m_sceneNext) {
        this->m_sceneNext->m_scenePrev = &this->m_sceneNext;
    }

    if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        const SkeletonData& skeleton = *this->m_shared->Model().skeleton;

        for (uint32_t i = 0; i < this->m_shared->Model().lights.size(); i++) {
            this->m_lights[i].m_light.Initialize(scene);
        }

        if (!skeleton.sequences.empty()) {
            M2SequenceFallback fallback;
            uint32_t sequenceId = this->HasSequence(this->SequenceFallbackById(&fallback, ANIM_STAND)->m_id) ? ANIM_STAND : skeleton.sequences[0].id;
            this->SetBoneSequence(M2_KEY_BONE_NONE, sequenceId, M2_RANDOM_VARIATION, 0, 1.0f, 0, 1);
        }
    } else {
        for (CM2ModelCall* call = this->m_modelCallList; call; call = call->m_next) {
            call->m_time += this->m_scene->m_time;
        }
    }
}

void CM2Model::AttachToSceneRecursive(CM2Scene* scene) {
    this->AttachToScene(scene);

    for (CM2Model* child = this->m_attachList; child; child = child->m_attachNext) {
        child->AttachToSceneRecursive(scene);
    }
}

CM2Model::SHADOW_CASTER CM2Model::PrepareShadowCaster() {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        const uint32_t loaded = CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED | CM2Shared::SHARED_FLAGS::FLAG_SKIN_LOADED;

        if (!(this->m_creationFlags & INSTANCE_FLAGS::INSTANCE_INITIALIZE_ON_DEMAND) || (this->m_shared->m_flags & loaded) != loaded) {
            return SHADOW_CASTER_NOT_LOADED;
        }

        this->InitializeLoaded();
    }

    if (this->m_attachParent || this->m_attachList || this->m_shared->m_billboardBoneCount) {
        return SHADOW_CASTER_ANIMATED;
    }

    const ModelData& data = this->m_shared->Model();
    const ModelBones& bones = data.skeleton->bones;
    // Of a track that changes, one key alone is not enough.
    const TrackReader tracks(this->m_shared->m_sequenceKeys, this->m_loops, data.skeleton->globalLoops.size(), true);

    for (uint32_t i = 0; i < bones.Count(); i++) {
        if ((bones.flags[i] | this->m_bones[i].flags) & (ModelBones::F_MOVES | ModelBones::F_BILLBOARDS | ModelBones::F_IGNORE_PARENT_PARTS)) {
            return SHADOW_CASTER_ANIMATED;
        }
    }

    for (const ModelColor& color : data.colors) {
        if (tracks.Moves(color.alpha)) {
            return SHADOW_CASTER_ANIMATED;
        }
    }

    for (const ModelTrack<ModelFixed16>& weight : data.textureWeights) {
        if (tracks.Moves(weight)) {
            return SHADOW_CASTER_ANIMATED;
        }
    }

    if (this->m_frameStamp != this->m_scene->m_frameStamp) {
        const C44Matrix matrix = this->m_worldTransform * this->m_scene->m_view;

        for (uint32_t i = 0; i < this->GetBoneCount(); i++) {
            if (memcmp(&this->m_boneMatrices[i], &matrix, sizeof(matrix)) != 0) {
                this->m_boneMatrices[i] = matrix;
                this->BonesChanged();
            }
        }
    }

    return SHADOW_CASTER_STILL;
}

void CM2Model::GatherModelBatchesShadowMap(CModelBatchList& untextured, CModelBatchList& textured) {
    if (!(this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        if (!(this->m_creationFlags & INSTANCE_FLAGS::INSTANCE_INITIALIZE_ON_DEMAND)) {
            return;
        }

        uint32_t sharedFlags = this->m_shared->m_flags;

        if (!(sharedFlags & CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED) || !(sharedFlags & CM2Shared::SHARED_FLAGS::FLAG_SKIN_LOADED)) {
            return;
        }

        this->InitializeLoaded();
    }

    this->AnimateSM();

    M2SkinProfile* skin = this->m_shared->m_skinData;
    bool optimized = this->m_optGeo != nullptr;
    uint32_t count = optimized ? this->m_optGeo->m_batchCount : skin->batches.count;

    for (uint32_t i = 0; i < count; i++) {
        M2Batch* batch;

        if (optimized) {
            batch = &this->m_optGeo->m_batches[i];
        } else {
            batch = &skin->batches[i];

            if (!this->m_skinSections[batch->m_skinSectionIndex]) {
                continue;
            }
        }

        if (batch->m_shader == M2Batch::SHADER_ID::SPECIAL_COMBINED || (batch->m_flags & M2Batch::FLAGS::PROJECTED_TEXTURE) || batch->m_materialLayer) {
            continue;
        }

        M2Data* data = this->m_shared->m_data;
        M2Material* material = &data->materials[batch->m_materialIndex];

        if ((material->m_flags & M2Material::FLAGS::NO_SHADOW_CAST) || (!(material->m_flags & M2Material::FLAGS::ALLOW_BLENDED_SHADOW_CAST) && material->m_blendMode > M2BLEND_ALPHA_KEY)) {
            continue;
        }

        float alpha = this->m_alpha;

        if (batch->m_colorIndex < data->colors.count) {
            alpha *= this->m_colors[batch->m_colorIndex].m_alphaTrack.m_currentValue;
        }

        if (batch->m_textureCount) {
            alpha *= this->m_textureWeights[data->textureWeightCombos[batch->m_textureWeightComboIndex]].m_currentValue;
        }

        if (alpha >= 0.55f) {
            (material->m_blendMode ? textured : untextured).Add(this, i);
        }
    }

    for (CM2Model* child = this->m_attachList; child; child = child->m_attachNext) {
        child->GatherModelBatchesShadowMap(untextured, textured);
    }
}

int32_t CM2Model::Initialize(CM2Scene* scene, CM2Shared* shared, CM2Model* source, uint32_t flags) {
    this->AttachToScene(scene);
    this->m_lastEmitterTime = this->m_scene->m_time;
    STORM_ASSERT(shared);
    this->m_shared = shared;
    shared->AddRef();
    this->m_model30 = source;

    if (source) {
        source->m_refCount++;
    }

    this->m_creationFlags = flags;
    this->m_modelCallTail = &this->m_modelCallList;
    this->m_loopOrigin = this->m_scene->m_time;

    if (this->m_model30) {
        for (CM2Model* child = this->m_model30->m_attachList; child; child = child->m_attachNext) {
            CM2Model* copy = this->m_scene->DuplicateModel(child, 0);

            if (copy) {
                copy->AttachToParent(this, child->m_attachmentId, nullptr, 0);

                STORM_ASSERT((int) copy->m_refCount > 0);
                if (copy->m_refCount-- == 1) {
                    STORM_ASSERT(g_modelPool);
                    g_modelPool->Delete(copy);
                }
            }
        }
    }

    return this->m_shared->CallbackWhenLoaded(this);
}

void CM2Model::SetWorldTransform(const C44Matrix& matrix) {
    this->m_runtimeFlags |= M2_FLAGS::M2_WORLD_TRANSFORM_VALID;
    this->m_worldTransform = matrix;
}

void CM2Lighting::Reset() {
    this->m_sunAmbient = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunDiffuse = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunSpecular = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunDir = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_redDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_greenDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_blueDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_luminanceDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_diffuseColorSum = C3Vector(0.0f, 0.0f, 0.0f);
}

CAaBox CM2Model::GetBoundingBox() {
    if (!(this->m_shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED)) {
        this->WaitForLoad(nullptr);
    }

    return this->m_shared->Model().bounds;
}

CAaSphere CM2Model::GetBoundingSphere() {
    if (!(this->m_shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED)) {
        this->WaitForLoad(nullptr);
    }

    return SphereOf(this->m_shared->Model().bounds, this->m_shared->Model().radius);
}

C44Matrix CM2Model::GetAnimatedWorldTransform() {
    this->Animate();

    return this->m_matrixF4 * this->m_scene->m_viewInv;
}

CM2Lighting::CM2Lighting(const CAaSphere& sphere) {
    this->m_sphere4.c.x = 0.0f;
    this->m_sphere4.r = 0.0f;
    this->m_sphere4.c.y = 0.0f;
    this->m_sphere4.c.z = 0.0f;
    this->m_redDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_greenDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_blueDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_luminanceDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_diffuseColorSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunAmbient = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunDiffuse = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunSpecular = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunDir = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_fogColor = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_liquidPlane.n.x = 0.0f;
    this->m_liquidPlane.n.y = 0.0f;
    this->m_liquidPlane.n.z = 1.0f;
    this->m_liquidPlane.d = 0.0f;
    this->Initialize(nullptr, sphere);
}

CM2Lighting::CM2Lighting(const C3Vector& position) {
    this->m_sphere4.c.x = 0.0f;
    this->m_sphere4.r = 0.0f;
    this->m_sphere4.c.y = 0.0f;
    this->m_sphere4.c.z = 0.0f;
    this->m_redDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_greenDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_blueDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_luminanceDirectionSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_diffuseColorSum = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunAmbient = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunDiffuse = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunSpecular = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_sunDir = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_fogColor = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_liquidPlane.n.x = 0.0f;
    this->m_liquidPlane.n.y = 0.0f;
    this->m_liquidPlane.n.z = 1.0f;
    this->m_liquidPlane.d = 0.0f;

    CAaSphere sphere;
    sphere.c = position;
    sphere.r = 0.0f;
    this->Initialize(nullptr, sphere);
}

void M2SequenceInfo::Clear() {
    this->m_bounds.b.x = 0.0f;
    this->m_bounds.b.y = 0.0f;
    this->m_bounds.b.z = 0.0f;
    this->m_bounds.t.x = 0.0f;
    this->m_bounds.t.y = 0.0f;
    this->m_bounds.t.z = 0.0f;
    this->m_center = C3Vector(0.0f, 0.0f, 0.0f);
    this->m_radius = 0.0f;
}

uint32_t CM2Model::GetBillboardBoneCount() const {
    if (this->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
        return this->m_shared->m_billboardBoneCount;
    }

    return 0;
}
