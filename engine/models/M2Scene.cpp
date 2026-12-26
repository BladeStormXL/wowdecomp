#include <algorithm>
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <new>
#include <xmmintrin.h>
#include "engine/models/M2Scene.h"
#include "engine/base/Jobs.h"
#include "engine/base/ObjectAlloc.h"
#include "engine/base/Profile.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/models/M2ModelGroup.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2ElementSort.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2ParticleBatches.h"
#include "engine/models/ModelFileParticles.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelDraws.h"
#include "engine/models/ModelGeometry.h"
#include "engine/models/ModelFilePrograms.h"
#include "engine/models/ModelGroups.h"
#include "engine/models/ModelMaterials.h"
#include "engine/models/data/ModelData.h"
#include "engine/models/CM2SceneRender.h"
#include "engine/graphics/particles/GfxSingletonManager.h"
#include "engine/graphics/particles/ParticleSystem2.h"
#include "engine/graphics/particles/RibbonEmitter.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/storm/storm.h"
#include "engine/math/C33Matrix.h"
#include "engine/math/geometry/C3Ray.h"
#include "engine/math/NTempest.h"
#include "engine/math/cmath.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/shader-effects/ShaderEffectManager.h"
#include "engine/math/c4vector.h"
#include "engine/math/CImVector.h"

const uint32_t s_localLighting[M2BLEND_COUNT] = { 1, 1, 1, 1, 1, 0, 0 };

const uint32_t s_blendModes[3][M2BLEND_COUNT] = { { 0, 1, 2, 10, 3, 4, 5 }, { 2, 2, 2, 10, 3, 4, 5 }, { 2, 2, 2, 10, 3, 4, 5 } };

uint32_t CM2Scene::s_optFlags = 0xFFFFFFFF;

static const float s_lightGridScale = 0.05f;

void CM2Scene::SetTime(uint32_t time) {
    this->m_time = time;
    this->m_cache->UpdateShared();
    this->m_cache->GarbageCollect(0);
}

void CM2Scene::AdvanceTime(uint32_t delta) {
    this->m_time += delta;
    this->m_cache->UpdateShared();
    this->m_cache->GarbageCollect(0);
    this->m_flags |= CM2Scene::SCENE_FLAGS::PROCESSING_CALLBACKS;
    this->m_timeDelta = delta;

    if (delta) {
        CM2Model* model = this->m_animateList;

        while (model) {
            CM2Model* next = model->m_animateNext;
            model->ProcessCallbacksRecursive();
            model = next;
        }
    }

    this->m_flags &= ~CM2Scene::SCENE_FLAGS::PROCESSING_CALLBACKS;
}

void CM2Scene::SetFloat18(float value) {
    this->m_float18 = value;
}

uint32_t ParticleBlendToM2Blend(uint32_t blend) {
    switch (blend) {
        case EGxBlend::GxBlend_AlphaKey:
            return M2BLEND_ALPHA_KEY;
        case EGxBlend::GxBlend_Alpha:
            return M2BLEND_ALPHA;
        case EGxBlend::GxBlend_Add:
            return M2BLEND_ADD;
        case EGxBlend::GxBlend_Mod:
            return M2BLEND_MOD;
        case EGxBlend::GxBlend_Mod2x:
            return M2BLEND_MOD2X;
        case EGxBlend::GxBlend_NoAlphaAdd:
            return M2BLEND_NO_ALPHA_ADD;
        default:
            STORM_ASSERT(0);
            [[fallthrough]];
        case EGxBlend::GxBlend_Opaque:
            return M2BLEND_OPAQUE;
    }
}

uint32_t ParticleFlagsToM2Flags(uint32_t flags) {
    uint32_t result = ModelFileMaterial::F_TWO_SIDED;

    if (!(flags & CParticleMat::FLAGS::LIT)) {
        result = ModelFileMaterial::F_UNLIT | ModelFileMaterial::F_TWO_SIDED;
    }

    if (!(flags & CParticleMat::FLAGS::FOGGED)) {
        result |= ModelFileMaterial::F_UNFOGGED;
    }

    if (!(flags & CParticleMat::FLAGS::DEPTH_WRITE)) {
        result |= ModelFileMaterial::F_NO_DEPTH_WRITE;
    }

    return result;
}

void CM2Scene::PurgeModelCache() {
    if (this->m_cache) {
        this->m_cache->GarbageCollect(1);
    }
}

void CM2Scene::BeginHitTest() {
    STORM_ASSERT(!IsHitTesting());
    STORM_ASSERT(!m_hitList);

    this->m_flags |= CM2Scene::SCENE_FLAGS::HIT_TEST_ACTIVE;
}

void CM2Scene::AllocateSpaceForHitList() {
    uint32_t count = 0;

    for (CM2Model* model = this->m_hitList; model; model = model->m_hitTestNext) {
        count++;
    }

    if (count <= this->m_hitCapacity) {
        return;
    }

    delete[] this->m_hitRecs;
    delete[] this->m_hitOrder;

    if (!this->m_hitCapacity) {
        this->m_hitCapacity = 1;
    }

    while (this->m_hitCapacity < count) {
        this->m_hitCapacity *= 2;
    }

    this->m_hitRecs = new (__FILE__, __LINE__) M2HitRec[this->m_hitCapacity];
    this->m_hitOrder = new (__FILE__, __LINE__) uint32_t[this->m_hitCapacity];
}

int32_t CM2Scene::SortHitNear(uint32_t a, uint32_t b, const void* param) {
    const M2HitRec* recs = static_cast<const M2HitRec*>(param);
    const M2HitRec* recA = &recs[a];
    const M2HitRec* recB = &recs[b];

    if (recB->m_interval.l > recA->m_interval.l) {
        return -1;
    }

    if (recB->m_interval.l < recA->m_interval.l) {
        return 1;
    }

    if (recB->m_interval.h > recA->m_interval.h) {
        return -1;
    }

    if (recB->m_interval.h < recA->m_interval.h) {
        return 1;
    }

    if (b > a) {
        return -1;
    }

    return b < a;
}

void CM2Scene::SetProjectTextureCallback(void (*callback)(const CAaBox&, const CImVector&, int32_t, void*, int32_t), void* param) {
    this->m_projectTextureCallback = callback;
    this->m_projectTextureParam = param;
}

CM2Model* CM2ModelHeap::New() {
    uint32_t handle;
    void* memory = nullptr;

    if (!ObjectAlloc(this->m_heapId, &handle, &memory, false)) {
        return nullptr;
    }

    CM2Model* model = memory ? new (memory) CM2Model() : nullptr;
    model->m_handle = handle;
    model->m_number = ++this->m_created;

    return model;
}

int32_t CM2Scene::ComputeRayDirAndLen(const C3Vector& start, const C3Vector& end, float t, float* length, C3Vector* dir) {
    if (t >= 0.0000099999997f) {
        float dx = end.x - start.x;
        float dy = end.y - start.y;
        float dz = end.z - start.z;
        float len = CMath::sqrt_(dx * dx + dz * dz + dy * dy);
        *length = len;

        if (len >= 0.0000099999997f) {
            float inv = 1.0f / len;
            dir->x = dx * inv;
            dir->y = dy * inv;
            dir->z = inv * dz;
            return 1;
        }
    }

    for (CM2Model* model = this->m_hitList; model; model = model->m_hitTestNext) {
        *model->m_hitTestPrev = nullptr;
        model->m_hitTestPrev = nullptr;
    }

    STORM_ASSERT(!m_hitList);
    this->m_flags &= ~CM2Scene::SCENE_FLAGS::HIT_TEST_ACTIVE;

    return 0;
}

uint32_t CM2Scene::SphereTestModels(const C3Vector& start, const C3Vector& dir, float length, int32_t frameCheck) {
    uint32_t count = 0;

    for (CM2Model* model = this->m_hitList; model; model = model->m_hitTestNext) {
        *model->m_hitTestPrev = nullptr;
        model->m_hitTestPrev = nullptr;

        if (!(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) || model->m_frameStamp == 0xFFFFFFFF) {
            continue;
        }

        if (frameCheck && model->m_frameStamp != this->m_frameStamp) {
            if (model->m_hitTestMode != CM2Model::HIT_TEST_COLLISION || model->m_attachParent) {
                continue;
            }

            model->m_matrixF4 = model->m_worldTransform * this->m_view;
        }

        // The file of an extra model has the bounds of one pose alone.
        const CM2Model& bounded = model->IsExtraModel() ? *model->m_attachParent : *model;
        const ModelData& data = bounded.m_shared->Model();
        const std::span<const ModelSequence> sequences = data.skeleton->sequences;
        const uint32_t sequence = bounded.m_bones->sequence.m_sequenceIndex;
        const CAaBox* bounds = &data.bounds;
        float boundsRadius = data.radius;

        if (model->m_hitTestMode == CM2Model::HIT_TEST_COLLISION) {
            bounds = &data.collisionBounds;
            boundsRadius = data.collisionRadius;
        } else if (sequence < sequences.size()) {
            bounds = &data.SequenceBounds(sequence);
            boundsRadius = sequences[sequence].radius;
        }

        if (fabsf(boundsRadius) < 0.00000023841858f) {
            continue;
        }

        const C44Matrix& matrix = model->m_matrixF4;
        C3Vector center((bounds->t.x + bounds->b.x) * 0.5f, (bounds->t.y + bounds->b.y) * 0.5f, 0.5f * (bounds->t.z + bounds->b.z));
        C3Vector position = center * matrix;
        float vx = position.x - start.x;
        float vy = position.y - start.y;
        float vz = position.z - start.z;
        float proj = dir.x * vx + dir.z * vz + dir.y * vy;
        float px = dir.x * proj - vx;
        float py = dir.y * proj - vy;
        float pz = dir.z * proj - vz;
        float radiusSq = boundsRadius * ((matrix.a2 * matrix.a2 + matrix.a1 * matrix.a1 + matrix.a0 * matrix.a0) * boundsRadius);
        float distSq = px * px + py * py + pz * pz;

        if (distSq > radiusSq) {
            continue;
        }

        float halfSq = radiusSq - distSq;

        if (proj < 0.0f && proj * proj > halfSq) {
            continue;
        }

        float over = proj - length;

        if (over > 0.0f && over * over > halfSq) {
            continue;
        }

        float half = CMath::sqrt_(halfSq);
        float tNear = proj - half;

        if ((tNear >= 0.0f ? tNear : 0.0f) > length) {
            tNear = length;
        } else if (tNear < 0.0f) {
            tNear = 0.0f;
        }

        float tFar = proj + half;

        if ((tFar >= 0.0f ? tFar : 0.0f) > length) {
            tFar = length;
        } else if (tFar < 0.0f) {
            tFar = 0.0f;
        }

        M2HitRec* rec = &this->m_hitRecs[count];
        rec->m_interval.l = tNear;
        rec->m_model = model;
        rec->m_interval.h = tFar;
        rec->m_priority = model->m_hitTestGroup;
        this->m_hitOrder[count] = count;
        count++;
    }

    return count;
}

void M2BlendBoneMatrices(const C44Matrix* bones, const ModelVertex& vertex, C44Matrix* result) {
    const float* bone = &bones[vertex.bones[0]].a0;
    __m128 weight = _mm_set1_ps(vertex.weights[0] * ONE_OVER_255);
    __m128 row0 = _mm_mul_ps(_mm_loadu_ps(&bone[0]), weight);
    __m128 row1 = _mm_mul_ps(_mm_loadu_ps(&bone[4]), weight);
    __m128 row2 = _mm_mul_ps(_mm_loadu_ps(&bone[8]), weight);
    __m128 row3 = _mm_mul_ps(_mm_loadu_ps(&bone[12]), weight);

    for (uint32_t i = 1; i < 4; i++) {
        if (!vertex.weights[i]) {
            break;
        }

        bone = &bones[vertex.bones[i]].a0;
        weight = _mm_set1_ps(vertex.weights[i] * ONE_OVER_255);
        row0 = _mm_add_ps(_mm_mul_ps(_mm_loadu_ps(&bone[0]), weight), row0);
        row1 = _mm_add_ps(_mm_mul_ps(_mm_loadu_ps(&bone[4]), weight), row1);
        row2 = _mm_add_ps(_mm_mul_ps(_mm_loadu_ps(&bone[8]), weight), row2);
        row3 = _mm_add_ps(_mm_mul_ps(_mm_loadu_ps(&bone[12]), weight), row3);
    }

    float* out = &result->a0;
    _mm_storeu_ps(&out[0], row0);
    _mm_storeu_ps(&out[4], row1);
    _mm_storeu_ps(&out[8], row2);
    _mm_storeu_ps(&out[12], row3);
    result->a3 = 0.0f;
    result->b3 = 0.0f;
    result->c3 = 0.0f;
    result->d3 = 1.0f;
}

bool M2SameBones(const ModelVertex& a, const ModelVertex& b) {
    return std::ranges::equal(a.weights, b.weights) && std::ranges::equal(a.bones, b.bones);
}

M2HitRec* CM2Scene::IntersectHitTestTriangles(const uint16_t* indices, const uint16_t* end, uint32_t vertexStart, const C3Vector& start, uint32_t pass, M2HitRec* rec, float& t, M2HitRec* best) {
    for (; indices < end; indices += 3) {
        const C3Vector& v0 = this->m_hitVerts[indices[0] - vertexStart];
        const C3Vector& v1 = this->m_hitVerts[indices[1] - vertexStart];
        const C3Vector& v2 = this->m_hitVerts[indices[2] - vertexStart];
        float det = (v2.y - v0.y) * (v1.x - v0.x) - (v2.x - v0.x) * (v1.y - v0.y);

        if (fabsf(det) < 0.0000099999997f) {
            continue;
        }

        float inv = 1.0f / det;
        float ax = v1.x - start.x;
        float ay = v1.y - start.y;
        float bx = v2.x - start.x;
        float by = v2.y - start.y;
        float w0 = (by * ax - bx * ay) * inv;

        if (w0 < 0.0f) {
            continue;
        }

        float cy = v0.y - start.y;
        float cx = v0.x - start.x;
        float w1 = (bx * cy - by * cx) * inv;

        if (w1 < 0.0f) {
            continue;
        }

        float w2 = inv * (ay * cx - ax * cy);

        if (w2 < 0.0f) {
            continue;
        }

        float z = w1 * v1.z + w2 * v2.z + v0.z * w0;

        if (z >= 0.0f && ((pass && (!best || best->m_priority != rec->m_priority)) || z <= t)) {
            t = z;
            best = rec;
        }
    }

    return best;
}

void CM2Scene::TransformHitTestVerticesBlend(const CM2Model* model, std::span<const ModelVertex> vertices, int32_t normals, const C3Vector& dir, float d) {
    C3Vector* out = this->m_hitVerts;
    C44Matrix matrix;
    const ModelVertex* last = nullptr;

    for (const ModelVertex& vertex : vertices) {
        if (!last || !M2SameBones(vertex, *last)) {
            M2BlendBoneMatrices(model->m_boneMatrices, vertex, &matrix);
        }

        last = &vertex;
        C3Vector p = vertex.position * matrix;

        if (normals) {
            p.x = vertex.normal.z * matrix.c0 + vertex.normal.y * matrix.b0 + vertex.normal.x * matrix.a0 + p.x;
            p.y = vertex.normal.z * matrix.c1 + vertex.normal.y * matrix.b1 + vertex.normal.x * matrix.a1 + p.y;
            p.z = vertex.normal.z * matrix.c2 + vertex.normal.y * matrix.b2 + vertex.normal.x * matrix.a2 + p.z;
        }

        float dist = dir.z * p.z + dir.y * p.y + dir.x * p.x - d;
        out->x = p.x - dir.x * dist;
        out->y = p.y - dir.y * dist;
        out->z = dist;
        out++;
    }
}

void CM2Scene::TransformHitTestVertices(const CM2Model* model, std::span<const ModelVertex> vertices, const ModelSection& section, int32_t normals, const C3Vector& dir, float d) {
    C3Vector* out = this->m_hitVerts;

    for (const ModelVertex& vertex : vertices) {
        const C44Matrix& matrix = model->m_boneMatrices[section.boneInfluences ? vertex.bones[0] : section.bone];
        C3Vector p = vertex.position * matrix;

        if (normals) {
            p.x = matrix.c0 * vertex.normal.z + matrix.b0 * vertex.normal.y + vertex.normal.x * matrix.a0 + p.x;
            p.y = matrix.c1 * vertex.normal.z + matrix.b1 * vertex.normal.y + matrix.a1 * vertex.normal.x + p.y;
            p.z = matrix.c2 * vertex.normal.z + matrix.b2 * vertex.normal.y + matrix.a2 * vertex.normal.x + p.z;
        }

        float dist = dir.z * p.z + dir.y * p.y + dir.x * p.x - d;
        out->x = p.x - dir.x * dist;
        out->y = p.y - dir.y * dist;
        out->z = dist;
        out++;
    }
}

M2HitRec* CM2Scene::HitTestGeometry(const CM2Model* model, uint32_t pass, const C3Vector& dir, float d, const C3Vector& start, M2HitRec* rec, float& t, M2HitRec* best) {
    const ModelData& data = model->m_shared->Model();
    const ModelSkin& skin = *model->m_shared->GetSkin();
    const ModelGeometryStore& geometry = *model->m_shared->GetGeometry();
    const ModelDraws& draws = model->m_shared->GetDraws();
    const bool byFile = ModelFilePrograms::WasTaken(*model);

    // The batches as the file has them: those the drawing merges into another are among them, and count.
    for (const ModelBatch& batch : skin.batches) {
        if (batch.layer || (batch.flags & ModelBatch::F_NO_HIT_TEST)) {
            continue;
        }

        // What nothing draws is not hit: a click would land on a surface the player does not see. Asked of the batch that draws
        // it; one drawn as a part of another has no answer of its own and is hit.
        const uint32_t drawn = draws.numbers[&batch - skin.batches.data()];

        if (!byFile && drawn != ModelDraws::NONE && draws.leftOut[drawn]) {
            continue;
        }

        const ModelFileMaterial& material = data.materials[batch.material];

        if (model->m_hitTestMode == CM2Model::HIT_TEST_NON_OPAQUE && material.blend == M2BLEND_OPAQUE) {
            continue;
        }

        if (model->m_hitTestMode == CM2Model::HIT_TEST_OPAQUE && material.blend != M2BLEND_OPAQUE && !(material.flags & ModelFileMaterial::F_HIT_TEST_BLENDED)) {
            continue;
        }

        if (!model->m_skinSections[batch.section] || model->GetFileBatchAlpha(batch) <= 0.0f) {
            continue;
        }

        const ModelSection& section = skin.sections[batch.section];

        if (section.vertexCount > this->m_hitVertCapacity) {
            delete[] this->m_hitVerts;

            if (!this->m_hitVertCapacity) {
                this->m_hitVertCapacity = 1;
            }

            while (this->m_hitVertCapacity < section.vertexCount) {
                this->m_hitVertCapacity *= 2;
            }

            this->m_hitVerts = new (__FILE__, __LINE__) C3Vector[this->m_hitVertCapacity];
        }

        const std::span<const ModelVertex> vertices = geometry.Vertices().subspan(section.firstVertex, section.vertexCount);

        if (section.boneInfluences <= 1) {
            this->TransformHitTestVertices(model, vertices, section, pass, dir, d);
        } else {
            this->TransformHitTestVerticesBlend(model, vertices, pass, dir, d);
        }

        const std::span<const uint16_t> indices = geometry.Indices().subspan(section.firstIndex, section.indexCount);
        best = this->IntersectHitTestTriangles(indices.data(), indices.data() + indices.size(), section.firstVertex, start, pass, rec, t, best);
    }

    return best;
}

M2HitRec* CM2Scene::HitTestCollision(const CM2Model* model, uint32_t pass, const C3Vector& dir, float d, const C3Vector& start, M2HitRec* rec, float& t, M2HitRec* best) {
    const ModelData& data = model->m_shared->Model();
    const std::span<const C3Vector> positions = data.collisionPositions;
    const std::span<const uint16_t> indices = data.collisionIndices;

    if (positions.size() > this->m_hitVertCapacity) {
        delete[] this->m_hitVerts;

        if (!this->m_hitVertCapacity) {
            this->m_hitVertCapacity = 1;
        }

        while (this->m_hitVertCapacity < positions.size()) {
            this->m_hitVertCapacity *= 2;
        }

        this->m_hitVerts = new (__FILE__, __LINE__) C3Vector[this->m_hitVertCapacity];
    }

    for (size_t i = 0; i < positions.size(); i++) {
        C3Vector p = positions[i] * model->m_matrixF4;
        C3Vector* out = &this->m_hitVerts[i];
        float dist = dir.y * p.y + dir.x * p.x + dir.z * p.z - d;
        out->x = p.x - dir.x * dist;
        out->y = p.y - dir.y * dist;
        out->z = dist;
    }

    return this->IntersectHitTestTriangles(indices.data(), indices.data() + indices.size(), 0, start, pass, rec, t, best);
}

void* CM2Scene::EndHitTest(const C3Vector& start, const C3Vector& end, float& t, int32_t twoPass) {
    STORM_ASSERT(IsHitTesting());

    C3Vector dir(0.0f, 0.0f, 0.0f);
    float length;

    if (!this->ComputeRayDirAndLen(start, end, t, &length, &dir)) {
        return nullptr;
    }

    this->AllocateSpaceForHitList();

    uint32_t count = this->SphereTestModels(start, dir, length, 1);
    M2HeapSort(&CM2Scene::SortHitNear, this->m_hitOrder, count, this->m_hitRecs);

    M2HitRec* best = nullptr;
    float d = start.z * dir.z + start.y * dir.y + start.x * dir.x;
    float tMax = length;

    if (t < 1.0f) {
        tMax = t * length;
    }

    for (uint32_t pass = 0; ;) {
        for (uint32_t i = 0; i < count; i++) {
            M2HitRec* rec = &this->m_hitRecs[this->m_hitOrder[i]];

            if (pass) {
                if (best && (best->m_priority > rec->m_priority || (best->m_priority == rec->m_priority && tMax <= rec->m_interval.l))) {
                    continue;
                }
            } else if (tMax <= rec->m_interval.l) {
                break;
            }

            if (rec->m_model->m_hitTestMode == CM2Model::HIT_TEST_COLLISION) {
                best = this->HitTestCollision(rec->m_model, pass, dir, d, start, rec, tMax, best);
            } else {
                best = this->HitTestGeometry(rec->m_model, pass, dir, d, start, rec, tMax, best);
            }
        }

        if (best || !twoPass || ++pass >= 2) {
            break;
        }

        tMax = length;
    }

    STORM_ASSERT(!m_hitList);
    this->m_flags &= ~CM2Scene::SCENE_FLAGS::HIT_TEST_ACTIVE;

    if (!best) {
        return nullptr;
    }

    t = tMax / length;

    void* owner = nullptr;

    for (CM2Model* model = best->m_model; model; model = model->m_attachParent) {
        if (model->m_hitTestOwner != reinterpret_cast<void*>(static_cast<intptr_t>(-1))) {
            owner = model->m_hitTestOwner;
            break;
        }
    }

    this->m_lastHit = *best;
    this->m_lastHitOwner = owner;

    return owner;
}

void* CM2Scene::EndHitTestCollisionWorld(const C3Vector& start, const C3Vector& end, float& t) {
    STORM_ASSERT(IsHitTesting());

    C3Vector dir(0.0f, 0.0f, 0.0f);
    float length;

    if (!this->ComputeRayDirAndLen(start, end, t, &length, &dir)) {
        return nullptr;
    }

    this->AllocateSpaceForHitList();

    C3Vector viewStart = start * this->m_view;
    C33Matrix rotation(this->m_view);
    C3Vector viewDir(rotation.a0 * dir.x + rotation.b0 * dir.y + rotation.c0 * dir.z, rotation.c1 * dir.z + rotation.b1 * dir.y + rotation.a1 * dir.x, dir.y * rotation.b2 + dir.z * rotation.c2 + dir.x * rotation.a2);
    float viewLength = CMath::sqrt_(this->m_view.a2 * this->m_view.a2 + this->m_view.a1 * this->m_view.a1 + this->m_view.a0 * this->m_view.a0) * length;

    uint32_t count = this->SphereTestModels(viewStart, viewDir, viewLength, 0);
    M2HeapSort(&CM2Scene::SortHitNear, this->m_hitOrder, count, this->m_hitRecs);

    float tMax = length;

    if (t < 1.0f) {
        tMax = length * t;
    }

    M2HitRec* best = nullptr;

    for (uint32_t i = 0; i < count; i++) {
        M2HitRec* rec = &this->m_hitRecs[this->m_hitOrder[i]];

        if (tMax <= rec->m_interval.l) {
            break;
        }

        CM2Model* model = rec->m_model;
        const ModelData& data = model->m_shared->Model();

        if (model->m_hitTestMode != CM2Model::HIT_TEST_COLLISION) {
            continue;
        }

        C44Matrix inverse = model->m_worldTransform.Inverse(model->m_worldTransform.Determinant());
        C3Vector localStart = start * inverse;
        C3Vector localEnd = end * inverse;

        C3Ray ray;
        float dx = localEnd.x - localStart.x;
        float dy = localEnd.y - localStart.y;
        float dz = localEnd.z - localStart.z;
        float invLength = 1.0f / CMath::sqrt_(dy * dy + dz * dz + dx * dx);
        ray.origin = localStart;
        ray.dir.x = dx * invLength;
        ray.dir.y = dy * invLength;
        ray.dir.z = invLength * dz;

        const uint16_t* indices = data.collisionIndices.data();
        const uint16_t* const indicesEnd = indices + data.collisionIndices.size();

        for (; indices < indicesEnd; indices += 3) {
            float hitT;

            if (NTempest::Intersect(ray, data.collisionPositions.data(), indices, &hitT, nullptr, 0.000001f) && hitT >= 0.0f) {
                float dist = hitT * invLength * length;

                if (tMax >= dist) {
                    tMax = dist;
                    best = rec;
                }
            }
        }
    }

    STORM_ASSERT(!m_hitList);
    this->m_flags &= ~CM2Scene::SCENE_FLAGS::HIT_TEST_ACTIVE;

    if (!best) {
        return nullptr;
    }

    t = tMax / length;

    return best->m_model->m_hitTestOwner;
}

void CM2Scene::SelectLights(CM2Lighting* lighting) {
    for (CM2Light* light = this->m_lightList; light; light = light->m_lightNext) {
        lighting->AddLight(light);
    }

    if (!this->m_lightGrid) {
        return;
    }

    const CAaSphere& sphere = lighting->m_sphere4;
    uint32_t maxX = static_cast<int32_t>(floorf((sphere.c.x + sphere.r) * s_lightGridScale + 0.5f)) & 0x3F;
    uint32_t minY = static_cast<int32_t>(floorf((sphere.c.y - sphere.r) * s_lightGridScale - 0.5f)) & 0x3F;
    uint32_t maxY = static_cast<int32_t>(floorf((sphere.r + sphere.c.y) * s_lightGridScale + 0.5f)) & 0x3F;
    uint32_t minX = static_cast<int32_t>(floorf((sphere.c.x - sphere.r) * s_lightGridScale - 0.5f)) & 0x3F;

    for (uint32_t x = minX; ; x = (x + 1) & 0x3F) {
        for (uint32_t y = minY; ; y = (y + 1) & 0x3F) {
            CM2Light* light = this->m_lightGrid[x + 64 * y];

            while (light) {
                CM2Light* next = light->m_lightNext;

                if (!light->m_scene || light->m_stamp == this->m_frameStamp) {
                    lighting->AddLight(light);
                } else {
                    light->SetVisible(0);
                }

                light = next;
            }

            if (y == maxY) {
                break;
            }
        }

        if (x == maxX) {
            break;
        }
    }
}

void CM2Scene::GatherPointLights(std::vector<const CM2Light*>& lights) const {
    const auto gather = [&lights](const CM2Light* light, const auto& isOfNow) {
        for (; light; light = light->m_lightNext) {
            if (light->m_visible && light->m_type == M2LIGHT_POINT && isOfNow(*light)) {
                lights.push_back(light);
            }
        }
    };
    gather(this->m_lightList, [](const CM2Light&) { return true; });

    for (uint32_t i = 0; this->m_lightGrid && i < 64 * 64; i++) {
        gather(this->m_lightGrid[i], [this](const CM2Light& light) { return !light.m_scene || light.m_stamp == this->m_frameStamp; });
    }
}

void CM2Scene::SetProjectPositionCallback(int32_t (*callback)(const C3Vector&, float&, void*), void* param) {
    this->m_projectPositionCallback = callback;
    this->m_projectPositionParam = param;
    ParticleSystemManager::SetProjectCallback(callback, param);
}

void __stdcall CM2Scene::ComputeElementShaders(M2Element* element) {
    const ModelFileMaterial* material = &element->m_model->m_shared->Model().materials[element->m_batch->material];
    CM2Lighting* lighting = element->m_model->m_currentLighting;
    uint32_t specular;
    uint32_t lightCount;
    uint32_t shadow;

    if ((material->flags & ModelFileMaterial::F_UNLIT) || s_localLighting[material->blend] == (material->flags & ModelFileMaterial::F_UNLIT)) {
        shadow = 0;
        specular = 0;

        if (material->flags & ModelFileMaterial::F_UNLIT) {
            lightCount = 0;
        } else {
            lightCount = lighting->m_lightCount;
        }
    } else {
        specular = 1;
        lightCount = lighting->m_lightCount;
        shadow = 0;
    }

    uint32_t boneInfluences = element->m_skinSection->boneInfluences;
    int32_t alphaTest;

    if (material->blend == M2BLEND_OPAQUE) {
        alphaTest = 0;
    } else if (material->blend == M2BLEND_ALPHA_KEY) {
        alphaTest = static_cast<int32_t>(element->m_alpha * 224.0f);
    } else {
        alphaTest = 1;
    }

    if (!(material->flags & ModelFileMaterial::F_UNLIT) && (lighting->m_flags & CM2Lighting::SHADOW_MAP_ALLOWED)) {
        if (material->flags & ModelFileMaterial::F_NO_SHADOW_RECEIVE) {
            shadow = 0;
        } else {
            shadow = CShadowCache::GetShadowValue();

            if (shadow) {
                if (lighting->m_flags & CM2Lighting::INTERIOR) {
                    shadow = 1;
                }

                if (element->m_type == M2_ELEMENT_PROJECTED_BATCH) {
                    shadow = 0;
                }
            }
        }
    }

    int32_t useAlphaTest = alphaTest && (!g_theGxDevicePtr->Caps().m_shaderAlphaRef || shadow);
    uint32_t shadowIndex = shadow > 2 ? 2 : shadow;
    uint32_t boneIndex = boneInfluences > 2 ? 2 : boneInfluences;

    element->m_vertexPermute = specular + 2 * (shadowIndex + boneIndex + 2 * shadowIndex + lightCount + 4 * (shadowIndex + boneIndex + 2 * shadowIndex));
    element->m_shadowValue = shadow;
    element->m_pixelPermute = shadow + 4 * (CShaderEffect::s_usePcfFiltering + 2 * useAlphaTest);
}

void CM2ModelHeap::Delete(CM2Model* model) {
    model->~CM2Model();
    ObjectFree(this->m_heapId, model->m_handle);
}

CM2Model* CM2Scene::CreateModel(const char* fileName, uint32_t flags) {
    if (!fileName) {
        return nullptr;
    }

    CM2Shared* shared = this->m_cache->CreateShared(fileName, flags);

    if (!shared) {
        shared = this->m_cache->CreateShared("Spells\\ErrorCube.mdx", 0);
    }

    CM2Model* model = nullptr;

    if (shared) {
        STORM_ASSERT(g_modelPool);
        model = g_modelPool->New();

        if (model && !model->Initialize(this, shared, nullptr, flags)) {
            g_modelPool->Delete(model);
            model = nullptr;
        }

        shared->Release();
    }

    return model;
}

CM2Model* CM2Scene::DuplicateModel(CM2Model* source, uint32_t flags) {
    if (!source) {
        return nullptr;
    }

    STORM_ASSERT(g_modelPool);
    CM2Model* model = g_modelPool->New();

    if (model && !model->Initialize(this, source->m_shared, source, flags)) {
        CM2ModelHeap* heap = g_modelPool;
        model->~CM2Model();
        ObjectFree(heap->m_heapId, model->m_handle);
        return nullptr;
    }

    return model;
}

namespace {
    /** The lists an element goes to. */
    enum ELEMENT_LIST : uint32_t {
        ELEMENT_LIST_PASS_0 = 0, // The passes first, in their order.
        ELEMENT_LIST_PASS_1 = 1,
        ELEMENT_LIST_PASS_2 = 2,
        ELEMENT_LIST_DOODADS = 3,
        ELEMENT_LIST_COUNT = 4,
    };

    /** A model whose elements are to be made. */
    struct ElementModel {
        CM2Model* model;
        uint32_t firstElement; // Room for as many as it can have; those it does not use stay empty.
        uint32_t firstDoodad; // Its room in s_doodadStates.
        uint32_t particles; // Whether they are those of its particles.
    };

    /** What a block of models put in the lists, from its first place in each. */
    struct ElementBlock {
        uint32_t firstItem;
        uint32_t counts[ELEMENT_LIST_COUNT];
        uint32_t additiveCount;
        uint32_t withoutProgram; // Batches that would be seen, but that nothing draws as the model is now.
        uint32_t late; // Batches a group draws, whose record was not there yet.
        uint32_t withoutQuads; // Emitters whose particles have neither a head nor a tail.
    };

    /**
     * What the elements of a doodad group have in common, apart from the file and the batch: they are drawn with the values of
     * the first.
     */
    struct DoodadGroupState {
        uint64_t m_hash;
        float m_values[21];

        void Set(const M2Element& element) {
            const CM2Model* model = element.m_model;
            const CM2Lighting* lighting = model->m_currentLighting;
            const uint32_t colorIndex = element.m_batch->color;
            const bool hasColor = colorIndex < model->m_shared->Model().colors.size();
            const C3Vector vectors[] = {
                lighting->m_fogColor,
                lighting->m_sunDiffuse,
                lighting->m_sunAmbient,
                hasColor ? model->m_colors[colorIndex].m_colorTrack.m_currentValue : C3Vector(0.0f, 0.0f, 0.0f),
                model->m_diffuseColor,
                model->m_emissiveColor,
            };
            float* value = this->m_values;
            *value++ = lighting->m_fogStart;
            *value++ = lighting->m_fogEnd;
            *value++ = model->unk_01B8;

            for (const C3Vector& vector : vectors) {
                *value++ = vector.x;
                *value++ = vector.y;
                *value++ = vector.z;
            }

            this->m_hash = 0;

            for (float number : this->m_values) {
                this->m_hash = M2MixHash(this->m_hash, std::bit_cast<uint32_t>(number));
            }

            this->m_hash = M2MixHash(this->m_hash, model->m_shared->GetSortKey() + static_cast<uint32_t>(element.index));
        }

        bool operator==(const DoodadGroupState& other) const {
            return this->m_hash == other.m_hash && !memcmp(this->m_values, other.m_values, sizeof(this->m_values));
        }
    };

    struct DoodadGroup {
        const M2Element* first; // The first seen.
        uint32_t state;
        uint32_t leastModel; // The first seen depends on the order of the models in the scene, the least number does not.
        uint32_t count;
    };

    TSGrowableArray<ElementModel> s_elementModels;
    TSGrowableArray<ElementBlock> s_elementBlocks;
    TSGrowableArray<M2SortItem> s_items[ELEMENT_LIST_COUNT];
    M2SortRoom s_sortRooms[ELEMENT_LIST_COUNT];
    TSGrowableArray<M2SortKey> s_keys; // By number of element: the lists of the blended passes share those of an element in both.
    TSGrowableArray<DoodadGroupState> s_doodadStates; // Room for each batch of the models that can be in a group.
    TSGrowableArray<DoodadGroup> s_doodadGroups;
    TSGrowableArray<uint32_t> s_doodadTable;
    M2MemoryUse s_memoryUse; // Of all of these, which every scene uses in turn.

    /** Makes room without what was there before. */
    template <class T>
    void Resize(TSGrowableArray<T>& array, uint32_t count) {
        array.m_count = 0;
        array.SetCount(count);
    }

    /** Frees what the scenes share to make their elements, but the list of the models, which is short and in use by then. */
    void FreeMemory() {
        s_elementBlocks.Clear();
        s_keys.Clear();
        s_doodadStates.Clear();
        s_doodadGroups.Clear();
        s_doodadTable.Clear();

        for (uint32_t list = 0; list < ELEMENT_LIST_COUNT; list++) {
            s_items[list].Clear();
            s_sortRooms[list].m_moved.Clear();
            s_sortRooms[list].m_run.Clear();
        }
    }

    /**
     * Whether what the programs of the game draw of a model among the blended things, and that writes the depth, gets a copy that
     * only writes it, drawn before the others of their pass.
     */
    bool CanCopyDepth(const CM2Cache* cache, const CM2Model* model) {
        return (cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_Z_FILL) && !(model->m_creationFlags & CM2Model::INSTANCE_FLAGS::INSTANCE_DISABLE_DEPTH_SORT_AND_CHILD_INHERITANCE) && (model->m_runtimeFlags & M2_FLAGS::M2_DEPTH_SORT_ALLOWED);
    }
}

bool M2MemoryUse::IsTooMuch(uint32_t count, uint32_t room) {
    this->m_most = std::max(this->m_most, count);

    if (++this->m_frames < PERIOD) {
        return false;
    }

    const bool tooMuch = room > LEAST && this->m_most < room / 4;
    this->m_most = 0;
    this->m_frames = 0;
    return tooMuch;
}

/**
 * Makes the elements of a block of models, on any thread. It writes only the room of its models, and the part of each list
 * that is as long as this room.
 */
class M2ElementWriter {
    public:
    ElementBlock m_block = {};

    M2ElementWriter(CM2Scene* scene, uint32_t firstItem) {
        this->m_elements = scene->m_elements.m_data;
        this->m_addParticles = (scene->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_FORCE_ADDITIVE_PARTICLE_SORT) != 0;
        this->m_block.firstItem = firstItem;
    }

    void BeginModel(const ElementModel& work) {
        this->m_next = work.firstElement;
        this->m_nextDoodad = work.firstDoodad;
    }

    /** @return the number of the next element of the model */
    uint32_t New() {
        return this->m_next++;
    }

    uint32_t GetNext() const {
        return this->m_next;
    }

    uint32_t GetNextDoodad() const {
        return this->m_nextDoodad;
    }

    M2Element& Get(uint32_t index) {
        return this->m_elements[index];
    }

    /** Puts an element in the list of a pass. All it is ordered by is set. */
    void AddToPass(uint32_t pass, uint32_t index) {
        M2SortItem& item = this->NewItem(pass, index);

        if (pass == ELEMENT_LIST_PASS_0) {
            MakeOpaqueKey(this->m_elements[index], item, s_keys.m_data[index]);
        } else {
            MakeTransparentKey(this->m_elements[index], this->m_addParticles, item, s_keys.m_data[index]);
        }
    }

    /** Puts an element of the first pass next to those it may be drawn with (ModelGroups). */
    void AddGrouped(uint32_t index, uint32_t formula) {
        MakeGroupedKey(this->m_elements[index], formula, this->NewItem(ELEMENT_LIST_PASS_0, index), s_keys.m_data[index]);
    }

    /** Puts an element in the list of those that may be drawn in a group of doodads. */
    void AddDoodad(uint32_t index) {
        const uint32_t place = this->m_nextDoodad++;
        this->NewItem(ELEMENT_LIST_DOODADS, index);
        s_doodadStates.m_data[place].Set(this->m_elements[index]);
        this->m_elements[index].m_doodadKey = place;
    }

    private:
    M2Element* m_elements;
    uint32_t m_next = 0;
    uint32_t m_nextDoodad = 0;
    bool m_addParticles;

    M2SortItem& NewItem(uint32_t list, uint32_t index) {
        M2SortItem& item = s_items[list].m_data[this->m_block.firstItem + this->m_block.counts[list]++];
        item.m_element = index;
        return item;
    }
};

CM2Scene::CM2Scene(CM2Cache* cache) {
    this->m_float18 = 0.0f;
    this->m_refCount = 1;
    this->m_cache = cache;
    this->m_modelList = nullptr;
    this->m_time = 0;
    this->m_frameStamp = 0;
    this->m_flags = CM2Scene::SCENE_FLAGS::NONE;
    this->m_lightList = nullptr;
    this->m_lightGrid = nullptr;
    this->m_animateList = nullptr;
    this->m_drawList = nullptr;
    this->m_particleList = nullptr;
    this->m_projectTextureCallback = nullptr;
    this->m_projectPositionCallback = nullptr;
    this->m_hitList = nullptr;
    this->m_hitRecs = nullptr;
    this->m_hitOrder = nullptr;
    this->m_hitCapacity = 0;
    this->m_hitVerts = nullptr;
    this->m_hitVertCapacity = 0;
    this->m_liquidTypeId = 0;
    CM2Scene::s_optFlags = 0;
    this->m_passMask = 0xFFFFFFFF;
}

CM2Scene::~CM2Scene() {
    for (CM2Model* model = this->m_modelList; model; model = this->m_modelList) {
        while (model->Release()) {
        }
    }

    delete[] this->m_lightGrid;
    delete[] this->m_hitRecs;
    delete[] this->m_hitOrder;
    delete[] this->m_hitVerts;
}

void CM2Scene::AddParticleElement(CParticleEmitter2* emitter, CM2Model* model, float depth, float alpha, int32_t split, M2ElementWriter& writer) {
    if (!emitter->HasLiveParticles() || emitter->m_particle.particleType == CParticleEmitter2::PARTICLE_TYPE::PT_MODEL) {
        return;
    }

    if (emitter->m_fileEmitter && !ModelFileParticles::IsWanted()) {
        return;
    }

    if (!emitter->m_vertsPerParticle) {
        writer.m_block.withoutQuads++;
        return;
    }

    const uint32_t index = writer.New();
    M2Element& element = writer.Get(index);
    element.m_alpha = alpha;
    element.m_model = model;
    element.m_type = M2_ELEMENT_PARTICLE;
    element.m_flags = emitter->m_fileEmitter ? M2Element::FLAGS::FILE_PARTICLES : M2Element::FLAGS::NONE;
    element.emitter = emitter;
    element.m_priorityPlane = emitter->m_priorityPlane;
    element.m_sortDepth = model->m_scaleSq;
    element.m_effect = nullptr;
    element.m_depth = depth;
    element.m_vertexPermute = 0xFFFFFFFF;
    element.m_pixelPermute = 0xFFFFFFFF;
    element.m_shadowValue = 0;

    int32_t blend = emitter->m_particle.material.blendMode;

    if (blend == 10 || blend == 3) {
        writer.m_block.additiveCount++;
    }

    if (blend > 1 || alpha < CM2Model::WHOLE_ALPHA) {
        writer.AddToPass((!split || (emitter->m_flags & CParticleEmitter2::RUNTIME_FLAGS::PROJECT)) ? 2 : 1, index);
    } else {
        writer.AddToPass(0, index);
    }
}

// Models of one block of the loops below: some 10 microseconds of animation.
static const uint32_t ANIMATE_BLOCK = 4;

/** Runs a loop on the threads of Jobs, or on this one when the player turned them off for the models. */
template <class F>
void CM2Scene::ForModels(uint32_t count, uint32_t grain, F&& func) {
    if (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_ANIMATION_THREADS) {
        Jobs::For(count, grain, func);
    } else if (count) {
        func(0, count);
    }
}

int32_t CM2Scene::Animate(const C3Vector& cameraPos) {
    this->m_frameStamp++;

    uint32_t optFlags = this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_OPT_TIER3_MASK;

    if (CM2Scene::s_optFlags != optFlags) {
        CM2Scene::s_optFlags = optFlags;
    }

    CGxMatrixStack& viewStack = g_theGxDevicePtr->m_xforms[GxXform_View];
    this->m_view = viewStack.m_mtx[viewStack.m_level];
    C3Vector move(-cameraPos.x, -cameraPos.y, -cameraPos.z);
    this->m_view.Translate(move);
    this->m_viewInv = this->m_view.Inverse(this->m_view.Determinant());
#if defined(WOWDECOMP_ASSERTIONS)
    CMath::checkfloats(reinterpret_cast<const float*>(&this->m_viewInv), 16, "CM2Scene::Animate: m_viewInv", -9.9999996e24f, 9.9999996e24f); // 12213
#endif

    // The models that are attached follow their parent.
    TSGrowableArray<CM2Model*>& roots = this->m_animateRoots;
    roots.m_count = 0;

    for (CM2Model* model = this->m_animateList; model; model = model->m_animateNext) {
        if (!model->m_attachParent) {
            roots.New(model);
        }
    }

    {
        PROFILE_ZONE_N("M2 animate jobs");
        this->ForModels(roots.m_count, ANIMATE_BLOCK, [this, &roots](uint32_t begin, uint32_t end) {
            for (uint32_t i = begin; i < end; i++) {
                CM2Model* model = roots.m_data[i];

                if (model->m_runtimeFlags & M2_FLAGS::M2_STATIC_SINGLE_BONE_OPTIMIZED) {
                    model->AnimateMTSimple(&this->m_view, C3Vector(1.0f, 1.0f, 1.0f), C3Vector(0.0f, 0.0f, 0.0f), 1.0f, 1.0f);
                } else {
                    model->AnimateMT(&this->m_view, C3Vector(1.0f, 1.0f, 1.0f), C3Vector(0.0f, 0.0f, 0.0f), 1.0f, 1.0f);
                }

                model->AnimateParts();
            }
        });
    }

    {
        PROFILE_ZONE_N("M2 animate main thread");

        for (uint32_t i = 0; i < roots.m_count; i++) {
            roots.m_data[i]->AnimateST();
        }
    }

    {
        PROFILE_ZONE_N("M2 lighting");

        while (this->m_animateList) {
            CM2Model* model = this->m_animateList;
            this->m_animateList = model->m_animateNext;
            model->m_animatePrev = nullptr;
            model->m_animateNext = nullptr;
            model->SetupLighting();
        }
    }

    uint32_t additiveCount = 0;

    this->MakeElements(additiveCount);
    this->GroupDoodads();
    this->SortPasses(additiveCount);
    return 1;
}

// Models of one block of the loop below: some microseconds.
static const uint32_t ELEMENT_BLOCK = 8;

void CM2Scene::MakeElements(uint32_t& additiveCount) {
    PROFILE_ZONE_N("M2 elements");

    s_elementModels.m_count = 0;
    uint32_t elements = 0;
    uint32_t doodads = 0;
    WorldRenderer* const records = this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_GROUP_MODELS ? g_theGxDevicePtr->World() : nullptr;

    while (this->m_drawList) {
        CM2Model* model = this->m_drawList;
        this->m_drawList = model->m_drawNext;
        model->m_runtimeFlags &= ~M2_FLAGS::M2_DRAW_AND_PARTICLES_MASK;
        model->m_drawPrev = nullptr;
        model->m_drawNext = nullptr;

        // Extra models are part of their body: hidden with it, while what else is attached to it stays.
        const CM2Model& body = model->IsExtraModel() ? *model->m_attachParent : *model;

        // It may ask for the textures of the model: not for the threads.
        if (!model->IsDrawable(0, 0) || (body.m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_4000)) {
            continue;
        }

#ifdef WOWDECOMP_DEBUG_FEATURES
        // Debug feature: model bounds and collision displays (CM2Model::ShowBoundingSphere / ShowBoundingBox /
        // ShowCollision / ShowCollisionAaBox), queued once per frame for each model that draws.
        model->DebugDraw(this->m_viewInv);
#endif

        // One that the programs of the player's files draw needs no record.
        if (!ModelFilePrograms::Decide(*this, *model) && records) {
            model->UpdateMaterials(*records);
        }

        s_elementModels.New({ model, elements, doodads, 0 });

        // One more for the callback.
        const uint32_t batches = static_cast<uint32_t>(model->GetDrawnBatches().size());
        const uint32_t ribbons = static_cast<uint32_t>(model->m_shared->GetDraws().ribbons.size());
        elements += (CanCopyDepth(this->m_cache, model) || ModelFilePrograms::IsTaken(*model) ? 2 * batches : batches) + ribbons + 1;
        doodads += model->CanGroupBatches() ? batches : 0;
    }

    while (this->m_particleList) {
        CM2Model* model = this->m_particleList;
        this->m_particleList = model->m_particleNext;
        model->m_particlePrev = nullptr;
        model->m_particleNext = nullptr;

        if (!model->IsDrawable(0, 0)) {
            continue;
        }

        s_elementModels.New({ model, elements, doodads, 1 });

        // Only an emitter whose file names a second model has children.
        const ModelData& data = model->m_shared->Model();

        for (const ModelEmitter& emitter : model->m_shared->GetDraws().emitters) {
            elements += *data.Name(emitter.recursionModel) ? 1 + CParticleEmitter2::MAX_CHILD_EMITTERS : 1;
        }
    }

    const uint32_t models = s_elementModels.m_count;
    const uint32_t blocks = (models + ELEMENT_BLOCK - 1) / ELEMENT_BLOCK;

    if (this->m_elementUse.IsTooMuch(elements, this->m_elements.m_alloc)) {
        this->m_elements.Clear();
        this->m_doodadElements.Clear();

        for (TSGrowableArray<uint32_t>& list : this->m_passElements) {
            list.Clear();
        }
    }

    if (s_memoryUse.IsTooMuch(elements, s_keys.m_alloc)) {
        FreeMemory();
    }

    Resize(this->m_elements, elements);
    Resize(s_keys, elements);
    Resize(s_doodadStates, doodads);
    Resize(s_elementBlocks, blocks);

    for (uint32_t list = 0; list < ELEMENT_LIST_COUNT; list++) {
        Resize(s_items[list], elements);
    }

    // On one thread all the blocks may come as one.
    for (uint32_t i = 0; i < blocks; i++) {
        s_elementBlocks.m_data[i] = {};
    }

    this->ForModels(models, ELEMENT_BLOCK, [this, elements, doodads](uint32_t begin, uint32_t end) {
        M2ElementWriter writer(this, s_elementModels.m_data[begin].firstElement);

        for (uint32_t i = begin; i < end; i++) {
            const ElementModel& work = s_elementModels.m_data[i];
            writer.BeginModel(work);

            if (work.particles) {
                this->MakeParticleElements(work.model, writer);
            } else {
                this->MakeModelElements(work.model, writer);
            }

            STORM_ASSERT(writer.GetNext() <= (i + 1 < s_elementModels.m_count ? s_elementModels.m_data[i + 1].firstElement : elements));
            STORM_ASSERT(writer.GetNextDoodad() <= (i + 1 < s_elementModels.m_count ? s_elementModels.m_data[i + 1].firstDoodad : doodads));
        }

        s_elementBlocks.m_data[begin / ELEMENT_BLOCK] = writer.m_block;
    });

    // What the blocks put in each list, one after the other.
    for (uint32_t list = 0; list < ELEMENT_LIST_COUNT; list++) {
        M2SortItem* items = s_items[list].m_data;
        uint32_t count = 0;

        for (uint32_t i = 0; i < blocks; i++) {
            const ElementBlock& block = s_elementBlocks.m_data[i];

            if (block.firstItem != count) {
                memmove(items + count, items + block.firstItem, block.counts[list] * sizeof(M2SortItem));
            }

            count += block.counts[list];
        }

        s_items[list].m_count = count;
    }

    uint32_t withoutProgram = 0;
    uint32_t late = 0;
    uint32_t withoutQuads = 0;

    for (uint32_t i = 0; i < blocks; i++) {
        additiveCount += s_elementBlocks.m_data[i].additiveCount;
        withoutProgram += s_elementBlocks.m_data[i].withoutProgram;
        late += s_elementBlocks.m_data[i].late;
        withoutQuads += s_elementBlocks.m_data[i].withoutQuads;
    }

    if (withoutQuads) {
        ModelFileParticles::CountWithoutQuads(withoutQuads);
    }

    if (WorldRenderer* const renderer = g_theGxDevicePtr->World()) {
        renderer->CountWithoutProgram(withoutProgram);
        renderer->CountLeftOut(late);
    }
}

void CM2Scene::MakeModelElements(CM2Model* model, M2ElementWriter& writer) {
    /// More than two priorities of a file are apart, those of its emitters too, of 16 bits with a sign: a body lowered by it is drawn
    /// before all that is blended, in its own order.
    constexpr int32_t BODY_PRIORITY_STEP = 0x10000;
    CM2Lighting* lighting = model->m_currentLighting;
    const ModelData& data = model->m_shared->Model();
    const ModelDraws& draws = model->m_shared->GetDraws();
    int32_t above = lighting->m_flags & CM2Lighting::ABOVE_LIQUID;
    int32_t below = lighting->m_flags & CM2Lighting::BELOW_LIQUID;

    if (above && below) {
        C3Vector center((data.bounds.b.x + data.bounds.t.x) * 0.5f, (data.bounds.t.y + data.bounds.b.y) * 0.5f, 0.5f * (data.bounds.t.z + data.bounds.b.z));
        const C44Matrix& matrix = model->m_matrixF4;
        float radius = CMath::sqrt_(matrix.a2 * matrix.a2 + matrix.a1 * matrix.a1 + matrix.a0 * matrix.a0) * data.radius;
        C3Vector position = center * matrix;
        const C4Plane& plane = lighting->m_liquidPlane;
        float dist = plane.n.y * position.y + plane.n.z * position.z + position.x * plane.n.x + plane.d;

        above = 1;

        if (-radius > dist) {
            above = 0;
        }

        below = radius >= dist;

        if (!(this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_CLIP_PLANES) && above && radius >= dist) {
            below = this->m_liquidTypeId != 0;
            above = this->m_liquidTypeId == 0;
        }
    }

    const bool depthSort = CanCopyDepth(this->m_cache, model);
    const std::span<const ModelDrawnBatch> batches = model->GetDrawnBatches();
    const std::span<const ModelSection> sections = model->GetDrawnSections();
    const bool byFile = ModelFilePrograms::IsTaken(*model);
    const bool grouped = !byFile && this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_GROUP_MODELS && ModelGroups::CanGroup(*model, this->m_projectTextureCallback != nullptr);

    for (uint32_t i = 0; i < batches.size(); i++) {
        const ModelBatch& batch = batches[i].batch;

        if (!model->IsBatchShown(batch)) {
            continue;
        }

        const ModelSection& section = sections[batch.section];
        const float alpha = model->GetBatchAlpha(batch);

        if (alpha < CM2Model::LEAST_ALPHA) {
            continue;
        }

        const ModelFileMaterial& material = data.materials[batch.material];
        BOOL projected = (batch.flags & ModelBatch::F_PROJECTED_TEXTURE) && this->m_projectTextureCallback;
        int32_t transparent = CM2Model::IsBatchTransparent(data, batch, alpha);
        const uint32_t part = model->GetDrawnPart(i);
        CShaderEffect* effect = draws.effects[part];

        // Draw lays it on the solid things, or it is hidden.
        if (byFile && !ModelFilePrograms::IsSky() && ModelFilePrograms::IsLaid(*model, part)) {
            continue;
        }

        const ModelMaterial record = grouped && !projected && !transparent ? model->GetMaterial(i, section) : ModelMaterial();
        const bool filePrograms = byFile && !projected;
        // The programs of the player's files are given no plane to cut at: what crosses the water is drawn on the side of the camera alone.
        const bool oneSide = filePrograms && above && below;
        const int32_t isAbove = oneSide ? this->m_liquidTypeId == 0 : above;
        const int32_t isBelow = oneSide ? this->m_liquidTypeId != 0 : below;

        // A sky writes no depth: its batches are drawn one after the other, what is not blended first.
        const bool ofSky = filePrograms && ModelFilePrograms::IsSky();
        const bool isFirst = ofSky && transparent < 1;

        // What writes no depth is drawn among what is blended, whatever its blend.
        if (ofSky || (filePrograms && material.flags & (ModelFileMaterial::F_NO_DEPTH_TEST | ModelFileMaterial::F_NO_DEPTH_WRITE))) {
            transparent = 1;
        }

        // The formulas are for those that go to the groups alone. One of them whose record is only late is drawn by a later frame; the
        // others are not, as long as the model fades or stands outside the groups.
        if (!filePrograms && !effect && !record.number.value) {
            const bool late = grouped && !projected && !transparent && !draws.leftOut[part];
            (late ? writer.m_block.late : writer.m_block.withoutProgram)++;
            continue;
        }

        const uint32_t index = writer.New();
        M2Element* element = &writer.Get(index);

        if (projected) {
            element->m_type = M2_ELEMENT_PROJECTED_BATCH;
        } else if (filePrograms || record.number.value || !model->IsBatchDoodadCompatible(batch) || transparent) {
            element->m_type = M2_ELEMENT_BATCH;
        } else {
            element->m_type = M2_ELEMENT_DOODAD_BATCH;
        }

        element->m_model = model;
        element->m_flags = M2Element::FLAGS::NONE;

        if (transparent == 1 && isAbove && isBelow && !projected) {
            element->m_flags = M2Element::FLAGS::LIQUID_CLIP;
        }

        if (model->m_optGeo) {
            element->m_flags |= M2Element::FLAGS::OPTIMIZED;
        }

        if (record.number.value) {
            element->m_flags |= M2Element::FLAGS::GROUPED;
        }

        if (filePrograms) {
            element->m_flags |= M2Element::FLAGS::FILE_PROGRAMS;
        }

        element->m_alpha = alpha;
        element->index = i;
        element->m_priorityPlane = batch.priority;
        element->m_batch = &batch;
        element->m_skinSection = &section;
        element->m_effect = effect;

        // The programs of the game have nothing for the blends of the newer files that they have no effect for.
        if (effect || !filePrograms) {
            CM2Scene::ComputeElementShaders(element);
        } else {
            element->m_vertexPermute = 0xFFFFFFFF;
            element->m_pixelPermute = 0xFFFFFFFF;
            element->m_shadowValue = 0;
        }

        float sortDepth;

        if (transparent < 1) {
            element->m_depth = model->m_scaleSq;
            sortDepth = model->m_scaleSq;
        } else if (data.flags & ModelData::F_SORT_BY_DISTANCE) {
            C3Vector position = section.sortCenter * model->m_boneMatrices[section.centerBone];
            element->m_depth = position.z * position.z + position.y * position.y + position.x * position.x;
            sortDepth = model->m_scaleSq;
        } else {
            const C44Matrix& bone = model->m_boneMatrices[section.centerBone];
            float depth;

            if (batch.flags & (ModelBatch::F_SORT_NEAR | ModelBatch::F_SORT_FAR)) {
                C3Vector position = section.sortCenter * bone;
                C3Vector normal = position;
                float lengthSq = position.x * position.x + position.z * position.z + position.y * position.y;

                if (lengthSq > 0.00000023841858f) {
                    float inv = 1.0f / CMath::sqrt_(lengthSq);
                    normal.x = position.x * inv;
                    normal.y = inv * position.y;
                    normal.z = inv * position.z;
                }

                float radius = CMath::sqrt_(bone.a2 * bone.a2 + bone.a1 * bone.a1 + bone.a0 * bone.a0) * section.sortRadius;

                if (batch.flags & ModelBatch::F_SORT_NEAR) {
                    position.x = position.x - normal.x * radius;
                    position.y = position.y - normal.y * radius;
                    position.z = position.z - normal.z * radius;
                } else {
                    position.x = normal.x * radius + position.x;
                    position.y = normal.y * radius + position.y;
                    position.z = normal.z * radius + position.z;
                }

                depth = position.y * position.y + position.x * position.x + position.z * position.z;

                if (position.z < 0.0f) {
                    depth = -depth;
                }
            } else {
                C3Vector position = section.sortCenter * bone;
                depth = position.z * position.z + position.y * position.y + position.x * position.x;
            }

            element->m_depth = depth;

            if (!depthSort || projected || (material.flags & ModelFileMaterial::F_NO_DEPTH_WRITE)) {
                sortDepth = element->m_depth;
            } else {
                sortDepth = model->m_scaleSq;
            }
        }

        element->m_sortDepth = sortDepth;

        // Of what the programs of the player's files draw, only what is not blended writes a depth. It gives one whenever it fades, the
        // models that fade with the distance too: without, their insides would show.
        const bool fadesByFile = filePrograms && !ofSky && material.blend <= M2BLEND_ALPHA_KEY && alpha < CM2Model::WHOLE_ALPHA;
        const bool depthCopy = (filePrograms ? fadesByFile : depthSort) && !projected && transparent >= 1 && !(material.flags & ModelFileMaterial::F_NO_DEPTH_WRITE);

        // A model that fades stays in one piece among what is blended: its glows come after its body, wherever their centres are and
        // whatever their priorities, as when the model is whole. In a sky the batches keep the order they have when it is whole.
        if ((depthCopy && fadesByFile) || (filePrograms && !ofSky && transparent >= 1 && model->m_effectiveAlpha < CM2Model::WHOLE_ALPHA)) {
            element->m_sortDepth = model->m_scaleSq;
        }

        if (depthCopy && fadesByFile) {
            element->m_priorityPlane -= BODY_PRIORITY_STEP;
        }

        if (depthCopy) {
            element->m_depth = FLT_MAX;
        }

        if (isFirst) {
            element->m_sortDepth = FLT_MAX;
        }

        if (element->m_type == M2_ELEMENT_DOODAD_BATCH) {
            writer.AddDoodad(index);
        } else if (element->m_flags & M2Element::FLAGS::GROUPED) {
            writer.AddGrouped(index, record.program.formula);
        } else if (filePrograms && !transparent) {
            // Next to the same batch of the other models of its file.
            writer.AddGrouped(index, 0);
        } else if (transparent == 1) {
            if (projected) {
                if (!below) {
                    writer.AddToPass(1, index);
                } else {
                    writer.AddToPass(2, index);
                }
            } else {
                if (isAbove) {
                    writer.AddToPass(1, index);
                }

                if (isBelow) {
                    writer.AddToPass(2, index);
                }
            }
        } else {
            writer.AddToPass(transparent, index);
        }

        if (depthCopy) {
            const uint32_t copyIndex = writer.New();
            M2Element* copy = &writer.Get(copyIndex);
            *copy = *element;
            copy->m_flags |= M2Element::FLAGS::DEPTH_ONLY;

            if (isAbove) {
                writer.AddToPass(1, copyIndex);
            }

            if (isBelow) {
                writer.AddToPass(2, copyIndex);
            }
        }
    }

    for (uint32_t i = 0; i < draws.ribbons.size(); i++) {
        if (model->m_ribbonEmitters[i]->IsDead()) {
            continue;
        }

        float alpha = model->m_effectiveAlpha;
        const ModelRibbon& ribbon = draws.ribbons[i];

        if (!ribbon.alpha.sequences.empty()) {
            alpha *= model->m_ribbons[i].m_alphaTrack.m_currentValue;
        }

        const uint32_t index = writer.New();
        M2Element* element = &writer.Get(index);

        element->m_alpha = alpha;
        element->index = i;
        element->m_type = M2_ELEMENT_RIBBON;
        element->m_model = model;
        element->m_flags = M2Element::FLAGS::NONE;
        element->m_priorityPlane = ribbon.priorityPlane;
        element->m_sortDepth = model->m_scaleSq;
        element->m_effect = nullptr;
        element->m_depth = model->m_scaleSq;
        element->m_vertexPermute = 0xFFFFFFFF;
        element->m_pixelPermute = 0xFFFFFFFF;
        element->m_shadowValue = 0;

        if (ModelDraws::RibbonMaterial(data, ribbon).blend > M2BLEND_ALPHA_KEY || alpha < CM2Model::WHOLE_ALPHA) {
            if (above) {
                writer.AddToPass(1, index);
            } else {
                writer.AddToPass(2, index);
            }
        } else {
            writer.AddToPass(0, index);
        }
    }

    if (model->m_drawCallback) {
        const uint32_t index = writer.New();
        M2Element* element = &writer.Get(index);
        element->m_type = M2_ELEMENT_CALLBACK;
        element->m_alpha = 1.0f;
        element->m_model = model;
        element->m_flags = M2Element::FLAGS::NONE;
        element->index = 0;
        element->m_priorityPlane = 0;
        element->m_sortDepth = model->m_scaleSq;
        element->m_effect = nullptr;
        element->m_depth = model->m_scaleSq;
        element->m_vertexPermute = 0xFFFFFFFF;
        element->m_pixelPermute = 0xFFFFFFFF;
        element->m_shadowValue = 0;

        if (model->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_20) {
            writer.AddToPass(0, index);
        } else if (above) {
            writer.AddToPass(1, index);
        } else {
            writer.AddToPass(2, index);
        }
    }
}

void CM2Scene::MakeParticleElements(CM2Model* model, M2ElementWriter& writer) {
    CM2Lighting* lighting = model->m_currentLighting;
    const ModelData& data = model->m_shared->Model();
    const std::span<const ModelEmitter> emitters = model->m_shared->GetDraws().emitters;
    int32_t split = lighting->m_flags & CM2Lighting::ABOVE_LIQUID;

    if ((lighting->m_flags & CM2Lighting::ABOVE_LIQUID) && (lighting->m_flags & CM2Lighting::BELOW_LIQUID)) {
        C3Vector center((data.bounds.t.x + data.bounds.b.x) * 0.5f, (data.bounds.t.y + data.bounds.b.y) * 0.5f, 0.5f * (data.bounds.t.z + data.bounds.b.z));
        const C44Matrix& matrix = model->m_matrixF4;
        float radius = CMath::sqrt_(matrix.a2 * matrix.a2 + matrix.a1 * matrix.a1 + matrix.a0 * matrix.a0) * data.radius;
        C3Vector position = center * matrix;
        const C4Plane& plane = lighting->m_liquidPlane;
        split = -radius <= plane.n.y * position.y + plane.n.z * position.z + plane.n.x * position.x + plane.d;
    }

    for (uint32_t i = 0; i < emitters.size(); i++) {
        CParticleEmitter2* emitter = model->m_particleEmitters[i];

        if ((model->m_runtimeFlags & M2_FLAGS::M2_CULLED) && (emitter->m_flags & CParticleEmitter2::RUNTIME_FLAGS::LOCAL_SPACE)) {
            continue;
        }

        if (emitter->m_flags & CParticleEmitter2::RUNTIME_FLAGS::UNKNOWN_02000000) {
            continue;
        }

        if (!model->m_particles[i].m_active) {
            continue;
        }

        float alpha = model->m_effectiveAlpha;

        if (alpha < 0.0001f) {
            continue;
        }

        C3Vector position = emitters[i].position * model->m_boneMatrices[emitters[i].bone];
        float depth = position.z * position.z + position.y * position.y + position.x * position.x;

        this->AddParticleElement(emitter, model, depth, alpha, split, writer);

        for (uint32_t j = 0; j < emitter->GetChildEmitterCount(); j++) {
            this->AddParticleElement(emitter->GetChildEmitter(j), model, depth, alpha, split, writer);
        }
    }
}

#if defined(WOWDECOMP_ASSERTIONS)
/**
 * Checks a sorted list against its keys made again. The number of the element, which is its place in the scene, may only
 * decide inside a model, where it is the order of the file: the order of the models in the scene is not one to rely on.
 */
static void CheckOrder(const CM2Scene* scene, uint32_t pass, bool addParticles) {
    const TSGrowableArray<M2SortItem>& items = s_items[pass];
    M2SortItem before;
    M2SortKey keyBefore;

    for (uint32_t i = 0; i < items.m_count; i++) {
        const uint32_t index = items.m_data[i].m_element;
        const M2Element& element = scene->m_elements.m_data[index];
        M2SortItem item;
        M2SortKey key;

        if (pass == ELEMENT_LIST_DOODADS) {
            MakeDoodadKey(element, s_doodadGroups.m_data[element.m_doodadKey].leastModel, item, key);
        } else if (element.m_flags & M2Element::FLAGS::GROUPED) {
            MakeGroupedKey(element, element.m_model->GetMaterial(element.index, *element.m_skinSection).program.formula, item, key);
        } else if (element.m_flags & M2Element::FLAGS::FILE_PROGRAMS && pass == ELEMENT_LIST_PASS_0) {
            MakeGroupedKey(element, 0, item, key);
        } else if (pass == ELEMENT_LIST_PASS_0) {
            MakeOpaqueKey(element, item, key);
        } else {
            MakeTransparentKey(element, addParticles, item, key);
        }

        item.m_element = index;

        if (i) {
            const bool less = before.m_word < item.m_word || (before.m_word == item.m_word && std::lexicographical_compare(std::begin(keyBefore.m_words), std::end(keyBefore.m_words), std::begin(key.m_words), std::end(key.m_words)));
            const bool tie = before.m_word == item.m_word && std::equal(std::begin(keyBefore.m_words), std::end(keyBefore.m_words), std::begin(key.m_words));
            STORM_ASSERT(less || (tie && before.m_element < index && scene->m_elements.m_data[before.m_element].m_model == element.m_model));
        }

        before = item;
        keyBefore = key;
    }
}

/** Checks that the elements of each doodad group follow each other: they are drawn from the first, whose count is trusted. */
static void CheckDoodadGroups(const CM2Scene* scene) {
    const TSGrowableArray<M2SortItem>& items = s_items[ELEMENT_LIST_DOODADS];

    for (uint32_t i = 0; i < items.m_count;) {
        const M2Element& first = scene->m_elements.m_data[items.m_data[i].m_element];
        STORM_ASSERT(first.m_count > 1 && first.m_count == s_doodadGroups.m_data[first.m_doodadKey].count);
        STORM_ASSERT(first.m_count <= items.m_count - i);

        for (const uint32_t end = i + first.m_count; i < end; i++) {
            const M2Element& element = scene->m_elements.m_data[items.m_data[i].m_element];
            STORM_ASSERT(element.m_type == M2_ELEMENT_DOODAD_BATCH && element.m_doodadKey == first.m_doodadKey);
        }
    }
}
#endif

void CM2Scene::GroupDoodads() {
    PROFILE_ZONE_N("M2 doodad groups");
    TSGrowableArray<M2SortItem>& items = s_items[ELEMENT_LIST_DOODADS];
    TSGrowableArray<M2SortItem>& single = s_items[ELEMENT_LIST_PASS_0];
    const uint32_t count = items.m_count;
    s_doodadGroups.m_count = 0;
    this->m_doodadElements.m_count = 0;

    if (!count) {
        return;
    }

    // Twice as many places as elements at least: each finds its group, or an empty place.
    uint32_t size = 256;

    while (size < 2 * count) {
        size *= 2;
    }

    s_doodadTable.SetCount(size);
    uint32_t* table = s_doodadTable.m_data;
    memset(table, 0xFF, size * sizeof(uint32_t));

    for (uint32_t i = 0; i < count; i++) {
        M2Element* element = &this->m_elements.m_data[items.m_data[i].m_element];
        const CM2Shared* shared = element->m_model->m_shared;
        const uint32_t stateIndex = element->m_doodadKey;
        const DoodadGroupState& state = s_doodadStates.m_data[stateIndex];
        uint32_t slot = static_cast<uint32_t>(state.m_hash) & (size - 1);

        while (table[slot] != 0xFFFFFFFF) {
            const DoodadGroup& group = s_doodadGroups.m_data[table[slot]];

            if (s_doodadStates.m_data[group.state] == state && group.first->m_model->m_shared == shared && group.first->index == element->index) {
                break;
            }

            slot = (slot + 1) & (size - 1);
        }

        if (table[slot] == 0xFFFFFFFF) {
            table[slot] = s_doodadGroups.m_count;
            s_doodadGroups.New({ element, stateIndex, element->m_model->m_number, 0 });
        }

        DoodadGroup& group = s_doodadGroups.m_data[table[slot]];
        group.leastModel = std::min(group.leastModel, element->m_model->m_number);
        group.count++;
        element->m_doodadKey = table[slot];
    }

    uint32_t grouped = 0;

    for (uint32_t i = 0; i < count; i++) {
        const uint32_t index = items.m_data[i].m_element;
        M2Element* element = &this->m_elements.m_data[index];
        const DoodadGroup& group = s_doodadGroups.m_data[element->m_doodadKey];
        M2SortItem item;
        item.m_element = index;

        if (group.count == 1) {
            element->m_type = M2_ELEMENT_BATCH;
            CM2Scene::ComputeElementShaders(element);
            MakeOpaqueKey(*element, item, s_keys.m_data[index]);
            single.New(item);
        } else {
            element->m_count = group.count;
            MakeDoodadKey(*element, group.leastModel, item, s_keys.m_data[index]);
            items.m_data[grouped++] = item;
        }
    }

    items.m_count = grouped;
    MakeSortRoom(s_sortRooms[ELEMENT_LIST_DOODADS], grouped, false);
    SortElements(items.m_data, s_keys.m_data, grouped, s_sortRooms[ELEMENT_LIST_DOODADS]);

#if defined(WOWDECOMP_ASSERTIONS)
    CheckOrder(this, ELEMENT_LIST_DOODADS, false);
    CheckDoodadGroups(this);
#endif

    Resize(this->m_doodadElements, grouped);
    this->SetList(this->m_doodadElements, items);
}

void CM2Scene::SetList(TSGrowableArray<uint32_t>& list, const TSGrowableArray<M2SortItem>& items) {
    STORM_ASSERT(list.m_count == items.m_count);

    for (uint32_t i = 0; i < items.m_count; i++) {
        list.m_data[i] = items.m_data[i].m_element;
    }
}

// Elements of the three passes under which their sorts are not worth a second thread: some microseconds in all. A scene of one
// model, as a window has, is far under it, and one of the world with something to gain far over.
static const uint32_t SORT_ALONE_UNDER = 512;

void CM2Scene::SortPasses(uint32_t additiveCount) {
    PROFILE_ZONE_N("M2 sorts");
    PROFILE_PLOT("M2 opaque elements", s_items[ELEMENT_LIST_PASS_0].m_count);
    PROFILE_PLOT("M2 grouped elements", this->m_doodadElements.m_count);
    PROFILE_PLOT("M2 blended elements", s_items[ELEMENT_LIST_PASS_1].m_count + s_items[ELEMENT_LIST_PASS_2].m_count);

    const bool additiveRuns = (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_BATCH_PARTICLES) && additiveCount > 1;

    uint32_t passes[] = { ELEMENT_LIST_PASS_0, ELEMENT_LIST_PASS_1, ELEMENT_LIST_PASS_2 };
    uint32_t count = 0;

    for (uint32_t pass : passes) {
        const uint32_t items = s_items[pass].m_count;
        MakeSortRoom(s_sortRooms[pass], items, pass != ELEMENT_LIST_PASS_0 && additiveRuns);
        Resize(this->m_passElements[pass], items);
        count += items;
    }

    const auto sortPass = [this, additiveRuns](uint32_t pass) {
        TSGrowableArray<M2SortItem>& items = s_items[pass];
        SortElements(items.m_data, s_keys.m_data, items.m_count, s_sortRooms[pass]);

#if defined(WOWDECOMP_ASSERTIONS)
        CheckOrder(this, pass, (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_FORCE_ADDITIVE_PARTICLE_SORT) != 0);
#endif

        if (pass != ELEMENT_LIST_PASS_0 && additiveRuns) {
            SortAdditiveRuns(items.m_data, s_keys.m_data, items.m_count, s_sortRooms[pass]);
        }

        SetList(this->m_passElements[pass], items);
    };

    if (count < SORT_ALONE_UNDER) {
        for (uint32_t pass : passes) {
            sortPass(pass);
        }

        return;
    }

    // The longest first, for it not to be the last one started and waited for.
    std::sort(std::begin(passes), std::end(passes), [](uint32_t a, uint32_t b) { return s_items[a].m_count != s_items[b].m_count ? s_items[a].m_count > s_items[b].m_count : a < b; });

    // Jobs asks for as many threads as the cost of an element in the last run times their number is worth. With the passes as
    // its elements that number would always be three, and a short scene would leave a long one without threads: the loop goes
    // over the elements of the passes, in as many blocks as there are passes, and block n sorts pass n.
    const uint32_t passCount = static_cast<uint32_t>(std::size(passes));
    const uint32_t block = (count + passCount - 1) / passCount;

    this->ForModels(count, block, [&sortPass, &passes, block](uint32_t begin, uint32_t end) {
        for (; begin < end; begin += block) {
            sortPass(passes[begin / block]);
        }
    });
}

void CM2Scene::Release() {
    STORM_ASSERT((int) m_refCount > 0);

    if (this->m_refCount-- == 1) {
        delete this;
    }
}

void CM2Scene::Draw(M2PASS pass) {
    if (!((1 << pass) & this->m_passMask)) {
        return;
    }

    PROFILE_ZONE_N("M2 draws");
    PROFILE_ZONE_VALUE(pass);
    DebugLog("Model2 Pass %d", pass);

    uint32_t optFlags = this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_OPT_TIER3_MASK;

    if (CM2Scene::s_optFlags != optFlags) {
        CM2Scene::s_optFlags = optFlags;
    }

    CM2SceneRender render(this);
    const std::span<uint32_t> order(this->m_passElements[pass].m_data, this->m_passElements[pass].m_count);
    std::span<uint32_t> covers;

    // What stands on a sheet that is laid on the ground is drawn after it, and hides it.
    if (pass == M2PASS_0 && ModelFilePrograms::HasDecals(*this)) {
        const std::ranges::subrange others = std::ranges::stable_partition(order, [this](uint32_t element) { return ModelFilePrograms::TakesDecals(*this->m_elements.m_data[element].m_model); });
        covers = std::span<uint32_t>(others);
    }

    render.Draw(pass, this->m_elements.m_data, order.data(), static_cast<uint32_t>(order.size() - covers.size()));

    if (pass == M2PASS_0) {
        {
            PROFILE_ZONE_N("M2 doodad draws");
            render.Draw(M2PASS_0, this->m_elements.m_data, this->m_doodadElements.m_data, this->m_doodadElements.m_count);
        }

        C44Matrix view;
        GxXformView(view);
        ModelFilePrograms::DrawDecals(*this, view);

        if (!covers.empty()) {
            CM2SceneRender after(this);
            after.Draw(M2PASS_0, this->m_elements.m_data, covers.data(), static_cast<uint32_t>(covers.size()));
        }
    }
}

const CM2SceneRender::FOG_MODE s_fogModes[M2BLEND_COUNT] = { CM2SceneRender::FOG_LIGHTING_COLOR, CM2SceneRender::FOG_LIGHTING_COLOR, CM2SceneRender::FOG_LIGHTING_COLOR, CM2SceneRender::FOG_BLACK, CM2SceneRender::FOG_BLACK, CM2SceneRender::FOG_WHITE, CM2SceneRender::FOG_GRAY };

uint32_t CM2Scene::DrawDepths() {
    if (!((1 << M2PASS_0) & this->m_passMask)) {
        return 0;
    }

    PROFILE_ZONE_N("M2 depths");
    const std::span<const M2Element> elements(this->m_elements.m_data, this->m_elements.m_count);
    const std::span<const uint32_t> orders[] = { { this->m_passElements[M2PASS_0].m_data, this->m_passElements[M2PASS_0].m_count }, { this->m_doodadElements.m_data, this->m_doodadElements.m_count } };
    C44Matrix view;
    GxXformView(view);
    uint32_t draws = 0;

    for (const std::span<const uint32_t> order : orders) {
        if (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_GROUP_MODELS) {
            draws += ModelGroups::DrawDepths(*this, elements, order);
        }

        draws += ModelFilePrograms::DrawDepths(*this, view, elements, order);
    }

    return draws;
}

static C44Matrix s_identity;

CM2SceneRender::CM2SceneRender(CM2Scene* scene) {
    this->m_scene = scene;
    this->m_cache = scene->m_cache;
    this->m_prevElement = nullptr;
    this->m_curElement = nullptr;
    this->m_prevType = M2_ELEMENT_UNSET;
    this->m_curType = M2_ELEMENT_UNSET;
    this->m_prevModel = nullptr;
    this->m_curModel = nullptr;
    this->m_prevShared = nullptr;
    this->m_curShared = nullptr;
    this->m_data = nullptr;
    this->m_prevLighting = nullptr;
    this->m_curLighting = nullptr;
    this->m_prevLocalLighting = 0;
    this->m_curLocalLighting = 0;
    this->m_prevFogMode = FOG_UNSET;
    this->m_curFogMode = FOG_UNSET;
    this->m_prevBatch = nullptr;
    this->m_curBatch = nullptr;
    this->m_buffersSet = false;
    this->m_skinSection = nullptr;
    this->m_prevMaterial = nullptr;
    this->m_curMaterial = nullptr;
    this->m_hParticleEffect = CShaderEffectManager::GetEffect("Particle");
    this->m_hParticleUnlitEffect = CShaderEffectManager::GetEffect("Particle_Unlit");
    this->m_hProjOpaqueEffect = CShaderEffectManager::GetEffect("Projected_ModMod");
    this->m_hProjOpaqueUnlitEffect = CShaderEffectManager::GetEffect("Projected_ModMod_Unlit");
    this->m_hProjAddEffect = CShaderEffectManager::GetEffect("Projected_ModAdd");
    this->m_hProjAddUnlitEffect = CShaderEffectManager::GetEffect("Projected_ModAdd_Unlit");

    STORM_ASSERT(m_hParticleEffect != nullptr);
    STORM_ASSERT(m_hParticleUnlitEffect != nullptr);
    STORM_ASSERT(m_hProjOpaqueEffect != nullptr);
    STORM_ASSERT(m_hProjOpaqueUnlitEffect != nullptr);
    STORM_ASSERT(m_hProjAddEffect != nullptr);
    STORM_ASSERT(m_hProjAddUnlitEffect != nullptr);
}

void CM2SceneRender::SetupTextures() {
    if (this->m_curType > M2_ELEMENT_DOODAD_BATCH) {
        for (uint32_t i = 0; i < 2; i++) {
            g_theGxDevicePtr->RsSet(static_cast<EGxRenderState>(GxRs_Texture0 + i), nullptr);
            CShaderEffect::SetTexMtx_Identity(i);
        }

        return;
    }

    const std::span<const ModelTextureStage> stages = this->m_curShared->GetDraws().drawn.Stages(*this->m_curBatch);
    const uint16_t effect = this->m_curBatch->effect;
    // No program reads a third.
    const uint32_t count = std::min<uint32_t>(static_cast<uint32_t>(stages.size()), 2);
    const bool envSecond = (effect & ModelBatch::EFFECT_SECOND_COORDINATES) && !(effect & ModelBatch::EFFECT_ENVIRONMENT << 4) && count == 1;

    uint32_t i = 0;

    if (count) {
        uint32_t shift = 4;

        do {
            const uint32_t number = stages[i].texture;
            CGxTex* gxTex = nullptr;
            HTEXTURE texture;

            if (number < this->m_data->textures.size() && (texture = this->m_curModel->m_textures[number]) != nullptr) {
                gxTex = TextureGetGxTex(texture, 1, nullptr);

                if (gxTex) {
                    uint32_t flags = this->m_data->textures[number].flags;
                    GxTexSetWrap(gxTex, static_cast<EGxTexWrapMode>(flags & 1), static_cast<EGxTexWrapMode>((flags >> 1) & 1));
                }
            }

            g_theGxDevicePtr->RsSet(static_cast<EGxRenderState>(GxRs_Texture0 + i), gxTex);

            const uint32_t transform = stages[i].transform;
            uint32_t stage = envSecond ? 1 : i;

            if ((effect & ModelBatch::EFFECT_BY_NUMBER) || !((effect >> shift) & ModelBatch::EFFECT_ENVIRONMENT)) {
                if (transform >= this->m_data->textureTransforms.size()) {
                    CShaderEffect::SetTexMtx_Identity(stage);
                } else {
                    CShaderEffect::SetTexMtx(this->m_curModel->m_textureMatrices[transform], stage);
                }
            } else {
                CShaderEffect::SetTexMtx_SphereMap(stage);
            }

            shift -= 4;
            i++;
        } while (i < count);

        if (i >= 2) {
            return;
        }
    }

    do {
        g_theGxDevicePtr->RsSet(static_cast<EGxRenderState>(GxRs_Texture0 + i), nullptr);
        i++;
    } while (i < 2);
}

void CM2SceneRender::SetupBillboardView(const C3Vector& position) {
    C44Matrix view = this->m_scene->m_view;
    view.Translate(position);
    g_theGxDevicePtr->XformSetView(view);

    GxXformSet(GxXform_World, s_identity);
}

void CM2SceneRender::EndFixed() {
    g_theGxDevicePtr->RsPop();
    g_theGxDevicePtr->XformSetView(s_identity);

    GxXformSet(GxXform_World, s_identity);
}

int32_t CM2SceneRender::LightingColorsMatch(const CM2Lighting* a, const CM2Lighting* b) {
    return fabsf(a->m_sunAmbient.x - b->m_sunAmbient.x) < ONE_OVER_255 && fabsf(a->m_sunAmbient.y - b->m_sunAmbient.y) < ONE_OVER_255 && fabsf(a->m_sunAmbient.z - b->m_sunAmbient.z) < ONE_OVER_255 && fabsf(a->m_sunDiffuse.x - b->m_sunDiffuse.x) < ONE_OVER_255 && fequalz(a->m_sunDiffuse.y, b->m_sunDiffuse.y, ONE_OVER_255) && fequalz(a->m_sunDiffuse.z, b->m_sunDiffuse.z, ONE_OVER_255);
}

std::optional<M2DepthFog> CM2Scene::PlaceFogAt(const C3Vector& place, const C44Matrix* frameOfReference, const CM2Lighting& lighting) const {
    if (!this->m_placeFogs) {
        return std::nullopt;
    }

    const C3Vector inWorld = frameOfReference ? place * *frameOfReference : place;
    const C3Vector eye(this->m_viewInv.d0, this->m_viewInv.d1, this->m_viewInv.d2);
    const C3Vector fromEye = inWorld - eye;
    const float depth = fromEye.x * this->m_view.a2 + fromEye.y * this->m_view.b2 + fromEye.z * this->m_view.c2;
    return this->m_placeFogs->At(inWorld, eye, depth, lighting.m_hasRoomFog);
}

void CM2SceneRender::SetupLightingOf(const CParticleEmitter2& emitter) {
    const std::optional<M2DepthFog> fog = this->m_scene->PlaceFogAt(emitter.GetPlace(), emitter.IsInWorld() ? nullptr : this->m_curModel->m_frameOfReference, *this->m_curLighting);
    this->SetupLighting(fog ? &*fog : nullptr);
}

void CM2SceneRender::SetupLighting(const M2DepthFog* placeFog) {
    const ModelFileMaterial* material = this->m_curMaterial;
    BOOL localLighting = !(material->flags & ModelFileMaterial::F_UNLIT) && s_localLighting[material->blend];
    uint32_t shadow = this->m_curElement->m_shadowValue;

    this->m_curLocalLighting = localLighting;
    CShaderEffect::SetLocalLighting(this->m_curLighting, localLighting, nullptr);
    CShaderEffect::s_shadowValue = shadow;

    FOG_MODE fogMode;

    if ((this->m_curMaterial->flags & ModelFileMaterial::F_UNFOGGED) || this->m_curLighting->m_fogScale <= 0.0f) {
        fogMode = FOG_DISABLED;
    } else {
        fogMode = s_fogModes[this->m_curMaterial->blend];
    }

    this->m_curFogMode = fogMode;

    if (fogMode) {
        uint32_t color = 0;

        switch (fogMode) {
            case FOG_LIGHTING_COLOR: {
                const C3Vector& fogColor = placeFog ? placeFog->color : this->m_curLighting->m_fogColor;
                uint8_t b = fogColor.z > 0.0f ? static_cast<uint8_t>(fogColor.z < 1.0f ? fogColor.z * 255.0f + 0.5f : 255.0f) : 0;
                uint8_t g = fogColor.y > 0.0f ? static_cast<uint8_t>(1.0f > fogColor.y ? fogColor.y * 255.0f + 0.5f : 255.0f) : 0;
                uint8_t r = 0.0f < fogColor.x ? static_cast<uint8_t>(1.0f > fogColor.x ? 255.0f * fogColor.x + 0.5f : 255.0f) : 0;
                color = 0xFF000000 | (r << 16) | (g << 8) | b;
                break;
            }
            case FOG_BLACK:
                color = 0;
                break;
            case FOG_WHITE:
                color = 0xFFFFFF;
                break;
            case FOG_GRAY:
                color = 0x808080;
                break;
            default:
                break;
        }

        const M2DepthFog ofLight = { this->m_curLighting->m_fogColor, this->m_curLighting->m_fogStart, this->m_curLighting->m_fogEnd };
        const M2DepthFog& fog = placeFog ? *placeFog : ofLight;
        CShaderEffect::SetFogParams(fog.start, fog.end, placeFog ? 1.0f : this->m_curLighting->m_fogDensity, std::bit_cast<CImVector>(color));
        CShaderEffect::SetFogEnabled(1);
    } else {
        CShaderEffect::SetFogEnabled(0);
    }

    if (this->m_curType == this->m_prevType && this->m_curModel == this->m_prevModel && this->m_curLighting == this->m_prevLighting && !((this->m_curElement->m_flags ^ this->m_prevElement->m_flags) & M2Element::FLAGS::LIQUID_CLIP)) {
        return;
    }

    if (this->m_curElement->m_flags & M2Element::FLAGS::LIQUID_CLIP) {
        C4Vector plane;
        plane.x = this->m_curLighting->m_liquidPlane.n.x;
        plane.y = this->m_curLighting->m_liquidPlane.n.y;
        plane.z = this->m_curLighting->m_liquidPlane.n.z;
        plane.w = this->m_curLighting->m_liquidPlane.d;

        plane = plane * this->m_matrix;

        if (this->m_pass == M2PASS_2) {
            plane.x = -plane.x;
            plane.y = -plane.y;
            plane.z = -plane.z;
            plane.w = -plane.w;
        }

        g_theGxDevicePtr->ClipPlaneSet(0, *reinterpret_cast<C4Plane*>(&plane));
        GxRsSet(GxRs_ClipPlaneMask, 1);
    } else {
        GxRsSet(GxRs_ClipPlaneMask, 0);
    }
}

void CM2SceneRender::SetupMaterial() {
    if (this->m_curType != this->m_prevType || this->m_curMaterial != this->m_prevMaterial || ((this->m_prevElement->m_flags ^ this->m_curElement->m_flags) & M2Element::FLAGS::DEPTH_ONLY) || this->m_prevElement->m_alpha != this->m_curElement->m_alpha) {
        int32_t blend;

        if (this->m_curElement->m_flags & M2Element::FLAGS::DEPTH_ONLY) {
            blend = this->m_curMaterial->blend == M2BLEND_ALPHA_KEY;
        } else {
            blend = s_blendModes[this->m_pass][this->m_curMaterial->blend];
        }

        GxRsSet(GxRs_ColorWrite, (this->m_curElement->m_flags & M2Element::FLAGS::DEPTH_ONLY) ? 0 : 15);
        GxRsSet(GxRs_BlendingMode, blend);

        float alphaRef;

        if (this->m_curMaterial->blend == M2BLEND_OPAQUE) {
            alphaRef = 0.0f;
        } else if (this->m_curMaterial->blend == M2BLEND_ALPHA_KEY) {
            alphaRef = this->m_curElement->m_alpha * 0.87843138f;
        } else {
            alphaRef = ONE_OVER_255;
        }

        CShaderEffect::SetAlphaRef(alphaRef);
    }

    if (this->m_curType != this->m_prevType || this->m_curMaterial != this->m_prevMaterial) {
        GxRsSet(GxRs_Culling, !(this->m_curMaterial->flags & ModelFileMaterial::F_TWO_SIDED));
        GxRsSet(GxRs_DepthTest, !(this->m_curMaterial->flags & ModelFileMaterial::F_NO_DEPTH_TEST));
        GxRsSet(GxRs_DepthWrite, !(this->m_curMaterial->flags & ModelFileMaterial::F_NO_DEPTH_WRITE));
    }

    M2Element* element = this->m_curElement;

    if (element->m_type > M2_ELEMENT_DOODAD_BATCH) {
        if (this->m_curType != this->m_prevType || this->m_prevElement->m_alpha != element->m_alpha) {
            C4Vector diffuse;
            diffuse.x = 1.0f;
            diffuse.y = 1.0f;
            diffuse.z = 1.0f;
            diffuse.w = element->m_alpha;
            CShaderEffect::SetDiffuse(diffuse);

            C4Vector emissive;
            emissive.x = 0.0f;
            emissive.y = 0.0f;
            emissive.z = 0.0f;
            emissive.w = 0.0f;
            CShaderEffect::SetEmissive(emissive);
        }

        return;
    }

    if (this->m_curType == this->m_prevType && this->m_curShared == this->m_prevShared && this->m_curLocalLighting == this->m_prevLocalLighting && this->m_curMaterial->blend == this->m_prevMaterial->blend && this->m_prevBatch && this->m_curBatch->color == this->m_prevBatch->color && this->m_prevElement->m_alpha == element->m_alpha) {
        if (!(this->m_curModel->m_diffuseColor != this->m_prevModel->m_diffuseColor) && !(this->m_curModel->m_emissiveColor != this->m_prevModel->m_emissiveColor)) {
            return;
        }
    }

    C3Vector diffuse = this->m_curModel->m_diffuseColor;
    C3Vector emissive = this->m_curModel->m_emissiveColor;
    const M2BLEND blend = static_cast<M2BLEND>(this->m_curMaterial->blend);

    if (blend == M2BLEND_MOD || blend == M2BLEND_MOD2X) {
        const float scale = blend == M2BLEND_MOD2X ? 0.5f : 1.0f;
        diffuse.x = 0.0f;
        diffuse.y = 0.0f;
        diffuse.z = 0.0f;
        emissive.x = scale;
        emissive.y = scale;
        emissive.z = scale;
    } else {
        uint32_t colorIndex = this->m_curBatch->color;

        if (colorIndex < this->m_data->colors.size()) {
            const C3Vector& color = this->m_curModel->m_colors[colorIndex].m_colorTrack.m_currentValue;
            diffuse.x = color.x * diffuse.x;
            diffuse.y = color.y * diffuse.y;
            diffuse.z = color.z * diffuse.z;
        }

        if (!this->m_curLocalLighting) {
            emissive.x = emissive.x + diffuse.x;
            emissive.y = emissive.y + diffuse.y;
            emissive.z = emissive.z + diffuse.z;
            diffuse.x = 0.0f;
            diffuse.y = 0.0f;
            diffuse.z = 0.0f;
        }
    }

    C4Vector color;
    color.x = diffuse.x;
    color.y = diffuse.y;
    color.z = diffuse.z;
    color.w = element->m_alpha;
    CShaderEffect::SetDiffuse(color);

    color.x = emissive.x;
    color.y = emissive.y;
    color.z = emissive.z;
    color.w = 0.0f;
    CShaderEffect::SetEmissive(color);
}

void CM2SceneRender::DrawBatch() {
    DebugLog("Batch: model=%s index=%d", this->m_curModel->m_shared->m_fileNameWithoutPath, this->m_curElement->index);

    M2Element* element = this->m_curElement;
    this->m_curBatch = element->m_batch;
    this->m_skinSection = element->m_skinSection;
    this->m_curMaterial = &this->m_data->materials[this->m_curBatch->material];
    element->m_effect->SetCurrent();

    this->SetupLighting();
    this->SetupMaterial();
    this->SetupTextures();

    const uint32_t joined = this->m_curElement->m_flags & M2Element::FLAGS::OPTIMIZED;

    if (this->m_curType != this->m_prevType || this->m_curShared != this->m_prevShared || joined != (this->m_prevElement->m_flags & M2Element::FLAGS::OPTIMIZED) || (joined && this->m_curModel != this->m_prevModel)) {
        this->m_buffersSet = this->m_curModel->SetBuffers();
    }

    if (!this->m_buffersSet) {
        return;
    }

    CShaderEffect::SetShaders(this->m_curElement->m_vertexPermute, this->m_curElement->m_pixelPermute);

    CGxBatch batch;
    batch.m_primType = GxPrim_Triangles;
    batch.m_start = this->m_skinSection->firstIndex;
    batch.m_count = this->m_skinSection->indexCount;

    batch.m_minIndex = this->m_skinSection->firstVertex;
    batch.m_maxIndex = this->m_skinSection->vertexCount + this->m_skinSection->firstVertex - 1;
    uint32_t firstBone;

    if (this->m_curModel->PlaceBones(*this->m_skinSection, firstBone)) {
        g_theGxDevicePtr->DrawBones(&batch, &firstBone, 1);
    }
}

void CM2SceneRender::DrawBatchProj() {
    DebugLog("BatchProj: model=%s index=%d", this->m_curModel->m_shared->m_fileNameWithoutPath, this->m_curElement->index);

    M2Element* element = this->m_curElement;
    this->m_curBatch = element->m_batch;
    this->m_skinSection = element->m_skinSection;

    CAaBox box;
    box.b.x = 0.0f;
    box.b.y = 0.0f;
    box.b.z = 0.0f;
    box.t.x = 0.0f;
    box.t.y = 0.0f;
    box.t.z = 0.0f;
    this->m_curMaterial = &this->m_data->materials[this->m_curBatch->material];

    C44Matrix texMatrix;

    if (!this->m_curModel->GetRegionBounds(*this->m_skinSection, box, texMatrix)) {
        return;
    }

    box.b.z = box.b.z - 2.0f;
    box.t.z = box.t.z + 2.0f;

    C44Matrix depthMatrix;
    depthMatrix.a0 = 0.0f;
    depthMatrix.a1 = 0.0f;
    depthMatrix.a2 = 0.0f;
    depthMatrix.a3 = 0.0f;
    depthMatrix.b0 = 0.0f;
    depthMatrix.b1 = 0.0f;
    depthMatrix.b2 = 0.0f;
    depthMatrix.b3 = 0.0f;
    depthMatrix.c1 = 0.0f;
    depthMatrix.c2 = 0.0f;
    depthMatrix.c3 = 0.0f;
    depthMatrix.d2 = 0.0f;
    depthMatrix.c0 = 1.0f / (box.t.z - box.b.z);
    depthMatrix.d0 = (this->m_scene->m_viewInv.d2 - box.b.z) * depthMatrix.c0;
    depthMatrix.d1 = 0.5f;
    depthMatrix.d3 = 1.0f;

    C3Vector color = this->m_curModel->m_diffuseColor;
    uint32_t colorIndex = this->m_curBatch->color;

    if (colorIndex < this->m_data->colors.size()) {
        const C3Vector& modelColor = this->m_curModel->m_colors[colorIndex].m_colorTrack.m_currentValue;
        color.x = modelColor.x * color.x;
        color.y = modelColor.y * color.y;
        color.z = modelColor.z * color.z;
    }

    color.x = color.x + this->m_curModel->m_emissiveColor.x;
    color.y = color.y + this->m_curModel->m_emissiveColor.y;
    color.z = color.z + this->m_curModel->m_emissiveColor.z;

    CImVector imColor;
    imColor.r = static_cast<uint8_t>(static_cast<int32_t>((color.x >= 0.0f ? (color.x >= 1.0f ? 1.0f : color.x) : 0.0f) * 255.0f));
    imColor.g = static_cast<uint8_t>(static_cast<int32_t>((color.y >= 0.0f ? (color.y >= 1.0f ? 1.0f : color.y) : 0.0f) * 255.0f));
    imColor.b = static_cast<uint8_t>(static_cast<int32_t>((color.z >= 0.0f ? (color.z >= 1.0f ? 1.0f : color.z) : 0.0f) * 255.0f));

    float alpha = this->m_curElement->m_alpha;
    imColor.a = static_cast<uint8_t>(static_cast<int32_t>((alpha < 0.0f ? 0.0f : (alpha >= 1.0f ? 1.0f : alpha)) * 255.0f));

    this->SetupTextures();
    this->SetupLighting();
    this->SetupMaterial();

    CShaderEffect* effect;

    if (g_theGxDevicePtr->m_appRenderStates[GxRs_BlendingMode].mValue.m_data.i[0] == GxBlend_Mod) {
        effect = this->m_curLocalLighting ? this->m_hProjAddEffect : this->m_hProjAddUnlitEffect;
    } else {
        effect = this->m_curLocalLighting ? this->m_hProjOpaqueEffect : this->m_hProjOpaqueUnlitEffect;
    }

    effect->SetCurrent();
    this->SetupBillboardView(*reinterpret_cast<const C3Vector*>(&this->m_scene->m_viewInv.d0));
    CShaderEffect::SetTexMtx_TexGen(GxTexGen_World, texMatrix, 0);
    CShaderEffect::SetTexMtx_TexGen(GxTexGen_World, depthMatrix, 1);
    this->m_scene->m_projectTextureCallback(box, imColor, this->m_curLocalLighting, this->m_scene->m_projectTextureParam, (this->m_curModel->m_runtimeFlags & M2_FLAGS::M2_FORCE_PROJECTED_TEXTURES) != 0);
    g_theGxDevicePtr->XformSetView(s_identity);

    GxXformSet(GxXform_World, s_identity);
}

void CM2SceneRender::DrawBatchDoodad(M2Element* elements, uint32_t* indices) {
    DebugLog("BatchDoodad: model=%s index=%d", this->m_curModel->m_shared->m_fileNameWithoutPath, this->m_curElement->index);

    M2Element* element = this->m_curElement;
    this->m_curBatch = element->m_batch;
    this->m_skinSection = element->m_skinSection;
    this->m_curMaterial = &this->m_data->materials[this->m_curBatch->material];
    CShaderEffect* pEffect = element->m_effect;
    STORM_ASSERT(pEffect != nullptr);
    pEffect->SetCurrent();

    this->SetupLighting();
    this->SetupMaterial();
    this->SetupTextures();

    if (!this->m_curShared->SetBuffers()) {
        return;
    }

    CGxBatch batch;
    batch.m_primType = GxPrim_Triangles;
    batch.m_start = this->m_skinSection->firstIndex;
    batch.m_count = this->m_skinSection->indexCount;
    batch.m_minIndex = 0;
    batch.m_maxIndex = this->m_curShared->GetSkin()->vertexCount - 1;

    CShaderEffect::SetShaders(this->m_curElement->m_vertexPermute, this->m_curElement->m_pixelPermute);
    DrawModelGroup(batch, *this->m_skinSection, this->m_curElement->m_count, [&](uint32_t i) { return elements[indices[i]].m_model; });
}

void CM2SceneRender::DrawRibbon() {
    DebugLog("Ribbon: model=%s index=%d", this->m_curModel->m_shared->m_fileNameWithoutPath, this->m_curElement->index);

    this->m_curMaterial = &ModelDraws::RibbonMaterial(*this->m_data, this->m_curShared->GetDraws().ribbons[this->m_curElement->index]);
    CShaderEffect* pEffect = this->m_hParticleUnlitEffect;
    STORM_ASSERT(pEffect != nullptr);
    pEffect->SetCurrent();
    this->SetupTextures();
    const std::optional<M2DepthFog> fog = this->m_scene->PlaceFogAt(this->m_curModel->m_ribbonEmitters[this->m_curElement->index]->GetPos(), this->m_curModel->m_frameOfReference, *this->m_curLighting);
    this->SetupLighting(fog ? &*fog : nullptr);
    this->SetupMaterial();
    this->SetupBillboardView(C3Vector(0.0f, 0.0f, 0.0f));
    CShaderEffect::SetTexMtx_Identity(0);
    this->m_curModel->m_ribbonEmitters[this->m_curElement->index]->Render(this->m_curModel->m_frameOfReference);
    g_theGxDevicePtr->XformSetView(s_identity);

    GxXformSet(GxXform_World, s_identity);
}

void CM2SceneRender::RenderBatchedParticle(CParticleEmitter2* emitter, CGxBuf* buf, EGxVertexBufferFormat format, uint32_t vertexCount, uint32_t indexCount) {
    CShaderEffect* effect = (emitter->m_particle.material.flags & CParticleMat::FLAGS::LIT) ? this->m_hParticleEffect : this->m_hParticleUnlitEffect;

    g_theGxDevicePtr->RsSet(GxRs_Texture0, TextureGetGxTex(emitter->m_texture, 0, nullptr));
    GxRsSet(GxRs_Texture1, nullptr);
    effect->SetCurrent();
    this->SetupLightingOf(*this->m_curElement->emitter);
    this->SetupMaterial();
    CParticleEmitter2::RenderParticleVertices(buf, format, vertexCount, indexCount);
}

/**
 * The start of DrawBatchedParticle in the original: counts the particle elements from one on that one draw can show.
 *
 * @param numVertices most vertices they can have
 * @return 0 when they have nothing to draw
 */
uint32_t CM2SceneRender::GetParticleBatch(uint32_t index, M2Element* elements, const uint32_t* indices, uint32_t count, uint32_t& numVertices) {
    M2Element* element = &elements[indices[index]];
    CParticleEmitter2* emitter = element->emitter;
    STORM_ASSERT(!emitter->IsModelEmitter());
    EGxVertexBufferFormat format = (emitter->m_particle.material.flags & CParticleMat::FLAGS::LIT) ? GxVBF_PNCT : GxVBF_PCT;
    uint32_t vertexSize = GxVertexSize(format);
    uint32_t materialFlags = emitter->m_particle.material.flags;
    uint32_t materialBlend = emitter->m_particle.material.blendMode;
    CM2Lighting* lighting = element->m_model->m_currentLighting;
    uint32_t live = emitter->m_liveList.m_count;
    uint32_t maxVertices = 0x100000 / vertexSize;
    HTEXTURE texture = emitter->m_texture;
    uint32_t particles = 0x4000 / emitter->m_vertsPerParticle;

    if (particles >= live) {
        particles = live;
    }

    numVertices = particles * emitter->m_vertsPerParticle;

    if (0x4000 / emitter->m_vertsPerParticle < live) {
        live = 0x4000 / emitter->m_vertsPerParticle;
    }

    uint32_t numIndices = live * emitter->m_indicesPerParticle;
    uint32_t batched = 1;

    for (uint32_t i = index + 1; i < count; i++) {
        M2Element* other = &elements[indices[i]];

        if (other->m_type != M2_ELEMENT_PARTICLE || (other->m_flags & M2Element::FLAGS::FILE_PARTICLES)) {
            break;
        }

        CParticleEmitter2* otherEmitter = other->emitter;
        uint32_t otherParticles = 0x4000 / otherEmitter->m_vertsPerParticle;
        uint32_t otherLive = otherEmitter->m_liveList.m_count;

        if (otherParticles >= otherLive) {
            otherParticles = otherLive;
        }

        uint32_t otherVertices = otherParticles * otherEmitter->m_vertsPerParticle;

        if (0x4000 / otherEmitter->m_vertsPerParticle < otherLive) {
            otherLive = 0x4000 / otherEmitter->m_vertsPerParticle;
        }

        uint32_t otherIndices = otherLive * otherEmitter->m_indicesPerParticle;

        if (otherEmitter->m_particle.material.blendMode != materialBlend) {
            break;
        }

        BOOL lit = otherEmitter->m_particle.material.flags & CParticleMat::FLAGS::LIT;

        if (lit != (materialFlags & CParticleMat::FLAGS::LIT) || ((otherEmitter->m_particle.material.flags ^ materialFlags) & CParticleMat::FLAGS::FOGGED) || ((otherEmitter->m_particle.material.flags ^ materialFlags) & CParticleMat::FLAGS::DEPTH_WRITE)) {
            break;
        }

        if ((reinterpret_cast<intptr_t>(otherEmitter->m_texture) - reinterpret_cast<intptr_t>(texture)) >> 2) {
            break;
        }

        if (otherVertices + numVertices > maxVertices) {
            break;
        }

        if (numIndices + otherIndices > 0x20000 || (lit && !CM2SceneRender::LightingColorsMatch(other->m_model->m_currentLighting, lighting))) {
            break;
        }

        batched++;
        numVertices += otherVertices;
        numIndices += otherIndices;
    }

    if (!numVertices || !numIndices) {
        return 0;
    }

    return batched;
}

uint32_t CM2SceneRender::DrawBatchedParticle(uint32_t index, M2Element* elements, uint32_t* indices, uint32_t count) {
    const CM2ParticleBatches::Batch* written = CM2ParticleBatches::Find(this->m_particlePass, index);

    if (written && !written->buf) {
        const std::span<const CM2ParticleBatches::Batch> drawn = CM2ParticleBatches::Draw(*written, this->m_pass);

        if (!drawn.empty()) {
            DebugLog("ParticleBatch");

            // Each batch tells the cache that its model is in use, as if it was drawn alone.
            for (const CM2ParticleBatches::Batch& next : drawn.subspan(1)) {
                this->m_cache->LinkToSharedUpdateList(elements[indices[next.index]].m_model->m_shared);
            }

            // The states are not those of a draw of particles: the next one has to set all of its own.
            this->m_curType = M2_ELEMENT_UNSET;

            return drawn.back().index + drawn.back().emitterCount - 1 - index;
        }

        // Its vertices are written below, as those of a batch that is not there.
        written = nullptr;
    }

    if (written) {
        DebugLog("ParticleBatch");

        if (written->vertices) {
            CParticleEmitter2* emitter = this->m_curElement->emitter;
            CGxMatrixStack& viewStack = g_theGxDevicePtr->m_xforms[GxXform_View];
            C44Matrix view = viewStack.m_mtx[viewStack.m_level];
            EGxVertexBufferFormat format = (emitter->m_particle.material.flags & CParticleMat::FLAGS::LIT) ? GxVBF_PNCT : GxVBF_PCT;

            this->SetupBillboardView(*reinterpret_cast<const C3Vector*>(&this->m_scene->m_viewInv.d0));
            this->RenderBatchedParticle(emitter, written->buf, format, written->vertices, written->vertices / CParticleEmitter2::VERTICES_PER_QUAD * CParticleEmitter2::INDICES_PER_QUAD);
            g_theGxDevicePtr->XformSetView(view);
        }

        return written->emitterCount - 1;
    }

    uint32_t* first = &indices[index];
    uint32_t numVertices;
    uint32_t batched = CM2SceneRender::GetParticleBatch(index, elements, indices, count, numVertices);

    if (!batched) {
        return 0;
    }

    CParticleEmitter2* emitter = this->m_curElement->emitter;
    EGxVertexBufferFormat format = (emitter->m_particle.material.flags & CParticleMat::FLAGS::LIT) ? GxVBF_PNCT : GxVBF_PCT;
    uint32_t vertexSize = GxVertexSize(format);

    DebugLog("ParticleBatch");

    CGxMatrixStack& viewStack = g_theGxDevicePtr->m_xforms[GxXform_View];
    C44Matrix view = viewStack.m_mtx[viewStack.m_level];
    this->SetupBillboardView(*reinterpret_cast<const C3Vector*>(&this->m_scene->m_viewInv.d0));

    CGxBuf* buf = g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, vertexSize, numVertices);
    uint8_t* data = reinterpret_cast<uint8_t*>(g_theGxDevicePtr->BufLock(buf));
    uint32_t actualVertices = 0;
    uint32_t actualIndices = 0;

    for (uint32_t i = 0; i < batched; i++) {
        emitter = elements[first[i]].emitter;
        emitter->Render(this->m_curModel->m_frameOfReference, data, i == 0);
        actualVertices += emitter->m_renderedParticles * emitter->m_vertsPerParticle;
        data += vertexSize * emitter->m_renderedParticles * emitter->m_vertsPerParticle;
        actualIndices += emitter->m_renderedParticles * emitter->m_indicesPerParticle;
    }

    g_theGxDevicePtr->BufUnlock(buf, 0);
    buf->m_hasData = 1;

    if (actualVertices && actualIndices) {
        STORM_ASSERT(actualVertices <= numVertices);
        this->RenderBatchedParticle(emitter, buf, format, actualVertices, actualIndices);
    }

    g_theGxDevicePtr->XformSetView(view);

    return batched - 1;
}

uint32_t CM2SceneRender::DrawParticle(uint32_t index, M2Element* elements, uint32_t* indices, uint32_t count) {
    CParticleEmitter2* emitter = this->m_curElement->emitter;
    uint32_t flags = emitter->m_particle.material.flags;
    ModelFileMaterial material;
    material.flags = static_cast<uint16_t>(ParticleFlagsToM2Flags(flags));
    material.blend = static_cast<uint16_t>(ParticleBlendToM2Blend(emitter->m_particle.material.blendMode));
    this->m_curMaterial = &material;
    this->m_prevMaterial = nullptr;

    if (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_BATCH_PARTICLES) {
        return this->DrawBatchedParticle(index, elements, indices, count);
    }

    CGxTex* gxTex = TextureGetGxTex(emitter->m_texture, 0, nullptr);

    if (!gxTex) {
        return 0;
    }

    DebugLog("Particle: model=%s", this->m_curModel->m_shared->m_fileNameWithoutPath);

    CShaderEffect* effect = (emitter->m_particle.material.flags & CParticleMat::FLAGS::LIT) ? this->m_hParticleEffect : this->m_hParticleUnlitEffect;
    g_theGxDevicePtr->RsSet(GxRs_Texture0, gxTex);
    GxRsSet(GxRs_Texture1, nullptr);
    effect->SetCurrent();
    this->SetupLightingOf(*emitter);
    this->SetupMaterial();
    this->SetupBillboardView(*reinterpret_cast<const C3Vector*>(&this->m_scene->m_viewInv.d0));
    emitter->Render(this->m_curModel->m_frameOfReference, nullptr, 1);
    g_theGxDevicePtr->XformSetView(s_identity);

    GxXformSet(GxXform_World, s_identity);

    return 0;
}

void CM2SceneRender::BeginFixed(const C3Vector& position) {
    this->SetupTextures();
    this->SetupLighting();
    this->SetupMaterial();
    g_theGxDevicePtr->RsSet(GxRs_VertexShader, nullptr);
    g_theGxDevicePtr->RsSet(GxRs_PixelShader, nullptr);
    this->SetupBillboardView(position);
    g_theGxDevicePtr->RsPush();
}

void CM2SceneRender::DrawCallback() {
    DebugLog("Callback");

    this->BeginFixed(C3Vector(0.0f, 0.0f, 0.0f));
    this->m_curModel->m_drawCallback(this->m_curModel, this->m_curModel->m_currentLighting, this->m_curModel->m_drawArg);
    CM2SceneRender::EndFixed();
    CShaderEffect::UpdateProjMatrix();
}

void CM2SceneRender::Draw(M2PASS pass, M2Element* elements, uint32_t* indices, uint32_t count) {
    if (!count) {
        return;
    }

    g_theGxDevicePtr->RsPush();

    CGxMatrixStack& viewStack = g_theGxDevicePtr->m_xforms[GxXform_View];
    C44Matrix view = viewStack.m_mtx[viewStack.m_level];

    for (uint32_t xf = GxXform_Tex0; xf <= GxXform_World; xf++) {
        g_theGxDevicePtr->XformPush(static_cast<EGxXform>(xf));
    }

    g_theGxDevicePtr->XformSetView(s_identity);

    GxXformSet(GxXform_World, s_identity);

    GxRsSet(GxRs_DepthFunc, GxCmp_LEqual);
    GxRsSet(GxRs_PolygonOffset, 0);
    GxRsSet(GxRs_Lighting, 0);
    GxRsSet(GxRs_Fog, 0);
    GxRsSet(GxRs_MatSpecularExp, 0.0f);

    C44Matrix projection;
    GxXformProjNative(projection);

    this->m_matrix = projection.Inverse(projection.Determinant());
    this->m_matrix = this->m_matrix.Transpose();
    CShaderEffect::UpdateProjMatrix();
    CShadowCache::SetShadowMapGenericGlobal();

    this->m_pass = pass;
    this->m_particlePass = 0;
    const bool grouped = pass == M2PASS_0 && this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_GROUP_MODELS;
    const uint32_t groups = grouped ? ModelGroups::Write(*this->m_scene, { elements, this->m_scene->m_elements.m_count }, { indices, count }) : 0;
    const uint32_t byFile = ModelFilePrograms::Write(*this->m_scene, view, { elements, this->m_scene->m_elements.m_count }, { indices, count });
    const uint32_t particlesByFile = ModelFileParticles::Write(*this->m_scene, view, { elements, this->m_scene->m_elements.m_count }, { indices, count });

    if (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_BATCH_PARTICLES) {
        this->m_particlePass = CM2ParticleBatches::Write(this->m_scene, elements, indices, count);
    }

    for (uint32_t i = 0; i < count; i++) {
        M2Element* element = &elements[indices[i]];

        if (element->m_type != M2_ELEMENT_DOODAD_BATCH && (element->m_model->m_runtimeFlags & M2_FLAGS::M2_CULLED) && element->m_type != M2_ELEMENT_PARTICLE) {
            continue;
        }

        // The particles of a newer file: by the particle programs of the player's files, or not at all.
        if (element->m_flags & M2Element::FLAGS::FILE_PARTICLES) {
            if (ModelFileParticles::Draw(particlesByFile, i)) {
                // The next one sets all of its states.
                this->m_prevType = M2_ELEMENT_UNSET;
            }

            continue;
        }

        if (element->m_flags & M2Element::FLAGS::FILE_PROGRAMS) {
            if (const uint32_t places = ModelFilePrograms::Draw(byFile, i)) {
                i += places - 1;
                this->m_prevType = M2_ELEMENT_UNSET;
                continue;
            }

            // What could not be drawn that way is left to the programs of the game, where they have something for it: an effect,
            // or the record of a formula in a group. A batch that only a formula draws is therefore missing in such a frame when its
            // model fades or stands outside the groups, or when its record is late, as it is without the programs of the files.
        }

        if (groups && element->m_flags & M2Element::FLAGS::GROUPED) {
            if (const uint32_t places = ModelGroups::Draw(groups, i)) {
                i += places - 1;
                // The next one sets all of its states.
                this->m_prevType = M2_ELEMENT_UNSET;
                continue;
            }
        }

        // No program of the game does what it asks, and its group could not be drawn.
        if (element->m_type <= M2_ELEMENT_DOODAD_BATCH && !element->m_effect) {
            g_theGxDevicePtr->World()->CountLeftOut(1);
            continue;
        }

        this->m_curElement = element;
        this->m_curType = element->m_type;
        this->m_curModel = element->m_model;
        this->m_curShared = this->m_curModel->m_shared;
        this->m_curLocalLighting = 1;
        this->m_curFogMode = FOG_LIGHTING_COLOR;
        this->m_curBatch = nullptr;
        this->m_skinSection = nullptr;
        this->m_curLighting = this->m_curModel->m_currentLighting;
        this->m_curMaterial = &this->m_defaultMaterial;
        this->m_data = &this->m_curShared->Model();
        this->m_cache->LinkToSharedUpdateList(this->m_curShared);

        switch (this->m_curElement->m_type) {
            case M2_ELEMENT_BATCH:
                this->DrawBatch();
                break;
            case M2_ELEMENT_PROJECTED_BATCH:
                this->DrawBatchProj();
                break;
            case M2_ELEMENT_DOODAD_BATCH:
                this->DrawBatchDoodad(elements, &indices[i]);
                i += this->m_curElement->m_count - 1;
                break;
            case M2_ELEMENT_RIBBON:
                this->DrawRibbon();
                break;
            case M2_ELEMENT_PARTICLE:
                i += this->DrawParticle(i, elements, indices, count);
                break;
            case M2_ELEMENT_CALLBACK:
                this->DrawCallback();
                break;
            default:
                continue;
        }

        this->m_prevElement = this->m_curElement;
        this->m_prevType = this->m_curType;
        this->m_prevModel = this->m_curModel;
        this->m_prevShared = this->m_curShared;
        this->m_curLighting = this->m_prevLighting;
        this->m_prevLocalLighting = this->m_curLocalLighting;
        this->m_prevFogMode = this->m_curFogMode;
        this->m_prevBatch = this->m_curBatch;
        this->m_prevMaterial = this->m_curMaterial;
    }

    for (uint32_t xf = GxXform_Tex0; xf <= GxXform_World; xf++) {
        CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[xf];

        if (stack.m_level) {
            stack.m_level--;
        }

        stack.m_dirty = 1;
    }

    g_theGxDevicePtr->XformSetView(view);
    g_theGxDevicePtr->RsPop();
    GxRsSet(GxRs_Fog, 0);
}
