#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>
#include "engine/models/DetailLevels.h"
#include "engine/models/M2PlaceFogs.h"
#include "engine/models/Types.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/CRange.h"
#include "engine/storm/stpl.h"

class C3Vector;
class CAaBox;
class CImVector;
class CM2Cache;
class CM2Light;
class CM2Lighting;
class CM2Model;
class M2ElementWriter;
class CParticleEmitter2;
class CShaderEffect;

struct ModelBatch;
struct ModelSection;
struct ModelVertex;

class M2HitRec {
    public:
    CM2Model* m_model;
    CRange m_interval; // Near/far distances along the query ray, clamped to its length.
    uint32_t m_priority;
};

struct M2SortItem;

struct M2Element {
    public:
    enum FLAGS : uint32_t {
        NONE = 0x0,
        DEPTH_ONLY = 0x1, // Depth-sorted copy of a transparent batch drawn with color writes off.
        LIQUID_CLIP = 0x2, // Transparent batch above and below liquid; clipped by the liquid plane.
        OPTIMIZED = 0x4, // Uses the model's own optimized vertex and index buffers.
        GROUPED = 0x8, // ModelGroups may draw it with those of other models.
        FILE_PROGRAMS = 0x10, // ModelFilePrograms draws it: its model goes by the programs of the player's files in this frame.
        FILE_PARTICLES = 0x20, // ModelFileParticles draws it, or nothing does: the particles of an emitter of a newer file.
    };

    M2_ELEMENT_TYPE m_type;
    CM2Model* m_model;
    uint32_t m_flags;
    float m_alpha;
    float m_sortDepth;
    float m_depth;
    union {
        int32_t index;
        CParticleEmitter2* emitter;
    };
    uint32_t m_count;
    uint32_t m_doodadKey; // The group it is in. Before the groups are made, where what it has in common with them is kept.
    int32_t m_priorityPlane;
    const ModelBatch* m_batch;
    const ModelSection* m_skinSection;
    CShaderEffect* m_effect;
    uint32_t m_vertexPermute;
    uint32_t m_pixelPermute;
    uint32_t m_shadowValue;
};

/**
 * Tells when arrays that are made again at each frame, and only grow, have kept the memory of one huge frame for long enough.
 *
 * The most a frame asked for in a period is compared with the memory there is, which is freed when it was never a quarter
 * full. The next frames take what they need: it cannot grow and shrink in turns, as each free leaves it four times smaller
 * at least, and one takes a whole period.
 */
struct M2MemoryUse {
    /// Under it, the memory is not worth a free.
    static constexpr uint32_t LEAST = 4096;
    /// Frames of a period.
    static constexpr uint32_t PERIOD = 1024;

    uint32_t m_most = 0;
    uint32_t m_frames = 0;

    /**
     * To be called once for each frame, before its room is made.
     *
     * @param count what the frame asks for
     * @param room  what there is memory for
     * @return whether to free the memory
     */
    bool IsTooMuch(uint32_t count, uint32_t room);
};

class CM2Scene {
    public:
    // Local world-animation,hit-test and callback scopes;M2Element flags are separate.
    enum SCENE_FLAGS : uint32_t {
        NONE = 0,
        WORLD_ANIMATION_ACTIVE = 1,
        HIT_TEST_ACTIVE = 2,
        PROCESSING_CALLBACKS = 4,
    };

    int32_t m_refCount;
    CM2Cache* m_cache;
    CM2Model* m_modelList;
    uint32_t m_time;
    uint32_t m_timeDelta;
    uint32_t m_frameStamp;
    float m_float18;
    uint32_t m_flags;
    CM2Light* m_lightList;
    CM2Light** m_lightGrid;
    CM2Model* m_animateList;
    CM2Model* m_drawList;
    CM2Model* m_particleList;
    TSGrowableArray<M2Element> m_elements;
    TSGrowableArray<uint32_t> m_doodadElements;
    TSGrowableArray<uint32_t> m_passElements [3];
    M2MemoryUse m_elementUse; // Of these lists.
    C44Matrix m_view;
    C44Matrix m_viewInv;
    void (*m_projectTextureCallback)(const CAaBox&, const CImVector&, int32_t, void*, int32_t);
    void* m_projectTextureParam;
    int32_t (*m_projectPositionCallback)(const C3Vector&, float&, void*);
    void* m_projectPositionParam;
    CM2Model* m_hitList;
    M2HitRec* m_hitRecs;
    uint32_t* m_hitOrder;
    uint32_t m_hitCapacity;
    C3Vector* m_hitVerts;
    uint32_t m_hitVertCapacity;
    M2HitRec m_lastHit;
    void* m_lastHitOwner;
    uint32_t m_liquidTypeId;
    uint32_t m_passMask;
    TSGrowableArray<CM2Model*> m_animateRoots; // The models of m_animateList attached to no other, only valid inside Animate.
    /// The fogs of the world the particles and the ribbons have, null for that of their light setting. The owner of the scene sets it.
    const M2PlaceFogs* m_placeFogs = nullptr;
    /// It is the scene of the world: what blends in it reads the lit fog of the view.
    bool m_isWorld = false;

    static uint32_t s_optFlags;

    /// The point lights that shine in this frame, in no order, among those SelectLights finds the nearest of.
    void GatherPointLights(std::vector<const CM2Light*>& lights) const;

    static void __stdcall ComputeElementShaders(M2Element* element);
    static int32_t SortHitNear(uint32_t a, uint32_t b, const void* param);

    CM2Scene(CM2Cache* cache);
    ~CM2Scene();
    void AddParticleElement(CParticleEmitter2* emitter, CM2Model* model, float depth, float alpha, int32_t split, M2ElementWriter& writer);
    void AdvanceTime(uint32_t delta);
    void AllocateSpaceForHitList();

    int32_t IsHitTesting() const {
        return (this->m_flags & HIT_TEST_ACTIVE) != 0;
    }
    // INLINED (12213 name).
    int32_t AllowDirectionalLights() const {
        return !(this->m_flags & WORLD_ANIMATION_ACTIVE);
    }
    int32_t Animate(const C3Vector& cameraPos);
    void BeginHitTest();
    int32_t ComputeRayDirAndLen(const C3Vector& start, const C3Vector& end, float t, float* length, C3Vector* dir);
    CM2Model* CreateModel(const char* fileName, uint32_t flags);
    void Draw(M2PASS pass);
    /**
     * Draws the models of the first pass that our own programs draw in groups into targets that take a distance and a normal in place
     * of a colour, where they are solid or cut out. Between Animate and the draws of the pass, which give the same depth to the bit.
     *
     * @return how many groups it drew
     */
    uint32_t DrawDepths();
    CM2Model* DuplicateModel(CM2Model* model, uint32_t flags);
    void* EndHitTest(const C3Vector& start, const C3Vector& end, float& t, int32_t twoPass);
    void* EndHitTestCollisionWorld(const C3Vector& start, const C3Vector& end, float& t);
    /// Which level of detail each model of the world shows in the main view. After m_animateRoots is made.
    void ChooseLevels(const DetailLevels::View& view);
    /// See M2SceneThreads.h.
    template <class F>
    void ForModels(uint32_t count, uint32_t grain, F&& func);
    M2HitRec* HitTestCollision(const CM2Model* model, uint32_t pass, const C3Vector& dir, float d, const C3Vector& start, M2HitRec* rec, float& t, M2HitRec* best);
    M2HitRec* HitTestGeometry(const CM2Model* model, uint32_t pass, const C3Vector& dir, float d, const C3Vector& start, M2HitRec* rec, float& t, M2HitRec* best);
    void GroupDoodads();
    M2HitRec* IntersectHitTestTriangles(const uint16_t* indices, const uint16_t* end, uint32_t vertexStart, const C3Vector& start, uint32_t pass, M2HitRec* rec, float& t, M2HitRec* best);
    /**
     * Makes the elements of the frame, with what they are sorted by, on the threads of Jobs.
     *
     * @param additiveCount one more for each additive particle element
     */
    void MakeElements(uint32_t& additiveCount);
    /** Makes the elements of a model but those of its particles. For any thread. */
    void MakeModelElements(CM2Model* model, M2ElementWriter& writer);
    /** Makes the elements of the particles of a model. For any thread. */
    void MakeParticleElements(CM2Model* model, M2ElementWriter& writer);
    /**
     * The fog of a particle emitter or a ribbon, by where it is. For any thread, between Animate and the end of the frame.
     *
     * @param place             in the frame of reference
     * @param frameOfReference  null for the world
     * @return none where the scene has no fogs of the world
     */
    std::optional<M2DepthFog> PlaceFogAt(const C3Vector& place, const C44Matrix* frameOfReference, const CM2Lighting& lighting) const;
    void PurgeModelCache();
    void Release();
    void SelectLights(CM2Lighting* lighting);
    void SetFloat18(float value);
    void SetProjectPositionCallback(int32_t (*callback)(const C3Vector&, float&, void*), void* param);
    void SetProjectTextureCallback(void (*callback)(const CAaBox&, const CImVector&, int32_t, void*, int32_t), void* param);
    void SetTime(uint32_t time);
    /**
     * Writes the numbers of the elements of a sorted list. It allocates nothing: it may run on any thread, for a list no other
     * thread uses.
     *
     * @param list has as many places as there are items
     */
    static void SetList(TSGrowableArray<uint32_t>& list, const TSGrowableArray<M2SortItem>& items);
    /**
     * Sorts the lists of the three passes, side by side on the threads of Jobs when they are long.
     *
     * @param additiveCount as MakeElements counted it
     */
    void SortPasses(uint32_t additiveCount);
    uint32_t SphereTestModels(const C3Vector& start, const C3Vector& dir, float length, int32_t frameCheck);
    /// Of a section whose vertices follow one bone each, or one all together.
    void TransformHitTestVertices(const CM2Model* model, std::span<const ModelVertex> vertices, const ModelSection& section, int32_t normals, const C3Vector& dir, float d);
    void TransformHitTestVerticesBlend(const CM2Model* model, std::span<const ModelVertex> vertices, int32_t normals, const C3Vector& dir, float d);
};

extern const uint32_t s_blendModes[3][M2BLEND_COUNT];
extern const uint32_t s_localLighting[M2BLEND_COUNT];

uint32_t ParticleBlendToM2Blend(uint32_t blend);
uint32_t ParticleFlagsToM2Flags(uint32_t flags);
/// The matrix of a vertex from those of its bones, for a section whose vertices name bones.
void M2BlendBoneMatrices(const C44Matrix* bones, const ModelVertex& vertex, C44Matrix* result);
/// Whether M2BlendBoneMatrices gives both the same matrix.
bool M2SameBones(const ModelVertex& a, const ModelVertex& b);
