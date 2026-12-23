#include "tools/render-bench/Queries.h"
#include <cstdio>
#include <cstring>
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/math/geometry/CFacet.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/CreatureDisplayInfoRec.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/map/CMap.h"
#include "game/world/map/MapEntity.h"
#include "game/world/map/Types.h"
#include "game/world/World.h"

// See Queries.h.

namespace {

/** A creature display every data set has; the probe only needs a model with a box. */
constexpr int32_t PROBE_DISPLAY = 26;

/** The sets of flags of the lines: collision, camera, what is drawn, liquid on top of collision, walkable only. */
constexpr uint32_t LINE_FLAGS[] = {
    WORLD_QUERY_COLLISION_MASK,
    WORLD_QUERY_COLLISION_MASK | WORLD_QUERY_WMO_CAMERA,
    WORLD_QUERY_RENDER_MASK,
    WORLD_QUERY_COLLISION_MASK | WORLD_QUERY_LIQUID,
    WORLD_QUERY_WMO_COLLISION | WORLD_QUERY_WALKABLE_ONLY,
    WORLD_QUERY_WMO_RENDER | WORLD_QUERY_WMO_NON_OPAQUE,
};

class Random {
    public:
    explicit Random(uint64_t seed) : m_state(seed) {}

    /** From -1 to 1. */
    float Next() {
        m_state = m_state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<float>(static_cast<int32_t>(m_state >> 40) - 0x800000) * (1.0f / 0x800000);
    }

    private:
    uint64_t m_state;
};

uint32_t Bits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

/** FNV-1a, over the bytes of what a query gave back. */
class Digest {
    public:
    void Add(const void* data, size_t size) {
        const auto* bytes = static_cast<const uint8_t*>(data);

        for (size_t i = 0; i < size; i++) {
            m_value = (m_value ^ bytes[i]) * 1099511628211ull;
        }
    }

    void Add(const C3Vector& vector) {
        const uint32_t bits[3] = { Bits(vector.x), Bits(vector.y), Bits(vector.z) };
        this->Add(bits, sizeof(bits));
    }

    uint64_t Value() const {
        return m_value;
    }

    private:
    uint64_t m_value = 14695981039346656037ull;
};

void WriteLine(FILE* file, const C3Vector& start, const C3Vector& end) {
    for (const uint32_t flags : LINE_FLAGS) {
        C3Vector from = start;
        C3Vector to = end;
        C3Vector hit(0.0f, 0.0f, 0.0f);
        float distance = 1.0f;
        const bool found = CMap::Intersect(&from, &to, &hit, &distance, flags, nullptr);
        fprintf(file, " %d:%08x:%08x%08x%08x", found, Bits(distance), found ? Bits(hit.x) : 0, found ? Bits(hit.y) : 0, found ? Bits(hit.z) : 0);
    }
}

void WriteTriangles(FILE* file, const CAaBox& box) {
    Digest digest;
    uint32_t faces = 0;

    // The query adds to what the lists hold: without this the answer would start with what an earlier query left,
    // which may point into a building that is gone.
    World::TriData::ResetPools();

    if (World::GetTris(box, nullptr, WORLD_QUERY_COLLISION_MASK)) {
        for (uint32_t b = 0; b < World::TriData::nBatches; b++) {
            const World::TriData::Batch& batch = World::TriData::GetBatch(b);
            faces += batch.faceCount;

            if (!batch.vertices) {
                continue;
            }

            for (uint32_t i = 0; i < batch.indexCount; i++) {
                digest.Add(batch.GetVertex(batch.GetVertexIndex(i)));
            }
        }
    }

    fprintf(file, " t%u:%08x:%016llx", World::TriData::nBatches, faces, static_cast<unsigned long long>(digest.Value()));
}

void WriteFacets(FILE* file, const CAaBox& box, uint32_t flags) {
    World::FacetData facets;
    uint32_t status = 0;
    CAaBox query = box;
    const bool found = World::GetFacets(&query, &facets, flags, &status);
    Digest digest;

    for (uint32_t i = 0; i < facets.facets.Count(); i++) {
        const CFacet& facet = facets.facets[i];
        digest.Add(facet.plane.n);
        const uint32_t distance = Bits(facet.plane.d);
        digest.Add(&distance, sizeof(distance));
        digest.Add(facet.vertices[0]);
        digest.Add(facet.vertices[1]);
        digest.Add(facet.vertices[2]);
    }

    fprintf(file, " f%d:%u:%x:%016llx", found, facets.facets.Count(), status, static_cast<unsigned long long>(digest.Value()));
}

/** What the world tells an object standing at the point. */
void WriteProbe(FILE* file, CMapEntity* probe, CM2Model* model, const C3Vector& position) {
    C44Matrix matrix;
    matrix.Translate(position);
    CAaBox box = model->GetMaxBoundingBoxPlusAttachments();
    CAaSphere sphere = model->GetMaxBoundingSpherePlusAttachments();
    C3Vector center(0.0f, 0.0f, 1.0f);
    CMap::ObjectUpdate(probe, matrix, box, sphere, center, false, 0xFFFFFFFF);

    int32_t wmoId = 0;
    int32_t wmoHash = 0;
    int32_t group = 0;
    const bool inBuilding = World::QueryMapObjIDs(probe, &wmoId, &wmoHash, &group);
    uint32_t area = 0;
    const bool hasArea = CMap::QueryAreaId(probe, area);
    int32_t ground = -1;
    const int32_t hasGround = World::QueryGroundType(probe, &ground);
    int32_t liquidType = 0;
    float liquidHeight = 0.0f;
    int32_t liquidExtra = 0;
    const int32_t inLiquid = World::QueryObjectLiquid(probe, &liquidType, &liquidHeight, &liquidExtra);
    uint32_t color;
    memcpy(&color, &probe->targetAmbientColor, sizeof(color));

    fprintf(file, " o%d:%d:%x:%d a%d:%u g%d:%d q%d:%d:%08x:%d i%d:%d c%08x:%08x", inBuilding, wmoId, static_cast<uint32_t>(wmoHash), group, hasArea, area, hasGround, ground, inLiquid,
        liquidType, Bits(liquidHeight), liquidExtra, World::QueryObjectInside(probe), World::QueryOutdoors(probe), color, Bits(probe->targetDiffuseLightScale));
}

int32_t ProbeCallback(void* param, uint32_t flags, uint64_t param64, uintptr_t param32) {
    return 1;
}

} // namespace

bool QueriesWrite(const char* path, const C3Vector& center, uint32_t count) {
    const CreatureDisplayInfoRec* display = g_creatureDisplayInfoDB.GetRecord(PROBE_DISPLAY);
    const CreatureModelDataRec* data = display ? g_creatureModelDataDB.GetRecord(display->m_modelID) : nullptr;
    CM2Model* model = data ? World::s_m2Scene->CreateModel(data->m_ModelName, 0) : nullptr;

    if (!model) {
        return false;
    }

    model->WaitForLoad(nullptr);
    FILE* file = fopen(path, "wb");

    if (!file) {
        model->Release();
        return false;
    }

    CMapEntity* probe = CMap::ObjectCreate(model, ProbeCallback, nullptr, 0, 0, 0);
    Random random(0x9E3779B97F4A7C15ull);

    for (uint32_t i = 0; i < count; i++) {
        const float spread = i % 2 ? 90.0f : 20.0f;
        const C3Vector point(center.x + random.Next() * spread, center.y + random.Next() * spread, center.z + random.Next() * 12.0f);
        fprintf(file, "%u %08x %08x %08x", i, Bits(point.x), Bits(point.y), Bits(point.z));

        float height = 0.0f;
        const bool hasHeight = CMap::QueryHeight(point, 30.0f, &height);
        fprintf(file, " h%d:%08x", hasHeight, hasHeight ? Bits(height) : 0);

        WriteLine(file, C3Vector(point.x, point.y, point.z + 25.0f), C3Vector(point.x, point.y, point.z - 60.0f));
        WriteLine(file, point, C3Vector(point.x, point.y, point.z + 40.0f));
        WriteLine(file, point, C3Vector(point.x + random.Next() * 40.0f, point.y + random.Next() * 40.0f, point.z + random.Next() * 10.0f));

        // The floor under the point, of a building or of the land: a point above the surface is in no liquid, and an
        // object in the air is in no room.
        C3Vector floor = hasHeight ? C3Vector(point.x, point.y, height) : point;
        C3Vector above(point.x, point.y, point.z + 1.0f);
        C3Vector below(point.x, point.y, point.z - 60.0f);
        C3Vector hit(0.0f, 0.0f, 0.0f);
        float fraction = 1.0f;

        if (CMap::Intersect(&above, &below, &hit, &fraction, WORLD_QUERY_COLLISION_MASK, nullptr)) {
            floor = hit;
        }

        C3Vector liquidPoint = floor;
        int32_t liquidType = 0;
        float liquidHeight = 0.0f;
        int32_t liquidExtra = 0;
        const bool liquid = CMap::QueryLiquidStatus(&liquidPoint, &liquidType, &liquidHeight, &liquidExtra, 1);
        fprintf(file, " l%d:%d:%08x:%d", liquid, liquid ? liquidType : 0, liquid ? Bits(liquidHeight) : 0, liquidExtra);

        CAaBox box;
        box.b = C3Vector(point.x - 3.0f, point.y - 3.0f, point.z - 4.0f);
        box.t = C3Vector(point.x + 3.0f, point.y + 3.0f, point.z + 4.0f);
        WriteTriangles(file, box);
        WriteFacets(file, box, WORLD_QUERY_COLLISION_MASK);
        WriteFacets(file, box, WORLD_QUERY_COLLISION_MASK | WORLD_QUERY_LIQUID | WORLD_QUERY_WALKABLE_ONLY);

        WriteProbe(file, probe, model, floor);
        fputc('\n', file);
    }

    World::ObjectDestroy(probe);
    model->Release();
    return fclose(file) == 0;
}
