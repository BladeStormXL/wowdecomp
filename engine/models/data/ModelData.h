#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include "engine/formats/Bytes.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/geometry/CAaBox.h"

/**
 * What the files of a model hold, in structures of the client's own: the model, its skins, its skeleton, the keys of
 * a sequence that are read later, and a set of bones. One reader for each version of the files fills them
 * (ModelRead.h); drawing and animation never ask which version a file was.
 *
 * Nothing here changes once it is ready, so any thread may read it without a lock. The arrays of an asset lie in one
 * block of memory that the asset owns; the spans point into it. A number that names something else (a bone, a
 * texture, a sequence) was checked by the reader, unless the member says that it is kept as the file has it.
 */

using ModelFile = Formats::FileRef;

/** The memory behind the spans of one asset. */
struct ModelBlock {
    struct Free {
        void operator()(std::byte* bytes) const;
    };

    std::unique_ptr<std::byte[], Free> bytes;
    size_t size = 0;
};

/** A number from -1 to 1 in 16 bits: the value is the number times 32767. */
struct ModelFixed16 {
    int16_t value;
};

/** A rotation as the file has it: four numbers of 16 bits, each (number / 32767.5) - 1. Unpacked when read. */
struct ModelPackedQuaternion {
    uint16_t values[4];
};

/** A key of a curve: the value with the tangent that comes in and the one that goes out. */
template <class T>
struct ModelSplineKey {
    T value;
    T inTan;
    T outTan;
};

/** The kinds of values a track may hold. The tracks of one kind are numbered together: ModelTrackBase::slot. */
enum class ModelKeyKind : uint8_t { Vector, PackedQuaternion, Quaternion, Float, Fixed16, Byte, Word, SplineVector, SplineFloat, Count };

template <class T>
struct ModelKeyKindOf;
template <>
struct ModelKeyKindOf<C3Vector> {
    static constexpr ModelKeyKind KIND = ModelKeyKind::Vector;
};
template <>
struct ModelKeyKindOf<ModelPackedQuaternion> {
    static constexpr ModelKeyKind KIND = ModelKeyKind::PackedQuaternion;
};
template <>
struct ModelKeyKindOf<C4Quaternion> {
    static constexpr ModelKeyKind KIND = ModelKeyKind::Quaternion;
};
template <>
struct ModelKeyKindOf<float> {
    static constexpr ModelKeyKind KIND = ModelKeyKind::Float;
};
template <>
struct ModelKeyKindOf<ModelFixed16> {
    static constexpr ModelKeyKind KIND = ModelKeyKind::Fixed16;
};
template <>
struct ModelKeyKindOf<uint8_t> {
    static constexpr ModelKeyKind KIND = ModelKeyKind::Byte;
};
template <>
struct ModelKeyKindOf<uint16_t> {
    static constexpr ModelKeyKind KIND = ModelKeyKind::Word;
};
template <>
struct ModelKeyKindOf<ModelSplineKey<C3Vector>> {
    static constexpr ModelKeyKind KIND = ModelKeyKind::SplineVector;
};
template <>
struct ModelKeyKindOf<ModelSplineKey<float>> {
    static constexpr ModelKeyKind KIND = ModelKeyKind::SplineFloat;
};

/**
 * The keys of one track for one sequence: the times in one array and the values in another, as the search of a key
 * reads the times alone. There are at least as many values as times, and no time without a value: a key found by
 * its time always has its value.
 */
template <class T>
struct ModelKeys {
    std::span<const uint32_t> times;
    std::span<const T> values;
};

struct ModelTrackBase {
    static constexpr uint16_t NO_LOOP = 0xFFFF;

    enum INTERPOLATION : uint16_t {
        STEP = 0,
        LINEAR = 1,
        BEZIER = 2,
        HERMITE = 3,
    };

    uint16_t interpolation = STEP;
    /// The loop of ModelData::globalLoops whose time the track follows in place of a sequence's, or NO_LOOP.
    uint16_t loop = NO_LOOP;
    /// The number of the track among those of its kind in its asset: where its keys are in a ModelSequenceKeys.
    uint32_t slot = 0;
};

/**
 * A value that changes with time. It has one list of keys for each sequence, as many as the file gives: fewer than
 * the sequences when the last ones have none, and one alone for a track that follows a loop. The keys of a sequence
 * that the file of the model does not hold are empty here: they arrive later in a ModelSequenceKeys.
 */
template <class T>
struct ModelTrack : ModelTrackBase {
    std::span<const ModelKeys<T>> sequences;
};

/** A track that has times and no values: the moments an event happens. */
struct ModelTimeTrack : ModelTrackBase {
    std::span<const std::span<const uint32_t>> sequences;
};

/** A value that changes over the life of a particle: the times go from 0 to 1. */
template <class T>
struct ModelLifeTrack {
    std::span<const ModelFixed16> times;
    std::span<const T> values;
};

struct ModelSequence {
    enum FLAGS : uint32_t {
        F_NOT_LOOPING = 0x1,
        F_BLEND_TO_UP = 0x2,
        F_BLEND_FROM_UP = 0x4,
        F_ALIGN_TO_UP = 0x8,
        F_UP_MASK = 0xE,
        /// The keys are in the file of the model, or of the skeleton, and so in the tracks themselves.
        F_KEYS_HELD = 0x20,
        /// The sequence plays the keys of aliasNext.
        F_ALIAS = 0x40,
        /// Set by the reader on a sequence that does not loop, before it clears F_NOT_LOOPING on the sequences the
        /// game always loops (standing, walking, running, swimming and their kin).
        F_SECOND_NOT_LOOPING = 0x80,
        /// A newer file gives the blend in and the blend out as two numbers of their own; a 0 is then a 0.
        F_BLEND_TIMES_APART = 0x200,
    };

    uint16_t id = 0;
    uint16_t variation = 0;
    /// In milliseconds.
    uint32_t duration = 0;
    float moveSpeed = 0.0f;
    uint32_t flags = 0;
    uint32_t frequency = 0;
    uint32_t replayMin = 0;
    uint32_t replayMax = 0;
    /// How long the blend from the sequence before lasts, and the blend to the next one, in milliseconds. A stock
    /// file has one number for both. A newer file has two when F_BLEND_TIMES_APART is set; without it the second
    /// is the first when the file leaves it at 0.
    uint16_t blendTimeIn = 0;
    uint16_t blendTimeOut = 0;
    CAaBox bounds;
    float radius = 0.0f;
    /// The next sequence of the same id, or 0xFFFF.
    uint16_t variationNext = 0xFFFF;
    /// With F_ALIAS: the sequence whose keys this one plays; the chain ends on a sequence that is no alias (checked).
    /// Without F_KEYS_HELD: the next of the sequences that share one file of keys, a ring that comes back to this
    /// one (checked). Else as the file has it.
    uint16_t aliasNext = 0;
};

/**
 * Where a list of keys that an asset does not hold lies in the file of its sequence (.anim): the count and the offset
 * of its times and of its values, as the file of the asset gave them.
 */
struct ModelLateKeys {
    /// The part of the file the offsets count from: all of it, or the chunk of the bones or of the attachments.
    enum PART : uint8_t {
        PART_MODEL = 0,
        PART_BONES = 1,
        PART_ATTACHMENTS = 2,
        PART_COUNT = 3,
    };

    uint8_t part = PART_MODEL;
    /// A ModelKeyKind, or TIMES_ALONE for a track without values.
    uint8_t kind = 0;
    /// Always 0. The lists are copied whole: without it two bytes would hold whatever the memory held before, and two
    /// reads of one file would not give the same bytes.
    uint16_t unused = 0;
    uint32_t slot = 0;
    uint32_t timeCount = 0;
    uint32_t timeOffset = 0;
    uint32_t valueCount = 0;
    uint32_t valueOffset = 0;

    static constexpr uint8_t TIMES_ALONE = static_cast<uint8_t>(ModelKeyKind::Count);
};

/** The bones of a skeleton, one array a field. A bone is named by its place in them, in 16 bits. */
struct ModelBones {
    static constexpr uint16_t NO_PARENT = 0xFFFF;

    enum FLAGS : uint32_t {
        F_IGNORE_PARENT_TRANSLATION = 0x1,
        F_IGNORE_PARENT_SCALE = 0x2,
        F_IGNORE_PARENT_ROTATION = 0x4,
        F_BILLBOARD = 0x8,
        F_BILLBOARD_LOCK_X = 0x10,
        F_BILLBOARD_LOCK_Y = 0x20,
        F_BILLBOARD_LOCK_Z = 0x40,
        F_PROCEDURAL = 0x80,
        F_TRANSFORMED = 0x200,
        F_IGNORE_PARENT_ROTATION_SCALE = 0x6,
        F_IGNORE_PARENT_PARTS = 0x7,
        F_BILLBOARDS = 0x78,
        /// The bone has keys, or a matrix the game gives it.
        F_MOVES = 0x280,
        F_MOVES_WITHOUT_KEYS = 0x2F8,
    };

    /// What the bone is for the game (an arm, the head, the root), or -1.
    std::span<const int32_t> keyBone;
    std::span<const uint32_t> flags;
    /// A bone earlier in the list, or NO_PARENT (checked: one pass in order can build every matrix).
    std::span<const uint16_t> parent;
    std::span<const uint16_t> distanceToParent;
    std::span<const uint32_t> nameHash;
    std::span<const C3Vector> pivot;
    std::span<const ModelTrack<C3Vector>> translation;
    std::span<const ModelTrack<ModelPackedQuaternion>> rotation;
    std::span<const ModelTrack<C3Vector>> scale;

    uint32_t Count() const {
        return static_cast<uint32_t>(flags.size());
    }
};

struct ModelAttachment {
    uint32_t id = 0;
    uint16_t bone = 0;
    uint16_t unknown = 0;
    C3Vector position;
    ModelTrack<uint8_t> visible;
};

/** How many tracks of each kind an asset has: the lengths of the lists of a ModelSequenceKeys for it. */
struct ModelTrackCounts {
    uint32_t byKind[static_cast<size_t>(ModelKeyKind::Count)] = {};
    uint32_t timeTracks = 0;
};

/**
 * What moves a model: its sequences, its loops, its bones and the points things are attached to. A file of its own
 * (.skel) when several models share it, else read from the file of the model and owned by it; the same structure in
 * both cases. A skeleton with a parent has the sequences of the parent it has none of its own for: JoinSkeletons.
 */
struct SkeletonData {
    ModelBlock block;

    std::span<const ModelSequence> sequences;
    /// For each of the last sequences, those that come from the parent: its place in the list of the parent. The chunks
    /// that a model has for its parent count by that list.
    std::span<const uint16_t> parentSequences;
    /// The first sequence of an id, by id; 0xFFFF for none.
    std::span<const uint16_t> sequenceLookup;
    /// The length of each loop, in milliseconds.
    std::span<const uint32_t> globalLoops;
    ModelBones bones;
    /// The bone of each meaning, by KEY_BONE_ID; 0xFFFF for none.
    std::span<const uint16_t> keyBones;
    std::span<const ModelAttachment> attachments;
    std::span<const uint16_t> attachmentLookup;
    /// The files of the keys of the sequences that are read later, when the files are named by number. The file
    /// of a sequence is looked for by its id and variation in one list, whole: that of the model, or this one when
    /// it is empty. A sequence that list does not have has no file: the other is not asked, but for a sequence of the
    /// parent, whose file is in this one. A stock model has no list: the file is named after the model, its
    /// id in four digits and its variation in two (model0060-00.anim).
    struct KeysFile {
        uint16_t id;
        uint16_t variation;
        uint32_t file;
    };
    std::span<const KeysFile> keysFiles;
    /// The sets of bones (.bone) of the skeleton, by number.
    std::span<const uint32_t> boneSetFiles;
    /// The skeleton that has the sequences and the files of keys this one lacks, or 0.
    uint32_t parentFile = 0;
    /// Whether the files of its keys keep bones, attachments and the rest apart (a skeleton of its own file).
    bool keysInParts = false;
    ModelTrackCounts tracks;
    /// For each sequence whose keys are read later, where the lists of its keys are in its file; empty for the
    /// others.
    std::span<const std::span<const ModelLateKeys>> lateKeys;
    /// Bones that move without a key: the billboards and the bones the game drives.
    uint16_t drivenBones = 0;

    static constexpr uint16_t NONE = 0xFFFF;

    /// The place of a sequence in the list of the parent, or NONE for one of the skeleton itself.
    uint16_t ParentSequence(size_t sequence) const {
        const size_t own = sequences.size() - parentSequences.size();
        return sequence >= own && sequence < sequences.size() ? parentSequences[sequence - own] : NONE;
    }

    /// The first sequence of an id, or NONE.
    uint16_t FindSequence(uint32_t id) const {
        const uint32_t places = static_cast<uint32_t>(sequenceLookup.size());

        if (!places) {
            for (uint32_t i = 0; i < sequences.size(); i++) {
                if (sequences[i].id == id) {
                    return static_cast<uint16_t>(i);
                }
            }

            return NONE;
        }

        uint32_t place = id % places;

        // The walk is back at its start after 6 times the places: a list without a free place has no other end.
        for (uint64_t step = 1; step <= uint64_t{ 6 } * places; step++) {
            const uint16_t index = sequenceLookup[place];

            if (index >= sequences.size() || sequences[index].id == id) {
                return index < sequences.size() ? index : NONE;
            }

            place = static_cast<uint32_t>((place + step * step) % places);
        }

        return NONE;
    }

    /// The place in attachments of the one with a meaning, or NONE.
    uint16_t FindAttachment(uint32_t id) const {
        return id < attachmentLookup.size() && attachmentLookup[id] < attachments.size() ? attachmentLookup[id] : NONE;
    }
};

struct ModelTexture {
    enum FLAGS : uint32_t {
        F_WRAP_U = 0x1,
        F_WRAP_V = 0x2,
    };

    /// 0: the file below. Else a texture the game gives: the skin of a creature, the hair, a cape.
    uint32_t kind = 0;
    /// The wrap is of this entry, not of the image: two entries may name one image and repeat otherwise.
    uint32_t flags = 0;
    ModelFile file;
};

struct ModelFileMaterial {
    enum FLAGS : uint16_t {
        F_UNLIT = 0x1,
        F_UNFOGGED = 0x2,
        F_TWO_SIDED = 0x4,
        F_NO_DEPTH_TEST = 0x8,
        F_NO_DEPTH_WRITE = 0x10,
        /// The mouse finds the surface through a test that leaves out the others that are blended.
        F_HIT_TEST_BLENDED = 0x20,
        F_NO_SHADOW_CAST = 0x40,
        /// The surface casts a shadow with any blend.
        F_BLENDED_SHADOW_CAST = 0x80,
        F_NO_SHADOW_RECEIVE = 0x100,
        /// Those the state of a draw follows.
        F_DRAW_STATE_MASK = 0x1F,
    };

    /// As the file has them, and F_UNLIT on every blend from 5 on: the client sets it when it reads.
    uint16_t flags = 0;
    /// 0 to 7.
    uint16_t blend = 0;
};

struct ModelColor {
    ModelTrack<C3Vector> color;
    ModelTrack<ModelFixed16> alpha;
};

struct ModelTextureTransform {
    ModelTrack<C3Vector> translation;
    ModelTrack<C4Quaternion> rotation;
    ModelTrack<C3Vector> scale;
};

struct ModelEvent {
    uint32_t id = 0;
    uint32_t data = 0;
    uint16_t bone = 0;
    uint16_t unknown = 0;
    C3Vector position;
    ModelTimeTrack enabled;
};

struct ModelLight {
    uint16_t type = 0;
    /// 0xFFFF: none.
    uint16_t bone = 0;
    C3Vector position;
    ModelTrack<C3Vector> ambientColor;
    ModelTrack<float> ambientIntensity;
    ModelTrack<C3Vector> diffuseColor;
    ModelTrack<float> diffuseIntensity;
    ModelTrack<float> attenuationStart;
    ModelTrack<float> attenuationEnd;
    ModelTrack<uint8_t> visible;
};

struct ModelCamera {
    uint32_t type = 0;
    /// Of a stock file. A newer file has a track, and here the first key of it, or 0.
    float fieldOfView = 0.0f;
    float farClip = 0.0f;
    float nearClip = 0.0f;
    ModelTrack<ModelSplineKey<C3Vector>> positions;
    C3Vector positionBase;
    ModelTrack<ModelSplineKey<C3Vector>> targetPositions;
    C3Vector targetPositionBase;
    ModelTrack<ModelSplineKey<float>> roll;
    /// Empty in a stock file. Like fieldOfView, the angle of the diagonal of the picture, in radians.
    ModelTrack<ModelSplineKey<float>> fieldOfViewTrack;
};

struct ModelRibbon {
    uint32_t id = 0;
    uint16_t bone = 0;
    uint16_t unknown = 0;
    C3Vector position;
    /// Numbers of ModelData::textures and of ModelData::materials. The reader leaves out a ribbon that names one past their end.
    std::span<const uint16_t> textures;
    std::span<const uint16_t> materials;
    ModelTrack<C3Vector> color;
    ModelTrack<ModelFixed16> alpha;
    ModelTrack<float> heightAbove;
    ModelTrack<float> heightBelow;
    float edgesPerSecond = 0.0f;
    /// In seconds.
    float edgeLifetime = 0.0f;
    float gravity = 0.0f;
    uint16_t textureRows = 0;
    uint16_t textureCols = 0;
    ModelTrack<uint16_t> textureSlot;
    ModelTrack<uint8_t> visible;
    int16_t priorityPlane = 0;
    /// Of a newer file, kept as the file has it: a number of a colour whose list is not known. 0 in a stock file.
    int8_t colorNumber = 0;
    /// A number of ModelData::textureTransforms that moves the texture of the ribbon, or NONE. Only a newer model
    /// with ModelData::F_RIBBON_TEXTURE_TRANSFORMS names one.
    uint16_t textureTransform = 0xFFFF;
};

struct ModelEmitter {
    static constexpr uint32_t MAX_TEXTURES = 3;
    static constexpr uint16_t NO_TEXTURE = 0xFFFF;

    /// Values of emitterType. The reader leaves out an emitter with any other.
    enum TYPE : uint8_t {
        TYPE_PLANE = 1,
        TYPE_SPHERE = 2,
        TYPE_SPLINE = 3,
    };

    enum FLAGS : uint32_t {
        F_UNLIT = 0x1,
        F_SORT_PARTICLES = 0x2,
        F_VELOCITY_ALIGNED_HEAD = 0x4,
        F_UNFOGGED = 0x8,
        F_LOCAL_SPACE = 0x10,
        F_TRANSFORM_SCALE = 0x20,
        F_INHERIT_VELOCITY = 0x40,
        F_KILL_OUTWARD_PARTICLES = 0x80,
        F_SPHERE_Z_VELOCITY = 0x100,
        F_RANDOM_SPIN_DIRECTION = 0x200,
        F_CLAMP_TAIL = 0x400,
        F_EMIT_ALONG_MOTION = 0x800,
        F_USE_BILLBOARD_AXIS = 0x1000,
        F_PROJECT = 0x2000,
        F_FOLLOW = 0x4000,
        F_BURST = 0x8000,
        F_RANDOM_TEXTURE = 0x10000,
        F_HEAD = 0x20000,
        F_TAIL = 0x40000,
        F_SCALE_VARIATION = 0x80000,
        /// The keys of the gravity are a direction and a strength packed in four bytes, not a number.
        F_PACKED_GRAVITY = 0x800000,
        /// The emitter has three textures: textures and the members that follow them.
        F_SEVERAL_TEXTURES = 0x10000000,
    };

    uint32_t id = 0;
    uint32_t flags = 0;
    C3Vector position;
    uint16_t bone = 0;
    /// Numbers of ModelData::textures, or NO_TEXTURE for one the model does not have; one, or three for F_SEVERAL_TEXTURES.
    uint16_t textures[MAX_TEXTURES] = {};
    uint8_t textureCount = 1;
    uint8_t blend = 0;
    uint8_t emitterType = 0;
    /// It comes from a newer file: the particle programs of the player's files draw it, and nothing else does.
    bool newer = false;
    /// The file gave extraZSource, colorScale and alphaScale: the first stands for the z source of the record.
    bool hasExtras = false;
    uint16_t color = 0;
    /// The scale of the second and of the third texture: a fixed point number, 2 bits then 5.
    uint8_t textureScale[2] = {};
    int16_t priorityPlane = 0;
    uint16_t rows = 0;
    uint16_t cols = 0;
    /// A model drawn for each particle, and a model whose emitters each particle carries.
    ModelFile geometryModel;
    ModelFile recursionModel;
    ModelTrack<float> speed;
    ModelTrack<float> variation;
    ModelTrack<float> latitude;
    ModelTrack<float> longitude;
    /// Four bytes a key: a number, or with F_PACKED_GRAVITY a packed vector, kept as the file has them.
    ModelTrack<float> gravity;
    ModelTrack<float> life;
    float lifeVariation = 0.0f;
    ModelTrack<float> emissionRate;
    float emissionRateVariation = 0.0f;
    ModelTrack<float> width;
    ModelTrack<float> length;
    ModelTrack<float> zSource;
    ModelLifeTrack<C3Vector> colorTrack;
    ModelLifeTrack<ModelFixed16> alphaTrack;
    ModelLifeTrack<C2Vector> scaleTrack;
    C2Vector scaleVariation;
    ModelLifeTrack<uint16_t> headCells;
    ModelLifeTrack<uint16_t> tailCells;
    float tailLength = 0.0f;
    float twinkleSpeed = 0.0f;
    float twinklePercent = 0.0f;
    float twinkleScaleMin = 0.0f;
    float twinkleScaleMax = 0.0f;
    float inheritVelocityScale = 0.0f;
    float drag = 0.0f;
    float baseSpin = 0.0f;
    float baseSpinVariation = 0.0f;
    float spin = 0.0f;
    float spinVariation = 0.0f;
    CAaBox tumble;
    C3Vector wind;
    float windTime = 0.0f;
    float followSpeed1 = 0.0f;
    float followScale1 = 0.0f;
    float followSpeed2 = 0.0f;
    float followScale2 = 0.0f;
    std::span<const C3Vector> spline;
    ModelTrack<uint8_t> visible;

    // What only a newer file has; the neutral values in a stock one.
    /// How fast the second and the third texture scroll: the middle and the range, fixed point numbers of 6 bits
    /// then 9, x then y.
    uint16_t scrollMiddle[2][2] = {};
    uint16_t scrollRange[2][2] = {};
    /// A depth the particles start from, and what multiplies their colour and their opacity.
    float extraZSource = 0.0f;
    float colorScale = 1.0f;
    float alphaScale = 1.0f;
    /// The alpha under which a pixel is left out, over the life of a particle. Empty: the rule of the blend.
    ModelLifeTrack<ModelFixed16> alphaCutoff;
    /// The two bytes the file gives each emitter beside its materials.
    uint8_t materialExtra[2] = {};
    /// The geoset that shows or hides the emitter, 0 for none.
    uint16_t geoset = 0;
};

/// How many bones a vertex can name, in 8 bits: the first ones of the skeleton.
constexpr uint32_t MODEL_NAMED_BONES = 256;

/** A part of a skin drawn in one piece. Its vertices and indices are in the geometry of the skin. */
struct ModelSection {
    uint16_t id = 0;
    /// How many bones its vertices name, 0 to 4. With 0 all follow `bone`, and it is the one they name
    /// when it is below MODEL_NAMED_BONES, else they name bone 0.
    uint16_t boneInfluences = 0;
    uint32_t firstVertex = 0;
    uint32_t vertexCount = 0;
    /// In the indices of the geometry of the skin, where the sections follow one another.
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    /// A bone of the skeleton (checked): the one every vertex follows when boneInfluences is 0. Else 0, and the
    /// vertices name their bones themselves. A model without bones still has one matrix, that of the model itself:
    /// 0 names it, here and in centerBone.
    uint16_t bone = 0;
    /// Where the list of bones the file gave the section started in the lists of the model, and how long it was.
    /// Not a bone, and nothing is read through it: two sections with the same place shared a list, and the
    /// original sorts its draws by it to change the bones of the card less often.
    uint16_t boneListPlace = 0;
    uint16_t boneCount = 0;
    /// The bone the sort point moves with (checked; one past the bones of the model is read as bone 0).
    uint16_t centerBone = 0;
    C3Vector center;
    C3Vector sortCenter;
    float sortRadius = 0.0f;
};

/** One texture of a batch. */
struct ModelTextureStage {
    static constexpr uint16_t NONE = 0xFFFF;

    /// A number of ModelData::textures. One past the end of the list is kept: the game draws it black.
    uint16_t texture = NONE;
    /// A number of ModelData::textureTransforms, or NONE.
    uint16_t transform = NONE;
    /// A number of ModelData::textureWeights, or NONE, which counts as 1. The weight of the first stage is the
    /// opacity of the whole batch. The weight of a later stage concerns its own texture alone, in the effects that
    /// take one; that second part is read from the files and is not proved for every effect. A stock batch has one
    /// weight, repeated on its stages. Most newer models list one weight: their later stages have NONE.
    uint16_t weight = NONE;
    /// The set of coordinates of the vertex this texture reads, 0 or 1. ENVIRONMENT: made from the normal.
    /// BY_EFFECT: always in a newer model, and only there. Any other value decides alone, and
    /// ModelBatch::EFFECT_SECOND_COORDINATES is not to be asked; only with BY_EFFECT does the effect say the set.
    /// For a stock model it is what the programs of the game read, not always what the model lists. One texture has
    /// the second set for anything listed but 0 and the environment. Two textures have the first set then the
    /// second, whatever is listed; beside an environment the other one has the first set
    /// (GetModelEffect, and the programs of vertices it names). What the model lists is not kept, and the
    /// client asks it when it merges batches: see ModelBatch::effect.
    uint8_t coordinates = 0;
    /// A copy of the wrap of the texture entry: ModelTexture::F_WRAP_U and F_WRAP_V.
    uint8_t wrap = 0;

    static constexpr uint8_t ENVIRONMENT = 0xFF;
    static constexpr uint8_t BY_EFFECT = 0xFE;
};

struct ModelBatch {
    static constexpr uint16_t NONE = 0xFFFF;
    /// The rest of `effect` is the number of an effect when this bit is set.
    static constexpr uint16_t EFFECT_BY_NUMBER = 0x8000;
    /// Those of the stock client, with that bit.
    static constexpr uint16_t EFFECT_STOCK_OPAQUE_MOD2X_NA_ALPHA = 0x8001;
    static constexpr uint16_t EFFECT_STOCK_OPAQUE_ADD_ALPHA = 0x8002;
    static constexpr uint16_t EFFECT_STOCK_OPAQUE_ADD_ALPHA_ALPHA = 0x8003;
    /// Two of the newer clients: from the first texture to the second and to the third, by their weights.
    static constexpr uint16_t EFFECT_CROSSFADE = 0x8012;
    static constexpr uint16_t EFFECT_MASKED_CROSSFADE = 0x8016;
    /// In an effect without EFFECT_BY_NUMBER: the last texture reads the second set of coordinates. Of use for a
    /// newer batch alone, see ModelTextureStage::coordinates: a stock one may read that set without it. It does not
    /// apply to a newer batch with a texture laid by the environment, the first or the second: the other one then
    /// reads the first set.
    static constexpr uint16_t EFFECT_SECOND_COORDINATES = 0x4000;
    /// In an effect without EFFECT_BY_NUMBER: how a texture is combined (0 opaque, 1 modulate, 2 decal, 3 add,
    /// 4 modulate twice, 5 fade, 6 modulate twice and leave the alpha, 7 add and leave the alpha), and the bit
    /// beside it for a texture laid by the environment.
    static constexpr uint16_t EFFECT_COMBINER_MASK = 0x7;
    static constexpr uint16_t EFFECT_ENVIRONMENT = 0x8;

    enum FLAGS : uint16_t {
        F_SORT_NEAR = 0x1,
        F_SORT_FAR = 0x2,
        F_PROJECTED_TEXTURE = 0x4,
        F_NO_HIT_TEST = 0x8,
        F_DRAWS_IN_GROUPS = 0x10,
        F_NO_PROJECTED_TEXTURE_RECEIVE = 0x20,
        F_FILE_MASK = 0xFF,
        /// A decal laid on what is under it.
        F_PROJECTED_DECAL = 0x200,
        /// The fade on the edges of ModelExtras::edgeFades applies.
        F_EDGE_FADE = 0x400,
        /// `effect` has the meaning of the stock client. Set by the reader on every batch of a stock skin, and on no
        /// other: it is not a flag of the file.
        F_STOCK_EFFECT = 0x800,
    };

    uint16_t section = 0;
    uint16_t material = 0;
    /// A number of ModelData::colors, or NONE.
    uint16_t color = NONE;
    int8_t priority = 0;
    uint8_t layer = 0;
    /// How the textures are combined. The form is one, the meaning is not: F_STOCK_EFFECT says which of the two
    /// clients numbered it, and some stock programs have no equal among the newer ones.
    ///
    /// Without EFFECT_BY_NUMBER, bits 4 to 7 are for the first texture and bits 0 to 3 for the second, each an
    /// EFFECT_COMBINER_MASK and an EFFECT_ENVIRONMENT, with EFFECT_SECOND_COORDINATES:
    ///   stock, one texture     0 Opaque, 2 Decal, 3 Add, 4 Mod2x, 5 Fade, any other Mod
    ///   newer, one texture     0 Opaque, any other Mod
    ///   stock, two textures    0 is Opaque and 1 is Mod, and after either the second is 0 Opaque, 3 Add, 4 Mod2x,
    ///                          6 Mod2xNA, 7 AddNA, any other Mod. 3 then 1 is Add_Mod, 4 then 1 Mod_Mod2x, 4 then 4
    ///                          Mod2x_Mod2x. The client has no program for the other pairs and draws them as Mod_Mod;
    ///                          no file of the game has one
    ///   newer, two textures    0 is Opaque and any other Mod, and the second is as above, but for 3 and 7 after
    ///                          Opaque: both are Opaque_AddAlpha, which adds the second texture times its alpha.
    ///                          The stock Opaque_Add and Opaque_AddNA add it whole
    ///
    /// With EFFECT_BY_NUMBER, the rest is a number:
    ///   stock                  1 Opaque_Mod2xNA_Alpha, 2 Opaque_AddAlpha, 3 Opaque_AddAlpha_Alpha, whose second
    ///                          texture is laid by the environment; 0 is not drawn
    ///   newer                  a number of the table of effects, where the same three are 0, 1 and 2
    ///
    /// A newer file holds the value. For a stock file the reader computes it from the blend of the material, the
    /// combiners of the model and the coordinates. The client then draws some batches of a stock section together as
    /// one (FindDrawnBatches), which is where its numbers come from: no file has one. That is left to whoever
    /// draws, and the batches are here as the file has them. The batch that stands for the others keeps the stock
    /// number with F_STOCK_EFFECT, or takes that number less one without it. The stock number 0 of those merged into
    /// it has no less one: they are left out.
    ///
    /// The client chooses what to merge by the coordinates the model lists, which are not kept. Whoever merges asks
    /// ModelTextureStage::coordinates in their place: 0 for a listed 0, ENVIRONMENT for a listed environment. It
    /// answers as the list does but in one case: the first of two textures, when the second is laid by the
    /// environment, has 0 here for a listed 1 or 2 too, and the client then does not merge where this test would. No
    /// file of the game has such a batch among those the client could merge.
    uint16_t effect = 0;
    uint16_t flags = 0;
    uint8_t stageCount = 0;
    /// In ModelSkin::stages.
    uint32_t firstStage = 0;
};

/**
 * The vertex the reader hands over: 48 bytes, the layout of the file. A bone is named by its number in the model, in
 * a byte. Each of the four numbers is a bone of the model, also where the weight is 0: they can be read without a check.
 * In a model without bones they are 0.
 */
struct ModelVertex {
    C3Vector position;
    uint8_t weights[4];
    uint8_t bones[4];
    C3Vector normal;
    C2Vector texCoords[2];
};

/**
 * What a batch that casts a shadow needs, when the file gives it: a newer skin. Only the section is checked; the
 * texture, the colour and the weight are kept as the file has them.
 */
struct ModelShadowBatch {
    uint8_t flags = 0;
    uint8_t flags2 = 0;
    uint16_t unknown = 0;
    uint16_t section = 0;
    uint16_t texture = 0;
    uint16_t color = 0;
    uint16_t weight = 0;
};

/**
 * One level of detail of a model. Its vertices and indices do not stay here: the reader gives them once to a
 * ModelGeometrySink, before the bytes of the file go.
 */
struct ModelSkin {
    ModelBlock block;

    std::span<const ModelSection> sections;
    std::span<const ModelBatch> batches;
    std::span<const ModelTextureStage> stages;
    std::span<const ModelShadowBatch> shadowBatches;
    uint32_t vertexCount = 0;
    uint32_t indexCount = 0;
    /// Where the vertices of the skin start in those of the model: 0 for the first level of detail.
    uint32_t firstModelVertex = 0;
    /// Of a stock skin: how many bones a draw may name, 256, 64, 53 or 21. 0 in a newer one.
    uint32_t boneCountMax = 0;
};

/** What few models have. */
struct ModelExtras {
    /// How a material goes away where its surface is seen along its side.
    struct EdgeFade {
        /// The cosines of the angle between the surface and the eye where the surface is whole, and where it is gone.
        float wholeCosine;
        float goneCosine;
        float power;
        uint16_t unknownC;
        uint16_t material;
        uint8_t unknown10[8];
    };
    /// How a blended material goes away near what is behind it: the share of it that is seen is
    /// clamp((depth behind - depth of the surface) * rate, 0, 1) ^ power, both depths along the view, in yards of the world.
    struct DepthFade {
        float rate;
        float power;
        uint32_t material;
        uint32_t unknownC;  ///< 0 in every file read so far
    };
    struct LightDetail {
        /// In the one room compared with the newer client, the lights that have it, those of the chandeliers, light
        /// nothing around them, only their flames show. Taken to hold everywhere; what else it says is not known.
        static constexpr uint16_t F_LIGHTS_NOTHING = 0x8;

        uint16_t flags;
        uint16_t scale;              ///< a half float
        uint16_t diffuseMultiplier;  ///< a half float
        uint16_t unknown6;
        uint32_t unknown8;
    };
    struct TexturedLight {
        float unknown0;
        float unknown4;
        int32_t texture;
        int32_t unknownC;
    };
    struct Level {
        uint16_t unknown0;
        /// Of the levels, the whole model too.
        uint16_t count;
        /// The triangles for a square yard of the whole model: counted again on some thirty files.
        float density;
        /// By the level, the last for those past it: the emitters of the bones with the flag 0x10000 moved left by this stop.
        uint8_t particleBoneLevel[4];
        uint32_t unknownC;
    };
    struct BoundsOfParent {
        CAaBox box;
        float radius;
    };

    std::span<const EdgeFade> edgeFades;
    /// One a material at most, with a rate and a power that are finite and above 0: the reader leaves the others out.
    std::span<const DepthFade> depthFades;
    std::span<const LightDetail> lightDetails;
    std::span<const TexturedLight> texturedLights;
    /// The levels of detail the file announces, when it does.
    const Level* level = nullptr;
    /// The physics the file carries, and the collision of a piece of furniture: the bytes of their chunks, for
    /// their own readers.
    std::span<const std::byte> physics;
    std::span<const std::byte> furnitureCollision;
    /// Chunks kept as bytes for readers of their own: DPIV, whose meaning is not known, the values of a waterfall
    /// effect (WFV1 to WFV3) and the alpha by distance (NERF).
    std::span<const std::byte> unknownDpiv;
    std::span<const std::byte> waterfall;
    uint32_t waterfallVersion = 0;
    std::span<const std::byte> alphaByDistance;
    /// What a model that borrows the sequences of another gives for them: bounds, the times of its events, the
    /// ids of the animations it leaves out (ModelSequence::id, not places in the list of sequences), and its own
    /// texture weights.
    std::span<const BoundsOfParent> parentSequenceBounds;
    std::span<const ModelTimeTrack> parentEvents;
    std::span<const uint16_t> parentSequencesLeftOut;
    std::span<const ModelTrack<ModelFixed16>> parentTextureWeights;
    /// The file of its physics, or 0.
    uint32_t physicsFile = 0;

    /**
     * Whether a light of the model shines on what is around it.
     * @param light its place in ModelData::lights; one without a detail shines
     */
    bool Shines(size_t light) const {
        return light >= lightDetails.size() || !(lightDetails[light].flags & LightDetail::F_LIGHTS_NOTHING);
    }
};

struct ModelData {
    enum FLAGS : uint32_t {
        F_TILT_X = 0x1,
        F_TILT_Y = 0x2,
        F_TILT_MASK = 0x3,
        /// Only the tint of the model itself colours it, not that of what it is attached to.
        F_OWN_TINT_ONLY = 0x4,
        F_OWN_COMBINERS = 0x8,
        F_SORT_BY_DISTANCE = 0x10,
        /// The list of coordinates of the file names bones for the texture transforms. That list is not kept.
        F_TEXTURE_TRANSFORMS_BY_BONE = 0x800,
        /// A ribbon may name a texture transform: ModelRibbon::textureTransform.
        F_RIBBON_TEXTURE_TRANSFORMS = 0x20000,
    };

    ModelBlock block;

    /// The texts the file refs point into; the first byte is a zero, so that a name of 0 is the empty text.
    std::span<const char> names;
    /// The name the file gives itself, in names.
    uint32_t name = 0;
    uint32_t flags = 0;
    /// The files are named by number: the textures, the skins, the keys.
    bool filesByNumber = false;

    /// Never null. The model's own, or the one of the file `skeletonFile` names, which the caller gave the reader
    /// and must keep alive as long as the model: the model does not own it.
    const SkeletonData* skeleton = nullptr;
    std::unique_ptr<SkeletonData> ownSkeleton;
    uint32_t skeletonFile = 0;

    std::span<const ModelTexture> textures;
    /// The first texture of each kind the game replaces; 0xFFFF for none.
    std::span<const uint16_t> textureReplacements;
    std::span<const ModelFileMaterial> materials;
    /// Two bytes the file gives each material, when it gives them: empty in most models.
    std::span<const uint16_t> materialExtras;
    std::span<const ModelColor> colors;
    std::span<const ModelTrack<ModelFixed16>> textureWeights;
    std::span<const ModelTextureTransform> textureTransforms;
    /// The combiners a stock model with F_OWN_COMBINERS lists. The reader of a skin has already put them into
    /// ModelBatch::effect: nothing has to read this list to draw.
    std::span<const uint16_t> textureCombiners;
    std::span<const ModelEvent> events;
    std::span<const ModelLight> lights;
    std::span<const ModelCamera> cameras;
    std::span<const uint16_t> cameraLookup;
    std::span<const ModelRibbon> ribbons;
    std::span<const ModelEmitter> emitters;

    std::span<const uint16_t> collisionIndices;
    std::span<const C3Vector> collisionPositions;
    std::span<const C3Vector> collisionNormals;
    CAaBox bounds;
    float radius = 0.0f;
    CAaBox collisionBounds;
    float collisionRadius = 0.0f;

    /// How many skins the model has, the lower levels of detail of a newer model after the others.
    uint32_t skinCount = 0;
    /// Their files when they are named by number: skinCount of them, then those of the lower levels.
    std::span<const uint32_t> skinFiles;
    /// The files of the keys of the sequences and the sets of bones the file of the model names, by number.
    std::span<const SkeletonData::KeysFile> keysFiles;
    std::span<const uint32_t> boneSetFiles;
    /// Null in most models.
    const ModelExtras* extras = nullptr;
    /// The tracks of the model itself: those of the skeleton are counted there.
    ModelTrackCounts tracks;
    /// As SkeletonData::lateKeys, for the tracks of the model itself and by the sequences of its skeleton.
    std::span<const std::span<const ModelLateKeys>> lateKeys;
    uint32_t vertexCount = 0;

    const char* Name(ModelFile file) const {
        return names.data() + file.name;
    }

    /// The box of the model while it plays a sequence: a model gives its own for those of the parent of its skeleton.
    const CAaBox& SequenceBounds(size_t sequence) const {
        const uint16_t place = skeleton->ParentSequence(sequence);
        return extras && place < extras->parentSequenceBounds.size() ? extras->parentSequenceBounds[place].box : skeleton->sequences[sequence].bounds;
    }

    /// The first event with an id, or null.
    const ModelEvent* FindEvent(uint32_t id) const {
        for (const ModelEvent& event : events) {
            if (event.id == id) {
                return &event;
            }
        }

        return nullptr;
    }
};

/**
 * The keys of one sequence that the file of the model does not hold, for every track of one asset: a block of its
 * own, made when the file of the sequence is read. The asset does not change; whoever animates looks here first for
 * the sequences that came later.
 */
struct ModelSequenceKeys {
    ModelBlock block;

    uint32_t sequence = 0;
    std::span<const ModelKeys<C3Vector>> vectors;
    std::span<const ModelKeys<ModelPackedQuaternion>> packedQuaternions;
    std::span<const ModelKeys<C4Quaternion>> quaternions;
    std::span<const ModelKeys<float>> floats;
    std::span<const ModelKeys<ModelFixed16>> fixed16s;
    std::span<const ModelKeys<uint8_t>> bytes;
    std::span<const ModelKeys<uint16_t>> words;
    std::span<const ModelKeys<ModelSplineKey<C3Vector>>> splineVectors;
    std::span<const ModelKeys<ModelSplineKey<float>>> splineFloats;
    std::span<const std::span<const uint32_t>> times;

    std::span<const ModelKeys<C3Vector>> Of(const C3Vector*) const { return vectors; }
    std::span<const ModelKeys<ModelPackedQuaternion>> Of(const ModelPackedQuaternion*) const { return packedQuaternions; }
    std::span<const ModelKeys<C4Quaternion>> Of(const C4Quaternion*) const { return quaternions; }
    std::span<const ModelKeys<float>> Of(const float*) const { return floats; }
    std::span<const ModelKeys<ModelFixed16>> Of(const ModelFixed16*) const { return fixed16s; }
    std::span<const ModelKeys<uint8_t>> Of(const uint8_t*) const { return bytes; }
    std::span<const ModelKeys<uint16_t>> Of(const uint16_t*) const { return words; }
    std::span<const ModelKeys<ModelSplineKey<C3Vector>>> Of(const ModelSplineKey<C3Vector>*) const { return splineVectors; }
    std::span<const ModelKeys<ModelSplineKey<float>>> Of(const ModelSplineKey<float>*) const { return splineFloats; }

    /// The keys of a track of the asset the block was read for. A track that follows a loop has none here.
    template <class T>
    ModelKeys<T> Keys(const ModelTrack<T>& track) const {
        const std::span<const ModelKeys<T>> list = this->Of(static_cast<const T*>(nullptr));
        return track.slot < list.size() ? list[track.slot] : ModelKeys<T>();
    }
};

/** A set of bones (.bone): a pose of some of the bones of a skeleton, for a look of a character. */
struct BoneSetData {
    ModelBlock block;

    /// Numbers of bones in the skeleton, each more than the one before. The reader does not know the skeleton: one may be past its end.
    std::span<const uint16_t> bones;
    /// One for each bone: four rows of four numbers, the last one the move. The last column is 0, 0, 0, 1.
    std::span<const float> matrices;
};
