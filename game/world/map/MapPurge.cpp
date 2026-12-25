#include "game/world/doodads/MapDoodadDef.h"
#include "engine/models/M2Data.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/map/Types.h"
#include "game/world/World.h"
#include "engine/models/M2Scene.h"
#include "game/world/map/MapDefs.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/base/Handle.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/util/GxuLight.h"
#include "engine/services/AsyncFile.h"
#include "engine/storm/stpl.h"
#include "game/world/liquid/Liquid.h"
#include "game/world/liquid/CChunkLiquid.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/map/FVBBList.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/map/MapLoad.h"
#include "game/world/terrain/MapLowDetail.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/terrain/TerrainChunkNumbers.h"
#include "engine/console/ConsoleVar.h"
#include "engine/memory/CDataAllocator.h"
#include "game/sound/SoundInterface2.h"

void CMapDoodadDef::Purge(CMapDoodadDef* doodadDef) {
    if (doodadDef->m_refCount) {
        return;
    }

    if (doodadDef->model) {
        doodadDef->model->SetSequenceCallback(nullptr, 0);
        doodadDef->model->SetEventCallback(nullptr, 0);
        doodadDef->model->m_lightingCallback = nullptr;
        doodadDef->model->m_lightingArg = nullptr;
        doodadDef->model->Release();
        doodadDef->model = nullptr;
    }

    doodadDef->doodadDefLink.Unlink();
    CMap::FreeDoodadDef(doodadDef);
}

void CMap::PurgeMapObjDefGroup(CMapObjDefGroup* mapObjDefGroup) {
    for (CMapBaseObjLink* link = mapObjDefGroup->doodadDefLinkList.Head(); link;) {
        CMapBaseObjLink* next = mapObjDefGroup->doodadDefLinkList.Next(link);
        CMapDoodadDef* doodadDef = static_cast<CMapDoodadDef*>(link->owner);
        CMap::FreeBaseObjLink(link);

        if (!(doodadDef->flags & MAPOBJ_FLAG_IN_MAPOBJ)) {
            CMapDoodadDef::Purge(doodadDef);
        }

        link = next;
    }

    for (CMapBaseObjLink* link = mapObjDefGroup->entityLinkList.Head(); link;) {
        CMapBaseObjLink* next = mapObjDefGroup->entityLinkList.Next(link);
        CMap::FreeBaseObjLink(link);
        link = next;
    }

    for (CMapBaseObjLink* link = mapObjDefGroup->lightLinkList.Head(); link;) {
        CMapBaseObjLink* next = mapObjDefGroup->lightLinkList.Next(link);
        CMap::FreeBaseObjLink(link);
        link = next;
    }

    for (CMapBaseObjLink* link = mapObjDefGroup->unkLinkList.Head(); link;) {
        CMapBaseObjLink* next = mapObjDefGroup->unkLinkList.Next(link);
        CMap::FreeBaseObjLink(link);
        link = next;
    }

    CMap::FreeMapObjDefGroup(mapObjDefGroup);
}

void CMap::PurgeMapObjDef(CMapObjDef* mapObjDef) {
    if (mapObjDef->m_refCount) {
        return;
    }

    for (CMapBaseObjLink* link = mapObjDef->groupLinkList.Head(); link;) {
        CMapBaseObjLink* next = mapObjDef->groupLinkList.Next(link);
        CMapObjDefGroup* mapObjDefGroup = static_cast<CMapObjDefGroup*>(link->owner);
        CMap::FreeBaseObjLink(link);
        CMap::PurgeMapObjDefGroup(mapObjDefGroup);
        link = next;
    }

    if (mapObjDef->defGroups.m_count == 0xFFFFFFFF) {
        mapObjDef->defGroups.m_dynamic.m_count = 0;
    } else {
        mapObjDef->defGroups.m_count = 0;
    }

    for (uint32_t i = 0; i < mapObjDef->lightsArray.m_count; i++) {
        if (mapObjDef->lightsArray.m_data[i]) {
            CMap::DestroyLight(mapObjDef->lightsArray.m_data[i]);
        }
    }

    mapObjDef->lightsArray.m_count = 0;
    CMapObj::Delete(mapObjDef->mapObj);
    mapObjDef->mapObj = nullptr;
    CMap::FreeMapObjDef(mapObjDef);

    DayNight::DNInfo* info = DayNight::GetInfo();

    if (info->interiorMapObjDef == mapObjDef) {
        info->interiorMapObjDef = nullptr;
        info->interiorFogBlend = 0.0f;
        info->interiorGroups.m_count = 0;
    }
}

void CMapChunk::Purge() {
    TerrainChunkNumbers::Gone(*this);

    if (this->m_renderChunk) {
        CMap::FreeRenderChunk(this->m_renderChunk);
        this->m_renderChunk = nullptr;
    }

    if (this->detailDoodadInst) {
        CDetailDoodad::FreeInst(this->detailDoodadInst);
        this->detailDoodadInst = nullptr;
    }

    CChunkLiquid* liquid = this->liquidsList.Head();

    while (liquid) {
        CChunkLiquid* next = this->liquidsList.Next(liquid);
        liquid->chunkLink.Unlink();
        liquid->Purge();
        CMap::FreeChunkLiquid(liquid);
        liquid = next;
    }

    this->sortListLink.Unlink();

    for (CMapBaseObjLink* link = this->doodadDefLinkList.Head(); link;) {
        CMapBaseObjLink* next = this->doodadDefLinkList.Next(link);
        CMapDoodadDef* doodadDef = static_cast<CMapDoodadDef*>(link->owner);
        CMap::FreeBaseObjLink(link);

        if (!(doodadDef->flags & MAPOBJ_FLAG_IN_MAPOBJ)) {
            CMapDoodadDef::Purge(doodadDef);
        }

        link = next;
    }

    for (CMapBaseObjLink* link = this->mapObjDefLinkList.Head(); link;) {
        CMapBaseObjLink* next = this->mapObjDefLinkList.Next(link);
        CMapObjDef* mapObjDef = static_cast<CMapObjDef*>(link->owner);
        CMap::FreeBaseObjLink(link);
        CMap::PurgeMapObjDef(mapObjDef);
        link = next;
    }

    for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link;) {
        CMapBaseObjLink* next = this->m_parentLinkList.Next(link);
        CMap::FreeBaseObjLink(link);
        link = next;
    }

    for (CMapBaseObjLink* link = this->entityLinkList.Head(); link;) {
        CMapBaseObjLink* next = this->entityLinkList.Next(link);
        CMap::FreeBaseObjLink(link);
        link = next;
    }

    for (CMapBaseObjLink* link = this->lightLinkList.Head(); link;) {
        CMapBaseObjLink* next = this->lightLinkList.Next(link);
        CMap::FreeBaseObjLink(link);
        link = next;
    }

    for (SI2SoundHandle* sound = this->soundHandleList.Head(); sound;) {
        SI2::StopAdvancedSound(sound->m_advancedId);
        sound = this->soundHandleList.DeleteNode(sound);
    }
}

void CMapArea::PurgeChunk(CMapChunk* chunk) {
    chunk->Purge();
    CMap::FreeChunk(chunk);
}

void CMapArea::Purge() {
    this->CancelLoad();
    this->DropSquares();

    for (CMapBaseObjLink* link = this->chunkLinkList.Head(); link;) {
        CMapChunk* chunk = static_cast<CMapChunk*>(link->owner);
        CMapBaseObjLink* next = this->chunkLinkList.Next(link);
        this->chunkTable[MAP_CHUNKS_PER_AREA_AXIS * chunk->aIndex.y + chunk->aIndex.x] = nullptr;
        CMap::FreeBaseObjLink(link);
        chunk->Purge();
        CMap::FreeChunk(chunk);
        link = next;
    }

    const auto close = [](HTEXTURE texture) {
        if (texture) {
            HandleClose(reinterpret_cast<HOBJECT>(texture));
        }
    };

    for (uint32_t i = 0; i < this->m_textures.m_count; i++) {
        close(this->m_textures.m_data[i].m_texture);
    }

    this->m_textures.m_count = 0;

    for (const HeightTextureSlot& slot : this->m_heightTextures) {
        close(slot.texture);
    }

    this->m_heightTextures.clear();

    for (CMapBaseObjLink* link = this->m_parentLinkList.Head(); link;) {
        CMapBaseObjLink* next = this->m_parentLinkList.Next(link);
        CMap::FreeBaseObjLink(link);
        link = next;
    }
}

void CMap::PurgeArea(CMapArea* area) {
    CMap::RemoveAreaFromTable(area);
    area->Purge();
    CMap::FreeArea(area);
}

void CMap::PurgeMaps() {
    CMapBaseObjLink* link = CMap::areaLinkList.Head();

    while (link) {
        CMapBaseObjLink* next = CMap::areaLinkList.Next(link);
        CMapArea* area = static_cast<CMapArea*>(link->owner);
        CMap::FreeBaseObjLink(link);
        CMap::RemoveAreaFromTable(area);
        area->Purge();
        CMap::FreeArea(area);
        link = next;
    }

    for (uint32_t i = 0; i < 4096; i++) {
        if (CMap::areaMedArray[i]) {
            CMap::FreeAreaMed(CMap::areaMedArray[i]);
            CMap::areaMedArray[i] = nullptr;
        }
    }

    CMap::s_lowDetail.Purge();
    TerrainSquares::Free();
}
