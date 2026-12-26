#include "tools/render-bench/World.h"

#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <iterator>
#include <span>
#include <vector>
#include <cstdlib>
#include <cstring>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/graphics/post-effects/FFX.h"
#include "engine/ui/frames/CSimpleTop.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/GroundRenderer.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/models/M2Scene.h"
#include "engine/models/ModelFileParticles.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CRect.h"
#include "game/entities/appearance/TextureCache.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/FootprintTexturesRec.h"
#include "game/data/records/MapRec.h"
#include "game/data/records/TerrainTypeRec.h"
#include "game/world/camera/Camera.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/Barrier.h"
#include "engine/math/NTempest.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/C3Ray.h"
#include "engine/math/geometry/C3Segment.h"
#include "game/world/buildings/BuildingAmbient.h"
#include "game/world/buildings/BuildingData.h"
#include "game/world/buildings/BuildingDraw.h"
#include "game/world/buildings/BuildingLights.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/post-effects/SmoothEdges.h"
#include "game/world/shadows/ProjectTex.h"
#include "game/world/shadows/ShadowMaps.h"
#include "game/world/time/FrameTime.h"
#include "game/world/time/GameTime.h"
#include "game/world/weather/MapWeather.h"
#include "game/world/map/CMap.h"
#include "game/world/map/MapDefs.h"
#include "game/world/map/Types.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/World.h"
#include "tools/render-bench/Buildings.h"
#include "tools/render-bench/Clock.h"
#include "tools/render-bench/Entities.h"

// See World.h.

static CSimpleTop* s_top;
static CGWorldFrame* s_frame;
static const MapRec* s_map;
static int32_t s_timeOfDay;
static WorldLook s_look;
static CMapBaseObj* s_building;
/// What WorldStandInBuilding made.
static std::vector<CMapBaseObjLink*> s_buildingLinks;
static float s_farClip;
static bool s_decals;
/// Where the decals are placed from: the camera that opened the map.
static C3Vector s_decalsFrom;
static float s_decalsYaw;
static HTEXTURE s_circleTexture;

void WorldInitialize() {
    CameraRegisterCVars();
    // The game registers this one with its interface (CGGameUI); the camera reads it.
    g_cvAutoInteract = CVar::Register("autoInteract", nullptr, CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_DEFAULT, false, nullptr, false);
    s_top = new (__FILE__, __LINE__) CSimpleTop();
    s_frame = static_cast<CGWorldFrame*>(CGWorldFrame::Create(nullptr));
    // Hidden, it gets no mouse nor key: its handlers expect the game's input control.
    s_frame->Hide();
}

void WorldShutdown() {
    WorldClose();

    if (s_circleTexture) {
        HandleClose(std::bit_cast<HOBJECT>(s_circleTexture));
        s_circleTexture = nullptr;
    }

    delete s_frame;
    s_frame = nullptr;
    delete s_top;
    s_top = nullptr;
}

int32_t WorldFindMap(const char* name) {
    char* end;
    const long id = strtol(name, &end, 10);

    for (int32_t i = 0; i < g_mapDB.GetNumRecords(); i++) {
        const MapRec* map = g_mapDB.GetRecordByIndex(i);

        if (*end ? map->m_Directory && !SStrCmpI(map->m_Directory, name, STORM_MAX_STR) : map->m_ID == id) {
            return map->m_ID;
        }
    }

    return -1;
}

WorldClouds WorldGetClouds() {
    const DayNight::DNClouds& clouds = DayNight::g_clouds;
    return { clouds.m_row, clouds.m_animFrame, clouds.m_texIndex, { clouds.m_prevRow.m_data, clouds.m_prevRow.m_data + clouds.m_prevRow.m_count } };
}

void WorldSetClouds(const WorldClouds& clouds) {
    DayNight::g_clouds.m_row = clouds.row;
    DayNight::g_clouds.m_animFrame = static_cast<uint16_t>(clouds.frame);
    DayNight::g_clouds.m_texIndex = static_cast<uint8_t>(clouds.texture);
    std::copy(clouds.lastRow.begin(), clouds.lastRow.end(), DayNight::g_clouds.m_prevRow.m_data);
}

void WorldResetClouds() {
    DayNight::DNClouds& clouds = DayNight::g_clouds;
    clouds.m_animTime = 0.0f;
    clouds.m_animFrame = 0;
    clouds.m_texIndex = 0;
    std::fill_n(clouds.m_prevRow.m_data, clouds.m_prevRow.m_count, 0.0f);
}

void WorldRedrawClouds() {
    DayNight::g_clouds.m_fullUpdate = 1;
}

void WorldRedrawShadows() {
    CShadowMaps::OnMapLoad();
}

void WorldStartClouds(uint32_t row) {
    DayNight::g_clouds.m_row = row % DayNight::g_clouds.m_size;
}

void WorldMoveCamera(const C3Vector& position, float yaw, float pitch) {
    const float level = cosf(pitch);
    CGCamera* camera = s_frame->m_camera;
    camera->m_position = position;
    camera->SetFacing(C3Vector(level * cosf(yaw), level * sinf(yaw), sinf(pitch)), C3Vector(0.0f, 0.0f, 1.0f));
}

bool WorldOpen(int32_t mapId, const C3Vector& position, float yaw, float pitch, int32_t timeOfDay, const WorldLook& look) {
    WorldClose();
    const MapRec* map = g_mapDB.GetRecord(mapId);

    if (!map || !map->m_Directory) {
        return false;
    }

    char path[260];
    SStrPrintf(path, sizeof(path), "World\\Maps\\%s\\%s.wdt", map->m_Directory, map->m_Directory);

    if (!SFile::FileExists(path)) {
        return false;
    }

    WorldMoveCamera(position, yaw, pitch);

    // As ClientInitializeGame.
    g_theGxDevicePtr->MasterEnableSet(GxMasterEnable_Fog, Gx_Enable);
    C3Vector start = position;
    CWorld::LoadMap(map->m_Directory, &start, map->m_ID, 1);
    s_map = map;
    s_farClip = World::farClip;
    s_timeOfDay = timeOfDay;
    s_look = look;
    s_decalsFrom = position;
    s_decalsYaw = yaw;
    CGWorldFrame::SetScreenEffect(look.screenEffect);

    if (look.weather) {
        World::s_weather->SetType(look.weather, 1.0f, nullptr, false, 1.0f);
    }

    return true;
}

bool WorldSetPortals([[maybe_unused]] bool on) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    CWorld::SetNoPortalCulling(!on);
    return true;
#else
    return on;
#endif
}

void WorldSetOcclusion(bool on) {
    CWorld::enables = on ? CWorld::enables | Enables::Enable_Culling : CWorld::enables & ~Enables::Enable_Culling;
}

bool WorldAddBuilding(const char* file, const C3Vector& position, CAaBox& bounds) {
    if (!s_map || s_building || !SFile::FileExists(file)) {
        return false;
    }

    CMapBaseObj* const object = CWorld::ObjectCreate(file, position, 0.0f, 1, 0, 0, 0, nullptr, nullptr, 0);
    s_building = object;
    CMapObjDef* const def = static_cast<CMapObjDef*>(object);

    if (!def->mapObj->isGroupLoaded || !def->mapObj->root) {
        return false;
    }

    // A building alone is looked at from as far as it is large: the fog of the map would hide the large ones.
    g_theGxDevicePtr->MasterEnableSet(GxMasterEnable_Fog, Gx_Disable);
    bounds = def->bbox;
    return true;
}

void WorldStandInBuilding(const C3Vector& position) {
    const int32_t cellY = CMath::fint_((HALF_WORLD_SIZE - position.y) * OO_COORD_TO_SUBCHUNK - 0.5f);
    const int32_t cellX = CMath::fint_((HALF_WORLD_SIZE - position.x) * OO_COORD_TO_SUBCHUNK - 0.5f);
    CMapArea* const area = s_building ? CMap::GetAreaForCell(cellY, cellX) : nullptr;
    CMapChunk* const chunk = area && !area->asyncObject ? area->GetChunkForCell(cellY, cellX) : nullptr;

    if (!chunk || std::ranges::any_of(s_buildingLinks, [chunk](const CMapBaseObjLink* link) { return link->ref == chunk; })) {
        return;
    }

    CMapBaseObjLink* const link = CMap::AllocBaseObjLink(s_building);
    link->ref = chunk;
    chunk->mapObjDefLinkList.LinkToTail(link);
    s_buildingLinks.push_back(link);
}

namespace {

/** From 0 to 1, the same in every run. */
class QueryRandom {
    public:
    float Next() {
        m_state = m_state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<float>(m_state >> 40) * (1.0f / 0x1000000);
    }

    private:
    uint64_t m_state = 0x9E3779B97F4A7C15ull;
};

} // namespace

/** Asks for the light over the middle of each floor of a room, and compares it with that of the floor by the rule of the walls. */
static void CheckRoomLight(CMapObj* mapObj, uint32_t index, uint32_t doodadSet, BuildingLines& lines) {
    const BuildingRoot& root = *mapObj->root;
    const BuildingGroup& data = *mapObj->groups[index]->data;

    if (!root.filesByNumber || data.flags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK) {
        return;
    }

    const C3Vector ambient(BuildingAmbient(root, data, doodadSet));

    for (uint32_t face = 0; face < data.faces.Count(); face++) {
        const uint32_t corners[3] = { data.faces.Corner(3 * face), data.faces.Corner(3 * face + 1), data.faces.Corner(3 * face + 2) };

        if (std::min({ data.normals[corners[0]].z, data.normals[corners[1]].z, data.normals[corners[2]].z }) < 0.7f) {
            continue;
        }

        C3Vector middle(0.0f, 0.0f, 0.0f);
        C3Vector floor = ambient;

        for (const uint32_t corner : corners) {
            middle += data.positions[corner] * (1.0f / 3.0f);
            floor += data.colors.empty() ? C3Vector(0.0f, 0.0f, 0.0f) : C3Vector(data.colors[corner]) * (2.0f / 3.0f);
        }

        const C3Vector lamps = BuildingLightAt(root, data, middle, C3Vector(0.0f, 0.0f, 1.0f));
        const C3Vector expected = WithLamps(floor, lamps);
        CImVector color;
        uint8_t flag = 0;
        const bool answered = mapObj->QueryLighting(index, middle, face, doodadSet, &color, &flag);
        const C3Vector light(color);
        const auto differs = [](float a, float b) { return fabsf(a - std::min(b, 1.0f)) > 4.0f / 255.0f; };
        lines.floors++;
        lines.floorsWithLamps += lamps.x + lamps.y + lamps.z > 0.0f;
        lines.floorsDifferent += !answered || differs(light.x, expected.x) || differs(light.y, expected.y) || differs(light.z, expected.z);
        lines.floorSum += std::max({ color.r, color.g, color.b });
    }
}

bool WorldCheckBuildingLines(uint32_t count, BuildingLines& lines) {
    // Not asked: the faces that are blended only (WORLD_QUERY_WMO_NON_OPAQUE). The two ways the client walks a
    // leaf, with and without its cache, do not skip the same faces for that question, in the stock buildings too.
    static const uint32_t QUERIES[] = {
        WORLD_QUERY_WMO_COLLISION,
        WORLD_QUERY_WMO_COLLISION | WORLD_QUERY_WMO_CAMERA,
        WORLD_QUERY_WMO_RENDER,
    };

    if (!s_building) {
        return false;
    }

    CMapObj* const mapObj = static_cast<CMapObjDef*>(s_building)->mapObj;
    lines.rootFlags = mapObj->root->flags;
    memcpy(&lines.rootAmbient, &mapObj->root->ambientColor, sizeof(lines.rootAmbient));
    const uint32_t groupCount = static_cast<uint32_t>(mapObj->root->groups.size());
    const uint32_t each = std::max<uint32_t>(count / std::max<uint32_t>(groupCount, 1), 16);
    QueryRandom random;

    for (uint32_t index = 0; index < groupCount; index++) {
        CMapObjGroup* const group = mapObj->groups[index];

        if (!group->IsLoaded() && !group->asyncObject) {
            mapObj->ReadGroup(index);
        }

        mapObj->WaitLoadGroup(index);

        if (!group->data) {
            lines.groupsNotRead++;
            continue;
        }

        const BuildingGroup& data = *group->data;
        lines.faces += data.faces.Count();
        lines.groupsWithColors += !data.colors.empty();
        lines.groupsWithColors2 += !data.colors2.empty();
        lines.groupsInside += !(data.flags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK);
        lines.groupsWithOwnAmbient += data.hasAmbientColor;

        for (const CImVector& color : data.colors) {
            lines.colorSum += static_cast<uint64_t>(color.r) + color.g + color.b;
            lines.colorCount += 3;
        }

        CheckRoomLight(mapObj, index, static_cast<CMapObjDef*>(s_building)->doodadSet, lines);

        if (data.nodes.empty()) {
            lines.groupsWithoutTree++;
            continue;
        }

        // Every face a leaf of the tree names, once.
        std::vector<bool> named(data.faces.Count());
        std::vector<uint32_t> faces;

        for (size_t i = 0; i < data.nodeFaces16.size() + data.nodeFaces32.size(); i++) {
            const uint32_t face = data.NodeFace(static_cast<uint32_t>(i));

            if (!named[face]) {
                named[face] = true;
                faces.push_back(face);
            }
        }

        lines.groups++;
        lines.treeFaces += faces.size();
        const CAaBox& box = data.bounds;
        const C3Vector size(box.t.x - box.b.x, box.t.y - box.b.y, box.t.z - box.b.z);
        const auto point = [&]() {
            return C3Vector(box.b.x + size.x * (random.Next() * 1.2f - 0.1f), box.b.y + size.y * (random.Next() * 1.2f - 0.1f), box.b.z + size.z * (random.Next() * 1.2f - 0.1f));
        };

        for (uint32_t i = 0; i < each; i++) {
            C3Segment line;
            line.start = point();
            line.end = point();

            // Every other line is short, or straight down: what a step and a fall ask.
            if (i % 4 == 1) {
                line.end = C3Vector(line.start.x + (random.Next() - 0.5f) * 6.0f, line.start.y + (random.Next() - 0.5f) * 6.0f, line.start.z + (random.Next() - 0.5f) * 6.0f);
            } else if (i % 4 == 3) {
                line.end = C3Vector(line.start.x, line.start.y, box.b.z - 1.0f);
            }

            const uint32_t flags = QUERIES[i % std::size(QUERIES)];
            const uint16_t ignore = static_cast<uint16_t>(CMapObj::CreateWmoIgnoreFlags(flags));
            float fast = 1.0f;
            float slow = 1.0f;
            int32_t face = -1;
            C3Segment asked = line;
            const bool fastHit = group->Intersect(asked, &fast, flags, ignore, &face);
            const bool slowHit = BuildingSlowIntersect(data, faces, mapObj->root->materials.data(), line, ignore | BuildingFace::F_COLLIDE_HIT, slow);
            lines.lines++;
            lines.hits += slowHit;

            // Counted apart: the slow answer is nearer, which is a face the walk of the tree passed by.
            if (fastHit != slowHit || memcmp(&fast, &slow, sizeof(fast))) {
                (slowHit && (!fastHit || slow < fast) ? lines.grazed : lines.different)++;
            }
        }
    }

    return true;
}

bool WorldBuildingLiquidPoint(C3Vector& point) {
    if (!s_building) {
        return false;
    }

    CMapObjDef* const def = static_cast<CMapObjDef*>(s_building);
    CMapObj* const mapObj = def->mapObj;

    for (uint32_t index = 0; index < mapObj->root->groups.size(); index++) {
        CMapObjGroup* const group = mapObj->groups[index];

        if (!group->IsLoaded() && !group->asyncObject) {
            mapObj->ReadGroup(index);
        }

        mapObj->WaitLoadGroup(index);

        if (!group->data || !group->GetLiquidType()) {
            continue;
        }

        const BuildingGroup& data = *group->data;
        const BuildingLiquid& liquid = data.liquid;
        C3Vector local((data.bounds.b.x + data.bounds.t.x) * 0.5f, (data.bounds.b.y + data.bounds.t.y) * 0.5f, (data.bounds.b.z + data.bounds.t.z) * 0.5f);

        // Under the first tile that has liquid, a yard below the lowest level; the middle of a group that is full.
        for (uint32_t tile = 0; tile < liquid.tiles.size(); tile++) {
            if ((liquid.tiles[tile].flags & BuildingLiquidTile::LIQUID_TYPE_MASK) != BuildingLiquidTile::LIQUID_TYPE_NONE) {
                const C3Vector& corner = liquid.positions[(tile / liquid.tilesX) * liquid.vertsX + tile % liquid.tilesX];
                local = C3Vector(corner.x + 2.0f, corner.y + 2.0f, liquid.minLevel - 1.0f);
                break;
            }
        }

        point = local * def->mat;
        printf("liquid: group %u, type %d, %u by %u tiles, levels %.1f to %.1f\n", index, group->GetLiquidType(), liquid.tilesX, liquid.tilesY, liquid.minLevel, liquid.maxLevel);
        return true;
    }

    return false;
}

bool WorldBuildingInsidePoint(int32_t wanted, C3Vector& point, float& yaw) {
    static const uint32_t STEPS = 9;
    static const uint32_t DIRECTIONS = 24;
    static const float EYES = 1.8f;
    static const float FAR_ENOUGH = 60.0f;
    /// What a way out counts for: better than a wall at the nose, less than a hall.
    static const float OPEN = 8.0f;

    if (!s_building) {
        return false;
    }

    CMapObjDef* const def = static_cast<CMapObjDef*>(s_building);
    CMapObj* const mapObj = def->mapObj;
    CMapObjGroup* chosen = nullptr;
    uint32_t chosenIndex = 0;
    uint32_t most = 0;

    for (uint32_t index = 0; index < mapObj->root->groups.size(); index++) {
        CMapObjGroup* const group = mapObj->groups[index];

        if (wanted >= 0 && index != static_cast<uint32_t>(wanted)) {
            continue;
        }

        if (!group->IsLoaded() && !group->asyncObject) {
            mapObj->ReadGroup(index);
        }

        mapObj->WaitLoadGroup(index);

        if (group->data && !group->data->nodes.empty()) {
            const bool inside = !(group->data->flags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK);
            const uint32_t size = group->data->faces.Count() + (inside ? 0x80000000u : 0);

            if (size > most) {
                most = size;
                chosen = group;
                chosenIndex = index;
            }
        }
    }

    if (!chosen) {
        return false;
    }

    const uint16_t ignore = static_cast<uint16_t>(CMapObj::CreateWmoIgnoreFlags(WORLD_QUERY_WMO_RENDER));
    const auto distance = [&](const C3Vector& start, const C3Vector& direction, float length) {
        C3Segment line;
        line.start = start;
        line.end = start + direction * length;
        float t = 1.0f;
        int32_t face = -1;
        return chosen->Intersect(line, &t, WORLD_QUERY_WMO_RENDER, ignore, &face) ? t * length : -1.0f;
    };

    const CAaBox& box = chosen->data->bounds;
    const C3Vector size = box.t - box.b;
    float best = 0.0f;
    C3Vector local;
    C3Vector ahead;

    for (uint32_t i = 0; i < STEPS * STEPS * STEPS; i++) {
        const auto part = [](uint32_t step) { return (static_cast<float>(step) + 0.5f) / static_cast<float>(STEPS); };
        C3Vector eyes(box.b.x + size.x * part(i % STEPS), box.b.y + size.y * part(i / STEPS % STEPS), box.b.z + size.z * part(i / STEPS / STEPS));
        const float floor = distance(eyes, C3Vector(0.0f, 0.0f, -1.0f), size.z);
        const float ceiling = distance(eyes, C3Vector(0.0f, 0.0f, 1.0f), size.z);

        if (floor < 0.0f || floor + std::max(ceiling, 0.0f) < EYES + 0.3f) {
            continue;
        }

        eyes.z += EYES - floor;
        float sum = ceiling < 0.0f ? 0.0f : OPEN;
        float farthest = 0.0f;
        C3Vector way(1.0f, 0.0f, 0.0f);

        for (uint32_t k = 0; k < DIRECTIONS; k++) {
            const float angle = static_cast<float>(k) * (2.0f * 3.14159265f / static_cast<float>(DIRECTIONS));
            const C3Vector direction(cosf(angle), sinf(angle), 0.0f);
            const float wall = distance(eyes, direction, FAR_ENOUGH);
            sum += wall < 0.0f ? OPEN : wall;

            if (wall > farthest) {
                farthest = wall;
                way = direction;
            }
        }

        if (sum > best) {
            best = sum;
            local = eyes;
            ahead = eyes + way;
        }
    }

    if (best <= 0.0f) {
        return false;
    }

    point = local * def->mat;
    const C3Vector to = ahead * def->mat;
    yaw = atan2f(to.y - point.y, to.x - point.x);
    printf("inside: group %u, %u faces\n", chosenIndex, chosen->data->faces.Count());
    return true;
}

void WorldPrintLight(const char* name) {
    const DayNight::DNInfo& info = *DayNight::GetInfo();
    const DayNight::LightState& place = DayNight::State();
    const auto part = [](float value) { return static_cast<int>(value * 255.0f + 0.5f); };
    const auto print = [](const char* what, const CImVector& color) { printf(", %s %u %u %u", what, color.r, color.g, color.b); };
    const auto printParts = [&](const char* what, const C3Vector& color) { printf(", %s %d %d %d", what, part(color.x), part(color.y), part(color.z)); };
    printf("%s light", name);
    print("ambient", info.light1.ambient);
    print("sun", info.light1.diffuse);
    print("windows ambient", info.light1.mid1);
    print("windows sun", info.light1.mid0);
    printParts("horizon", place.horizonAmbient);
    printParts("ground", place.groundAmbient);
    printf(", glow %.2f, fog from %.0f to %.0f", info.curve0, info.fog.start, info.fog.end);
    print("of", info.fog.color);
    printf(", rooms from %.0f to %.0f", info.fogInterior.start, info.fogInterior.end);
    print("of", info.fogInterior.color);
    printf("\n");
}

void WorldPrintMemory(const char* name) {
    PROCESS_MEMORY_COUNTERS process = {};
    process.cb = sizeof(process);
    K32GetProcessMemoryInfo(GetCurrentProcess(), &process, sizeof(process));
    VmaTotalStatistics card = {};
    vmaCalculateStatistics(static_cast<CGxDeviceVulkan*>(g_theGxDevicePtr)->m_vk.m_allocator, &card);
    printf("memory: %s: %.1f MB in the program, %.1f MB on the card in %u pieces\n", name, static_cast<double>(process.PagefileUsage) / 1048576.0,
        static_cast<double>(card.total.statistics.allocationBytes) / 1048576.0, card.total.statistics.allocationCount);
    const GxVk::WorldTables::Counts counts = static_cast<WorldRendererVulkan*>(g_theGxDevicePtr->World())->Tables().Count();
    printf("memory: %s: %u materials and %u textures with a number, room for %u lights\n", name, counts.materials, counts.textures, counts.lightRoom);
    // Both read now: what the device keeps of them is up to a second old.
    const GxVk::VideoMemoryUse use = static_cast<CGxDeviceVulkan*>(g_theGxDevicePtr)->m_vk.VideoMemoryInUse();
    printf("memory: %s: the card says %.1f MB used; the blocks of the textures %.1f MB, the textures %.1f MB; %u textures lack levels\n", name, static_cast<double>(use.used) / 1048576.0,
        static_cast<double>(use.textureBlocks) / 1048576.0, static_cast<double>(g_theGxDevicePtr->m_videoMemory.textures) / 1048576.0, g_theGxDevicePtr->m_videoMemory.lacking);
}

void WorldSeeAsFarAs(float distance) {
    World::farClip = std::max(World::farClip, distance);
}

void WorldClose() {
    if (!s_map) {
        return;
    }

    EntitiesDestroy();

    // The land would destroy the building too.
    for (CMapBaseObjLink* link : s_buildingLinks) {
        CMap::FreeBaseObjLink(link);
    }

    s_buildingLinks.clear();

    if (s_building) {
        CWorld::ObjectDestroy(s_building);
        s_building = nullptr;
    }

    World::farClip = s_farClip;
    s_map = nullptr;
    World::UnloadMap();

    if (World::s_weather) {
        World::s_weather->Reset();
    }
}

/** CGWorldFrame::UpdateDayNight with the scene's time of day, the world's clock and no player. */
static void UpdateDayNight(const CGCamera* camera, float elapsedSec) {
    DayNight::DNInfo* info = DayNight::GetInfo();
    info->farClip = camera->m_clipRange.h;
    info->deltaSec = elapsedSec;
    info->timeSec = static_cast<float>(ClockGet()) * 0.001f;
    info->cameraPos = camera->m_position;
    info->cameraDir = camera->Forward();
    info->lightRefPos = camera->m_position;
    info->playerPos = camera->m_position;

    // The pictures the stock maps are compared with were drawn with the clock at midnight, whatever the hour of the light.
    if (CMap::s_map.filesByNumber) {
        g_clientGameTime.SetHourAndMinutes(s_timeOfDay);
    }

    info->timeOfDay = s_timeOfDay;
    info->dayProgression = static_cast<float>(s_timeOfDay) * (1.0f / 1440.0f);
    info->day = 0.0f;

    if (s_map->m_timeOfDayOverride >= 0 && s_map->m_timeOfDayOverride <= 1440) {
        info->timeOfDay = 0;
        info->dayProgression = static_cast<float>(s_map->m_timeOfDayOverride) * (1.0f / 1440.0f);
    }

    info->weatherIntensity = World::s_weather->m_densityBlend * World::s_weather->m_fogIntensity;
}

/** CGWorldFrame::OnWorldUpdate without the objects. */
static void UpdateWorld(CGCamera* camera, const CRect& window, float elapsedSec) {
    C3Vector position = camera->m_position;
    C3Vector target = position + camera->Forward();

    CBarrier::SetViewerPos(position);
    camera->m_clipRange.l = World::s_nearClip;
    camera->m_clipRange.h = World::farClip;
    camera->SetupWorldProjection(window);
    UpdateDayNight(camera, elapsedSec);
    CWorld::Update(&position, &target, &position);
}

void WorldSetDecals(bool on) {
    s_decals = on;
}

void WorldSetOwnGround(bool own) {
    if (GroundRenderer* const ground = g_theGxDevicePtr->Ground()) {
        ground->UseOwnPrograms(own);
    }
}

/** A place on the ground from the camera of the decals; false where there is none. */
static bool DecalPlace(float forward, float left, C3Vector& place) {
    place = s_decalsFrom + C3Vector(cosf(s_decalsYaw) * forward - sinf(s_decalsYaw) * left, sinf(s_decalsYaw) * forward + cosf(s_decalsYaw) * left, 0.0f);
    constexpr float RANGE = 60.0f;
    float height;

    if (!CMap::QueryHeight(place, RANGE, &height)) {
        return false;
    }

    place.z = height;
    return true;
}

/** Footprints that are all made again in each frame, so that none fades. */
static void DrawFootprints() {
    // As many as the client keeps for the player.
    constexpr uint32_t ROWS = 4;
    constexpr uint32_t PRINTS = 16;
    const FootprintTexturesRec* const texture = g_footprintTexturesDB.GetRecordByIndex(0);
    const TerrainTypeRec* type = nullptr;

    for (int32_t i = 0; i < g_terrainTypeDB.GetNumRecords() && !type; i++) {
        const TerrainTypeRec* const record = g_terrainTypeDB.GetRecordByIndex(i);
        type = record->m_flags & TERRAIN_TYPE_FLAG_FOOTPRINTS ? record : nullptr;
    }

    if (!texture || !type) {
        return;
    }

    for (uint32_t i = 0; i < ROWS * PRINTS; i++) {
        const float row = static_cast<float>(i / PRINTS);
        const float print = static_cast<float>(i % PRINTS);
        const float size[2] = { 0.6f, 0.9f };
        C3Vector place;

        if (DecalPlace(4.0f + print * 1.2f, row * 4.0f - 6.0f, place)) {
            CMap::NewFootprint(texture->m_ID, size, &place, s_decalsYaw, i % 2, type->m_generatedID, 1);
        }
    }

    CMap::RenderFootprints();
}

/** The circle under a selected unit (CGObject_C::SetCircleRenderStates), of several sizes. */
static void DrawCircles() {
    if (!s_circleTexture) {
        CStatus status;
        s_circleTexture = TextureCreate("Textures\\UnitSelectTexture.blp", CGxTexFlags(), &status, 1);
    }

    CGxTex* const texture = TextureGetGxTex(s_circleTexture, 1, nullptr);

    if (!texture) {
        return;
    }

    g_theGxDevicePtr->RsPush();
    GxRsSet(GxRs_BlendingMode, GxBlend_Add);
    GxRsSet(GxRs_AlphaRef, static_cast<int32_t>(CGxDevice::s_alphaRef[GxBlend_Add]));
    GxRsSet(GxRs_Culling, 0);
    GxRsSet(GxRs_Lighting, 0);
    GxRsSet(GxRs_DepthWrite, 0);
    g_theGxDevicePtr->RsSet(GxRs_Texture0, texture);
    g_theGxDevicePtr->RsSet(GxRs_Texture1, ProjectTex2dGetAddFadeTex());
    GxRsSet(GxRs_ColorOp0, GxTexOp_Mod);
    GxRsSet(GxRs_AlphaOp0, GxTexOp_Mod);
    GxRsSet(GxRs_ColorOp1, GxTexOp_Mod);
    GxRsSet(GxRs_AlphaOp1, GxTexOp_Mod);

    for (const float forward : { 7.0f, 14.0f, 28.0f, 56.0f }) {
        for (const float side : { -0.5f, 0.0f, 0.5f }) {
            const float radius = forward * 0.1f;
            C3Vector place;

            if (!DecalPlace(forward, side * forward, place)) {
                continue;
            }

            const C3Vector reach(radius, radius, std::max(radius, 2.0f));
            CAaBox box;
            box.b = place - reach;
            box.t = place + reach;
            CImVector color;
            color.b = 0x00;
            color.g = 0xFF;
            color.r = 0xFF;
            color.a = 0xFF;
            ProjectTex::Render2d(box, color, nullptr, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_DOODADS, 0.4f);
        }
    }

    g_theGxDevicePtr->RsPop();
}

/** CGWorldFrame::OnWorldRender without the objects, in the same order. */
static void RenderWorld(CGCamera* camera, float elapsedSec) {
    g_theGxDevicePtr->RsPush();
    GxRsSet(GxRs_Multisample, 1);
    CGWorldFrame::UpdateScreenEffectParams();
    FFX::Start();
    GxXformSetViewport(s_look.left, s_look.right, s_look.bottom, s_look.top, 0.0f, 1.0f);

    float minX;
    float maxX;
    float minY;
    float maxY;
    float minZ;
    float maxZ;
    GxXformViewport(minX, maxX, minY, maxY, minZ, maxZ);
    GxXformSetViewport(minX, maxX, minY, maxY, minZ, CWorld::s_unk_ADEEE4);
    TextureCacheResetLoadCount();
    CShaderEffect::UpdateProjMatrix();

    CWorld::Render(camera->m_position, elapsedSec);

    if (s_decals) {
        DrawFootprints();
        DrawCircles();
    }

    CM2Scene* scene = World::s_m2Scene;
    scene->SetFloat18(-CWorld::s_unk_CD7758);
    scene->m_passMask = CWorld::m_M2PassMask;
    scene->Draw(M2PASS_0);

    GxuSortDrawList(GxuCat_0, GxuSort_VtxStream, *World::GetCamPos());
    GxuFlushDrawList(GxuCat_0, *World::GetCamPos());
    CWorldScene::RenderDetailDoodads();
    CWorldScene::RenderLitFog();

    if (World::SceneCamLiquidStatus(nullptr)) {
        BuildingDraw::DrawSeenThrough();
        CWorldScene::RenderBarriers(elapsedSec);
        scene->Draw(M2PASS_1);
        CWorldScene::RenderWeather();
        CWorldScene::RenderLiquidPass();
        scene->Draw(M2PASS_2);
    } else {
        scene->Draw(M2PASS_2);
        CWorldScene::RenderLiquidPass();
        BuildingDraw::DrawSeenThrough();
        CWorldScene::RenderWeather();
        CWorldScene::RenderBarriers(elapsedSec);
        scene->Draw(M2PASS_1);
    }

    CWorldScene::RenderParticulate();
    GxuSortDrawList(GxuCat_1, GxuSort_B2F, *World::GetCamPos());
    GxuFlushDrawList(GxuCat_1, *World::GetCamPos());
    DayNight::RenderGlares();
    ModelFileParticles::DrawBends(World::SceneCamLiquidStatus(nullptr) != 0);

    g_theGxDevicePtr->RsPop();
    GxXformSetViewport(minX, maxX, minY, maxY, minZ, maxZ);
    FFX::Finish();
    SmoothEdges::Draw();
}

void WorldDrawFrame(float elapsedSec, const std::function<void()>& after) {
    CImVector black;
    black.b = 0x00;
    black.g = 0x00;
    black.r = 0x00;
    black.a = 0xFF;
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, black);

    CRect window = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_theGxDevicePtr->CapsWindowSize(window);

    if (!s_map || window.maxX - window.minX <= 0.0f || window.maxY - window.minY <= 0.0f) {
        return;
    }

    FrameTime::Update(elapsedSec, ClockGet());

    EntitiesUpdate();

    C44Matrix projection = g_theGxDevicePtr->m_projection;
    C44Matrix view;
    GxXformView(view);

    CRect area = window;
    area.minX = window.minX + s_look.left * (window.maxX - window.minX);
    area.maxX = window.minX + s_look.right * (window.maxX - window.minX);
    area.minY = window.minY + s_look.bottom * (window.maxY - window.minY);
    area.maxY = window.minY + s_look.top * (window.maxY - window.minY);
    UpdateWorld(s_frame->m_camera, area, elapsedSec);
    RenderWorld(s_frame->m_camera, elapsedSec);

    if (after) {
        after();
    }

    g_theGxDevicePtr->XformSetProjection(projection);
    g_theGxDevicePtr->XformSetView(view);
    CShaderEffect::UpdateProjMatrix();
}
