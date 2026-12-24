#include "tools/render-bench/Terrain.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/C3Segment.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/CreatureDisplayInfoRec.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/world/buildings/BuildingData.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/map/CMap.h"
#include "game/world/map/MapDefs.h"
#include "game/world/map/MapEntity.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/World.h"

// See Terrain.h: the checks that ask a loaded world.

namespace {

/** A creature display every data set has; the probe only needs a model with a box. */
constexpr int32_t PROBE_DISPLAY = 26;
/** The size every other one is compared with comes first. */
constexpr float SIZES[] = { 1.0f, 2.0f, 0.5f };
constexpr uint32_t SIZE_COUNT = sizeof(SIZES) / sizeof(SIZES[0]);
/** A way out farther than this, in yards of the world, is answered as none. */
constexpr float WAY_OUT_REACH = 25.0f;
constexpr float NO_WAY_OUT = 1.0e8f;

/** From 0 to 1, the same in every run. */
class Random {
    public:
    float Next() {
        m_state = m_state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<float>(m_state >> 40) * (1.0f / 0x1000000);
    }

    C3Vector In(const CAaBox& box) {
        const float x = box.b.x + (box.t.x - box.b.x) * this->Next();
        const float y = box.b.y + (box.t.y - box.b.y) * this->Next();
        const float z = box.b.z + (box.t.z - box.b.z) * this->Next();
        return C3Vector(x, y, z);
    }

    private:
    uint64_t m_state = 0x9E3779B97F4A7C15ull;
};

int32_t ProbeCallback(void*, uint32_t, uint64_t, uintptr_t) {
    return 1;
}

bool Near(float one, float other, float allowed) {
    return fabsf(one - other) <= allowed * std::max(1.0f, std::max(fabsf(one), fabsf(other)));
}

/// Yards two lengths of the world may differ by: a place far from the middle of the map is known to a thousandth of a
/// yard, and a wrong size is off by yards.
constexpr float YARDS_ALLOWED = 0.05f;

bool NearYards(float one, float other) {
    return fabsf(one - other) <= YARDS_ALLOWED;
}

/** Whether the distance the world gives to a way out is the one measured without a limit, or none when that is too far. */
bool RightWayOut(float given, float measured) {
    return fabsf(measured - WAY_OUT_REACH) <= YARDS_ALLOWED || (measured < WAY_OUT_REACH ? NearYards(given, measured) : given >= NO_WAY_OUT);
}

/** What one question answered at one size. */
struct Answer {
    bool found = false;
    float values[3] = {};
};

/** The counts of one of the four questions. */
struct Question {
    const char* name;
    uint32_t asked = 0;
    /// The answers that tell a right size from a wrong one: a question whose answer is nothing at both sizes proves nothing.
    uint32_t telling = 0;
    uint32_t wrong = 0;
};

/** Puts the building at a size, as a placement at that size does. */
void SetSize(CMapObjDef* def, const C44Matrix& base, float size) {
    def->mat = base;

    if (size != 1.0f) {
        def->mat.Scale(size);
    }

    def->invMat = def->mat.AffineInverse(size);
    CMapObjDef::UpdateMoved(def);
    // A building that moved is left out of the heights until the world has sorted it again: this one stands still.
    def->flags = static_cast<MapObjFlag>(def->flags & ~MAPOBJ_FLAG_NO_DEPTH_SORT);
}

} // namespace

bool TerrainCheckSizes(const char* file, float x, float y, float z, uint32_t count) {
    const C3Vector place(x, y, z);
    const int32_t cellY = CMath::fint_((HALF_WORLD_SIZE - place.y) * OO_COORD_TO_SUBCHUNK - 0.5f);
    const int32_t cellX = CMath::fint_((HALF_WORLD_SIZE - place.x) * OO_COORD_TO_SUBCHUNK - 0.5f);
    CMapArea* const area = CMap::GetAreaForCell(cellY, cellX);
    CMapChunk* const chunk = area && !area->asyncObject ? area->GetChunkForCell(cellY, cellX) : nullptr;
    const CreatureDisplayInfoRec* display = g_creatureDisplayInfoDB.GetRecord(PROBE_DISPLAY);
    const CreatureModelDataRec* modelData = display ? g_creatureModelDataDB.GetRecord(display->m_modelID) : nullptr;
    CM2Model* model = modelData ? World::s_m2Scene->CreateModel(modelData->m_ModelName, 0) : nullptr;

    if (!chunk || !model) {
        printf("sizes: %s: no ground under the place, or no model for the probe\n", file);
        return false;
    }

    model->WaitForLoad(nullptr);
    CMapBaseObj* const object = CWorld::ObjectCreate(file, place, 0.0f, 1, 0, 0, 0, nullptr, nullptr, 0);
    CMapObjDef* const def = static_cast<CMapObjDef*>(object);
    CMapObj* const mapObj = def ? def->mapObj : nullptr;

    if (!mapObj || !mapObj->isGroupLoaded || !mapObj->root) {
        printf("sizes: %s: the building could not be read\n", file);
        return false;
    }

    const uint32_t groupCount = static_cast<uint32_t>(mapObj->root->groups.size());

    for (uint32_t index = 0; index < groupCount; index++) {
        CMapObjGroup* const group = mapObj->groups[index];

        if (!group->IsLoaded() && !group->asyncObject) {
            mapObj->ReadGroup(index);
        }

        mapObj->WaitLoadGroup(index);
    }

    CMapEntity* const probe = CMap::ObjectCreate(model, ProbeCallback, nullptr, 0, 0, 0);
    CMapBaseObjLink* const chunkLink = CMap::AllocBaseObjLink(def);
    chunkLink->ref = chunk;
    chunk->mapObjDefLinkList.LinkToTail(chunkLink);

    const C44Matrix base = def->mat;
    CAaBox box;
    mapObj->GetBounds(&box);
    const uint32_t each = std::max<uint32_t>(count / std::max<uint32_t>(groupCount, 1), 8);
    Question height{ "height" }, light{ "interior light" }, sound{ "liquid sound" }, fog{ "fog" };
    std::vector<Answer> heights[SIZE_COUNT], lights[SIZE_COUNT], sounds[SIZE_COUNT], fogs[SIZE_COUNT];
    uint32_t liquidGroups = 0;
    uint32_t groupsNotPlaced = 0;

    // What the world sees from inside a building is kept by the scene: it is set for the fog, and put back.
    CMapObjDef* const viewerDef = CWorldScene::s_viewerMapObjDef;
    const C3Vector viewer = CWorldScene::s_activeWorldView;
    std::vector<uint32_t> viewerGroups(CWorldScene::s_viewerMapObjGroups.m_data, CWorldScene::s_viewerMapObjGroups.m_data + CWorldScene::s_viewerMapObjGroups.m_count);

    for (uint32_t which = 0; which < SIZE_COUNT; which++) {
        const float size = SIZES[which];
        SetSize(def, base, size);
        Random random;

        // Lines straight down through the building. Where one first meets a face from behind, the height is taken a
        // little before the face: that little is the same length in the world at any size.
        for (uint32_t i = 0; i < count; i++) {
            // From anywhere in the building: a line that starts in a wall or between a ceiling and a roof meets a
            // face from behind.
            const C3Vector local = random.In(box);
            C3Vector localStart(local.x, local.y, local.z);
            C3Vector localEnd(local.x, local.y, box.b.z - 1.0f);
            const C3Vector start = localStart * def->mat;
            const C3Vector end = localEnd * def->mat;
            Answer answer;
            float inBuilding = 1.0f;
            float inWorld = 1.0f;
            answer.found = mapObj->VectorIntersect(localStart, localEnd, WORLD_QUERY_RENDER_MASK | WORLD_QUERY_LIQUID, 0, &inBuilding, def, nullptr, nullptr);
            CMap::VectorIntersectMapObjs(chunk, start, end, &inWorld);
            answer.values[0] = inBuilding;
            // How far before the face the height is taken, in yards of the world; -1 where the line starts too near
            // the face to tell.
            answer.values[1] = answer.found && inWorld > 0.0f ? (inBuilding - inWorld) * (start.z - end.z) : -1.0f;
            heights[which].push_back(answer);
        }

        for (uint32_t index = 0; index < groupCount; index++) {
            CMapObjGroup* const group = mapObj->groups[index];

            if (!group->data) {
                continue;
            }

            const CAaBox& groupBox = mapObj->GetGroupInfo(static_cast<int32_t>(index))->boundingBox;

            // The light of a room: asked a yard over the place and twelve under it, in yards of the world. The same
            // segment asked of the building itself, in its own yards, is the answer to find.
            if (!(group->flags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK)) {
                for (uint32_t i = 0; i < each; i++) {
                    const C3Vector local = random.In(groupBox);
                    Answer answer;
                    CImVector color;
                    uint8_t flag = 0;
                    C3Segment segment;
                    segment.start = C3Vector(local.x, local.y, local.z + 1.0f / size);
                    segment.end = C3Vector(local.x, local.y, local.z - 12.0f / size);
                    const bool expected = mapObj->QueryLighting(index, segment, static_cast<uint32_t>(def->doodadSet), &color, &flag);
                    probe->position = local * def->mat;
                    answer.found = probe->QueryInteriorLighting(def, static_cast<int32_t>(index), nullptr, nullptr);
                    answer.values[0] = expected ? 1.0f : 0.0f;
                    lights[which].push_back(answer);
                }

                // The fog: how far the eye is from the nearest way out, in yards of the world.
                if (mapObj->FogCount() > 1) {
                    for (uint32_t i = 0; i < each; i++) {
                        const C3Vector local = random.In(groupBox);
                        CWorldScene::s_viewerMapObjDef = def;
                        CWorldScene::s_viewerMapObjGroups.SetCount(1);
                        CWorldScene::s_viewerMapObjGroups.m_data[0] = index;
                        CWorldScene::s_activeWorldView = local * def->mat;
                        SMOFog found;
                        CMapObjDef* foundDef = nullptr;
                        uint8_t inside = 0;
                        TSGrowableArray<uint32_t>* groups = nullptr;
                        float distance = 1.0e9f;
                        Answer answer;
                        CMapEntity::QueryCameraFog(&found, &foundDef, &inside, &groups, &distance);
                        answer.found = inside != 0;
                        answer.values[0] = distance;
                        answer.values[1] = mapObj->DistFromClosestExtPortal(group, local, 1, FLT_MAX) * size;
                        fogs[which].push_back(answer);
                    }
                }
            }

            // The sound of a liquid: where it is from the listener, in yards of the world.
            if (group->GetLiquidType() && !group->data->liquid.tiles.empty()) {
                CMapObjDefGroup* defGroup = nullptr;

                for (CMapBaseObjLink* link = def->groupLinkList.Head(); link; link = def->groupLinkList.Next(link)) {
                    CMapObjDefGroup* const candidate = static_cast<CMapObjDefGroup*>(link->owner);

                    if (candidate->groupNum == index) {
                        defGroup = candidate;
                    }
                }

                // The world gives a building the records of its groups when it first comes near. For a group that
                // has none yet, one is made for the question and taken away after it.
                CMapObjDefGroup* ownGroup = nullptr;
                CMapBaseObjLink* ownLink = nullptr;

                if (!defGroup) {
                    groupsNotPlaced++;
                    ownGroup = CMap::AllocMapObjDefGroup();
                    ownGroup->groupNum = index;
                    ownLink = CMap::AllocBaseObjLink(ownGroup);
                    ownLink->ref = def;
                    defGroup = ownGroup;
                }

                liquidGroups++;

                for (uint32_t i = 0; i < each; i++) {
                    const C3Vector local = random.In(groupBox);
                    TSGrowableArray<World::LiquidQueryResult> results;
                    uint32_t depth = 1000;
                    Answer answer;
                    probe->position = local * def->mat;
                    const uint32_t flags = probe->staticFlags;
                    probe->staticFlags |= MAP_STATIC_FLAGS::MAP_STATIC_FLAG_INSIDE;
                    CMapBaseObjLink* const link = CMap::AllocBaseObjLink(probe);
                    link->ref = defGroup;
                    probe->QueryLiquidSounds(results, &depth);
                    CMap::FreeBaseObjLink(link);
                    probe->staticFlags = flags;
                    answer.found = results.Count() != 0;

                    if (answer.found) {
                        answer.values[0] = results[0].m_offset.x;
                        answer.values[1] = results[0].m_offset.y;
                        answer.values[2] = static_cast<float>(results.Count());
                    }

                    sounds[which].push_back(answer);
                }

                if (ownGroup) {
                    CMap::FreeBaseObjLink(ownLink);
                    CMap::FreeMapObjDefGroup(ownGroup);
                }
            }
        }
    }

    CWorldScene::s_viewerMapObjDef = viewerDef;
    CWorldScene::s_activeWorldView = viewer;
    CWorldScene::s_viewerMapObjGroups.SetCount(static_cast<uint32_t>(viewerGroups.size()));
    std::copy(viewerGroups.begin(), viewerGroups.end(), CWorldScene::s_viewerMapObjGroups.m_data);

    for (uint32_t which = 1; which < SIZE_COUNT; which++) {
        const float size = SIZES[which];

        for (size_t i = 0; i < heights[0].size(); i++) {
            const Answer& one = heights[0][i];
            const Answer& two = heights[which][i];
            height.asked++;
            // A face met from behind moves the height by more than nothing.
            height.telling += one.found && one.values[1] > 0.5f && two.values[1] > 0.5f;
            height.wrong += one.found != two.found || !Near(one.values[0], two.values[0], 0.001f) || ((one.values[1] >= 0.0f && two.values[1] >= 0.0f) && !NearYards(one.values[1], two.values[1]));
        }

        for (size_t i = 0; i < lights[0].size(); i++) {
            light.asked++;
            // The floor is in reach at one size and out of reach at the other.
            light.telling += lights[0][i].values[0] != lights[which][i].values[0];
            light.wrong += (lights[0][i].found != (lights[0][i].values[0] != 0.0f)) || (lights[which][i].found != (lights[which][i].values[0] != 0.0f));
        }

        for (size_t i = 0; i < fogs[0].size(); i++) {
            fog.asked++;
            const Answer& one = fogs[0][i];
            const Answer& two = fogs[which][i];
            fog.telling += two.found && two.values[1] > 1.0f && two.values[1] < WAY_OUT_REACH;
            fog.wrong += one.found != two.found || (one.found && (!RightWayOut(one.values[0], one.values[1]) || !RightWayOut(two.values[0], two.values[1])));
        }

        for (size_t i = 0; i < sounds[0].size(); i++) {
            const Answer& one = sounds[0][i];
            const Answer& two = sounds[which][i];
            sound.asked++;
            sound.telling += one.found && (fabsf(one.values[0]) > 1.0f || fabsf(one.values[1]) > 1.0f);
            sound.wrong += one.found != two.found || one.values[2] != two.values[2] || !NearYards(one.values[0] * size, two.values[0]) || !NearYards(one.values[1] * size, two.values[1]);
        }
    }

    SetSize(def, base, 1.0f);
    CMap::FreeBaseObjLink(chunkLink);
    World::ObjectDestroy(probe);
    model->Release();
    CWorld::ObjectDestroy(object);

    bool good = true;

    for (const Question* question : { &height, &light, &fog, &sound }) {
        printf("sizes: %s: %s at size 1, against 2 and 0.5: %u asked, %u that tell a size from another, %u that do not agree with the size\n", file, question->name, question->asked, question->telling,
            question->wrong);
        good = good && !question->wrong;
    }

    printf("sizes: %s: %u groups, %u with a liquid asked at each size, %u of them with a record made for the question\n", file, groupCount, liquidGroups / SIZE_COUNT, groupsNotPlaced / SIZE_COUNT);
    fflush(stdout);
    return good;
}

void TerrainCheckCamera(const char* scene, float x, float y, float z) {
    C3Vector start(x, y, z + 3000.0f);
    C3Vector end(x, y, z);
    C3Vector hit(0.0f, 0.0f, 0.0f);
    float distance = 1.0f;

    if (CMap::Intersect(&start, &end, &hit, &distance, WORLD_QUERY_TERRAIN, nullptr) && distance < 1.0f) {
        printf("%s: THE CAMERA IS UNDER THE GROUND, by %.1f yards: the ground over it is at %.1f\n", scene, static_cast<double>((1.0f - distance) * 3000.0f),
            static_cast<double>(z + (1.0f - distance) * 3000.0f));
        fflush(stdout);
    }
}
