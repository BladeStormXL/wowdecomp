#ifndef ENGINE_SOURCE_MODEL2_M2DATA_H
#define ENGINE_SOURCE_MODEL2_M2DATA_H

#include <cstddef>
#include <cstdint>
#include "engine/models/Types.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/CRange.h"

template <class T>
class M2Array {
    public:
    uint32_t count;
    uint32_t offset;

    T& operator[](uint32_t index) const;
    T* Data() const;
    void Relocate(const void* base);
    void Set(const T* data);
};

class fixed16 {
    public:
    int16_t m_value;

    fixed16() = default;
    fixed16(float value);
};

class ubyte4 {
    public:
    uint8_t b [4];

    uint8_t operator[](uint32_t index) const;
    operator uint32_t() const;
};

template <class T>
class M2SplineKey {
    public:
    T m_value;
    T m_inTan;
    T m_outTan;
};

class M2CompQuat {
    public:
    uint16_t m_values [4];
};

class M2TrackBase {
    public:
    M2TRACKTYPE m_trackType;
    uint16_t m_loopIndex;
    M2Array<M2Array<uint32_t> > m_sequenceTimes;
};

template <class T>
class M2Track : public M2TrackBase {
    public:
    M2Array<M2Array<T> > m_sequenceKeys;
};

template <class T>
class M2PartTrack {
    public:
    M2Array<fixed16> m_times;
    M2Array<T> m_values;
};

class M2Bounds {
    public:
    CAaBox m_extent;
    float m_radius;
};

class M2Loop {
    public:
    uint32_t m_length;
};

class M2Sequence {
    public:
    // Sequence flags, including runtime loading state; names reconstructed from current consumers.
    enum FLAGS : uint32_t {
        NONE = 0,
        NON_LOOPING = 1,
        BLEND_TO_UP = 2,
        BLEND_FROM_UP = 4,
        ALIGN_TO_UP = 8,
        LOAD_PENDING = 0x10,
        LOADED = 0x20,
        ALIAS = 0x40,
        SECONDARY_NON_LOOPING = 0x80,
        UP_VECTOR_MASK = 0xe,
        LOAD_STATE_MASK = 0x30,
    };

    uint16_t id;
    uint16_t variationIndex;
    uint32_t duration;
    float moveSpeed;
    uint32_t flags;
    uint32_t frequency;
    CiRange replay;
    uint32_t blendTime;
    M2Bounds bounds;
    uint16_t variationNext;
    uint16_t aliasNext;
};

class M2CompBone {
    public:
    // File and runtime bone controls; names reconstructed from transform consumers.
    enum FLAGS : uint32_t {
        NONE = 0,
        IGNORE_PARENT_TRANSLATION = 1,
        IGNORE_PARENT_SCALE = 2,
        IGNORE_PARENT_ROTATION = 4,
        BILLBOARD = 8,
        BILLBOARD_LOCK_X = 0x10,
        BILLBOARD_LOCK_Y = 0x20,
        BILLBOARD_LOCK_Z = 0x40,
        PROCEDURAL_TRANSFORM = 0x80,
        TRANSFORMED = 0x200,
        PARENT_OVERRIDE_MASK = 7,
        PARENT_ROTATION_SCALE_MASK = 6,
        BILLBOARD_MASK = 0x78,
        LOCAL_TRANSFORM_MASK = 0x280,
        DYNAMIC_TRANSFORM_MASK = 0x2f8,
    };

    uint32_t boneId;
    FLAGS flags;
    uint16_t parentIndex;
    uint16_t uDistToParent;
    uint32_t boneNameCRC;
    M2Track<C3Vector> translationTrack;
    M2Track<M2CompQuat> rotationTrack;
    M2Track<C3Vector> scaleTrack;
    C3Vector pivot;
};

class M2VertexPNT2 {
    public:
    C3Vector m_position;
    C3Vector m_normal;
    C2Vector m_texcoord [2];
};

class M2Vertex {
    public:
    C3Vector m_position;
    ubyte4 m_weights;
    ubyte4 m_indices;
    C3Vector m_normal;
    C2Vector m_texcoord [2];
};

class M2Color {
    public:
    M2Track<C3Vector> m_color;
    M2Track<fixed16> m_alpha;
};

class M2Texture {
    public:
    M2TEXTURETYPE m_type;
    uint32_t m_flags;
    M2Array<char> m_filename;
};

class M2TextureWeight {
    public:
    M2Track<fixed16> m_weight;
};

class M2TextureTransform {
    public:
    M2Track<C3Vector> m_translation;
    M2Track<C4Quaternion> m_rotation;
    M2Track<C3Vector> m_scaling;
};

class M2Material {
    public:
    // Material flags; names reconstructed from rendering, hit-test and shadow consumers.
    enum FLAGS : uint16_t {
        NONE = 0,
        UNLIT = 1,
        UNFOGGED = 2,
        TWO_SIDED = 4,
        NO_DEPTH_TEST = 8,
        NO_DEPTH_WRITE = 0x10,
        HIT_TEST_NON_OPAQUE = 0x20,
        NO_SHADOW_CAST = 0x40,
        ALLOW_BLENDED_SHADOW_CAST = 0x80,
        NO_SHADOW_RECEIVE = 0x100,
        UNLIT_TWO_SIDED = 5,
        RENDER_STATE_MASK = 0x1f,
    };

    uint16_t m_flags;
    M2BLEND m_blendMode;
};

class M2Attachment {
    public:
    uint32_t id;
    uint16_t boneIndex;
    uint16_t unused_0006;
    C3Vector position;
    M2Track<uint8_t> animateAttached;
};

class M2Event {
    public:
    uint32_t m_eventId;
    uint32_t m_data;
    uint16_t m_bone;
    uint16_t unused_000A;
    C3Vector m_position;
    M2TrackBase m_enabled;
};

class M2Light {
    public:
    uint16_t m_type;
    uint16_t m_bone;
    C3Vector m_position;
    M2Track<C3Vector> m_ambientColor;
    M2Track<float> m_ambientIntensity;
    M2Track<C3Vector> m_diffuseColor;
    M2Track<float> m_diffuseIntensity;
    M2Track<float> m_attenuationStart;
    M2Track<float> m_attenuationEnd;
    M2Track<uint8_t> m_visibility;
};

class M2Camera {
    public:
    uint32_t m_type;
    float m_fieldOfView;
    float m_farClip;
    float m_nearClip;
    M2Track<M2SplineKey<C3Vector> > m_positions;
    C3Vector m_positionBase;
    M2Track<M2SplineKey<C3Vector> > m_targetPositions;
    C3Vector m_targetPositionBase;
    M2Track<M2SplineKey<float> > m_roll;
};

class M2Ribbon {
    public:
    uint32_t m_ribbonId;
    uint16_t m_boneIndex;
    uint16_t unused_0006;
    C3Vector m_position;
    M2Array<uint16_t> m_textureIndices;
    M2Array<uint16_t> m_materialIndices;
    M2Track<C3Vector> m_colorTrack;
    M2Track<fixed16> m_alphaTrack;
    M2Track<float> m_heightAboveTrack;
    M2Track<float> m_heightBelowTrack;
    float m_edgesPerSecond;
    float m_edgeLifetime;
    float m_gravity;
    uint16_t m_textureRows;
    uint16_t m_textureCols;
    M2Track<uint16_t> m_textureSlotTrack;
    M2Track<uint8_t> m_visibilityTrack;
    int16_t m_priorityPlane;
    uint16_t unused_00AE;
};

class M2Particle {
    public:
    // Serialized particle controls; separate from runtime emitter and material flags.
    enum FLAGS : uint32_t {
        NONE = 0,
        UNLIT = 1,
        SORT_PARTICLES = 2,
        VELOCITY_ALIGNED_HEAD = 4,
        UNFOGGED = 8,
        LOCAL_SPACE = 0x10,
        TRANSFORM_SCALE = 0x20,
        INHERIT_VELOCITY = 0x40,
        KILL_OUTWARD_PARTICLES = 0x80,
        SPHERE_Z_VELOCITY = 0x100,
        RANDOM_SPIN_DIRECTION = 0x200,
        CLAMP_TAIL = 0x400,
        EMIT_ALONG_MOTION = 0x800,
        USE_BILLBOARD_AXIS = 0x1000,
        PROJECT = 0x2000,
        FOLLOW = 0x4000,
        BURST = 0x8000,
        RANDOM_TEXTURE = 0x10000,
        HEAD = 0x20000,
        TAIL = 0x40000,
        SCALE_VARIATION = 0x80000,
    };

    // Constructor tags read from the file byte; other values keep their existing fall-through.
    enum EMITTER_TYPE : uint8_t {
        PET_PLANE = 1,
        PET_SPHERE = 2,
        PET_SPLINE = 3,
    };

    uint32_t m_particleId;
    FLAGS m_flags;
    C3Vector m_position;
    uint16_t m_boneIndex;
    uint16_t m_textureIndex;
    M2Array<char> m_geometryMdl;
    M2Array<char> m_recursionMdl;
    M2PARTICLEBLENDMODE m_blendMode;
    EMITTER_TYPE m_emitterType;
    uint16_t m_colorIndex;
    uint16_t unused_002C;
    int16_t m_priorityPlane;
    uint16_t m_rows;
    uint16_t m_cols;
    M2Track<float> m_speedTrack;
    M2Track<float> m_variationTrack;
    M2Track<float> m_latitudeTrack;
    M2Track<float> m_longitudeTrack;
    M2Track<float> m_gravityTrack;
    M2Track<float> m_lifeTrack;
    float m_lifeVariation;
    M2Track<float> m_emissionRateTrack;
    float m_emissionRateVariation;
    M2Track<float> m_widthTrack;
    M2Track<float> m_lengthTrack;
    M2Track<float> m_zsourceTrack;
    M2PartTrack<C3Vector> m_colorTrack;
    M2PartTrack<fixed16> m_alphaTrack;
    M2PartTrack<C2Vector> m_scaleTrack;
    C2Vector m_scaleVariation;
    M2PartTrack<uint16_t> m_headCellTrack;
    M2PartTrack<uint16_t> m_tailCellTrack;
    float m_tailLength;
    float m_twinkleFPS;
    float m_twinkleOnOff;
    CRange m_twinkleScale;
    float m_ivelScale;
    float m_drag;
    float m_initialSpin;
    float m_initialSpinVariation;
    float m_spin;
    float m_spinVariation;
    CAaBox m_tumble;
    C3Vector m_windVector;
    float m_windTime;
    float m_followSpeed1;
    float m_followScale1;
    float m_followSpeed2;
    float m_followScale2;
    M2Array<C3Vector> m_spline;
    M2Track<uint8_t> m_visibilityTrack;
};

class M2Batch {
    public:
    // File and runtime batch controls; keep the mutable byte carrier raw.
    enum FLAGS : uint8_t {
        NONE = 0,
        SORT_NEAR_SURFACE = 1,
        SORT_FAR_SURFACE = 2,
        PROJECTED_TEXTURE = 4,
        NO_HIT_TEST = 8,
        DOODAD_BATCHABLE = 0x10,
        NO_PROJECTED_TEXTURE_RECEIVE = 0x20,
        SURFACE_SORT_MASK = 3,
        MULTI_SAMPLE_VERTICES = 0x40,
    };

    // Runtime m_shader word (CM2Shared::SubstituteSimpleShaders): bits 4..7 hold the first
    // texture's M2COMBINER op and bits 0..3 the second's. With SPECIAL set, the low bits index
    // the fixed effects in CM2Shared::GetEffect, named here after their pixel shaders.
    enum SHADER_ID : uint16_t {
        TEX_COORD_1 = 0x4000, // The last texture samples texture coord set 1 (SetVertices(1)).
        SPECIAL = 0x8000,
        SPECIAL_INDEX_MASK = 0x7FFF,
        SPECIAL_COMBINED = 0x8000, // Merged into the preceding batch; GetEffect returns nullptr.
        SPECIAL_OPAQUE_MOD2XNA_ALPHA = 0x8001,
        SPECIAL_OPAQUE_ADDALPHA = 0x8002,
        SPECIAL_OPAQUE_ADDALPHA_ALPHA = 0x8003,
    };

    uint8_t m_flags;
    int8_t m_priorityPlane;
    uint16_t m_shader;
    uint16_t m_skinSectionIndex;
    uint16_t m_geosetIndex;
    uint16_t m_colorIndex;
    uint16_t m_materialIndex;
    uint16_t m_materialLayer;
    uint16_t m_textureCount;
    uint16_t m_textureComboIndex;
    uint16_t m_textureCoordComboIndex;
    uint16_t m_textureWeightComboIndex;
    uint16_t m_textureTransformComboIndex;
};

class M2SkinSection {
    public:
    uint32_t skinSectionId;
    uint16_t vertexStart;
    uint16_t vertexCount;
    uint16_t indexStart;
    uint16_t indexCount;
    uint16_t boneCount;
    uint16_t boneComboIndex;
    uint16_t boneInfluences;
    uint16_t centerBoneIndex;
    C3Vector centerPosition;
    C3Vector sortCenterPosition;
    float sortRadius;
};

class M2Data {
    public:
    // File options and runtime ownership bits; keep the mutable carrier raw.
    enum FLAGS : uint32_t {
        NONE = 0,
        ALIGN_UP_KEEP_Y_HORIZONTAL = 1,
        UNKNOWN_2 = 2,
        LOCAL_TINT_ONLY = 4,
        HAS_TEXTURE_COMBINER_COMBOS = 8,
        SORT_BY_DISTANCE = 0x10,
        OWNS_TEXTURE_COMBOS = 0x20,
        OWNS_TEXTURE_TRANSFORM_COMBOS = 0x40,
        UP_ALIGNMENT_MASK = 3,
        RUNTIME_ALLOCATION_MASK = 0x60,
    };

    static const uint32_t MAGIC = 0x3032444D; // 'MD20'
    static const uint32_t VERSION = 0x108; // the only version M2Init accepts

    uint32_t magic;
    uint32_t version;
    M2Array<char> name;
    uint32_t flags;
    M2Array<M2Loop> loops;
    M2Array<M2Sequence> sequences;
    M2Array<uint16_t> sequenceIdxHashById;
    M2Array<M2CompBone> bones;
    M2Array<uint16_t> boneIndicesById;
    M2Array<M2Vertex> vertices;
    uint32_t numSkinProfiles;
    M2Array<M2Color> colors;
    M2Array<M2Texture> textures;
    M2Array<M2TextureWeight> textureWeights;
    M2Array<M2TextureTransform> textureTransforms;
    M2Array<uint16_t> textureIndicesById;
    M2Array<M2Material> materials;
    M2Array<uint16_t> boneCombos;
    M2Array<uint16_t> textureCombos;
    M2Array<uint16_t> textureCoordCombos;
    M2Array<uint16_t> textureWeightCombos;
    M2Array<uint16_t> textureTransformCombos;
    M2Bounds bounds;
    M2Bounds collisionBounds;
    M2Array<uint16_t> collisionIndices;
    M2Array<C3Vector> collisionPositions;
    M2Array<C3Vector> collisionFaceNormals;
    M2Array<M2Attachment> attachments;
    M2Array<uint16_t> attachmentIndicesById;
    M2Array<M2Event> events;
    M2Array<M2Light> lights;
    M2Array<M2Camera> cameras;
    M2Array<uint16_t> cameraIndicesById;
    M2Array<M2Ribbon> ribbons;
    M2Array<M2Particle> particles;
    M2Array<uint16_t> textureCombinerCombos;
};

class M2SkinProfile {
    public:
    uint32_t magic;
    M2Array<uint16_t> vertices;
    M2Array<uint16_t> indices;
    M2Array<ubyte4> bones;
    M2Array<M2SkinSection> skinSections;
    M2Array<M2Batch> batches;
    uint32_t boneCountMax;
};

template <class T>
inline T& M2Array<T>::operator[](uint32_t index) const {
    return this->Data()[index];
}

template <class T>
inline T* M2Array<T>::Data() const {
    return reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(this) + static_cast<intptr_t>(static_cast<int32_t>(this->offset)));
}

template <class T>
inline void M2Array<T>::Relocate(const void* base) {
    this->Set(this->count ? reinterpret_cast<const T*>(static_cast<const uint8_t*>(base) + this->offset) : nullptr);
}

template <class T>
inline void M2Array<T>::Set(const T* data) {
    this->offset = data ? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(data) - reinterpret_cast<uintptr_t>(this)) : 0;
}

#endif
