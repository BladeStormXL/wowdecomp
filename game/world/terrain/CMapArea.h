#ifndef WOW_SOURCE_WORLDCLIENT_CMAPAREA_H
#define WOW_SOURCE_WORLDCLIENT_CMAPAREA_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"
#include "game/world/liquid/Liquid.h"
#include "game/world/map/MapBaseObj.h"
#include "game/world/map/MapDefs.h"
#include "engine/math/C2iVector.h"
#include "game/world/World.h"

class CiRect;

class CAsyncObject;
class SFileImpl;
class CMapArea;
class CMapAreaChunkLink;
class CMapBaseObjLink;
class CMapAreaTexture;
class CMapChunk;
struct SMAreaHeader;
struct SMChunkInfo;
struct SMDoodadDef;
struct SMMapObjDef;

class CMapAreaChunkLink {
    public:
    uint32_t m_objectIndex;
    CMapChunk* m_owner;
    CMapArea* m_ref;
    TSLink<CMapAreaChunkLink> m_refLink;
    TSLink<CMapAreaChunkLink> m_ownerLink;
};

class CMapArea : public CMapBaseObj {
    public:
    // ADT MTXF texture flags.
    enum TEXTURE_FLAGS : uint32_t {
        // Skip the "_s" specular texture; without pixel shaders the layer is drawn solid black.
        TEXTURE_FLAG_NO_SPECULAR = 0x1,
    };

    void QueryLiquidSounds(C3Vector* pos, float radius, TSGrowableArray<World::LiquidQueryResult>& results);
    static void Destroy();
    static void Initialize();
    static void FreeAsyncObject(CAsyncObject* object);

    CAaBox bounds;
    C3Vector topLeft2;
    C2iVector index;
    C2iVector tileChunkIndex;
    TSGrowableArray<CMapAreaTexture> m_textures;
    SMAreaHeader* header;
    SFileImpl* adtFile;
    CAsyncObject* asyncObject;
    TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > chunkLinkList;
    void* rawAreaData;
    int32_t rawAreaDataSize;
    SMChunkInfo* chunkInfo;
    int32_t unused_008C;
    SMDoodadDef* doodadDef;
    SMMapObjDef* mapObjDef;
    int32_t doodadDefCount;
    int32_t mapObjDefCount;
    char* m2FileNames;
    char* wmoFileNames;
    uint32_t* modelFilenamesOffsets;
    uint32_t* wmoFilenamesOffsets;
    int16_t* flyingBbox;
    int32_t* textureFlags; // MTXF, TEXTURE_FLAGS per texture
    Liquid::CAreaData* liquid;
    CMapChunk* chunkTable [MAP_CHUNKS_PER_AREA];

    CMapArea();
    ~CMapArea() override;
    // INLINED: chunk lookups by world chunk coordinates (16 per area) and cell coordinates (8 per chunk).
    CMapChunk* GetChunk(int32_t chunkX, int32_t chunkY) const {
        return this->chunkTable[MAP_CHUNKS_PER_AREA_AXIS * (chunkY & MAP_CHUNK_INDEX_MASK) + (chunkX & MAP_CHUNK_INDEX_MASK)];
    }
    // INLINED (name inferred): 12213 CMapArea.h chunk table store.
    void SetChunk(int32_t x, int32_t y, CMapChunk* chunk) {
        STORM_ASSERT(this->chunkTable[MAP_CHUNKS_PER_AREA_AXIS * y + x] == nullptr);
        this->chunkTable[MAP_CHUNKS_PER_AREA_AXIS * y + x] = chunk;
    }
    CMapChunk* GetChunkForCell(int32_t cellX, int32_t cellY) const {
        return this->GetChunk(cellX >> MAP_CELL_TO_CHUNK_SHIFT, cellY >> MAP_CELL_TO_CHUNK_SHIFT);
    }
    void Load(const char* fileName);
    void LoadTerrainTexture(CMapAreaTexture& mapAreaTexture, int32_t textureId);
    private:
    void LoadTextures(char* texNames, uint32_t size);
    void ProcessIffChunks();

    public:
    CMapChunk* PrepareChunk(int32_t x, int32_t y);
    void PurgeChunks(CiRect* chunkRect);
    static void PurgeChunk(CMapChunk* chunk);
    void Purge();
    void Update(int32_t addToScene, CiRect* chunkRect);
    void BatchChunks(const C2iVector& pos);

    private:
    static void* AllocAsyncLoadBuffer(int32_t fileSize);
    static void AsyncCallback(void* param);
    static void FreeAsyncLoadBuffer(void* buffer, int32_t size);
};

struct SMAreaHeader {
    // MHDR flags tested by the client.
    enum FLAGS : uint32_t {
        NONE = 0x0,
        // The MFBO flying bounding box chunk is present.
        HAS_FLYING_BBOX = 0x1,
    };

    uint32_t flags; // FLAGS
    uint32_t mcin;
    uint32_t mtex;
    uint32_t mmdx;
    uint32_t mmid;
    uint32_t mwmo;
    uint32_t mwid;
    uint32_t mddf;
    uint32_t modf;
    uint32_t mfbo;
    uint32_t mh2o;
    uint32_t mtxf;
    uint8_t mampValue;
    uint8_t padding [3];
    uint32_t unused [3];
};

// ADT MCIN entry.
struct SMChunkInfo {
    enum FLAGS : uint32_t {
        F_PREPARED = 0x1, // Runtime: set by CMapArea::PrepareChunk, cleared when the area's chunks are purged.
    };

    uint32_t offset;
    uint32_t size;
    uint32_t flags; // FLAGS
    uint8_t unused_000C[4];
};

class CMapAreaMed : public CMapBaseObj {
    public:
    uint8_t unused_0024[33368];
};

#endif
