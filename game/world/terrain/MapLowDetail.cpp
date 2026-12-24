#include "game/world/buildings/BuildingData.h"
#include "game/world/terrain/MapLowDetail.h"
#include "game/world/terrain/TerrainRead.h"
#include "engine/console/IConsole.h"
#include "engine/math/Color.h"
#include "game/world/map/MapDefs.h"
#include <cmath>
#include <cstring>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/storm/storm.h"
#include "engine/math/cmath.h"
#include "game/world/visibility/CWorldOcclusion.h"
#include "game/world/map/FVBBList.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/World.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "engine/graphics/device/gpu-resources/CGxVertexPC.h"

CMapAreaLow::CMapAreaLow() {
    this->sphere.r = 0.0f;
    this->index.x = 0;
    this->index.y = 0;
    this->horizonLink.m_prevLink = nullptr;
    this->horizonLink.m_next = nullptr;
    this->indexCount = 0;
    this->block = nullptr;
    this->flags = CMapAreaLow::FLAGS::NONE;
    this->heights = nullptr;
    this->holes = nullptr;
}

CMapLowDetail::CMapLowDetail() {
    memset(this->m_areaTable, 0, sizeof(this->m_areaTable));
}

CMapLowDetail::~CMapLowDetail() {
    STORM_ASSERT(m_terrain == nullptr);

    for (uint32_t i = 0; i < MAP_AREA_COUNT; i++) {
        STORM_ASSERT(m_areaTable[i] == nullptr);
    }

    STORM_ASSERT(m_mapObjDefList.Count() == 0);
}

void CMapLowDetail::Purge() {
    for (uint32_t i = 0; i < 4096; i++) {
        CMapAreaLow* areaLow = this->m_areaTable[i];

        if (areaLow) {
            if (areaLow->block) {
                CMap::s_vbbList.Release(areaLow->block);
            }

            this->m_areaTable[i]->block = nullptr;
        }
    }
}

void CMapLowDetail::CullHorizonAreas(const C3Vector* pos) {
    float y = -(pos->y - 17066.666f);
    float x = -(pos->x - 17066.666f) * OO_COORD_TO_CHUNK;
    int32_t row = CMath::fint_(x - 0.5f);
    y = y * OO_COORD_TO_CHUNK;
    int32_t col = CMath::fint_(y - 0.5f);
    int32_t radius = static_cast<int32_t>(static_cast<int64_t>(World::s_horizonFarClipScale * World::farClip * 0.030000001f));

    int32_t minCol = ((col - radius) >> 4) - 2;
    int32_t minRow = ((row - radius) >> 4) - 2;
    int32_t maxCol = ((col + radius) >> 4) + 2;
    int32_t maxRow = ((radius + row) >> 4) + 2;

    if (minRow < 0) {
        minRow = 0;
    }

    if (minCol < 0) {
        minCol = 0;
    }

    if (maxCol >= MAP_AREAS_PER_AXIS) {
        maxCol = MAP_AREAS_PER_AXIS - 1;
    }

    if (maxRow >= MAP_AREAS_PER_AXIS) {
        maxRow = MAP_AREAS_PER_AXIS - 1;
    }

    for (int32_t r = minRow; r <= maxRow; r++) {
        for (int32_t c = minCol; c <= maxCol; c++) {
            CMapAreaLow* area = this->m_areaTable[CMap::GetAreaIndex(c, r)];

            if (!area || CWorldScene::FrustumCull(&area->bbox) || CWorldOcclusion::QueryVolumes(&area->sphere)) {
                continue;
            }

            if (World::farClip > 300.0f && CWorldOcclusion::QueryBuffer(&area->bbox, CWorldOcclusion::QUERY_FLAG_UNKNOWN_20 | CWorldOcclusion::QUERY_FLAG_TEST_NEAR)) {
                continue;
            }

            CWorldScene::AddHorizonChunk(area);
        }
    }

    for (uint32_t i = 0; i < this->m_mapObjDefList.Count(); i++) {
        CMapObjDef* def = this->m_mapObjDefList.m_data[i];

        if (def->mapObj->isGroupLoaded && !CWorldScene::FrustumCull(&def->bbox) && !CWorldOcclusion::QueryVolumes(&def->sphere)) {
            CWorldScene::AddHorizonMapObjDef(def);
        }
    }
}

void CMapLowDetail::Load(const char* mapPath, const char* mapName) {
    char fileName[256];
    SFileImpl* file;

    SStrPrintf(fileName, sizeof(fileName), "%s\\%s.wdl", mapPath, mapName);
    SFileOpenFile(fileName, &file);

    if (!file) {
        return;
    }

    const uint32_t size = SFileGetFileSize(file, nullptr);
    const std::unique_ptr<std::byte[]> bytes = std::make_unique_for_overwrite<std::byte[]>(size ? size : 1);
    const bool wasRead = SFileReadFile(file, bytes.get(), size, nullptr, nullptr, 0) != 0;
    SFileCloseFile(file);

    ReadReport report;

    if (wasRead) {
        this->m_terrain = ReadLowDetailTerrain(Bytes(bytes.get(), size), report);
    } else {
        report.reason = "the file could not be read";
    }

    // A map whose low detail was refused has none, as a map without the file.
    if (!this->m_terrain) {
        ConsoleWriteA("Low detail refused: %s: %s", ERROR_COLOR, fileName, report.reason);
        return;
    }

    const LowDetailTerrain& terrain = *this->m_terrain;
    uint32_t index = 0;

    for (uint32_t y = 0; y < MAP_CHUNKS_PER_MAP_AXIS; y += MAP_CHUNKS_PER_AREA_AXIS) {
        for (uint32_t x = 0; x < MAP_CHUNKS_PER_MAP_AXIS; x += MAP_CHUNKS_PER_AREA_AXIS) {
            const uint16_t tile = terrain.tiles[index];

            if (tile != LowDetailTerrain::NONE) {
                CMapAreaLow* mapAreaLow = CMap::AllocAreaLow();
                STORM_ASSERT(mapAreaLow);
                this->m_areaTable[index] = mapAreaLow;
                mapAreaLow->heights = terrain.heights.data() + static_cast<size_t>(tile) * LowDetailTerrain::HEIGHTS_PER_TILE;

                int32_t minHeight = 100000;
                int32_t maxHeight = -100000;

                for (uint32_t i = 0; i < LOW_DETAIL_VERTEX_COUNT; i++) {
                    int32_t height = mapAreaLow->heights[i];

                    if (height > maxHeight) {
                        maxHeight = height;
                    }

                    if (height < minHeight) {
                        minHeight = height;
                    }
                }

                mapAreaLow->index.x = x >> 4;
                mapAreaLow->index.y = y >> 4;

                float top = 17066.666f - static_cast<float>(y) * 33.333332f;
                mapAreaLow->topLeft.x = top;
                mapAreaLow->bbox.t.x = top;

                float left = static_cast<float>(x) * -33.333332f + 17066.666f;
                mapAreaLow->topLeft.y = left;
                mapAreaLow->bbox.t.y = left;
                mapAreaLow->bbox.t.z = static_cast<float>(maxHeight);
                mapAreaLow->bbox.b.x = top - 533.33331f;
                mapAreaLow->bbox.b.y = left - 533.33331f;
                mapAreaLow->bbox.b.z = static_cast<float>(minHeight);

                mapAreaLow->sphere.c.x = (mapAreaLow->bbox.t.x + mapAreaLow->bbox.b.x) * 0.5f;
                mapAreaLow->sphere.c.y = (mapAreaLow->bbox.b.y + mapAreaLow->bbox.t.y) * 0.5f;
                mapAreaLow->sphere.c.z = 0.5f * (mapAreaLow->bbox.b.z + mapAreaLow->bbox.t.z);
                float dz = mapAreaLow->bbox.t.z - mapAreaLow->sphere.c.z;
                float dy = mapAreaLow->bbox.t.y - mapAreaLow->sphere.c.y;
                float dx = mapAreaLow->bbox.t.x - mapAreaLow->sphere.c.x;
                mapAreaLow->sphere.r = CMath::sqrt_(dx * dx + dy * dy + dz * dz);

                if (terrain.hasHoles[tile]) {
                    const uint16_t* holes = terrain.holes.data() + static_cast<size_t>(tile) * LowDetailTerrain::HOLE_ROWS;
                    mapAreaLow->holes = holes;
                    mapAreaLow->indexCount = 0;

                    for (uint32_t row = 0; row < LOW_DETAIL_CELLS_PER_AXIS; row++) {
                        for (uint32_t bit = 0; bit < LOW_DETAIL_CELLS_PER_AXIS; bit++) {
                            if (!((1 << bit) & holes[row])) {
                                mapAreaLow->indexCount += LOW_DETAIL_INDICES_PER_CELL;
                            }
                        }
                    }
                } else {
                    mapAreaLow->holes = nullptr;
                    mapAreaLow->indexCount = LOW_DETAIL_INDEX_COUNT;
                }
            }

            index++;
        }
    }

    C3Vector center(17066.666f, 17066.666f, 0.0f);
    this->m_mapObjDefList.SetCount(static_cast<uint32_t>(terrain.buildings.size()));

    for (uint32_t i = 0; i < terrain.buildings.size(); i++) {
        const BuildingPlacement& def = terrain.buildings[i];
        CMapObjDef* mapObjDef = CMap::CreateMapObjDef(terrain.names.data() + def.name, def, &center, false);

        if (!CMap::s_isStreamingMode) {
            CMapObj* mapObj = mapObjDef->mapObj;

            if (!mapObj->isGroupLoaded) {
                mapObj->WaitLoad();
            }

            uint32_t groupCount = mapObj->GroupCount();

            for (uint32_t j = 0; j < groupCount; j++) {
                if (!mapObj->IsGroupLoaded(j)) {
                    STORM_ASSERT(mapObj->IsGroupLoading(j) == 0);
                    mapObj->ReadGroup(j);
                    mapObj->WaitLoadGroup(j);
                }
            }
        }

        mapObjDef->AddRef();
        this->m_mapObjDefList.m_data[i] = mapObjDef;
    }
}

void CMapLowDetail::Unload() {
    for (uint32_t i = 0; i < 4096; i++) {
        if (this->m_areaTable[i]) {
            CMap::FreeAreaLow(this->m_areaTable[i]);
            this->m_areaTable[i] = nullptr;
        }
    }

    for (uint32_t i = 0; i < this->m_mapObjDefList.m_count; i++) {
        this->m_mapObjDefList.m_data[i]->ReleaseRef();
        CMap::PurgeMapObjDef(this->m_mapObjDefList.m_data[i]);
    }

    this->m_mapObjDefList.m_count = 0;
    this->m_terrain.reset();
}
