#include "game/world/liquid/Liquid.h"
#include "game/world/terrain/TerrainData.h"

// What a vertex of a liquid of the ground has, by the kind of its vertices. The kind is the liquid's own, or for one
// of the old kinds the one the tables give its material.

static const uint16_t s_defaultTexCoord[2] = { 0, 0 };

Liquid::CTerrainVertexData::CTerrainVertexData(const TerrainLiquid& liquid, uint32_t format) : liquid(&liquid), format(format) {
}

float Liquid::CTerrainVertexData::GetHeight(uint32_t index) {
    if (this->liquid->flat) {
        return this->liquid->minLevel;
    }

    if (this->format > LIQUID_VERTEX_HEIGHT_TEXCOORD) {
        return 0.0f;
    }

    return this->liquid->heights[index];
}

uint8_t Liquid::CTerrainVertexData::GetDepth(uint32_t index) {
    if (this->liquid->flat) {
        return 0xFF;
    }

    if (this->format != LIQUID_VERTEX_HEIGHT_DEPTH && this->format != LIQUID_VERTEX_DEPTH_ONLY) {
        return 0;
    }

    // A liquid of depths alone that has none is deep everywhere.
    return this->liquid->depths.empty() ? 0xFF : this->liquid->depths[index];
}

uint8_t Liquid::CTerrainVertexData::GetFileDepth(uint32_t index) {
    return this->liquid->flat || index >= this->liquid->depths.size() ? 0xFF : this->liquid->depths[index];
}

const uint16_t* Liquid::CTerrainVertexData::GetTexCoord(uint32_t index) {
    if (this->format == LIQUID_VERTEX_HEIGHT_TEXCOORD && !this->liquid->flat) {
        return &this->liquid->coords[2 * index];
    }

    return s_defaultTexCoord;
}
