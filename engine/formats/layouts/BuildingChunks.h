#ifndef ENGINE_FORMATS_LAYOUTS_BUILDINGCHUNKS_H
#define ENGINE_FORMATS_LAYOUTS_BUILDINGCHUNKS_H

#include "engine/formats/Chunks.h"

#include <array>

/// Every chunk of a building file (.wmo, version 17) with the size of its records, and what the client does with it.
/// A chunk is marked held once a reader keeps what it holds; until then it waits for its reader.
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
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("MOHD", 0, 64, "Header", ChunkMark::Checked, ""),
    Row("MOTX", 0, 0, "TextureNames", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOMT", 64, 0, "Materials", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOGN", 0, 0, "GroupNames", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOGI", 32, 0, "GroupInfo", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOSB", 0, 0, "SkyboxName", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOSI", 0, 0, "SkyboxFileDataId", ChunkMark::Checked, "no file read so far has one: its size is not proved, and not checked"),
    Row("MOPV", 12, 0, "PortalVertices", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOPT", 20, 0, "Portals", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOPR", 8, 0, "PortalRefs", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOVV", 0, 0, "VisibleBlockVertices", ChunkMark::NotReadYet, "the reader of buildings; the files read so far have it empty: its size is not proved, and not checked"),
    Row("MOVB", 0, 0, "VisibleBlocks", ChunkMark::NotReadYet, "the reader of buildings; the files read so far have it empty: its size is not proved, and not checked"),
    Row("MOLT", 48, 0, "Lights", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MODS", 32, 0, "DoodadSets", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MODN", 0, 0, "DoodadNames", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MODI", 4, 0, "DoodadFileDataIds", ChunkMark::Checked, ""),
    Row("MODD", 40, 0, "DoodadDefs", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MFOG", 48, 0, "Fogs", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MCVP", 0, 0, "ConvexVolumePlanes", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("GFID", 4, 0, "GroupFileDataIds", ChunkMark::Checked, ""),
    Row("MDDI", 4, 0, "DoodadColorScales", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MAVG", 48, 0, "GlobalAmbientVolumes", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MAVD", 48, 0, "AmbientVolumes", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MBVD", 0, 0, "AmbientBoxVolumes", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MPVD", 0, 0, "ParticulateVolumes", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MFED", 0, 0, "FogExtras", ChunkMark::NotReadYet, "the reader of buildings; the files read so far have it empty: its size is not proved, and not checked"),
    Row("MGI2", 8, 0, "GroupInfoLods", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MNLD", 184, 0, "NewLights", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MDDL", 0, 0, "DetailDoodadLayers", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOMX", 16, 0, "MaterialExtras", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOUV", 0, 0, "UvAnimations", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MOLV", 0, 0, "LightExtras", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MOPE", 16, 0, "PortalExtras", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MFOB", 0, 0, "FogObjects", ChunkMark::NotReadYet, "the reader of buildings"),
};

/// The top of a group file: its version and the one chunk that holds all the others.
inline constexpr std::array GROUP_TOP_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("MOGP", 0, 0, "GroupHeader", ChunkMark::Checked, ""),
};

/// Inside a group, after its header.
inline constexpr std::array GROUP_RULES{
    Row("MOPY", 2, 0, "Polys", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MPY2", 4, 0, "WidePolys", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOGX", 0, 256, "QueryFaceStarts", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOQG", 0, 0, "QueryFaceGroundTypes", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MOVI", 2, 0, "Indices", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOVX", 0, 0, "WideIndices", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MOVT", 12, 0, "Vertices", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MONR", 12, 0, "Normals", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOTV", 8, 0, "TexCoords", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOBA", 24, 0, "Batches", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOLR", 0, 0, "LightRefs", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MODR", 2, 0, "DoodadRefs", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOBN", 16, 0, "BspNodes", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOBR", 2, 0, "BspFaces", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOCV", 4, 0, "VertexColors", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MLIQ", 0, 0, "Liquid", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOC2", 4, 0, "LayerColors", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOBS", 24, 0, "ShadowBatches", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOPB", 24, 0, "PrepassBatches", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MDAL", 0, 4, "AmbientColor", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MNLR", 2, 0, "NewLightRefs", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOLP", 44, 0, "PointLights", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MOP2", 0, 0, "PointLights2", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MOLS", 0, 0, "SpotLights", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MLSP", 8, 0, "PointLightSets", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MLSS", 0, 0, "SpotLightSets", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MLSK", 0, 0, "LightSetKeys", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MOPL", 0, 0, "TerrainCuttingPlanes", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MOTA", 2, 0, "Tangents", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MAVR", 0, 0, "AmbientVolumeRefs", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MBVR", 0, 0, "BoxVolumeRefs", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
    Row("MFVR", 2, 0, "FogVolumeRefs", ChunkMark::NotReadYet, "the reader of buildings"),
    Row("MPVR", 0, 0, "ParticulateVolumeRefs", ChunkMark::NotReadYet, "the reader of buildings; no file read so far has one: its size is not proved, and not checked"),
};

inline constexpr ChunkCatalog ROOT{ "building root", TagOrder::Reversed, ROOT_RULES };
inline constexpr ChunkCatalog GROUP_TOP{ "building group", TagOrder::Reversed, GROUP_TOP_RULES };
inline constexpr ChunkCatalog GROUP{ "building group, inside", TagOrder::Reversed, GROUP_RULES };

} // namespace Formats::Buildings

#endif
