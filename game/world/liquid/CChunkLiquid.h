#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/base/BitArray.h"
#include "engine/graphics/device/Types.h"
#include "engine/math/C44Matrix.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2Vector.h"
#include "engine/math/CRange.h"
#include "engine/math/C2iVector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "game/world/map/MapDefs.h"

class CMapChunk;

namespace Liquid {
    class CInstance;
    class CWaveManager;
    class IVertexData;
}

namespace World { class TriData; }
class CiRect;
class CFrustum;

// A liquid of a chunk of ground as it is drawn and asked about.
class CChunkLiquid {
    private:
    friend class CMapChunk; // (inferred)

    static Liquid::CWaveManager* s_waveManager;
    static int32_t s_waveManagerRefs;

    public:
    int32_t objectIndex;
    int32_t type;
    int32_t vertexFormat; // LIQUID_VERTEX_FORMAT values in the native signed DWORD carrier.
    /// The rows of LiquidType and LiquidObject its file names, whether the 3.3.5 files have them or not. 0: no row of LiquidObject.
    uint32_t fileType = 0;
    uint32_t fileObject = 0;
    C3Vector topLeftCoords;
    CAaSphere sphere;
    CRange m_height{}; // Preserve the native constructor's zeroed endpoints.
    float resPurgeTimer;
    C2iVector tileBegin;
    C2iVector tileEnd;
    private:
    Liquid::IVertexData* m_vtxData;

    public:
    /// The cells of its rectangle that have liquid, a bit each, a row after the other.
    uint64_t cells;
    /// For one of the old kinds, what each of the 64 cells of the chunk is; else null.
    const uint8_t* tiles;
    private:
    Liquid::CInstance* m_instance;

    public:
    CMapChunk* owner;
    TSLink<CChunkLiquid> link;
    TSLink<CChunkLiquid> updateLink;
    TSLink<CChunkLiquid> chunkLink;
    C3Vector verts[LIQUID_VERTEX_COUNT_PER_CHUNK];

    CChunkLiquid();
    ~CChunkLiquid();
    void Batch();
    void BuildIndices(uint16_t* indices, uint16_t baseVertex, CGxBatch* batch) const;
    void BuildVertices(const C44Matrix* transform, uint32_t stride, C3Vector** position, C3Vector** normal, uint32_t** color, C2Vector** texCoord1, C2Vector** texCoord0) const;
    void CreateVertXY();
    void GetAaBox(CAaBox& aaBox) const;
    bool GetHeight(const C2Vector& frac, const C2iVector& tile, float& height) const;
    CAaSphere* GetSphere();
    bool GetTileInfo(const C2iVector& pos, int32_t* type, int32_t* flag6, int32_t* flag7) const;
    void Purge();
    void RenderPrep();
    Liquid::CInstance* GetInstance() const { return this->m_instance; } // (inferred)
    bool TileExists(uint32_t x, uint32_t y) const;
    /// Of a vertex of its rectangle, counted along the rows.
    float FileHeight(uint32_t vertex) const;
    /// The depth byte its file has there, whatever its material draws of it: 255 where it is deep everywhere.
    uint8_t FileDepth(uint32_t vertex) const;
    /// Whether a cell of its rectangle, counted along the rows, has liquid; not for one of the old kinds.
    bool CellHasLiquid(uint32_t cell) const {
        return cell < 64 && ((this->cells >> cell) & 1);
    }
    bool GetTris(World::TriData* triData, const CAaBox& box, const CiRect& rect);
    bool GetTris(World::TriData* triData, uint8_t* codes, const C2iVector& start, const C2iVector& size) const;
    bool GetTris(World::TriData* triData, const CFrustum& frustum, const CiRect& rect) const;
    void UpdateResourcePurging();
};
