#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include <windows.h>
#include "engine/graphics/device/Types.h"
#include "engine/storm/stpl.h"
#include "engine/math/C44Matrix.h"
#include "game/world/liquid/Liquid.h"

class CChunkLiquid;
class CMapChunkLiquidBuf;
class CMapObj;
class CMapObjGroup;

namespace Liquid {
    class CChunkGeomFactory : public IGeomFactory {
        public:
        static CChunkGeomFactory* Create(const TSGrowableArray<CChunkLiquid*>& chunks);

        private:
        int32_t m_refs;
        BOOL m_dirty;
        TSGrowableArray<CChunkLiquid*> m_chunks;
        CMapChunkLiquidBuf* m_buf;
        CGxBatch m_batch;
        EGxVertexBufferFormat m_vtxFormat;
        C44Matrix m_transform;

        public:
        ~CChunkGeomFactory() override;
        void Release() override;
        void GetBuffers(EGxVertexBufferFormat vtxFormat, CGxBuf** vtxBuffer, CGxBuf** idxBuffer, CGxBatch* batch) override;
        void Purge() override;
        bool SetTransform(C44Matrix* transform) override;

        CChunkGeomFactory();
    };

    /** A corner of the liquid of a building. */
    struct MeshCorner {
        /// In the space of the building.
        C3Vector place = C3Vector(0.0f, 0.0f, 0.0f);
        /// The second number is 0 where the liquid has its close colour, 1 where it has the far one.
        C2Vector depth = C2Vector(0.0f, 0.0f);
    };

    class CMeshGeomFactory : public IGeomFactory {
        public:
        static CMeshGeomFactory* Create(CMapObj* mapObj, CMapObjGroup* mapObjGroup);

        void SetDiffuseColor(const CImVector& color);
        void SetMagma(int32_t magma);
        void SetTexCoord1ValueX(float value);
        /// Its surface as the buffers have it: cut at the portals where two groups share its cells, and in one strip of triangles.
        void GetSurface(std::vector<MeshCorner>& corners, std::vector<uint16_t>& strip) const;

        private:
        int32_t m_refs;
        CMapObj* m_mapObj;
        CMapObjGroup* m_mapObjGroup;
        CGxBatch* m_batch;
        CImVector m_diffuseColor;
        int32_t unused_0018;
        int32_t m_magma;
        float m_texCoord1ValueX;
        int32_t unused_0024;
        TSGrowableArray<uint8_t> m_sharedVerts[2];

        public:
        ~CMeshGeomFactory() override;
        void Release() override;
        void GetBuffers(EGxVertexBufferFormat vtxFormat, CGxBuf** vtxBuffer, CGxBuf** idxBuffer, CGxBatch* batch) override;
        void Purge() override;
        bool SetTransform(C44Matrix* transform) override;

        CMeshGeomFactory();
    };

    void ClearGeomFactories();
}
