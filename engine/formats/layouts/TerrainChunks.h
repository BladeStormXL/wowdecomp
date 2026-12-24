#pragma once

#include "engine/formats/Chunks.h"

#include <array>

/// Every chunk of the terrain files (the map, its low-detail map, the four files of a tile, the other files of a map)
/// with the size of its records, and what the client does with it.
/// The layouts were first written for the public headers of an extension kit by the same author (GPL-3.0-or-later).
/// A size that no file read so far has shown is not checked: a file is not refused on a size nobody has proved.
namespace Formats::Terrain {

/// The version of the tile, map and low-detail map files; the other files of a map have their own.
inline constexpr uint32_t FILE_VERSION = 18;
inline constexpr uint32_t CELLS_PER_TILE = 256;
/// The header of a cell of a root file; the cells of the other files of a tile have none.
inline constexpr size_t ROOT_CELL_HEADER_SIZE = 0x80;

constexpr ChunkRule Row(const char (&tag)[5], uint32_t recordSize, uint32_t fixedSize, const char* name, ChunkMark mark, const char* note) {
    return { Tag(tag), recordSize, fixedSize, name, mark, note };
}

inline constexpr std::array ROOT_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("MHDR", 0, 64, "AreaHeader", ChunkMark::NotNeeded, "it says where the chunks are: they are found by their tags"),
    Row("MCNK", 0, 0, "MapChunk", ChunkMark::Held, ""),
    Row("MFBO", 0, 36, "FlightBounds", ChunkMark::Held, ""),
    Row("MH2O", 0, 0, "Liquids", ChunkMark::Held, ""),
    Row("MBMH", 28, 0, "BlendMeshHeaders", ChunkMark::NotNeeded, "the meshes that blend a building into the ground are drawn by programs to come: nothing reads them yet"),
    Row("MBBB", 28, 0, "BlendMeshBounds", ChunkMark::NotNeeded, "the meshes that blend a building into the ground are drawn by programs to come: nothing reads them yet"),
    Row("MBMI", 2, 0, "BlendMeshIndices", ChunkMark::NotNeeded, "the meshes that blend a building into the ground are drawn by programs to come: nothing reads them yet"),
    Row("MBNV", 44, 0, "BlendMeshVertices", ChunkMark::NotNeeded, "the meshes that blend a building into the ground are drawn by programs to come: nothing reads them yet"),
};

inline constexpr std::array ROOT_CELL_RULES{
    Row("MCVT", 0, 580, "Heights", ChunkMark::Held, ""),
    Row("MCNR", 0, 448, "Normals", ChunkMark::Held, ""),
    Row("MCSE", 0, 0, "SoundEmitters", ChunkMark::Held, "the files read so far have it empty: its size is not proved, and not checked"),
    Row("MCCV", 0, 580, "VertexColors", ChunkMark::Held, ""),
    Row("MCLV", 0, 0, "VertexLighting", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MPTX", 16, 0, "PredominantLayerHighBits", ChunkMark::Held, ""),
    Row("MCBB", 20, 0, "BlendBatches", ChunkMark::NotNeeded, "the meshes that blend a building into the ground are drawn by programs to come: nothing reads them yet"),
};

inline constexpr std::array TEXTURES_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("MAMP", 0, 4, "AlphaMapScale", ChunkMark::Held, ""),
    Row("MCNK", 0, 0, "MapChunk", ChunkMark::Held, ""),
    Row("MDID", 4, 0, "DiffuseTextureIds", ChunkMark::Held, ""),
    Row("MHID", 4, 0, "HeightTextureIds", ChunkMark::Held, ""),
    Row("MTXP", 16, 0, "TextureParams", ChunkMark::Held, ""),
    Row("MTEX", 0, 0, "TextureNames", ChunkMark::Held, ""),
    Row("MTXF", 4, 0, "TextureFlags", ChunkMark::Held, ""),
    Row("MTCG", 0, 0, "TextureColorGrading", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
};

inline constexpr std::array TEXTURES_CELL_RULES{
    Row("MCLY", 16, 0, "Layers", ChunkMark::Held, ""),
    Row("MCAL", 0, 0, "AlphaMaps", ChunkMark::Held, ""),
    Row("MCSH", 0, 512, "ShadowMap", ChunkMark::Held, ""),
    Row("MCMT", 0, 0, "TerrainMaterials", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
};

inline constexpr std::array OBJECTS_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("MMDX", 0, 0, "ModelNames", ChunkMark::Held, ""),
    Row("MMID", 0, 0, "ModelNameOffsets", ChunkMark::Held, "no file read so far has one: its size is not proved, and not checked"),
    Row("MWMO", 0, 0, "MapObjectNames", ChunkMark::Held, ""),
    Row("MWID", 0, 0, "MapObjectNameOffsets", ChunkMark::Held, "no file read so far has one: its size is not proved, and not checked"),
    Row("MWDR", 0, 0, "DoodadSetRanges", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MWDS", 0, 0, "DoodadSetIds", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MLMB", 1, 0, "MapObjectLodBits", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MDDF", 36, 0, "DoodadPlacements", ChunkMark::Held, ""),
    Row("MODF", 64, 0, "MapObjectPlacements", ChunkMark::Held, ""),
    Row("MCNK", 0, 0, "MapChunk", ChunkMark::Held, ""),
};

inline constexpr std::array OBJECTS_CELL_RULES{
    Row("MCRD", 4, 0, "DoodadRefs", ChunkMark::Held, ""),
    Row("MCRW", 4, 0, "MapObjectRefs", ChunkMark::Held, ""),
};

inline constexpr std::array FAR_OBJECTS_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("MMDX", 0, 0, "ModelNames", ChunkMark::NotReadYet, "the far view, in the last step"),
    Row("MMID", 0, 0, "ModelNameOffsets", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MWMO", 0, 0, "MapObjectNames", ChunkMark::NotReadYet, "the far view, in the last step"),
    Row("MWID", 0, 0, "MapObjectNameOffsets", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MWDR", 0, 0, "DoodadSetRanges", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MWDS", 0, 0, "DoodadSetIds", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MLMB", 1, 0, "MapObjectLodBits", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MLDD", 36, 0, "FarDoodadPlacements", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MLDX", 28, 0, "FarDoodadBounds", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MLMD", 40, 0, "FarMapObjectPlacements", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MLMX", 28, 0, "FarMapObjectBounds", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MLFD", 0, 48, "FarLodOffsets", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MLDL", 4, 0, "FarDoodadDistances", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MLDB", 0, 0, "FarDoodadLodBits", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MDLI", 4, 0, "DestructibleRefs", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MDLD", 32, 0, "Destructibles", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
};

inline constexpr std::array LOD_RULES{
    Row("MVER", 0, 0, "Version", ChunkMark::Checked, "no file read so far has one: its size is not proved, and not checked"),
    Row("MLHD", 0, 0, "LodHeader", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MLVH", 0, 0, "LodHeights", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MLLL", 0, 0, "LodLevels", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MLND", 0, 0, "LodQuadTree", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MLVI", 0, 0, "LodIndices", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MLSI", 0, 0, "LodSkirtIndices", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MLLD", 0, 0, "LodLiquidMaps", ChunkMark::NotReadYet, "the far view, in the last step"),
    Row("MLLN", 0, 0, "LodLiquidHeader", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MLLI", 0, 0, "LodLiquidIndices", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MLLV", 0, 0, "LodLiquidVertices", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MBMH", 0, 0, "BlendMeshHeaders", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MBBB", 0, 0, "BlendMeshBounds", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MBMI", 0, 0, "BlendMeshIndices", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MBNV", 0, 0, "BlendMeshVertices", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MBMB", 0, 0, "BlendMeshBatches", ChunkMark::NotReadYet, "the far view, in the last step; no file read so far has one: its size is not proved, and not checked"),
};

inline constexpr std::array MAP_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("MPHD", 0, 32, "MapHeader", ChunkMark::Held, ""),
    Row("MAIN", 0, 32768, "TileFlags", ChunkMark::Held, ""),
    Row("MAID", 0, 131072, "TileFileIds", ChunkMark::Held, ""),
    Row("MAI2", 0, 0, "TileFileIdsMore", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MWMO", 0, 0, "MapObjectNames", ChunkMark::Held, ""),
    Row("MODF", 0, 0, "MapObjectPlacements", ChunkMark::Held, "no file read so far has one: its size is not proved, and not checked"),
    Row("MANM", 0, 0, "NavigationMeshes", ChunkMark::NotNeeded, "the client finds no path itself"),
};

inline constexpr std::array LOW_MAP_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("MAOF", 0, 16384, "LowAreaOffsets", ChunkMark::Held, ""),
    Row("MARE", 0, 1090, "LowAreaHeights", ChunkMark::Held, ""),
    Row("MAHO", 0, 32, "LowAreaHoles", ChunkMark::Held, ""),
    Row("MAOE", 0, 32, "LowAreaOcean", ChunkMark::NotNeeded, "the level of the sea seen from far: nothing reads it yet"),
    Row("MLDD", 0, 0, "FarDoodadPlacements", ChunkMark::NotReadYet, "the reader of terrain; the files read so far have it empty: its size is not proved, and not checked"),
    Row("MLDX", 0, 0, "FarDoodadBounds", ChunkMark::NotReadYet, "the reader of terrain; the files read so far have it empty: its size is not proved, and not checked"),
    Row("MLMD", 40, 0, "FarMapObjectPlacements", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MLMX", 28, 0, "FarMapObjectBounds", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MLDF", 0, 0, "LowDoodadLods", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MLMB", 1, 0, "MapObjectLodBits", ChunkMark::NotNeeded, "what is seen from far is drawn by a later step: nothing reads it yet"),
    Row("MLDL", 0, 0, "FarDoodadDistances", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MLDB", 0, 0, "FarDoodadLodBits", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MWMO", 0, 0, "MapObjectNames", ChunkMark::Held, ""),
    Row("MWID", 0, 0, "MapObjectNameOffsets", ChunkMark::Held, "no file read so far has one: its size is not proved, and not checked"),
    Row("MODF", 0, 0, "MapObjectPlacements", ChunkMark::Held, "no file read so far has one: its size is not proved, and not checked"),
    Row("MSSN", 0, 0, "SkyScenes", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MSSC", 0, 0, "SkySceneColors", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MSSO", 0, 0, "SkySceneObjects", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MSSF", 0, 0, "SkySceneFlags", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MSLD", 0, 0, "SkyLightData", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
    Row("MSLI", 0, 0, "SkyLightIds", ChunkMark::NotReadYet, "the reader of terrain; no file read so far has one: its size is not proved, and not checked"),
};

inline constexpr std::array MAP_OCCLUSION_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("MAOI", 12, 0, "OcclusionIndex", ChunkMark::NotReadYet, "the last step"),
    Row("MAOH", 578, 0, "OcclusionHeights", ChunkMark::NotReadYet, "the last step"),
};

inline constexpr std::array MAP_LIGHTS_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("MPL3", 56, 0, "PointLights", ChunkMark::NotReadYet, "the map lights, in the last step"),
    Row("MSLT", 0, 0, "SpotLights", ChunkMark::NotReadYet, "the map lights, in the last step; the files read so far have it empty: its size is not proved, and not checked"),
    Row("MTEX", 0, 0, "LightTextures", ChunkMark::NotReadYet, "the map lights, in the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MLTA", 12, 0, "LightAnimations", ChunkMark::NotReadYet, "the map lights, in the last step"),
};

inline constexpr std::array MAP_FOGS_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("VFOG", 104, 0, "FogVolumes", ChunkMark::NotReadYet, "the last step"),
    Row("VFEX", 0, 96, "FogVolumeExtras", ChunkMark::NotReadYet, "the last step"),
    Row("VFE2", 0, 176, "FogVolumeExtras2", ChunkMark::NotReadYet, "the last step"),
};

inline constexpr std::array MAP_PARTICULATES_RULES{
    Row("MVER", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("PVMI", 0, 0, "ParticleVolume", ChunkMark::NotReadYet, "the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("PVPD", 0, 0, "ParticleVolumePlanes", ChunkMark::NotReadYet, "the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("PVBD", 0, 0, "ParticleVolumeBounds", ChunkMark::NotReadYet, "the last step; no file read so far has one: its size is not proved, and not checked"),
};

inline constexpr std::array MAP_PRELOAD_RULES{
    Row("MVER", 0, 0, "Version", ChunkMark::Checked, "no file read so far has one: its size is not proved, and not checked"),
    Row("MHDR", 0, 0, "PreloadHeader", ChunkMark::NotReadYet, "the last step; no file read so far has one: its size is not proved, and not checked"),
    Row("MMFE", 0, 0, "PreloadFileIds", ChunkMark::NotReadYet, "the last step; no file read so far has one: its size is not proved, and not checked"),
};

/// The low-resolution textures of a map (.tex): its version chunk is TXVR, and it is 0 or 1.
inline constexpr std::array MAP_TEXTURES_RULES{
    Row("TXVR", 0, 4, "Version", ChunkMark::Checked, ""),
    Row("TXBT", 12, 0, "LowTextureDirectory", ChunkMark::NotReadYet, "the far view, in the last step"),
    Row("TXMD", 0, 0, "LowTextureData", ChunkMark::NotReadYet, "the far view, in the last step"),
    Row("TXFN", 0, 0, "LowTextureNames", ChunkMark::NotReadYet, "the far view, in the last step"),
};

inline constexpr ChunkCatalog ROOT{ "tile root", TagOrder::Reversed, ROOT_RULES };
inline constexpr ChunkCatalog ROOT_CELL{ "tile root, inside a cell", TagOrder::Reversed, ROOT_CELL_RULES };
inline constexpr ChunkCatalog TEXTURES{ "tile textures (tex0)", TagOrder::Reversed, TEXTURES_RULES };
inline constexpr ChunkCatalog TEXTURES_CELL{ "tile textures (tex0), inside a cell", TagOrder::Reversed, TEXTURES_CELL_RULES };
inline constexpr ChunkCatalog OBJECTS{ "tile objects (obj0)", TagOrder::Reversed, OBJECTS_RULES };
inline constexpr ChunkCatalog OBJECTS_CELL{ "tile objects (obj0), inside a cell", TagOrder::Reversed, OBJECTS_CELL_RULES };
inline constexpr ChunkCatalog FAR_OBJECTS{ "tile far objects (obj1)", TagOrder::Reversed, FAR_OBJECTS_RULES };
inline constexpr ChunkCatalog LOD{ "tile distance terrain (lod)", TagOrder::Reversed, LOD_RULES };
inline constexpr ChunkCatalog MAP{ "map (wdt)", TagOrder::Reversed, MAP_RULES };
inline constexpr ChunkCatalog LOW_MAP{ "low-detail map (wdl)", TagOrder::Reversed, LOW_MAP_RULES };
inline constexpr ChunkCatalog MAP_OCCLUSION{ "map occlusion (_occ.wdt)", TagOrder::Reversed, MAP_OCCLUSION_RULES };
inline constexpr ChunkCatalog MAP_LIGHTS{ "map lights (_lgt.wdt)", TagOrder::Reversed, MAP_LIGHTS_RULES };
inline constexpr ChunkCatalog MAP_FOGS{ "map fogs (_fogs.wdt)", TagOrder::Reversed, MAP_FOGS_RULES };
inline constexpr ChunkCatalog MAP_PARTICULATES{ "map particulates (_mpv.wdt)", TagOrder::Reversed, MAP_PARTICULATES_RULES };
inline constexpr ChunkCatalog MAP_PRELOAD{ "map preload (_preload.wdt)", TagOrder::Reversed, MAP_PRELOAD_RULES };
inline constexpr ChunkCatalog MAP_TEXTURES{ "map textures (.tex)", TagOrder::Reversed, MAP_TEXTURES_RULES };

} // namespace Formats::Terrain
