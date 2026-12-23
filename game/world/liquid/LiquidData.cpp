#include "game/world/liquid/Liquid.h"
#include "engine/storm/storm.h"
#include "game/world/terrain/CMapChunk.h"

uint8_t Liquid::CAreaData::s_emptyTable[8] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

uint8_t Liquid::CAreaData::s_fullTable[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

uint16_t Liquid::CAreaData::s_defaultTexCoord[2] = { 0, 0 };

void Liquid::CAreaData::SetData(const void* data) {
    this->dataPtr = static_cast<const uint8_t*>(data);
}

Liquid::CAreaData::CAreaData(const void* data) {
    this->dataPtr = static_cast<const uint8_t*>(data);
}

bool Liquid::CAreaData::HasData() const {
    return this->dataPtr != nullptr;
}

const SMLiquidChunkDesc* Liquid::CAreaData::GetChunkDesc(uint32_t cx, uint32_t cy) const {
    STORM_ASSERT(dataPtr);
    STORM_ASSERT(cx<16);
    STORM_ASSERT(cy<16);

    return reinterpret_cast<const SMLiquidChunkDesc*>(this->dataPtr) + (cx + 16 * cy);
}

const SMLiquidInstance* Liquid::CAreaData::GetInstanceDesc(const SMLiquidChunkDesc* chunkDesc, uint32_t index) const {
    STORM_ASSERT(dataPtr);
    STORM_ASSERT(chunkDesc);

    return reinterpret_cast<const SMLiquidInstance*>(this->dataPtr + chunkDesc->m_offsetInstances) + index;
}

const uint8_t* Liquid::CAreaData::GetFishableTable(const SMLiquidChunkDesc* chunkDesc) const {
    STORM_ASSERT(dataPtr);
    STORM_ASSERT(chunkDesc);

    if (!chunkDesc->m_layerCount) {
        return Liquid::CAreaData::s_emptyTable;
    }

    if (chunkDesc->m_offsetAttributes) {
        return this->dataPtr + chunkDesc->m_offsetAttributes;
    }

    return Liquid::CAreaData::s_fullTable;
}

const uint8_t* Liquid::CAreaData::GetDeepTable(const SMLiquidChunkDesc* chunkDesc) const {
    STORM_ASSERT(dataPtr);
    STORM_ASSERT(chunkDesc);

    if (!chunkDesc->m_layerCount) {
        return Liquid::CAreaData::s_emptyTable;
    }

    if (chunkDesc->m_offsetAttributes) {
        return this->dataPtr + chunkDesc->m_offsetAttributes + 8;
    }

    return Liquid::CAreaData::s_fullTable;
}

const uint8_t* Liquid::CAreaData::GetExistsTable(const SMLiquidInstance* instDesc) const {
    STORM_ASSERT(dataPtr);
    STORM_ASSERT(instDesc);

    if (instDesc->offsetExistsBitmap) {
        return this->dataPtr + instDesc->offsetExistsBitmap;
    }

    return Liquid::CAreaData::s_fullTable;
}

float Liquid::CInstanceVertexData::GetHeight(uint32_t index) {
    STORM_ASSERT(dataPtr);
    STORM_ASSERT(instDesc);

    if (this->instDesc->vertexFormat > LIQUID_VERTEX_HEIGHT_TEXCOORD) {
        return 0.0f;
    }

    STORM_ASSERT(instDesc->vtxOffset);
    return reinterpret_cast<const float*>(this->dataPtr + this->instDesc->vtxOffset)[index];
}

uint8_t Liquid::CInstanceVertexData::GetDepth(uint32_t index) {
    STORM_ASSERT(dataPtr);
    STORM_ASSERT(instDesc);

    const SMLiquidInstance* instDesc = this->instDesc;

    if (instDesc->vertexFormat == LIQUID_VERTEX_HEIGHT_DEPTH) {
        STORM_ASSERT(instDesc->vtxOffset);
        return (this->dataPtr + instDesc->vtxOffset + 4 * this->vertexCount)[index];
    }

    if (instDesc->vertexFormat != LIQUID_VERTEX_DEPTH_ONLY) {
        return 0;
    }

    if (instDesc->vtxOffset) {
        return (this->dataPtr + instDesc->vtxOffset)[index];
    }

    return 0xFF;
}

const uint16_t* Liquid::CInstanceVertexData::GetTexCoord(uint32_t index) {
    STORM_ASSERT(dataPtr);
    STORM_ASSERT(instDesc);

    if (this->instDesc->vertexFormat == LIQUID_VERTEX_HEIGHT_TEXCOORD) {
        STORM_ASSERT(instDesc->vtxOffset);
        return reinterpret_cast<const uint16_t*>(this->dataPtr + this->instDesc->vtxOffset + 4 * (index + this->vertexCount));
    }

    return Liquid::CAreaData::s_defaultTexCoord;
}

Liquid::CChunkVertexData::CChunkVertexData(const uint8_t* data, uint32_t format) {
    this->vtxData = data;
    this->format = format;
}

float Liquid::CChunkVertexData::GetHeight(uint32_t index) {
    STORM_ASSERT(vtxData);

    if (this->format > LIQUID_VERTEX_HEIGHT_TEXCOORD) {
        return 0.0f;
    }

    return reinterpret_cast<const SLVert*>(this->vtxData + 8 * index)->m_waterVert.height;
}

uint8_t Liquid::CChunkVertexData::GetDepth(uint32_t index) {
    STORM_ASSERT(vtxData);

    uint32_t format = this->format;

    if (format == LIQUID_VERTEX_HEIGHT_DEPTH || format == LIQUID_VERTEX_DEPTH_ONLY) {
        return reinterpret_cast<const SLVert*>(this->vtxData + 8 * index)->m_waterVert.depth;
    }

    return 0;
}

const uint16_t* Liquid::CChunkVertexData::GetTexCoord(uint32_t index) {
    STORM_ASSERT(vtxData);

    if (this->format == LIQUID_VERTEX_HEIGHT_TEXCOORD) {
        return &reinterpret_cast<const SLVert*>(this->vtxData + 8 * index)->m_magmaVert.s;
    }

    return Liquid::CAreaData::s_defaultTexCoord;
}

Liquid::CInstanceVertexData::CInstanceVertexData(const Liquid::CAreaData* areaData, const SMLiquidInstance* instance) {
    this->dataPtr = areaData->dataPtr;
    this->instDesc = instance;
    this->vertexCount = (instance->width + 1) * (instance->height + 1);
}
