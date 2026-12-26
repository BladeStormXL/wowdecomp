#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/graphics/device/Types.h"
#include "engine/graphics/particles/ParticleStyle.h"
#include "engine/models/data/ModelData.h"
#include "engine/storm/stpl.h"
#include "engine/math/geometry/C3Spline_Bezier3.h"
#include "engine/math/C33Matrix.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/CImVector.h"
#include "engine/math/cpriorityq.h"
#include "engine/math/crandom.h"
#include "engine/services/Types.h"

class C2Vector;
class CM2Model;
class CM2Scene;
class CParticleEmitter2;
class CRange;
struct CGxBuf;
struct CGxPool;
struct ModelFixed16;
template <class T>
struct ModelLifeTrack;

class CParticle2 {
    public:
    float m_age;
    C3Vector m_position;
    C3Vector m_velocity;
    ModelFixed16 m_lifeSeed;
    uint16_t m_randomSeed;
};

class CParticle2_Model : public CParticle2 {
    public:
    C4Quaternion m_orientation;
    C3Vector m_angularVelocity;
    CM2Model* m_model;

    CParticle2_Model();
    CParticle2_Model(const CParticle2_Model& source);
    ~CParticle2_Model();
};

struct CParticleMat {
    // Positive particle material enables; ModelFileMaterial uses separate inverted flags.
    enum FLAGS : uint32_t {
        NONE = 0,
        LIT = 1,
        FOGGED = 2,
        DEPTH_WRITE = 4,
        DEFAULT = 7,
    };

    uint32_t blendMode;
    uint32_t flags;
};

struct CSortableParticleRecord {
    float dist;
    CParticle2* p;
};

class CSortableParticleQueue : public CPriorityQ<CSortableParticleRecord, CSortableParticleRecord> {
    public:
    CSortableParticleQueue(const uint32_t* params);
    CSortableParticleRecord Pop();
    void Push(float depth, CParticle2* particle);

    static CSortableParticleRecord Pop(CSortableParticleRecord* records, uint32_t used);
    static void Push(CSortableParticleRecord* records, uint32_t used, float depth, CParticle2* particle);
};

class CParticleEmitter2 {
    protected:
    static const float VEL_UPDATE_TIME;
    static const float MIN_ZSOURCE;

    public:
    // First render contribution to GetNumBatches; not a flag of ModelBatch.
    enum BATCH_FLAGS : int32_t {
        BATCH_FIRST_RENDER = 0x1,
    };

    enum PARTICLE_EMITTER_TYPE : int32_t {
        PET_BASE_EMITTER = 0,
        PET_PLANE_EMITTER = 1,
        PET_SPHERE_EMITTER = 2,
        PET_SPLINE_EMITTER = 3,
        PET_NUMS_PETS = 4,
    };

    enum : uint32_t {
        NUM_PARTICLE_KEYS = 2,
        MAX_CHILD_EMITTERS = 4,
    };

    enum : uint32_t {
        MAX_RECURSIVE_PARTICLES = 0x1000,
        RND_TABLE_SIZE = 128,
        RND_TABLE_MASK = 0x7F,
    };

    static const uint32_t VERTICES_PER_QUAD = 4;
    static const uint32_t INDICES_PER_QUAD = 6;
    static const uint32_t INDICES_PER_TRIANGLE = 3;
    static const uint32_t MAX_VERTICES_PER_BATCH = 0x4000;
    static const uint32_t INDEX_BUFFER_CAPACITY = 0x1fff8;

    enum PARTICLE_TYPE : uint32_t {
        PT_QUAD = 0,
        PT_MODEL = 1,
    };

    struct ParticleVertex {
        uint8_t* m_position;
        uint8_t* m_normal;
        uint8_t* m_color;
        uint8_t* m_texCoord;
        uint32_t m_positionStride;
        uint32_t m_normalStride;
        uint32_t m_colorStride;
        uint32_t m_texCoordStride;
        uint32_t m_count;
        C3Vector m_normalValue; // The same for all. A static in the original.
    };

    /** What a drawn particle was when its corners were written, for who draws it with more than the corners hold. */
    struct ParticleSource {
        float age;
        /// Its age to its life, 0 to 1.
        float lifeShare;
        uint16_t seed;
        /// How many corners it wrote.
        uint16_t corners;
    };

    /** From the space of the particles to the view. Statics in the original. */
    struct ParticleXform {
        C44Matrix m_particle;
        C33Matrix m_billboard; // Only set for emitters with USE_BILLBOARD_AXIS.
        C3Vector m_normal;
    };

    struct SimpleKey {
        CImVector m_color;
        int32_t m_deltaR;
        int32_t m_deltaG;
        int32_t m_deltaB;
        int32_t m_deltaA;
        float m_scale;
        float m_deltaScale;
        int32_t m_headCell;
        int32_t m_deltaHeadCell;
        int32_t m_tailCell;
        int32_t m_deltaTailCell;

        SimpleKey();
    };

    struct Params {
        PARTICLE_TYPE particleType;
        float emissionRate;
        float emissionRateVariation;
        float life;
        float lifeVariation;
        float tailLength;
        float speed;
        float gravity;
        float variation;
        float zsource;
        float initialSpin;
        float initialSpinVariation;
        float spin;
        float spinVariation;
        CParticleMat material; // Same blend/flag pair accepted by SetMaterial.
        const ModelLifeTrack<C3Vector>* colorTrack;
        const ModelLifeTrack<ModelFixed16>* alphaTrack;
        const ModelLifeTrack<C2Vector>* scaleTrack;
        float scaleVariationX;
        float scaleVariationY;
        const ModelLifeTrack<uint16_t>* headCellTrack;
        const ModelLifeTrack<uint16_t>* tailCellTrack;
        C3Vector replacementColors [3];
        float simpleMidTime;
        SimpleKey* simpleKeys;

        Params();
    };

    static CGxBuf* s_indexBuf;
    static CGxPool* s_indexPool;
    static uint32_t s_initCount;
    static uint8_t s_noIndexBuffer;
    static CSortableParticleQueue s_pq;
    static float s_rndTable[CParticleEmitter2::RND_TABLE_SIZE];

    static void Destroy();
    static void Init();
    static void __stdcall RenderIndices(CGxBuf* buf);
    static void __stdcall RenderParticleVertices(CGxBuf* buf, EGxVertexBufferFormat format, uint32_t vertexCount, uint32_t indexCount);

    int32_t m_refCount;
    float m_emitAccumulator;
    uint32_t m_textureCellShift;
    float m_textureCellWidth;
    float m_textureCellHeight;
    uint32_t m_priorityPlane;
    /// What the file says of it, for an emitter of a newer file; null for any other. Its particles are drawn by the particle
    /// programs of the player's files and by nothing else.
    const ModelEmitter* m_fileEmitter = nullptr;
    uint32_t m_renderedParticles;
    PARTICLE_EMITTER_TYPE m_emitterType;
    CRndSeed m_random;
    TSGrowableArray<CParticle2> m_particles;
    TSGrowableArray<CParticle2_Model> m_particleModels;
    TSGrowableArray<uint32_t> m_liveList;
    TSGrowableArray<uint32_t> m_freeList;
    private:
    static void RecursiveEmitterModelLoaded(CM2Model* model, void* arg);
    uint32_t m_childEmitterCount;
    CParticleEmitter2* m_childEmitters [CParticleEmitter2::MAX_CHILD_EMITTERS];
    public:
    uint32_t GetChildEmitterCount() const { return this->m_childEmitterCount; } // (inferred)
    CParticleEmitter2* GetChildEmitter(uint32_t index) const { return this->m_childEmitters[index]; } // (inferred)

    CM2Model* m_model;
    CM2Scene* m_scene;
    CM2Model* m_childModel;
    uint32_t m_vertsPerParticle;
    uint32_t m_indicesPerParticle;
    uint32_t unused_0094;
    CParticleEmitter2::Params m_particle;
    uint32_t m_textureRows;
    uint32_t m_textureCols;
    HTEXTURE m_texture;
    uint32_t unused_012C;
    float m_alphaScale;
    uint32_t m_flags;
    uint32_t m_batchFlags;
    float m_twinkleFPS;
    float m_twinkleOnOff;
    float m_twinkleScaleBase;
    float m_twinkleScaleSpan;
    float m_ivelScale;
    float m_tumbleBaseX;
    float m_tumbleSpanX;
    float m_tumbleBaseY;
    float m_tumbleSpanY;
    float m_tumbleBaseZ;
    float m_tumbleSpanZ;
    float m_drag;
    float m_windVectorX;
    float m_windVectorY;
    float m_windVectorZ;
    float m_windTime;
    float m_followIntercept;
    float m_followSlope;
    C44Matrix m_xform;
    C3Vector m_viewPos;
    C3Vector m_parentPosition;
    float m_ivelTimer;
    C3Vector m_parentVelocity;
    float m_xformScale;
    uint32_t unused_01F0;
    C3Vector m_followOffset;
    C3Vector m_burstOffset;
    C3Vector m_billboardAxis;
    /// For the program that makes the quads.
    ParticleStyle m_style;
    private:
    uint32_t m_worldEmitter; // (inferred) Windows only clears this slot.
    float m_viewDist = 0.0f; // Distance to the eye at the last update. A static in the original.

    protected:
    virtual void Sync();
    virtual void CreateParticle(CParticle2& particle, float time, const C44Matrix& transform);
    virtual void CreateParticle(CParticle2_Model& particle, float time, const C44Matrix& transform);
    virtual void DestroyParticle(CParticle2& p);
    public:
    virtual CParticleEmitter2* Clone(int32_t copyParticles) = 0;
    virtual ~CParticleEmitter2();
    virtual void SetWidth(float radius) = 0;
    virtual void SetHeight(float radius) = 0;
    virtual void SetLatitude(float latInRadians) = 0;
    virtual void SetLongitude(float longInRadians) = 0;
    virtual void SetEmissionRate(float particlesPerSecond);

    CParticleEmitter2();
    CParticleEmitter2(const CParticleEmitter2& source, int32_t copyParticles);
    CParticleEmitter2* AddRef();
    /// Where it is: in the world, or in the frame of reference of its particles (IsInWorld).
    C3Vector GetPlace() const { return C3Vector(this->m_xform.d0, this->m_xform.d1, this->m_xform.d2); }
    /// Whether its own matrix goes to the world, whatever the frame of reference.
    bool IsInWorld() const { return (this->m_flags & CParticleEmitter2::RUNTIME_FLAGS::LOCAL_SPACE) != 0; }
    bool BeginRender(uint32_t first);
    void BuildParticleVertices(ParticleVertex& vertex, uint32_t count, const ParticleXform& xform, CSortableParticleRecord* records, ParticleSource* sources = nullptr);
    int32_t BuildVertex(const CParticle2& particle, const ParticleXform& xform, ParticleVertex& vertex);
    void ChangeFrameOfReference(const C44Matrix* matrix);
    void CreateChildEmittersFromModel(CM2Scene* scene, const char* name);
    void DecRef();
    void DetermineIfSimple();
    void EmitParticle(float time, const C44Matrix& transform);
    void FillOutParticleVertex(void* buffer, EGxVertexBufferFormat format, ParticleVertex* vertex);
    uint32_t GetDrawnParticles() const;
    uint32_t GetNumBatches();
    uint32_t GetNumParticleModels();
    uint32_t GetNumPrimitives();
    CM2Model* GetParticleModelInternal(uint32_t& index);
    void GetReplacementColors(CImVector& color0, CImVector& color1, CImVector& color2) const;
    bool IsModelEmitter() const {
        return this->m_particle.particleType == PT_MODEL;
    }
    uint32_t GetSortRecords() const;
    BOOL HasLiveParticles();
    bool IsEmitting() const;
    bool NeedsSerialUpdate() const;
    void InterpolateAllTracks(const CParticle2& particle, CImVector* color, C2Vector* scale, int32_t* headCell, int32_t* tailCell);
    void InterpolateAllTracksSimple(const CParticle2& particle, CImVector* color, C2Vector* scale, int32_t* headCell, int32_t* tailCell);
    CImVector InterpolateColorTrack(float t);
    void PlaceParticleModels(const C44Matrix* frameOfReference);
    void RandomizeSpin(const CParticle2& particle, float* spin, float* spinRate);
    void Render(const C44Matrix* frameOfReference, void* buffer, uint32_t first);
    void RenderParticlesPrep(const C44Matrix* frameOfReference, const C44Matrix& view, ParticleXform& xform);
    void SetChooseRandomTexture(int32_t choose);
    void SetFollowParams(float speed1, float scale1, float speed2, float scale2);
    void SetMaterial(const CParticleMat& material, HTEXTURE texture);
    void SetModel(CM2Scene* scene, const char* name);
    void SetParticleColors(const CImVector& color0, const CImVector& color1, const CImVector& color2);
    void SetParticleStyle(int32_t head, int32_t tail, float tailLength, int32_t clampTail);
    void SetSimpleAlphaKeys();
    void SetSimpleColorKeys();
    void SetSimpleHeadCellKeys();
    void SetSimpleScaleKeys();
    void SetSimpleTailCellKeys();
    void SetTexture(HTEXTURE texture);
    void SetTextureDimensions(uint32_t rows, uint32_t columns);
    void SetTwinkleScale(const CRange& scale);
    void SetZsource(float zsource);
    void Update(float deltaTime, const C44Matrix& transform, const C3Vector& viewPos, const C44Matrix* frameOfReference);
    int32_t UpdateLiveParticle(float deltaTime, CParticle2* particle, uint32_t index);
    void WriteParticles(const ParticleXform& xform, GxVk::ParticleGpu* target, CSortableParticleRecord* records);
    uint32_t WriteVertices(const C44Matrix* frameOfReference, const C44Matrix& view, void* buffer, CSortableParticleRecord* records, ParticleSource* sources = nullptr);

    // Runtime m_flags only; distinct from material, batch and M2 file flags.
    // UNKNOWN bits preserve verified update markers/render exclusion without
    // assigning unsupported original identities.
    enum RUNTIME_FLAGS : uint32_t {
        DATA_EMITTING = 0x1,
        USER_ENABLED = 0x2,
        HEAD = 0x4,
        TAIL = 0x8,
        PROP_PARTICLE_COLOR_SET = 0x10,
        SORT_PARTICLES = 0x20,
        BURST_PENDING = 0x40,
        UNKNOWN_00000080 = 0x80,
        UNKNOWN_00000100 = 0x100,
        LOCAL_SPACE = 0x200,
        TRANSFORM_SCALE = 0x400,
        INHERIT_VELOCITY = 0x800,
        KILL_OUTWARD_PARTICLES = 0x1000,
        EMIT_ALONG_MOTION = 0x2000,
        USE_BILLBOARD_AXIS = 0x4000,
        SPHERE_Z_VELOCITY = 0x8000,
        RANDOM_SPIN_DIRECTION = 0x10000,
        CLAMP_TAIL = 0x20000,
        PROJECT = 0x40000,
        FOLLOW = 0x80000,
        RANDOM_TEXTURE = 0x100000,
        VELOCITY_ALIGNED_HEAD = 0x200000,
        IGNORE_DISTANCE = 0x400000,
        SCALE_VARIATION = 0x800000,
        SIMPLE_TRACKS = 0x1000000,
        UNKNOWN_02000000 = 0x2000000,
        EMISSION_ENABLED_MASK = 0x3,
        INITIAL_FLAGS = 0x6,
    };

    protected:
    /// Calls visit(particle) for the particles one draw shows, in the order they are drawn in.
    template<typename Visit>
    void VisitDrawnParticles(uint32_t count, const ParticleXform& xform, CSortableParticleRecord* records, Visit&& visit);
    float CalcVelocity();
    void InternalUpdate(float elapsedTime, int32_t child);
    int32_t MoveParticle(CParticle2& p, float elapsedTime);
    int32_t MoveParticle(CParticle2_Model& p, float elapsedTime);
    void ProjectParticle(CParticle2& particle);
    int32_t RenderParticle(CParticle2_Model& particle, const C44Matrix* frameOfReference);
    void RenderParticles(const C44Matrix* frameOfReference, void* buffer);
    void StepUpdate(float elapsedTime, int32_t child);
    void UpdateXform(const C44Matrix& transform, const C3Vector& viewPos, const C44Matrix* frameOfReference);

    private:
    void EmitNewParticles(float deltaTime, const C44Matrix& transform);
    uint32_t GetChildAllocation(const CParticleEmitter2* child) const;
    float GetExpectedParticles() const;
    void SyncAllocation(uint32_t count);
    void SyncReserve(uint32_t arraySize, uint32_t oldSize, uint32_t oldReserve);
};

class CPlaneParticleEmitter : public CParticleEmitter2 {
    public:
    float m_width;
    float m_height;
    float m_latitude;
    float m_longitude;

    CPlaneParticleEmitter();
    CPlaneParticleEmitter(const CPlaneParticleEmitter& rhs, int32_t deep);
    protected:
    void CreateParticle(CParticle2& particle, float time, const C44Matrix& transform) override;
    CParticleEmitter2* Clone(int32_t copyParticles) override;
    public:
    ~CPlaneParticleEmitter() override;
    void SetWidth(float radius) override;
    void SetHeight(float radius) override;
    void SetLatitude(float latInRadians) override;
    void SetLongitude(float longInRadians) override;
};

class CSphereParticleEmitter : public CParticleEmitter2 {
    public:
    float m_minRadius;
    float m_maxRadius;
    float m_radiusSpan;
    float m_latitude;
    float m_longitude;

    CSphereParticleEmitter();
    CSphereParticleEmitter(const CSphereParticleEmitter& rhs, int32_t deep);
    protected:
    void CreateParticle(CParticle2& particle, float time, const C44Matrix& transform) override;
    CParticleEmitter2* Clone(int32_t copyParticles) override;
    public:
    ~CSphereParticleEmitter() override;
    void SetWidth(float radius) override;
    void SetHeight(float radius) override;
    void SetLatitude(float latInRadians) override;
    void SetLongitude(float longInRadians) override;
};

class CSplineParticleEmitter : public CParticleEmitter2 {
    public:
    float m_requestedEmissionRate; // Requested rate before multiplication by m_end.
    float m_start; // Normalized arc-length start parameter, set by SetWidth.
    float m_end; // Normalized arc-length end parameter, set by SetHeight; also scales the requested rate.
    float m_latitude; // Random rotation about the spline tangent is scaled by this angle in radians.
    float m_radius; // Local-space position offset scale along the rotated direction, set by SetLongitude.
    int32_t m_emitAtEnd; // The next particle uses m_end after SetHeight changes it.
    C3Spline_Bezier3 m_spline;

    CSplineParticleEmitter();
    CSplineParticleEmitter(const CSplineParticleEmitter& rhs, int32_t deep);
    protected:
    void CreateParticle(CParticle2& particle, float time, const C44Matrix& transform) override;
    CParticleEmitter2* Clone(int32_t copyParticles) override;
    public:
    ~CSplineParticleEmitter() override;
    void SetWidth(float radius) override;
    void SetHeight(float radius) override;
    void SetLatitude(float latInRadians) override;
    void SetLongitude(float radius) override;
    void SetEmissionRate(float particlesPerSecond) override;
    void SetSpline(const C3Vector* points, uint32_t numPoints);
};
