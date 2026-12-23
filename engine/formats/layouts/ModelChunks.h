#ifndef ENGINE_FORMATS_LAYOUTS_MODELCHUNKS_H
#define ENGINE_FORMATS_LAYOUTS_MODELCHUNKS_H

#include "engine/formats/Chunks.h"

#include <array>

/// Every chunk of the files of a model (.m2 with its chunks around the model block, .skin, .skel, .anim, .bone) with
/// the size of its records, the arrays of the model block and of a skin, and what the client does with each.
/// The layouts were first written for the public headers of an extension kit by the same author (GPL-3.0-or-later).
/// A size that no file read so far has shown is not checked: a file is not refused on a size nobody has proved.
namespace Formats::Models {

/// The model block starts with this magic and a version: 264 in the stock files, 272 to 274 in the modern ones.
inline constexpr uint32_t MAGIC_MD20 = 0x3032444D;
inline constexpr uint32_t STOCK_VERSION = 264;
inline constexpr uint32_t FIRST_MODERN_VERSION = 272;
inline constexpr uint32_t LAST_MODERN_VERSION = 274;
/// The flag of the header that adds the last array of the header.
inline constexpr uint32_t FLAG_TEXTURE_COMBINER_COMBOS = 0x8;
inline constexpr size_t HEADER_VERSION = 0x04;
inline constexpr size_t HEADER_FLAGS = 0x10;
inline constexpr size_t HEADER_SKIN_PROFILES = 0x44;
inline constexpr size_t HEADER_SIZE = 0x130;

/// An array of the model block: a count and an offset from the start of the block, at `offset` of the header.
struct HeaderArray {
    uint32_t offset;
    uint32_t recordSize;
    const char* name;
};

/// The arrays of the header. Two record sizes depend on the version: a camera is 0x64 bytes in the stock files and
/// 0x74 in the modern ones, a particle emitter 0x1DC and 0x1EC.
inline constexpr HeaderArray HEADER_ARRAYS[] = {
    { 0x08, 1, "Name" },                 { 0x14, 4, "GlobalLoops" },
    { 0x1C, 0x40, "Sequences" },         { 0x24, 2, "SequenceLookup" },
    { 0x2C, 0x58, "Bones" },             { 0x34, 2, "KeyBoneLookup" },
    { 0x3C, 0x30, "Vertices" },          { 0x48, 0x28, "Colors" },
    { 0x50, 0x10, "Textures" },          { 0x58, 0x14, "TextureWeights" },
    { 0x60, 0x3C, "TextureTransforms" }, { 0x68, 2, "TextureReplacements" },
    { 0x70, 4, "Materials" },            { 0x78, 2, "BoneCombos" },
    { 0x80, 2, "TextureCombos" },        { 0x88, 2, "TextureCoordCombos" },
    { 0x90, 2, "TextureWeightCombos" },  { 0x98, 2, "TextureTransformCombos" },
    { 0xD8, 2, "CollisionIndices" },     { 0xE0, 12, "CollisionPositions" },
    { 0xE8, 12, "CollisionNormals" },    { 0xF0, 0x28, "Attachments" },
    { 0xF8, 2, "AttachmentLookup" },     { 0x100, 0x24, "Events" },
    { 0x108, 0x9C, "Lights" },           { 0x110, 0, "Cameras" },
    { 0x118, 2, "CameraLookup" },        { 0x120, 0xB0, "Ribbons" },
    { 0x128, 0, "Particles" },
};
inline constexpr HeaderArray HEADER_COMBINER_COMBOS = { 0x130, 2, "TextureCombinerCombos" };
inline constexpr size_t HEADER_BONES = 0x2C;
inline constexpr size_t HEADER_VERTICES = 0x3C;
inline constexpr size_t HEADER_TEXTURES = 0x50;
inline constexpr size_t HEADER_MATERIALS = 0x70;
inline constexpr size_t HEADER_LIGHTS = 0x108;
inline constexpr size_t HEADER_CAMERAS = 0x110;
inline constexpr size_t HEADER_RIBBONS = 0x120;
inline constexpr size_t HEADER_PARTICLES = 0x128;
inline constexpr uint32_t STOCK_CAMERA_SIZE = 0x64;
inline constexpr uint32_t MODERN_CAMERA_SIZE = 0x74;
inline constexpr uint32_t STOCK_PARTICLE_SIZE = 0x1DC;
inline constexpr uint32_t MODERN_PARTICLE_SIZE = 0x1EC;
inline constexpr uint32_t RIBBON_SIZE = 0xB0;

/// A batch of a skin names an effect by number when this bit of its shader word is set.
inline constexpr uint32_t BATCH_SHADER_EFFECT_FLAG = 0x8000;

/// A skin file: its magic, then five arrays (a count and an offset from the start of the file), a word, and in the
/// modern skins a sixth array.
inline constexpr uint32_t MAGIC_SKIN = Tag("SKIN", TagOrder::AsRead);
inline constexpr uint32_t SKIN_HEADER_SIZE = 0x30;
inline constexpr uint32_t MODERN_SKIN_HEADER_SIZE = 0x38;
inline constexpr uint32_t SKIN_SECTION_SIZE = 0x30;
inline constexpr uint32_t SKIN_BATCH_SIZE = 0x18;
inline constexpr HeaderArray SKIN_ARRAYS[] = {
    { 0x04, 2, "VertexLookup" }, { 0x0C, 2, "Indices" },  { 0x14, 4, "BoneIndices" },
    { 0x1C, 0x30, "Sections" },  { 0x24, 0x18, "Batches" },
};
/// The word after the five arrays: where the vertices of the skin start in the model, 0 for the first level.
inline constexpr size_t SKIN_VERTEX_START = 0x2C;
inline constexpr HeaderArray SKIN_SHADOW_BATCHES = { 0x30, 0x0C, "ShadowBatches" };
/// In a section: the level, which holds the high bits of the first index, and the count of bones.
inline constexpr size_t SECTION_LEVEL = 0x02;
inline constexpr size_t SECTION_VERTEX_START = 0x04;
inline constexpr size_t SECTION_BONE_COUNT = 0x0C;

/// A set of bones (.bone) starts with a version of 32 bits, then its chunks.
inline constexpr size_t BONE_FILE_HEADER_SIZE = 4;

constexpr ChunkRule Row(const char (&tag)[5], uint32_t recordSize, uint32_t fixedSize, const char* name, ChunkMark mark, const char* note) {
    return { Tag(tag, TagOrder::AsRead), recordSize, fixedSize, name, mark, note };
}

/// The chunks of a model. A size of records of 0 on a list: its records are padded, or follow a count and an offset.
inline constexpr std::array MODEL_RULES{
    Row("MD21", 0, 0, "ModelData", ChunkMark::NotReadYet, "the reader of models"),
    Row("SFID", 4, 0, "SkinFileIds", ChunkMark::Checked, ""),
    Row("TXID", 4, 0, "TextureFileIds", ChunkMark::Checked, ""),
    Row("AFID", 8, 0, "AnimFileIds", ChunkMark::Checked, ""),
    Row("SKID", 0, 4, "SkeletonFileId", ChunkMark::Checked, ""),
    Row("GPID", 4, 0, "ParticleGeometryModelIds", ChunkMark::Checked, ""),
    Row("RPID", 0, 0, "ParticleRecursionModelIds", ChunkMark::Checked, "no file read so far has one: its size is not proved, and not checked"),
    Row("EXPT", 12, 0, "ParticleExtrasV1", ChunkMark::NotReadYet, "the reader of models"),
    Row("EXP2", 0, 0, "ParticleExtras", ChunkMark::NotReadYet, "the reader of models"),
    Row("BFID", 4, 0, "BoneFileIds", ChunkMark::Checked, ""),
    Row("PFID", 0, 4, "PhysicsFileId", ChunkMark::Checked, ""),
    Row("PFDC", 0, 0, "InlinePhysics", ChunkMark::NotReadYet, "the reader of models"),
    Row("LDV1", 0, 16, "LodData", ChunkMark::NotReadYet, "the reader of models"),
    Row("TXAC", 2, 0, "MaterialExtras", ChunkMark::NotReadYet, "the reader of models"),
    Row("PGD1", 0, 0, "ParticleGeosets", ChunkMark::NotReadYet, "the reader of models"),
    Row("PABC", 0, 0, "ParentSequenceBlacklist", ChunkMark::NotReadYet, "the reader of models"),
    Row("PADC", 0, 0, "ParentTextureWeights", ChunkMark::NotReadYet, "the reader of models"),
    Row("PSBC", 0, 0, "ParentSequenceBounds", ChunkMark::NotReadYet, "the reader of models"),
    Row("PEDC", 0, 0, "ParentEventTracks", ChunkMark::NotReadYet, "the reader of models"),
    Row("EDGF", 0, 0, "EdgeFade", ChunkMark::NotReadYet, "the reader of models"),
    Row("NERF", 0, 0, "AlphaByDistance", ChunkMark::NotReadYet, "the reader of models; no file read so far has one: its size is not proved, and not checked"),
    Row("DETL", 0, 0, "LightDetails", ChunkMark::NotReadYet, "the reader of models"),
    Row("TEXL", 16, 0, "TexturedLights", ChunkMark::NotReadYet, "the reader of models"),
    Row("DBOC", 16, 0, "Dboc", ChunkMark::NotReadYet, "the reader of models"),
    Row("AFRA", 0, 0, "Afra", ChunkMark::NotReadYet, "the reader of models; no file read so far has one: its size is not proved, and not checked"),
    Row("DPIV", 32, 0, "Dpiv", ChunkMark::NotReadYet, "the reader of models"),
    Row("PCOL", 0, 0, "HousingCollision", ChunkMark::NotReadYet, "the reader of models"),
    Row("WFV1", 0, 0, "WaterfallV1", ChunkMark::NotReadYet, "the reader of models; no file read so far has one: its size is not proved, and not checked"),
    Row("WFV2", 0, 0, "WaterfallV2", ChunkMark::NotReadYet, "the reader of models; no file read so far has one: its size is not proved, and not checked"),
    Row("WFV3", 0, 0, "WaterfallV3", ChunkMark::NotReadYet, "the reader of models"),
};

/// A file of keys is either one block without chunks (the stock layout), or these chunks.
inline constexpr std::array ANIMATION_RULES{
    Row("AFM2", 0, 0, "ModelAnimKeys", ChunkMark::NotReadYet, "the reader of models"),
    Row("AFSA", 0, 0, "AttachmentAnimKeys", ChunkMark::NotReadYet, "the reader of models"),
    Row("AFSB", 0, 0, "BoneAnimKeys", ChunkMark::NotReadYet, "the reader of models"),
};

inline constexpr std::array SKELETON_RULES{
    Row("SKL1", 0, 0, "SkeletonHeader", ChunkMark::NotReadYet, "the reader of models"),
    Row("SKA1", 0, 0, "SkeletonAttachments", ChunkMark::NotReadYet, "the reader of models"),
    Row("SKB1", 0, 0, "SkeletonBones", ChunkMark::NotReadYet, "the reader of models"),
    Row("SKS1", 0, 0, "SkeletonSequences", ChunkMark::NotReadYet, "the reader of models"),
    Row("SKPD", 0, 16, "SkeletonParent", ChunkMark::NotReadYet, "the reader of models"),
    Row("AFID", 8, 0, "SkeletonAnimFileIds", ChunkMark::Checked, ""),
    Row("BFID", 4, 0, "SkeletonBoneFileIds", ChunkMark::Checked, ""),
};

inline constexpr std::array BONE_SET_RULES{
    Row("BIDA", 2, 0, "BoneIds", ChunkMark::NotReadYet, "the looks of characters"),
    Row("BOMT", 64, 0, "BoneMatrices", ChunkMark::NotReadYet, "the looks of characters"),
};

inline constexpr ChunkCatalog MODEL{ "model (m2)", TagOrder::AsRead, MODEL_RULES };
inline constexpr ChunkCatalog ANIMATION{ "animation (anim)", TagOrder::AsRead, ANIMATION_RULES };
inline constexpr ChunkCatalog SKELETON{ "skeleton (skel)", TagOrder::AsRead, SKELETON_RULES };
inline constexpr ChunkCatalog BONE_SET{ "bone set (bone)", TagOrder::AsRead, BONE_SET_RULES };

} // namespace Formats::Models

#endif
