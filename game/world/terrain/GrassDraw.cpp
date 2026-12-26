#include "game/world/terrain/GrassDraw.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>
#include "engine/base/Handle.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/Types.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/GrassRenderer.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelFilePrograms.h"
#include "engine/models/ModelGeometry.h"
#include "engine/models/data/ModelData.h"
#include "game/data/db2/ClientTables.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/GroundEffectDoodadRec.h"
#include "game/data/records/GroundEffectTextureRec.h"
#include "game/world/World.h"
#include "game/world/doodads/CDetailDoodadData.h"
#include "game/world/doodads/DetailDoodad.h"
#include "game/world/lighting/ViewFrame.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/terrain/GroundPlants.h"
#include "game/world/time/FrameTime.h"
#include "game/world/visibility/SortTable.h"
#include "game/world/visibility/WorldScene.h"

namespace {

using namespace ModernPrograms;

CVar* s_modernGrass;
CVar* s_fade;
CVar* s_farDensity;
CVar* s_shadows;
CVar* s_lamps;
CVar* s_lampSize;
CVar* s_wind;

/// The distance the picture of the lamps has the texels of modernGrassLampSize for: nearer grass has as many for each yard.
constexpr float LAMP_SIZE_DISTANCE = 320.0f;
constexpr uint32_t LAMP_SIZE_STEP = 64;
/// Once this many plants were set in a frame, the chunks where grass has started to fade wait for the next one. The nearer ones never do.
constexpr uint32_t MOST_SET = 4096;
/// The plants and the chunks that are kept, before those out of view for the longest time go: more than all around the eye has at the highest
/// settings, 7 MB on the card.
constexpr uint32_t MOST_KEPT = 1u << 18;
constexpr uint32_t MOST_KEPT_CHUNKS = 2048;
/// Without room for the plants nothing is asked for again for this long, in milliseconds: twice as long each time, up to the last.
constexpr uint32_t FIRST_HOLD = 30000;
constexpr uint32_t LONGEST_HOLD = 600000;
/// The same once chunks out of view went for it: the card is soon done with them.
constexpr uint32_t SHORT_HOLD = 500;
/// How far from its middle the size of a plant goes.
constexpr float SIZE_SPREAD = 0.33f;
/// The places of the baked shadow of a chunk on a side, a bit each.
constexpr uint32_t SHADOW_PLACES = 64;

/** A model with its picture, which only a map of the newer rows asks for. */
struct NewerPlant {
    CM2Model* model = nullptr;
    HTEXTURE texture = nullptr;
    uint32_t flags = 0;
    float sway = 1.0f;
    float push = 0.0f;

    /// Whether nothing more is to come.
    bool IsDone() const { return !this->model || this->texture || this->model->m_shared->GetLoadState() == ModelLoadState::Refused; }
};

/** A row of GroundEffectDoodad, of the newer or of the older table. */
struct Doodad {
    uint32_t row = 0;
    bool isNewer = false;
    /// Of a number of a chunk: it names a row.
    bool isUsed = false;

    bool Is(uint32_t other, bool isOtherNewer) const { return this->row == other && this->isNewer == isOtherNewer; }
};

using Doodads = std::array<Doodad, GRASS_MAX_RUNS>;

/** What the card has of a chunk. */
struct Kept {
    /// The number the renderer gave, GrassRenderer::NONE where nothing grows.
    uint32_t chunk = GrassRenderer::NONE;
    uint32_t plants = 0;
    /// The last view it was in.
    uint32_t seen = 0;
};

enum class Planting : uint8_t {
    Done,
    /// A model or its picture is on its way, or nothing can be recorded now.
    Later,
    NoRoom
};

std::unordered_map<uint32_t, NewerPlant> s_newerPlants;
/// The models the renderer has, by the number it gave.
std::vector<Doodad> s_models;
/// By KeyOf.
std::unordered_map<uint32_t, Kept> s_kept;
uint32_t s_keptPlants = 0;
uint32_t s_view = 0;
GrassDraw::Counts s_counts;
/// GrassRenderer::Memory the ones above are for.
uint64_t s_memory = 0;
/// Whether the rows of the newer tables say what grows, and the frame that was found in.
bool s_takesRows = false;
int32_t s_takesRowsFrame = -1;
/// Nothing is asked for before this time, in milliseconds, and for how long the last lack of room held that; 0 for none.
uint32_t s_heldUntil = 0;
uint32_t s_heldFor = 0;
bool s_isHeld = false;
/// There was none for the view itself: nothing is drawn either.
bool s_isViewHeld = false;

// Kept from call to call for their memory.
std::vector<GrassPlant> s_list;
std::vector<GrassInstance> s_plants;
std::vector<CDetailDoodadInst*> s_missing;
std::vector<std::pair<uint32_t, uint32_t>> s_unseen;
std::vector<GrassChunkDrawn> s_shown;
std::vector<CGxTex*> s_pictures;
std::vector<GrassVertex> s_vertices;

CVar* Add(const char* name, const char* help, const char* value) {
    return CVar::Register(name, help, CVAR_FLAGS::CVAR_ARCHIVE, value, nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

GrassRenderer* Renderer() {
    return g_theGxDevicePtr ? g_theGxDevicePtr->Grass() : nullptr;
}

bool IsWanted() {
    return s_modernGrass && s_modernGrass->m_intValue && CMap::DrawsNewer() && Renderer();
}

/// The list of a chunk holds the plants of the density the player asked for: the card draws all of it, but for what the distance takes away.
GrassSettings ReadSettings() {
    GrassSettings settings;
    settings.groundEffectDist = CWorld::detailDoodadDist;
    settings.groundEffectFade = GroundPlantsFade(s_fade->m_floatValue, settings.groundEffectDist);
    settings.farDensity = static_cast<uint32_t>(std::clamp(s_farDensity->m_intValue, 0, static_cast<int32_t>(GRASS_FULL_DENSITY)));
    settings.sunShadows = s_shadows->m_intValue != 0;
    settings.lamps = s_lamps->m_intValue > 0 && s_lampSize->m_intValue > 0;
    const float texels = static_cast<float>(std::clamp(s_lampSize->m_intValue, 0, static_cast<int32_t>(LARGEST_GRASS_LAMP_PICTURE))) * settings.groundEffectDist / LAMP_SIZE_DISTANCE;
    settings.lampPictureSize = std::clamp(static_cast<uint32_t>(std::ceil(texels / LAMP_SIZE_STEP)) * LAMP_SIZE_STEP, SMALLEST_GRASS_LAMP_PICTURE, LARGEST_GRASS_LAMP_PICTURE);
    return settings;
}

uint32_t KeyOf(const CMapChunk& chunk) {
    return static_cast<uint32_t>(chunk.cOffset.x) | static_cast<uint32_t>(chunk.cOffset.y) << 16;
}

/// What the renderer was given is gone.
void ForgetAll() {
    s_models.clear();
    s_kept.clear();
    s_keptPlants = 0;
}

void ReleaseNewerPlants() {
    for (auto& [row, plant] : s_newerPlants) {
        if (plant.texture) {
            HandleClose(static_cast<HOBJECT>(static_cast<void*>(plant.texture)));
        }

        if (plant.model) {
            plant.model->Release();
        }
    }

    s_newerPlants.clear();
}

/// Whether a lack of room still counts.
bool IsHeld() {
    s_isHeld = s_isHeld && static_cast<int32_t>(FrameTime::s_curTimeMs - s_heldUntil) < 0;
    s_isViewHeld = s_isViewHeld && s_isHeld;
    return s_isHeld;
}

void Hold() {
    s_heldFor = std::clamp(s_heldFor * 2, FIRST_HOLD, LONGEST_HOLD);
    s_heldUntil = FrameTime::s_curTimeMs + s_heldFor;
    s_isHeld = true;
}

/// Lets go of chunks out of view, those seen last at the end, until no more plants and chunks than these are kept. @return whether one went
bool DropUnseen(GrassRenderer& renderer, uint32_t plants, size_t chunks) {
    s_unseen.clear();

    for (const auto& [key, kept] : s_kept) {
        if (kept.seen != s_view) {
            s_unseen.push_back({ s_view - kept.seen, key });
        }
    }

    std::ranges::sort(s_unseen, std::greater());
    bool isAnyGone = false;

    for (const auto& [age, key] : s_unseen) {
        if (s_keptPlants <= plants && s_kept.size() <= chunks) {
            break;
        }

        const auto kept = s_kept.find(key);

        if (kept->second.chunk != GrassRenderer::NONE) {
            renderer.RemoveChunk(kept->second.chunk);
            isAnyGone = true;
        }

        s_keptPlants -= kept->second.plants;
        s_kept.erase(kept);
    }

    return isAnyGone;
}

// ---------------------------------------------------------------------------------------------------------------
// The newer rows
// ---------------------------------------------------------------------------------------------------------------

/// Null for a row that is not there. A place of an effect that is not used names no row.
const NewerPlant* FindNewerPlant(uint32_t row) {
    const auto found = s_newerPlants.find(row);

    if (found != s_newerPlants.end()) {
        return &found->second;
    }

    const GroundEffectDoodadRow* const values = g_groundEffectDoodadTable.FindOf(Formats::SourceKind::Modern, row);

    if (!values) {
        return nullptr;
    }

    NewerPlant& plant = s_newerPlants[row];
    plant.flags = values->flags;
    plant.sway = values->animScale;
    plant.push = values->pushScale;
    const char* const name = values->model ? CMap::FindModelByNumber(values->model) : nullptr;
    plant.model = name ? World::s_m2Scene->CreateModel(name, 0) : nullptr;
    return &plant;
}

/// Asks for the picture once the file of the model is read. @return false while something of it is on its way
bool LoadNewerPlant(uint32_t row) {
    FindNewerPlant(row);
    const auto found = s_newerPlants.find(row);

    if (found == s_newerPlants.end() || found->second.IsDone()) {
        return true;
    }

    NewerPlant& plant = found->second;

    if (!plant.model->IsLoaded(0, 0) || !plant.model->EnsureInitialized()) {
        return plant.IsDone();
    }

    const ModelData& data = plant.model->m_shared->Model();
    char buffer[260];
    plant.texture = data.textures.empty() ? nullptr : CMap::LoadTexture(CM2Shared::TextureName(data, 0, buffer));

    if (!plant.texture) {
        // It has nothing to be drawn with.
        plant.model->Release();
        plant.model = nullptr;
    }

    return true;
}

const GroundEffectTextureRow* FindEffect(const TerrainLayer& layer) {
    return layer.effect ? g_groundEffectTextureTable.FindOf(Formats::SourceKind::Modern, layer.effect) : nullptr;
}

/// Whether only the older rows know what grows on a layer.
bool HasOlderPlants(const CMapChunk& chunk) {
    return std::ranges::any_of(chunk.tile->Layers(*chunk.data), [](const TerrainLayer& layer) { return layer.effect && !FindEffect(layer) && g_groundEffectTextureDB.GetRecord(static_cast<int32_t>(layer.effect)); });
}

/// Whether both newer tables are there: without one of them the older rows say all.
bool HasNewerRows() {
    const auto has = [](const auto& table) { return std::ranges::any_of(table.Sources(), [](const Formats::SourceCount& source) { return source.kind == Formats::SourceKind::Modern && source.read; }); };
    return has(g_groundEffectTextureTable) && has(g_groundEffectDoodadTable);
}

/// Asks for all models of the newer rows a chunk may need. @return whether all are there, or will never be
bool HasNewerPlants(const CMapChunk& chunk) {
    bool isReady = true;

    for (const TerrainLayer& layer : chunk.tile->Layers(*chunk.data)) {
        const GroundEffectTextureRow* const effect = FindEffect(layer);

        for (uint32_t i = 0; effect && i < GroundEffectTextureRow::DOODADS; i++) {
            isReady &= LoadNewerPlant(effect->doodadId[i]);
        }
    }

    return isReady;
}

/**
 * Found once a frame. When the answer changes, the plants of all chunks are to be made again, those of the game or these: the world does it
 * before it culls the next frame. The rows wait for the programs, but keep the map while another choice of these is on its way.
 */
bool TakesRows() {
    const int32_t now = g_theGxDevicePtr->m_frameCount;

    if (s_takesRowsFrame != now) {
        s_takesRowsFrame = now;
        bool takes = CMap::s_map.filesByNumber && IsWanted() && HasNewerRows();

        if (takes) {
            const bool isReady = Renderer()->HasPrograms(ReadSettings());
            takes = isReady || (s_takesRows && !Renderer()->IsRefused());
        }

        if (takes != s_takesRows) {
            s_takesRows = takes;
            CDetailDoodad::s_bPoolsDirty = 1;
        }
    }

    return s_takesRows;
}

// ---------------------------------------------------------------------------------------------------------------
// The plants of a chunk
// ---------------------------------------------------------------------------------------------------------------

/// The number the renderer has for the model of a row, given now if it has none. Nothing: without room for it now.
std::optional<uint32_t> FindModel(GrassRenderer& renderer, uint32_t row, bool isNewer) {
    const auto found = std::ranges::find_if(s_models, [&](const Doodad& model) { return model.Is(row, isNewer); });

    if (found != s_models.end()) {
        return static_cast<uint32_t>(found - s_models.begin());
    }

    CM2Model* model = nullptr;
    float sway = 1.0f;

    if (isNewer) {
        const auto plant = s_newerPlants.find(row);
        model = plant != s_newerPlants.end() && plant->second.texture ? plant->second.model : nullptr;
        sway = model ? plant->second.sway : sway;
    } else {
        const CDetailDoodadData* const data = CDetailDoodad::s_doodadList[row];
        model = data->model;
        // What lies on the ground stands still: bones, stones, leaves.
        sway = data->groundEffectDoodad->m_flags & GROUND_EFFECT_DOODAD_ALIGN_TO_TERRAIN ? 0.0f : sway;
    }

    if (!model || !model->EnsureInitialized() || !model->m_shared->GetGeometry()) {
        return GRASS_NO_MODEL;
    }

    const ModelGeometryStore& geometry = *model->m_shared->GetGeometry();
    s_vertices.clear();

    for (const ModelVertex& vertex : geometry.Vertices()) {
        GrassVertex& to = s_vertices.emplace_back();
        to.place = { vertex.position.x, vertex.position.y, vertex.position.z };
        to.texture = { vertex.texCoords[0].x, vertex.texCoords[0].y };
        to.sways = GrassSways(vertex.position.z) ? 1.0f : 0.0f;
        to.sway = sway;
        to.second = { vertex.texCoords[1].x, vertex.texCoords[1].y };
    }

    const size_t vertices = s_vertices.size();

    // Of a file that is not right its plants alone are missing.
    if (!vertices || geometry.Indices().size() < 3 || std::ranges::any_of(geometry.Indices(), [vertices](uint16_t index) { return index >= vertices; })) {
        return GRASS_NO_MODEL;
    }

    // The game shows both sides of the plants of its own rows, whatever their files say.
    const ModelSkin* const skin = model->m_shared->GetSkin();
    const std::span<const ModelFileMaterial> materials = model->m_shared->Model().materials;
    const uint16_t material = skin && !skin->batches.empty() ? skin->batches[0].material : 0;
    const bool isOneSided = isNewer && material < materials.size() && !(materials[material].flags & ModelFileMaterial::F_TWO_SIDED);
    const uint32_t number = renderer.AddModel({ s_vertices, geometry.Indices(), isOneSided });

    if (number == GrassRenderer::NONE) {
        return std::nullopt;
    }

    s_models.resize(std::max(s_models.size(), static_cast<size_t>(number) + 1));
    s_models[number] = { row, isNewer, true };
    return number;
}

const TerrainLayer* LayerAt(const CMapChunk& chunk, uint32_t row, uint32_t column) {
    return chunk.tile->PredominantLayer(*chunk.data, column, row);
}

/**
 * Adds the plants the game set in a chunk, a list for each texture. How far each comes in its own list is when it goes as grass gets thinner,
 * so the lists are gone through side by side.
 */
void ListGamePlants(const CDetailDoodadInst& inst, Doodads& doodads, std::vector<GrassPlant>& list) {
    for (const CDetailDoodadInstBatch& batch : inst.batches) {
        const uint32_t count = batch.m_adds.Count();
        const std::span<const CDetailDoodadInstAdd> adds(batch.m_adds.m_data, count);
        // The plants of a triangle that lean with it are all turned as its first one.
        uint32_t cell = UINT32_MAX;
        std::array<std::optional<float>, 4> turns;

        for (uint32_t i = 0; i < count; i++) {
            const CDetailDoodadInstAdd& add = adds[i];
            const uint32_t place = add.m_triIndex / 4u;

            // The newer rows say what grows there.
            if (const TerrainLayer* const layer = s_takesRows ? LayerAt(*inst.chunk, place / GRASS_CELLS, place % GRASS_CELLS) : nullptr; layer && FindEffect(*layer)) {
                continue;
            }

            auto doodad = std::ranges::find_if(doodads, [&](const Doodad& one) { return one.isUsed && one.Is(add.m_doodadId, false); });

            if (doodad == doodads.end()) {
                doodad = std::ranges::find(doodads, false, &Doodad::isUsed);

                if (doodad == doodads.end()) {
                    continue;
                }

                *doodad = { add.m_doodadId, false, true };
            }

            GrassPlant plant;
            plant.row = static_cast<uint8_t>(place / GRASS_CELLS);
            plant.column = static_cast<uint8_t>(place % GRASS_CELLS);
            plant.doodad = static_cast<uint8_t>(doodad - doodads.begin());
            plant.density = static_cast<uint8_t>(i * GRASS_FULL_DENSITY / count);
            plant.down = std::clamp(-add.m_position.x - static_cast<float>(plant.row) * GRASS_CELL_SIDE, 0.0f, GRASS_CELL_SIDE);
            plant.across = std::clamp(-add.m_position.y - static_cast<float>(plant.column) * GRASS_CELL_SIDE, 0.0f, GRASS_CELL_SIDE);
            plant.turn = add.m_rotation;
            plant.size = add.m_scale;

            if (CDetailDoodad::s_doodadList[add.m_doodadId]->groundEffectDoodad->m_flags & GROUND_EFFECT_DOODAD_ALIGN_TO_TERRAIN) {
                if (place != cell) {
                    cell = place;
                    turns = {};
                }

                std::optional<float>& turn = turns[add.m_triIndex % 4u];
                turn = turn.value_or(add.m_rotation);
                plant.turn = *turn;
            }

            list.push_back(plant);
        }
    }
}

/// The plants the newer rows name for a chunk. Row i of layer n is number n * GroundCover::DOODADS + i.
void ListNewerPlants(const CMapChunk& chunk, const GrassChunk& ground, Doodads& doodads, std::vector<GrassPlant>& list) {
    GroundCover cover;
    std::array<GroundCover::Effect, GroundCover::LAYERS> effects;
    const std::span<const TerrainLayer> layers = chunk.tile->Layers(*chunk.data);

    for (uint32_t i = 0; i < std::min<size_t>(layers.size(), effects.size()); i++) {
        const GroundEffectTextureRow* const values = FindEffect(layers[i]);

        if (!values) {
            continue;
        }

        GroundCover::Effect& effect = effects[i];
        effect.density = values->density;

        for (uint32_t doodad = 0; doodad < GroundCover::DOODADS; doodad++) {
            const uint32_t row = values->doodadId[doodad];
            doodads[i * GroundCover::DOODADS + doodad] = { row, true, true };
            effect.doodads[doodad] = { s_newerPlants.contains(row), 1.0f - SIZE_SPREAD, 1.0f + SIZE_SPREAD };
            effect.weights[doodad] = static_cast<float>(values->doodadWeight[doodad]);
        }

        cover.effects[i] = &effect;
    }

    for (uint32_t row = 0; row < GRASS_CELLS; row++) {
        for (uint32_t column = 0; column < GRASS_CELLS; column++) {
            const TerrainLayer* const layer = LayerAt(chunk, row, column);
            const uint32_t bit = 1u << column;
            cover.layers[row][column] = layer ? static_cast<uint8_t>(layer - layers.data()) : static_cast<uint8_t>(GroundCover::LAYERS);
            cover.holes[row] = static_cast<uint8_t>(cover.holes[row] | (chunk.IsHole(static_cast<int32_t>(column), static_cast<int32_t>(row)) ? bit : 0));
            cover.empty[row] = static_cast<uint8_t>(cover.empty[row] | (TerrainIsHole(chunk.data->noGrass, column, row) ? bit : 0));
        }
    }

    // A lower density is the start of the list of the full one.
    const uint32_t density = static_cast<uint32_t>(std::clamp(World::s_detailDoodadDensity, 1, static_cast<int32_t>(GRASS_FULL_DENSITY)));
    SetGroundPlants(ground, cover, GRASS_FULL_DENSITY, list, density);

    for (GrassPlant& plant : list) {
        plant.density = static_cast<uint8_t>(plant.density * GRASS_FULL_DENSITY / density);
    }
}

/// Whether a place, from the corner of the chunk down its rows and across its columns, lies in the shadow its file holds.
bool IsInBakedShadow(const CMapChunk& chunk, float down, float across) {
    const auto place = [](float along) { return static_cast<uint32_t>(std::clamp(along * (SHADOW_PLACES / GRASS_CHUNK_SIDE), 0.0f, SHADOW_PLACES - 1.0f)); };
    const uint32_t column = place(across);
    return chunk.shadowMap && (chunk.shadowMap[place(down) * (SHADOW_PLACES / 8) + column / 8] >> (column % 8) & 1) != 0;
}

/// Gives the card the plants of a chunk, which it does not have.
Planting Plant(GrassRenderer& renderer, const CDetailDoodadInst& inst) {
    const CMapChunk& chunk = *inst.chunk;

    if (s_takesRows && !HasNewerPlants(chunk)) {
        return Planting::Later;
    }

    GrassChunk ground;
    ground.column = static_cast<uint32_t>(chunk.cOffset.x);
    ground.row = static_cast<uint32_t>(chunk.cOffset.y);
    ground.corner = { chunk.topLeftCoords.x, chunk.topLeftCoords.y, chunk.topLeftCoords.z };
    ground.heights = std::span<const float>(chunk.height, chunk.height ? GRASS_CHUNK_VERTICES : 0);
    std::array<std::array<uint8_t, 3>, GRASS_CHUNK_VERTICES> colours;

    if (chunk.vertexShading) {
        for (uint32_t i = 0; i < colours.size(); i++) {
            const CImVector& colour = chunk.vertexShading[i];
            colours[i] = { colour.r, colour.g, colour.b };
        }

        ground.colours = colours;
    }

    Doodads rows;
    Kept kept;
    kept.seen = s_view;
    s_list.clear();

    if (s_takesRows) {
        ListNewerPlants(chunk, ground, rows, s_list);
    }

    ListGamePlants(inst, rows, s_list);
    std::ranges::stable_sort(s_list, {}, &GrassPlant::density);
    s_counts.set += static_cast<uint32_t>(s_list.size());

    if (s_list.empty()) {
        s_kept[KeyOf(chunk)] = kept;
        return Planting::Done;
    }

    std::array<GrassDoodad, GRASS_MAX_RUNS> doodads;

    for (const GrassPlant& plant : s_list) {
        GrassDoodad& doodad = doodads[plant.doodad];

        if (doodad.model != GRASS_NO_MODEL) {
            continue;
        }

        const Doodad& named = rows[plant.doodad];
        const std::optional<uint32_t> model = FindModel(renderer, named.row, named.isNewer);

        if (!model) {
            return renderer.IsFull() ? Planting::NoRoom : Planting::Later;
        }

        doodad.model = *model;
        doodad.flags = named.isNewer ? s_newerPlants[named.row].flags : static_cast<uint32_t>(CDetailDoodad::s_doodadList[named.row]->groundEffectDoodad->m_flags);
        doodad.push = named.isNewer ? s_newerPlants[named.row].push : 0.0f;
    }

    ground.doodads = doodads;
    s_plants.resize(s_list.size());
    std::array<GrassRun, GRASS_MAX_RUNS> runs;
    GrassPlanted planted;

    if (!PlantGrass(ground, s_list, {}, s_plants, runs, planted) || !planted.plants) {
        s_kept[KeyOf(chunk)] = kept;
        return Planting::Done;
    }

    const std::span<GrassInstance> plants = std::span(s_plants).first(planted.plants);

    for (GrassInstance& plant : plants) {
        // What the sun gives a plant is held under this.
        plant.colour[3] = IsInBakedShadow(chunk, -plant.place[0], -plant.place[1]) ? 0 : UINT8_MAX;
    }

    const std::span<const int8_t> normals(chunk.normals, chunk.normals ? 3 * GRASS_CHUNK_VERTICES : 0);
    kept.chunk = renderer.AddChunk({ ground.corner, plants, std::span(runs).first(planted.runs), GRASS_FULL_DENSITY, ground.heights, normals });

    if (kept.chunk == GrassRenderer::NONE) {
        return renderer.IsFull() ? Planting::NoRoom : Planting::Later;
    }

    kept.plants = planted.plants;
    s_kept[KeyOf(chunk)] = kept;
    s_keptPlants += kept.plants;
    return Planting::Done;
}

/**
 * Gives the card the plants of the chunks of a view it does not have, the nearest first.
 *
 * @return false without room for all of them
 */
bool PlantMissing(GrassRenderer& renderer, const GrassSettings& settings) {
    std::ranges::stable_sort(s_missing, {}, [](const CDetailDoodadInst* inst) { return inst->chunk->distToCamera; });
    const bool isHeld = IsHeld();
    bool hasRoom = !isHeld;

    for (const CDetailDoodadInst* const inst : s_missing) {
        const bool isFaded = inst->chunk->distToCamera > settings.groundEffectFade;
        Planting planting = Planting::Later;

        if (hasRoom && !(isFaded && s_counts.set >= MOST_SET)) {
            planting = Plant(renderer, *inst);
            hasRoom = planting != Planting::NoRoom;
        }

        if (planting != Planting::Done) {
            (isFaded ? s_counts.fadedWaiting : s_counts.waiting)++;
        }
    }

    if (!hasRoom && !isHeld) {
        if (DropUnseen(renderer, 0, 0)) {
            s_heldUntil = FrameTime::s_curTimeMs + SHORT_HOLD;
            s_isHeld = true;
        } else {
            Hold();
        }
    }

    return hasRoom;
}

CGxTex* FindPicture(const Doodad& model) {
    HTEXTURE texture = nullptr;

    if (!model.isNewer) {
        texture = CDetailDoodad::s_doodadList[model.row]->texture;
    } else if (const auto plant = s_newerPlants.find(model.row); plant != s_newerPlants.end()) {
        texture = plant->second.texture;
    }

    return texture ? TextureGetGxTex(texture, 0, nullptr) : nullptr;
}

/// A number made of all lamps that reach the grass. 0: none does.
uint64_t StampLamps(std::span<const Lamp> lamps, float distance) {
    constexpr uint64_t START = 14695981039346656037u;
    constexpr uint64_t PRIME = 1099511628211u;
    uint64_t stamp = 0;

    for (const Lamp& lamp : lamps) {
        if (std::hypot(lamp.place.x, lamp.place.y, lamp.place.z) - lamp.end > distance) {
            continue;
        }

        const float values[] = { lamp.place.x, lamp.place.y, lamp.place.z, lamp.colour.x, lamp.colour.y, lamp.colour.z, lamp.start, lamp.end, lamp.cone ? 1.0f : 0.0f,
            lamp.direction.x, lamp.direction.y, lamp.direction.z, lamp.innerAngle, lamp.outerAngle, lamp.edgePower };
        stamp = stamp ? stamp : START;

        for (const float value : values) {
            stamp = (stamp ^ std::bit_cast<uint32_t>(value)) * PRIME;
        }
    }

    return stamp;
}

} // namespace

void GrassDraw::Register() {
    s_modernGrass = Add("modernGrass", "On the maps the programs of the newer client draw, draws the grass and the flowers of the ground with the programs of the player's files too (0-1), 0 for the grass of the game", "1");
    s_fade = Add("groundEffectFade", "With modernGrass: how far away the grass starts to fade, never farther than 0.85 of groundEffectDist", "280");
    s_farDensity = Add("modernGrassFarDensity", "With modernGrass: how much of the grass is left at groundEffectDist (0-256), from half of the way on. 256 for all of it", "256");
    s_shadows = Add("modernGrassShadows", "With modernGrass: the grass is in the shadow of what stands in the sun (0-1)", "1");
    s_lamps = Add("modernGrassLamps", "With modernGrass: the lamps light the grass (0-1)", "1");
    s_lampSize = Add("modernGrassLampSize", "With modernGrassLamps: how fine their light on the grass is (64-2048), in points for a groundEffectDist of 320", "1024");
    s_wind = Add("modernGrassWind", "With modernGrass: how strong the wind in the grass is (0-4), 0 for grass that stands still", "1");
}

void GrassDraw::Destroy() {
    ReleaseNewerPlants();
    ForgetAll();
    s_memory = 0;
}

void GrassDraw::Unload() {
    if (GrassRenderer* const renderer = Renderer()) {
        renderer->Clear();
    }

    GrassDraw::Clear();
    ForgetAll();
    ReleaseNewerPlants();
    s_takesRows = false;
}

void GrassDraw::Clear() {
    GrassRenderer* const renderer = Renderer();

    for (const auto& [key, kept] : s_kept) {
        if (renderer && kept.chunk != GrassRenderer::NONE && renderer->Memory() == s_memory) {
            renderer->RemoveChunk(kept.chunk);
        }
    }

    s_kept.clear();
    s_keptPlants = 0;
    s_isHeld = false;
    s_heldFor = 0;
}

void GrassDraw::StartView() {
    s_view++;
    s_counts = {};
}

bool GrassDraw::Keep(CMapChunk& chunk) {
    if (!TakesRows()) {
        return false;
    }

    if (!chunk.detailDoodadInst) {
        if (HasOlderPlants(chunk)) {
            return false;
        }

        chunk.detailDoodadInst = CDetailDoodad::AllocInst();
        chunk.detailDoodadInst->chunk = &chunk;
    }

    CWorldScene::AddChunkToSortList(chunk.detailDoodadInst);
    return true;
}

bool GrassDraw::Draw() {
    auto& list = CWorldScene::sortTable.visDetailDoodadList;
    GrassRenderer* const renderer = Renderer();

    if (renderer && renderer->Memory() != s_memory) {
        ForgetAll();
        ReleaseNewerPlants();
        s_memory = renderer->Memory();
    }

    for (CDetailDoodadInst* inst = list.Head(); inst; inst = list.Next(inst)) {
        s_counts.chunks++;
    }

    s_counts.isFormer = s_counts.chunks != 0;

    // Without room the view of an older map is the game's as a whole. What the newer rows name is not in the game: the card draws what it has.
    if (!list.Head() || !IsWanted() || (IsHeld() && (!s_takesRows || s_isViewHeld))) {
        return false;
    }

    GrassView view;
    view.settings = ReadSettings();

    if (!renderer->HasPrograms(view.settings)) {
        return false;
    }

    const CGxMatrixStack& toView = g_theGxDevicePtr->m_xforms[GxXform_View];
    const C44Matrix& matrix = toView.m_mtx[toView.m_level];

    if (!ModelFilePrograms::FindFrame(*World::s_m2Scene, matrix, view.frame)) {
        return false;
    }

    s_missing.clear();

    for (CDetailDoodadInst* inst = list.Head(); inst; inst = list.Next(inst)) {
        if (const auto kept = s_kept.find(KeyOf(*inst->chunk)); kept != s_kept.end()) {
            kept->second.seen = s_view;
        } else {
            s_missing.push_back(inst);
        }
    }

    if (!s_missing.empty() && !PlantMissing(*renderer, view.settings) && !s_takesRows) {
        return false;
    }

    if (s_keptPlants > MOST_KEPT || s_kept.size() > MOST_KEPT_CHUNKS) {
        DropUnseen(*renderer, MOST_KEPT / 8 * 7, MOST_KEPT_CHUNKS / 8 * 7);
    }

    s_shown.clear();

    for (CDetailDoodadInst* inst = list.Head(); inst; inst = list.Next(inst)) {
        const uint32_t density = GrassDensityAt(view.settings, inst->chunk->distToCamera);

        if (const auto kept = s_kept.find(KeyOf(*inst->chunk)); density && kept != s_kept.end() && kept->second.chunk != GrassRenderer::NONE) {
            s_shown.push_back({ kept->second.chunk, density });
        }
    }

    s_pictures.clear();

    for (const Doodad& model : s_models) {
        s_pictures.push_back(FindPicture(model));
    }

    view.moment.wind = std::clamp(s_wind->m_floatValue, 0.0f, 4.0f);
    // Without any wind the programs still have a plant sway a little: only a time that does not go on stops it.
    view.moment.time = view.moment.wind > 0.0f ? FrameTime::s_curTimeMs / 1000.0 : 0.0;
    view.chunks = s_shown;
    view.pictures = s_pictures;

    if (view.settings.lamps) {
        view.lampStamp = StampLamps(ViewFrame::OfView(matrix).Lamps(), view.settings.groundEffectDist);
        view.hasLamps = view.lampStamp != 0;
    }

    if (!renderer->Prepare(view)) {
        if (renderer->IsFull()) {
            Hold();
            s_isViewHeld = true;
        }

        return false;
    }

    // The buffers the game has drawn it with, if it did, are of no more use.
    for (CDetailDoodadInst* inst = list.Head(); inst; inst = list.Next(inst)) {
        if (inst->HasBatches()) {
            inst->FreeBuffers();
        }
    }

    renderer->Draw();
    s_counts.isFormer = false;
    return true;
}

const GrassDraw::Counts& GrassDraw::LastView() {
    return s_counts;
}
