#pragma once

#include "engine/formats/Chunks.h"

#include <array>

/// Every chunk of a building file (.wmo, version 17) with the size of its records, and what the client does with it.
/// A chunk is marked held when the reader of buildings keeps what it holds, in its own structures; the others say why not.
/// The reader of the newer files walks these lists, so the marks are what it does.
/// The layouts were first written for the public headers of an extension kit by the same author (GPL-3.0-or-later).
/// A size that no file read so far has shown is not checked: a file is not refused on a size nobody has proved.
namespace Formats::Buildings {

inline constexpr uint32_t FILE_VERSION = 17;

/// The header of a group, before its chunks; its second flags, and the split indices of a group cut in pieces.
inline constexpr size_t GROUP_HEADER_SIZE = 0x44;
inline constexpr size_t GROUP_HEADER_FLAGS = 0x08;
inline constexpr size_t GROUP_HEADER_BATCH_COUNTS = 0x28; // three counts of 16 bits: transparent, interior, exterior
inline constexpr size_t GROUP_HEADER_FLAGS2 = 0x3C;
/// In the flags of a group: the sets of colours and of coordinates it says it has.
inline constexpr uint32_t GROUP_FLAG_TWO_COLOURS = 0x01000000;
inline constexpr uint32_t GROUP_FLAG_TWO_COORDINATES = 0x02000000;
inline constexpr uint32_t GROUP_FLAG_THREE_COORDINATES = 0x40000000;

/// A batch whose material is the 16 bits at 0x0A of its record, where older files end a box; else the byte at 0x17.
inline constexpr uint8_t BATCH_FLAG_WIDE_MATERIAL = 0x2;
inline constexpr size_t BATCH_FLAGS = 0x16;

/// The header of a root: its counts, in this order, then the flags and the number of levels at the end.
inline constexpr size_t HEADER_TEXTURES = 0x00;
inline constexpr size_t HEADER_GROUPS = 0x04;
inline constexpr size_t HEADER_PORTALS = 0x08;
inline constexpr size_t HEADER_LIGHTS = 0x0C;
inline constexpr size_t HEADER_DOODAD_NAMES = 0x10;
inline constexpr size_t HEADER_DOODAD_DEFS = 0x14;
inline constexpr size_t HEADER_DOODAD_SETS = 0x18;
inline constexpr size_t HEADER_LEVELS = 0x3E;

/// A material: its shader, its blending, and its textures. Without a block of names in the file they are FileDataIDs.
inline constexpr size_t MATERIAL_SIZE = 64;
inline constexpr size_t MATERIAL_SHADER = 0x04;
inline constexpr size_t MATERIAL_BLEND = 0x08;
inline constexpr size_t MATERIAL_TEXTURES[] = { 0x0C, 0x18, 0x24 };
/// The shader whose six other words are textures too.
inline constexpr uint32_t MATERIAL_SHADER_NINE_TEXTURES = 23;
inline constexpr size_t MATERIAL_MORE_TEXTURES[] = { 0x28, 0x2C, 0x30, 0x34, 0x38, 0x3C };

constexpr ChunkRule Row(const char (&tag)[5], uint32_t recordSize, uint32_t fixedSize, const char* name, ChunkMark mark, const char* note) {
    return { Tag(tag), recordSize, fixedSize, name, mark, note };
}

inline constexpr std::array ROOT_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Held, ""),
    Row("MOHD", 0, 64, "Header", ChunkMark::Held, ""),
    Row("MOTX", 0, 0, "TextureNames", ChunkMark::Held, ""),
    Row("MOMT", 64, 0, "Materials", ChunkMark::Held, ""),
    Row("MOGN", 0, 0, "GroupNames", ChunkMark::Held, ""),
    Row("MOGI", 32, 0, "GroupInfo", ChunkMark::Held, ""),
    Row("MOSB", 0, 0, "SkyboxName", ChunkMark::Held, ""),
    Row("MOSI", 0, 0, "SkyboxFileDataId", ChunkMark::Held, ""),
    Row("MOPV", 12, 0, "PortalVertices", ChunkMark::Held, ""),
    Row("MOPT", 20, 0, "Portals", ChunkMark::Held, ""),
    Row("MOPR", 8, 0, "PortalRefs", ChunkMark::Held, ""),
    Row("MOVV", 0, 0, "VisibleBlockVertices", ChunkMark::Held, ""),
    Row("MOVB", 0, 0, "VisibleBlocks", ChunkMark::Held, ""),
    Row("MOLT", 48, 0, "Lights", ChunkMark::Held, ""),
    Row("MODS", 32, 0, "DoodadSets", ChunkMark::Held, ""),
    Row("MODN", 0, 0, "DoodadNames", ChunkMark::Held, ""),
    Row("MODI", 4, 0, "DoodadFileDataIds", ChunkMark::Held, ""),
    Row("MODD", 40, 0, "DoodadDefs", ChunkMark::Held, ""),
    Row("MFOG", 48, 0, "Fogs", ChunkMark::Held, ""),
    Row("MCVP", 0, 0, "ConvexVolumePlanes", ChunkMark::Held, ""),
    Row("GFID", 4, 0, "GroupFileDataIds", ChunkMark::Held, ""),
    Row("MDDI", 4, 0, "DoodadColorScales", ChunkMark::Held, ""),
    Row("MAVG", 48, 0, "GlobalAmbientVolumes", ChunkMark::Held, ""),
    Row("MAVD", 48, 0, "AmbientVolumes", ChunkMark::Held, ""),
    Row("MBVD", 0, 0, "AmbientBoxVolumes", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MPVD", 0, 0, "ParticulateVolumes", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MFED", 0, 0, "FogExtras", ChunkMark::NotReadYet, "the files read so far have it empty: its layout is not proved"),
    Row("MGI2", 8, 0, "GroupInfoLods", ChunkMark::Held, ""),
    Row("MNLD", 184, 0, "NewLights", ChunkMark::Held, ""),
    Row("MDDL", 0, 0, "DetailDoodadLayers", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MOMX", 16, 0, "MaterialExtras", ChunkMark::NotNeeded, "eight numbers of 16 bits for a material, whose meaning nobody knows"),
    Row("MOUV", 0, 0, "UvAnimations", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MOLV", 0, 0, "LightExtras", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MOPE", 16, 0, "PortalExtras", ChunkMark::NotNeeded, "three words for a portal, whose meaning nobody knows"),
    Row("MFOB", 0, 0, "FogObjects", ChunkMark::NotReadYet, "the files read so far have it empty: its layout is not proved"),
};

/// The top of a group file: its version and the one chunk that holds all the others.
inline constexpr std::array GROUP_TOP_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Held, ""),
    Row("MOGP", 0, 0, "GroupHeader", ChunkMark::Held, ""),
};

/// Inside a group, after its header.
inline constexpr std::array GROUP_RULES{
    Row("MOPY", 2, 0, "Polys", ChunkMark::Held, ""),
    Row("MPY2", 4, 0, "WidePolys", ChunkMark::Held, ""),
    Row("MOGX", 0, 0, "QueryFaceStarts", ChunkMark::Held, "only its first number is used; the rest is held by nothing"),
    Row("MOQG", 0, 0, "QueryFaceGroundTypes", ChunkMark::Held, ""),
    Row("MOVI", 2, 0, "Indices", ChunkMark::Held, ""),
    Row("MOVX", 0, 0, "WideIndices", ChunkMark::Held, ""),
    Row("MOVT", 12, 0, "Vertices", ChunkMark::Held, ""),
    Row("MONR", 12, 0, "Normals", ChunkMark::Held, ""),
    Row("MOTV", 8, 0, "TexCoords", ChunkMark::Held, ""),
    Row("MOBA", 24, 0, "Batches", ChunkMark::Held, ""),
    Row("MOLR", 0, 0, "LightRefs", ChunkMark::Held, ""),
    Row("MODR", 2, 0, "DoodadRefs", ChunkMark::Held, ""),
    Row("MOBN", 16, 0, "BspNodes", ChunkMark::Held, ""),
    Row("MOBR", 2, 0, "BspFaces", ChunkMark::Held, ""),
    Row("MOCV", 4, 0, "VertexColors", ChunkMark::Held, ""),
    Row("MLIQ", 0, 0, "Liquid", ChunkMark::Held, ""),
    Row("MOC2", 4, 0, "LayerColors", ChunkMark::Held, ""),
    Row("MOBS", 24, 0, "ShadowBatches", ChunkMark::Held, ""),
    Row("MOPB", 24, 0, "PrepassBatches", ChunkMark::Held, ""),
    Row("MDAL", 0, 4, "AmbientColor", ChunkMark::Held, ""),
    Row("MNLR", 2, 0, "NewLightRefs", ChunkMark::Held, ""),
    Row("MOLP", 44, 0, "PointLights", ChunkMark::Held, ""),
    Row("MOP2", 0, 0, "PointLights2", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MOLS", 0, 0, "SpotLights", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MLSP", 8, 0, "PointLightSets", ChunkMark::Held, ""),
    Row("MLSS", 0, 0, "SpotLightSets", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MLSK", 0, 0, "LightSetKeys", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MOPL", 0, 0, "TerrainCuttingPlanes", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MOTA", 2, 0, "Tangents", ChunkMark::NotNeeded, "tangents for the two window shaders (10 and 14), which no material read so far uses"),
    Row("MAVR", 0, 0, "AmbientVolumeRefs", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MBVR", 0, 0, "BoxVolumeRefs", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
    Row("MFVR", 2, 0, "FogVolumeRefs", ChunkMark::Held, ""),
    Row("MPBV", 0, 0, "BoundingPlaneVertices", ChunkMark::NotNeeded, "bounding planes of the stock files: nothing reads them"),
    Row("MPBP", 0, 0, "BoundingPlanes", ChunkMark::NotNeeded, "bounding planes of the stock files: nothing reads them"),
    Row("MPBI", 0, 0, "BoundingPlaneIndices", ChunkMark::NotNeeded, "bounding planes of the stock files: nothing reads them"),
    Row("MPBG", 0, 0, "BoundingPlaneGroups", ChunkMark::NotNeeded, "bounding planes of the stock files: nothing reads them"),
    Row("MORI", 0, 0, "StripIndices", ChunkMark::NotNeeded, "triangle strips of the stock files: the lists are drawn"),
    Row("MORB", 0, 0, "StripBatches", ChunkMark::NotNeeded, "triangle strips of the stock files: the lists are drawn"),
    Row("MPVR", 0, 0, "ParticulateVolumeRefs", ChunkMark::NotReadYet, "no file read so far has one: its layout is not proved"),
};

inline constexpr ChunkCatalog ROOT{ "building root", TagOrder::Reversed, ROOT_RULES };
inline constexpr ChunkCatalog GROUP_TOP{ "building group", TagOrder::Reversed, GROUP_TOP_RULES };
inline constexpr ChunkCatalog GROUP{ "building group, inside", TagOrder::Reversed, GROUP_RULES };

} // namespace Formats::Buildings
