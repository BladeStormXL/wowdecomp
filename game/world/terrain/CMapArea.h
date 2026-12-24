#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CiRect.h"
#include "engine/services/Types.h"
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"
#include "game/world/liquid/Liquid.h"
#include "game/world/map/MapBaseObj.h"
#include "game/world/map/MapDefs.h"
#include "engine/math/C2iVector.h"
#include "game/world/terrain/TerrainData.h"
#include "game/world/terrain/TerrainSquares.h"
#include "game/world/World.h"

class CAsyncObject;
class CMapArea;
class CMapAreaChunkLink;
class CMapBaseObjLink;
class CMapAreaTexture;
class CMapChunk;
struct TerrainTileLoad;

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
    void QueryLiquidSounds(C3Vector* pos, float radius, TSGrowableArray<World::LiquidQueryResult>& results);
    static void Destroy();
    static void Initialize();
    static void FreeAsyncObject(CAsyncObject* object);

    CAaBox bounds;
    C3Vector topLeft2;
    C2iVector index;
    C2iVector tileChunkIndex;
    /// One for each texture of the tile, in its order.
    TSGrowableArray<CMapAreaTexture> m_textures;
    /// The names of those of them the tile names by number.
    std::vector<std::string> m_textureNames;
    /// The texture with the heights of a texture of the tile.
    struct HeightTextureSlot {
        HTEXTURE texture = nullptr;
        bool asked = false;
    };
    /// Empty until one is asked for, then one for each texture of the tile, in its order.
    std::vector<HeightTextureSlot> m_heightTextures;
    /// What the file of the tile says. Null until the tile is read; a tile that was refused has an empty one. A job that
    /// makes squares of the tile may keep it a little longer than the area does.
    std::shared_ptr<TerrainTile> tile;
    /// The read in progress, while asyncObject is set.
    TerrainTileLoad* load;
    CAsyncObject* asyncObject;
    TSList<CMapBaseObjLink, TSGetExplicitLink<CMapBaseObjLink> > chunkLinkList;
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
    /// Whether the tile was asked for: it is read, or its read is on its way.
    bool IsRequested() const {
        return this->tile || this->asyncObject;
    }
    void Load(const char* fileName);
    void CancelLoad();
    /** Has the tile read now, while its read is on its way. The rest of its thread's work is left to the frame. */
    void WaitLoad();
    /**
     * Has the squares made of the chunks the view is about to cover, and drops those of the chunks far from it. Once the
     * chunks in view are made; it does something only while the chunks are listened to and when the view has moved.
     */
    void MakeSquaresAhead();
    /** The squares made ahead of a chunk that is being made; null when they are not there. */
    TerrainSquares::Memory TakeSquares(const CMapChunk& chunk);
    /** Forgets the squares made ahead: nobody listens any more, or the area goes. */
    void DropSquares();
    void LoadTerrainTexture(CMapAreaTexture& mapAreaTexture, int32_t textureId);
    /**
     * The texture with the heights of a texture of the tile, opened when it is first asked for and closed with the
     * tile. The world does not draw with it.
     *
     * @return    null for a texture without heights, and for one whose file no table names or is not there
     */
    HTEXTURE HeightTexture(uint32_t textureId);
    private:
    /// The view its squares were last made ahead for; that of no view when they were not.
    static constexpr int32_t NO_VIEW = -1;
    CiRect m_squaresView;
    /// Null while no chunk has any.
    std::shared_ptr<TerrainSquares::Ahead> m_squares;

    void LoadTextures();
    void Attach(std::shared_ptr<TerrainTile> read, std::shared_ptr<TerrainSquares::Ahead> squares);
    TerrainSquares::ChunkSet ChunksNearView() const;
    void MakeSquaresNow(const CiRect& chunkRect);

    public:
    CMapChunk* PrepareChunk(int32_t x, int32_t y);
    void PurgeChunks(CiRect* chunkRect);
    static void PurgeChunk(CMapChunk* chunk);
    void Purge();
    void Update(int32_t addToScene, CiRect* chunkRect);
    void BatchChunks(const C2iVector& pos);

    private:
    static void ParseCallback(void* param);
    static void PostloadCallback(void* param);
};

class CMapAreaMed : public CMapBaseObj {
    public:
    uint8_t unused_0024[33368];
};
