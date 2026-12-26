#include "game/world/doodads/PlacedObjects.h"
#include <algorithm>
#include <cmath>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/graphics/device/Gx.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/storm/storm.h"
#include "game/data/tables/ClientTables.h"
#include "game/world/buildings/BuildingData.h"
#include "game/world/doodads/MapDoodadDef.h"
#include "game/world/map/CMap.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/map/MapDefs.h"
#include "game/world/terrain/CMapChunk.h"

// See PlacedObjects.h.

namespace {

/// The second key of these props among those of the map: 0 is that of the models of the tiles, and a building gives its own, its number
/// plus one, to its furniture. A row can so have the number of a model of a tile.
constexpr uint32_t PROP_KEY = 0x80000000u;

constexpr float CHUNK_SIZE = 100.0f / 3.0f;
constexpr float WORLD_CORNER = CHUNK_SIZE * MAP_CHUNKS_PER_MAP_AXIS / 2;
/// Four tiles: a prop that is longer than this along one side of the world comes from a damaged row.
constexpr float LONGEST_PROP = 64 * CHUNK_SIZE;

struct Prop {
    uint32_t id = 0;
    BuildingDoodad placement;
};

CVar* s_setting;
std::vector<Prop> s_props;
/// The props of each chunk that has some, by their place in s_props.
std::unordered_map<int32_t, std::vector<uint32_t>> s_ofChunk;

/** Whether the player is in the phase of a row. No server says yet which phases of the newer world a player is in: in none. */
bool InPhase(const PlacedObjectRow&) {
    return false;
}

int32_t ChunkKey(int32_t x, int32_t y) {
    return MAP_CHUNKS_PER_MAP_AXIS * y + x;
}

/** The chunk, along one side of the world, that a place is in. The chunks are counted from the north and from the west. */
int32_t ChunkAt(float place) {
    return static_cast<int32_t>(std::clamp((WORLD_CORNER - place) / CHUNK_SIZE, 0.0f, static_cast<float>(MAP_CHUNKS_PER_MAP_AXIS - 1)));
}

/** The room a prop takes in the world. */
CAaBox BoxOf(const BuildingDoodad& placement, const PlacedObjectDisplayRow& display) {
    C44Matrix matrix;
    matrix.Translate(placement.pos);
    matrix.Rotate(placement.rot);
    matrix.Scale(placement.scale);
    const CAaBox box(C3Vector(display.box[0], display.box[1], display.box[2]), C3Vector(display.box[3], display.box[4], display.box[5]));
    return CAaBox::Transform(box, matrix);
}

bool IsBuilding(std::string_view name) {
    return name.size() > 4 && !SStrCmpI(name.data() + name.size() - 4, ".wmo", STORM_MAX_STR);
}

bool AreFinite(std::span<const float> numbers) {
    return std::ranges::all_of(numbers, [](float number) { return std::isfinite(number); });
}

/** Whether a prop can stand in the world with these numbers. */
bool IsSound(const PlacedObjectRow& row, const PlacedObjectDisplayRow& display) {
    return AreFinite(row.position) && AreFinite(row.rotation) && AreFinite(display.box) && std::isfinite(row.scale) && row.scale > 0.0f
        && std::abs(row.position[0]) < WORLD_CORNER && std::abs(row.position[1]) < WORLD_CORNER;
}

/** @return false, with nothing kept, when the numbers of the row are damaged */
bool Add(const PlacedObjectRow& row, const PlacedObjectDisplayRow& display) {
    if (!IsSound(row, display)) {
        return false;
    }

    Prop prop;
    prop.id = row.id;
    prop.placement.model.id = display.model;
    prop.placement.pos = C3Vector(row.position[0], row.position[1], row.position[2]);
    prop.placement.rot.x = row.rotation[0];
    prop.placement.rot.y = row.rotation[1];
    prop.placement.rot.z = row.rotation[2];
    prop.placement.rot.w = row.rotation[3];
    prop.placement.scale = row.scale;
    prop.placement.color = CImVector{ 0xFF, 0xFF, 0xFF, 0xFF };

    const CAaBox box = BoxOf(prop.placement, display);

    // Written so that a side that is no number is refused too.
    if (!(box.t.x - box.b.x <= LONGEST_PROP && box.t.y - box.b.y <= LONGEST_PROP)) {
        return false;
    }

    s_props.push_back(prop);

    for (int32_t y = ChunkAt(box.t.x); y <= ChunkAt(box.b.x); y++) {
        for (int32_t x = ChunkAt(box.t.y); x <= ChunkAt(box.b.y); x++) {
            s_ofChunk[ChunkKey(x, y)].push_back(static_cast<uint32_t>(s_props.size() - 1));
        }
    }

    return true;
}

/** The name of the model of a display; null when nothing names it, and for a building: only models are placed. */
const char* FindName(uint32_t model) {
    const char* const name = CMap::FindModelByNumber(model);
    return name && !IsBuilding(name) ? name : nullptr;
}

} // namespace

void PlacedObjects::Register() {
    s_setting = CVar::Register("modernPlacedObjects", "Shows the objects that the tables of the newer client place on its maps, beside those of their tiles (0-1), from the next map loaded on", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

void PlacedObjects::LoadMap(int32_t mapId) {
    s_props.clear();
    s_ofChunk.clear();

    if (!CMap::s_map.filesByNumber || !s_setting->m_intValue) {
        return;
    }

    uint32_t rows = 0;
    uint32_t otherPhase = 0;
    uint32_t notProps = 0;
    uint32_t withoutModel = 0;
    uint32_t damaged = 0;

    for (const PlacedObjectRow& row : g_placedObjectTable.Rows()) {
        if (row.map != static_cast<uint32_t>(mapId)) {
            continue;
        }

        rows++;
        const PlacedObjectDisplayRow* const display = g_placedObjectDisplayTable.Find(row.display);

        if (!row.IsProp()) {
            notProps++;
        } else if (!row.IsSeen(InPhase(row))) {
            otherPhase++;
        } else if (!display || !FindName(display->model)) {
            withoutModel++;
        } else if (!Add(row, *display)) {
            damaged++;
        }
    }

    if (rows) {
        GxLog("Objects of the table for %s: %u of %u are placed with their chunks; left out: %u for their phase, %u that are no props, %u without a named model, %u damaged", CMap::mapName, static_cast<uint32_t>(s_props.size()), rows, otherPhase, notProps, withoutModel, damaged);
    }
}

void PlacedObjects::Place(CMapChunk& chunk) {
    const auto found = s_ofChunk.find(ChunkKey(chunk.cOffset.x, chunk.cOffset.y));

    if (found == s_ofChunk.end()) {
        return;
    }

    for (const uint32_t index : found->second) {
        const Prop& prop = s_props[index];
        const char* const name = FindName(prop.placement.model.id);

        if (!name) {
            continue;
        }

        C44Matrix world;
        CMapDoodadDef* const doodadDef = CMap::CreateDoodadDef(prop.id, &prop.placement, name, PROP_KEY, &world, 0);
        STORM_ASSERT(doodadDef);
        CMapBaseObjLink* const link = CMap::AllocBaseObjLink(doodadDef);
        link->ref = &chunk;
        chunk.doodadDefLinkList.LinkToTail(link);
        doodadDef->diffuseLightScale = 1.0f;
        doodadDef->flags = static_cast<MapObjFlag>(doodadDef->flags | MAPOBJ_FLAG_EXTERIOR);

        if (doodadDef->flags & MAPOBJ_FLAG_PREPARED) {
            CMapDoodadDef::ExtendBounds(doodadDef, &chunk);
        }
    }
}
