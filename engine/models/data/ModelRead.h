#pragma once

#include <memory>
#include "engine/formats/Chunks.h"
#include "engine/models/data/ModelData.h"
#include "engine/models/data/ModelGeometrySink.h"

namespace Formats {
class FileNames;
}

/**
 * The readers of the files of a model. They run on any thread and touch nothing but their arguments.
 *
 * Which reader runs is decided by what the file holds: a model block of version 264 goes to the reader of the stock
 * files, one of version 272 to 274 to the reader of the newer ones, any other version is refused by name and
 * version. A file is read whole or refused whole: every count, offset, index and track is checked once, here, and
 * the spans of the result are then trusted. The report names the file, the part and the reason.
 */

/**
 * What a reader saw that is neither a fault nor in the structures; for the check tools. All are counts. A reader
 * adds to the notes it is given without a lock: two reads at the same time take notes of their own.
 */
struct ModelReadNotes {
    /// Chunks no list of the reader knows, and the tag of the last one.
    uint32_t unknownChunks = 0;
    uint32_t unknownChunk = 0;
    /// Files named by a number that no table gives a name: the number is kept.
    uint32_t filesWithoutName = 0;
    /// Tracks with more lists of keys than the skeleton has sequences: the lists past them are left empty.
    uint32_t tracksPastSequences = 0;
    /// Lists of keys with a count of times that is not the count of values; the shorter count is kept.
    uint32_t keyCountsOff = 0;
    /// Lists of keys whose times do not go up.
    uint32_t timesOutOfOrder = 0;
    /// Tracks that follow a loop and have more than one list of keys: the first is the one kept.
    uint32_t loopTracksSeveralLists = 0;
    /// Batches that name a colour or a transform the model does not have: read as none.
    uint32_t colorsPastEnd = 0;
    uint32_t transformsPastEnd = 0;
    /// Stages without a weight in the model, read as none: the first stage of a batch, whose weight is the opacity
    /// of the batch, and the later ones.
    uint32_t firstWeightsPastEnd = 0;
    uint32_t laterWeightsPastEnd = 0;
    /// Sections whose sort point moves with a bone the model does not have: bone 0.
    uint32_t centerBonesPastEnd = 0;
    /// Newer models whose list of coordinates is said to name bones for the texture transforms: not kept.
    uint32_t transformsByBone = 0;
    /// Stages of a newer model that does list a set of coordinates for them: not read, the effect says it.
    uint32_t newerCoordinatesListed = 0;
    /// Batches of a newer skin with bits of their second flags that the reader does not keep; all of them count
    /// for a version that does not say what they mean.
    uint32_t secondFlagsLeftOut = 0;
    /// Textures past the end of the list of file numbers: file 0.
    uint32_t texturesWithoutNumber = 0;
    /// Emitters or materials past the end of a chunk that gives each of them something: left at their defaults.
    uint32_t emitterExtrasShort = 0;
    uint32_t emitterGeosetsShort = 0;
    uint32_t materialExtrasShort = 0;
    /// Emitters past the end of the older chunk of extras (EXPT), left at their defaults, and of the chunks that name
    /// their models by number (GPID, RPID), which keep the names of the block.
    uint32_t emitterOldExtrasShort = 0;
    uint32_t emitterGeometryShort = 0;
    uint32_t emitterRecursionShort = 0;
    /// Models of the stock version inside a chunk: read as stock, the chunks beside them are not read.
    uint32_t stockBlocksInChunks = 0;
    /// Lists of keys of the chunks for the sequences of a parent that do not fit their chunk: left empty.
    uint32_t parentKeysPastChunk = 0;
    /// Normals of a collision past those of its faces: left out.
    uint32_t collisionNormalsPastFaces = 0;
    /// Ribbons that name a texture transform past the end of a list: read as none.
    uint32_t ribbonTransformsPastEnd = 0;
    /// Ribbons with a texture or a material the model does not have, and emitters of no known type: not in the lists.
    uint32_t ribbonsLeftOut = 0;
    uint32_t emittersLeftOut = 0;
    /// Textures of emitters past the end of the list: ModelEmitter::NO_TEXTURE.
    uint32_t emitterTexturesPastEnd = 0;
    /// Sequences with a blend out of 0 that takes the time of the blend in, and sequences whose 0 is kept.
    uint32_t blendOutFromIn = 0;
    uint32_t blendOutZeroKept = 0;
    /// Stages whose texture is past the end of the list: kept, the game draws them black.
    uint32_t texturesPastEnd = 0;
    /// Stages of a stock model that lists other coordinates for them than the programs of the game read, 2 among
    /// them, a set no vertex has: they have what is read.
    uint32_t coordinatesOdd = 0;
    /// Stages of a newer model that lists no set of coordinates at their place: the effect of the batch says it.
    uint32_t coordinatesByEffect = 0;
    /// Batches with more than 4 textures, and the most textures met in one.
    uint32_t batchesOverFourTextures = 0;
    uint32_t mostTextures = 0;
    /// Batches of a stock skin whose file gives the effect by its number: kept.
    uint32_t stockEffectsByNumber = 0;
    /// Vertices that name a place past the end of the list of bones of their section: bone 0, or the one they all follow.
    uint32_t bonesPastPalette = 0;
    /// Bones of vertices, without a weight, that are none of the model or cannot be named (MODEL_NAMED_BONES): bone 0.
    uint32_t idleBonesPastEnd = 0;
    /// Sections of a stock skin with a level: the stock client reads their first index in 16 bits.
    uint32_t stockSectionsWithLevel = 0;
    /// Sections whose count of indices is not whole triangles: the count of a section past 65,535 indices, cut.
    uint32_t sectionsNotWholeTriangles = 0;
    /// Vertices whose own bone bytes are not the bones the skin gives them, on a bone with a weight.
    uint32_t vertexBonesDiffer = 0;
    /// Emitters of a stock file with the mark of several textures: read as one texture.
    uint32_t stockEmittersSeveralTextures = 0;
    /// The most bytes of keys a file of keys gave for one byte of its own: above 1 when lists lie on one another.
    double mostKeyBytesPerFileByte = 0.0;
    /// Bytes the readers took for the block of the asset, and how many times the first size was too small.
    uint64_t blockBytes = 0;
    uint32_t blocksMadeTwice = 0;
};

/** What a caller must know of the file of a model before it reads it: the other files to fetch. */
struct ModelFileFacts {
    uint32_t version = 0;
    /// The file is made of chunks, with the model block in one of them.
    bool chunked = false;
    /// The skeleton of its own file (.skel), or 0: it must be read first and given to ReadModel.
    uint32_t skeletonFile = 0;
};

/** Looks at the start of the file of a model. False for a file that is no model, or of a version no reader knows. */
bool ReadModelFacts(Formats::Bytes file, ModelFileFacts& facts, Formats::ReadReport& report);

/** What the reader of a model is given beside the file. */
struct ModelReadContext {
    /// The names of the files named by number; null when the caller has none.
    const Formats::FileNames* names = nullptr;
    /// The skeleton of ModelFileFacts::skeletonFile, already read. It must outlive the model.
    const SkeletonData* skeleton = nullptr;
    ModelReadNotes* notes = nullptr;
};

/**
 * Reads the file of a model.
 *
 * @return    null for a refused file
 */
std::unique_ptr<ModelData> ReadModel(Formats::Bytes file, const ModelReadContext& context, Formats::ReadReport& report);

/** Reads a skeleton of its own file (.skel). */
std::unique_ptr<SkeletonData> ReadSkeleton(Formats::Bytes file, Formats::ReadReport& report, ModelReadNotes* notes = nullptr);

/**
 * Makes one skeleton of a skeleton and of its parent (SkeletonData::parentFile). Its own sequences come first, at their places;
 * those only the parent has, by their id and variation, come after them, on the bones that have the same name hash in both.
 * The bones themselves, their places and their pivots are those of the skeleton.
 *
 * What is made points into both of them: they must outlive it.
 *
 * @return    null when the two do not fit in one
 */
std::unique_ptr<SkeletonData> JoinSkeletons(const SkeletonData& skeleton, const SkeletonData& parent, Formats::ReadReport& report);

/**
 * Reads a skin: one level of detail of a model.
 *
 * @param modelFile    the bytes of the file of the model, which hold the vertices
 * @param sink         receives the geometry; null to check the file only
 * @return             null for a refused file
 */
std::unique_ptr<ModelSkin> ReadModelSkin(Formats::Bytes skinFile, Formats::Bytes modelFile, const ModelData& model, ModelGeometrySink* sink, Formats::ReadReport& report, ModelReadNotes* notes = nullptr);

/**
 * Reads the keys of one sequence from its file (.anim), for the tracks of the model itself, and for those of a
 * skeleton. A model that owns its skeleton reads the same file twice, once for each. A sequence that is an alias has
 * its keys in the file of the sequence it plays.
 *
 * @return    null for a refused file, and for a sequence whose keys the asset already holds
 */
std::unique_ptr<ModelSequenceKeys> ReadModelSequenceKeys(Formats::Bytes file, const ModelData& model, uint32_t sequence, Formats::ReadReport& report, ModelReadNotes* notes = nullptr);
std::unique_ptr<ModelSequenceKeys> ReadSkeletonSequenceKeys(Formats::Bytes file, const SkeletonData& skeleton, uint32_t sequence, Formats::ReadReport& report, ModelReadNotes* notes = nullptr);

/** Reads a set of bones (.bone). */
std::unique_ptr<BoneSetData> ReadBoneSet(Formats::Bytes file, Formats::ReadReport& report, ModelReadNotes* notes = nullptr);
