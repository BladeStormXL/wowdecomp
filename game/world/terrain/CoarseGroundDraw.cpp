#include "game/world/terrain/CoarseGroundDraw.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <string>
#include "engine/base/Handle.h"
#include "engine/base/Status.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/ConsoleVar.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/FarGroundRenderer.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CWFrustum.h"
#include "engine/services/JobThreads.h"
#include "engine/services/SysMessage.h"
#include "game/world/World.h"
#include "game/world/WorldParam.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/terrain/CoarseGroundKeep.h"
#include "game/world/terrain/GroundDraw.h"
#include "game/world/terrain/MapLowDetail.h"

namespace {

/// What is given to the card in a frame: two tiles or so. One is always given, whatever its size.
constexpr size_t MOST_BYTES = 2 * 1024 * 1024;
/// The reach goes a little past the corners of the picture: the tiles are chosen from where the camera was at the last update.
constexpr float REACH_MARGIN = 32.0f;
/// Until a view has said how wide it is: that of a wide picture.
constexpr float FIRST_SPREAD = 1.6f;
/// Without memory a tile is given again after about a second: a try that fails is not free.
constexpr uint32_t LACK_UPDATES = 60;
constexpr uint32_t CHUNKS_PER_TILE_SIDE = 16;
constexpr uint32_t CHUNKS_PER_SQUARE_SIDE = CHUNKS_PER_TILE_SIDE / CoarseGround::FINEST_PER_SIDE;
constexpr uint32_t CELLS_PER_SQUARE_SIDE = CoarseGround::CELLS_PER_SIDE / CoarseGround::FINEST_PER_SIDE;

static_assert(FAR_GROUND_MOST_TILES < UINT8_MAX);

/// The mesh of a tile, made by a job. Both have a hold of it.
struct Mesh {
    /// Held while the ground is read: the tile may go at any time.
    std::mutex mutex;
    /// Null once the tile is gone.
    const CoarseGround* ground = nullptr;
    std::string colours;
    std::string normals;
    std::vector<C3Vector> places;
    bool hasPictures = false;
    std::atomic<bool> isDone = false;
};

struct Tile {
    uint32_t number = 0;
    const CoarseGround* ground = nullptr;
    /// From when its mesh is asked for until the card has it.
    std::shared_ptr<Mesh> mesh;
    HTEXTURE colours = nullptr;
    HTEXTURE normals = nullptr;
    bool isOnCard = false;
    /// The map or the files have no pictures of it: its ground stays what it was.
    bool isRefused = false;
};

/// What the keeper said of a tile, in the order it said it.
struct Note {
    uint32_t tile = 0;
    /// Null for one that is gone.
    const CoarseGround* ground = nullptr;
};

class Listener final : public CoarseGroundListener {
    public:
    float Reach() const override;
    void TileMade(uint32_t tile, const CoarseGround& ground) override;
    void TileGone(uint32_t tile) override;
};

Listener s_listener;
std::vector<Note> s_notes;
std::vector<Tile> s_tiles;
CoarseGroundDraw::View s_main;
/// FarGroundRenderer::Generation when the tiles were given to the card.
uint32_t s_generation;
/// How much farther than the middle of the far end of the projection its corners are.
float s_spread = FIRST_SPREAD;
bool s_listens;
/// The updates left until a tile the card had no memory for is given again.
uint32_t s_lacks;

FarGroundRenderer* Renderer() {
    return g_theGxDevicePtr ? g_theGxDevicePtr->FarGround() : nullptr;
}

uint32_t TileOf(const CMapChunk& chunk) {
    return static_cast<uint32_t>(chunk.cOffset.y) / CHUNKS_PER_TILE_SIDE * TERRAIN_TILES_PER_SIDE + static_cast<uint32_t>(chunk.cOffset.x) / CHUNKS_PER_TILE_SIDE;
}

/// The place of a chunk on its tile, counted in squares of the finest level: a row after the other.
uint32_t PlaceOf(const CMapChunk& chunk) {
    const uint32_t row = static_cast<uint32_t>(chunk.cOffset.y) % CHUNKS_PER_TILE_SIDE / CHUNKS_PER_SQUARE_SIDE;
    return row * CoarseGround::FINEST_PER_SIDE + static_cast<uint32_t>(chunk.cOffset.x) % CHUNKS_PER_TILE_SIDE / CHUNKS_PER_SQUARE_SIDE;
}

/// Whether the player and the map want the far ground, whatever the programs.
bool IsWanted() {
    // The displays of the full chunks are of the chunks.
    constexpr uint32_t DISPLAYS = Enables::Enable_ShowNormals | Enables::Enable_ZoneBounds;
    return GroundDraw::g_on && CMap::s_map.filesByNumber && CWorldParam::cvar_modernFarGround->m_intValue && !(CWorld::enables & DISPLAYS) && (CWorld::enables & Enables::Enable_Chunks);
}

void Forget(Mesh& mesh) {
    // A job that is reading the ground ends first: it takes a tenth of a millisecond.
    const std::lock_guard lock(mesh.mutex);
    mesh.ground = nullptr;
}

float Listener::Reach() const {
    return World::farClip * s_spread + REACH_MARGIN;
}

void Listener::TileMade(uint32_t tile, const CoarseGround& ground) {
    s_notes.push_back({ tile, &ground });
}

void Listener::TileGone(uint32_t tile) {
    s_notes.push_back({ tile, nullptr });

    // The ground goes when this returns.
    for (Tile& kept : s_tiles) {
        if (kept.number == tile) {
            kept.ground = nullptr;

            if (kept.mesh) {
                Forget(*kept.mesh);
            }
        }
    }
}

void Leave(Tile& tile) {
    if (FarGroundRenderer* const renderer = Renderer(); renderer && tile.isOnCard) {
        renderer->TileGone(tile.number);
    }

    for (HTEXTURE* const texture : { &tile.colours, &tile.normals }) {
        if (*texture) {
            HandleClose(static_cast<HOBJECT>(static_cast<void*>(*texture)));
            *texture = nullptr;
        }
    }
}

void TakeNotes() {
    for (size_t i = 0; i < s_notes.size(); i++) {
        const Note& note = s_notes[i];

        if (note.ground) {
            // One that is gone again since has no ground any more.
            const bool isGone = std::any_of(s_notes.begin() + static_cast<ptrdiff_t>(i) + 1, s_notes.end(), [&note](const Note& later) { return later.tile == note.tile && !later.ground; });

            if (!isGone) {
                Tile& tile = s_tiles.emplace_back();
                tile.number = note.tile;
                tile.ground = note.ground;
            }

            continue;
        }

        std::erase_if(s_tiles, [&note](Tile& tile) {
            if (tile.number != note.tile || tile.ground) {
                return false;
            }

            Leave(tile);
            return true;
        });
    }

    s_notes.clear();
}

bool IsThere(const std::string& name) {
    // A damaged archive costs this tile its coarse ground, and nothing more.
    const SFileFailingReads failing;
    SFileImpl* file = nullptr;

    if (!SFileOpenFile(name.c_str(), &file)) {
        return false;
    }

    SFileCloseFile(file);
    return true;
}

/// On a job thread.
void Make(Mesh& mesh) {
    mesh.hasPictures = IsThere(mesh.colours) && IsThere(mesh.normals);

    if (mesh.hasPictures) {
        const std::lock_guard lock(mesh.mutex);

        if (const CoarseGround* const ground = mesh.ground) {
            constexpr float CELL = CoarseGround::CELL;
            constexpr uint32_t CORNERS_PER_SIDE = CoarseGround::CORNERS_PER_SIDE;
            constexpr uint32_t CELLS_PER_SIDE = CoarseGround::CELLS_PER_SIDE;
            mesh.places.reserve(ground->heights.size() + ground->skirtPlaces.size());

            // Rows go to the south and columns to the east: x and y fall.
            for (uint32_t i = 0; i < CoarseGround::CORNERS; i++) {
                mesh.places.push_back({ -static_cast<float>(i / CORNERS_PER_SIDE) * CELL, -static_cast<float>(i % CORNERS_PER_SIDE) * CELL, ground->heights[i] });
            }

            for (uint32_t i = 0; i < CELLS_PER_SIDE * CELLS_PER_SIDE; i++) {
                mesh.places.push_back({ -(static_cast<float>(i / CELLS_PER_SIDE) + 0.5f) * CELL, -(static_cast<float>(i % CELLS_PER_SIDE) + 0.5f) * CELL, ground->heights[CoarseGround::CORNERS + i] });
            }

            for (const uint16_t place : ground->skirtPlaces) {
                C3Vector under = mesh.places[place];
                under.z -= CoarseGround::SKIRT_DEPTH;
                mesh.places.push_back(under);
            }
        }
    }

    mesh.isDone.store(true, std::memory_order_release);
}

void Ask(Tile& tile) {
    char colours[256];
    char normals[256];
    const int32_t column = static_cast<int32_t>(tile.number % TERRAIN_TILES_PER_SIDE);
    const int32_t row = static_cast<int32_t>(tile.number / TERRAIN_TILES_PER_SIDE);

    if (!CMap::TileFileName(column, row, CMap::TILE_FILE_FAR_PICTURE, colours, sizeof(colours)) || !CMap::TileFileName(column, row, CMap::TILE_FILE_FAR_NORMALS, normals, sizeof(normals))) {
        tile.isRefused = true;
        return;
    }

    tile.mesh = std::make_shared<Mesh>();
    tile.mesh->ground = tile.ground;
    tile.mesh->colours = colours;
    tile.mesh->normals = normals;
    JobThreads::Run([mesh = tile.mesh] { Make(*mesh); });
}

/// Each covers its tile once.
HTEXTURE OpenPicture(const std::string& name) {
    CStatus status;
    const HTEXTURE texture = TextureCreate(name.c_str(), CGxTexFlags(GxTex_LinearMipLinear, 0, 0, 0, 0, 0, 1), &status, 0);
    SysMsgAdd(&status);
    return texture;
}

/// @return what the card was given, in bytes
size_t Give(FarGroundRenderer& renderer, Tile& tile) {
    const Mesh& mesh = *tile.mesh;

    if (!mesh.hasPictures) {
        tile.isRefused = true;
        tile.mesh.reset();
        return 0;
    }

    if (!tile.colours) {
        tile.colours = OpenPicture(mesh.colours);
    }

    if (!tile.normals) {
        tile.normals = OpenPicture(mesh.normals);
    }

    if (!tile.colours || !tile.normals) {
        tile.isRefused = true;
        tile.mesh.reset();
        return 0;
    }

    const size_t bytes = mesh.places.size() * sizeof(C3Vector) + tile.ground->indices.size() * sizeof(uint16_t);

    if (renderer.TileMade(tile.number, CoarseGroundChoice::CornerOf(tile.number), tile.colours, tile.normals, mesh.places, tile.ground->indices)) {
        tile.isOnCard = true;
        tile.mesh.reset();
        // Its pictures are asked for at once.
        static_cast<void>(renderer.IsReady(tile.number));
    } else {
        s_lacks = LACK_UPDATES;
    }

    return bytes;
}

} // namespace

CoarseGroundDraw::View& CoarseGroundDraw::Main() {
    return s_main;
}

void CoarseGroundDraw::Update(const C3Vector& eye) {
    FarGroundRenderer* const renderer = Renderer();
    const bool listens = renderer && IsWanted() && renderer->FindPrograms() == FarGroundRenderer::Programs::Ready;

    if (listens != s_listens) {
        s_listens = listens;

        if (listens) {
            renderer->SetTextures([](HTEXTURE texture) { return TextureGetGxTex(texture, 0, nullptr); });
            s_generation = renderer->Generation();
        } else {
            s_main.Clear();
        }

        CoarseGroundKeep::Listen(listens ? &s_listener : nullptr);
    }

    TakeNotes();

    if (!listens) {
        return;
    }

    // The card has lost them. The textures come back by themselves.
    if (renderer->Generation() != s_generation) {
        s_generation = renderer->Generation();

        for (Tile& tile : s_tiles) {
            tile.isOnCard = false;
        }
    }

    s_lacks -= s_lacks > 0;

    if (std::ranges::all_of(s_tiles, [](const Tile& tile) { return tile.isOnCard || tile.isRefused; })) {
        return;
    }

    // The nearest first: they are the largest on the screen.
    std::ranges::sort(s_tiles, {}, [&eye](const Tile& tile) { return CoarseGroundChoice::DistanceToTile(tile.number, eye); });
    const uint32_t most = std::max(JobThreads::Count(), 1u);
    uint32_t meshes = 0;
    size_t given = 0;

    for (Tile& tile : s_tiles) {
        if (tile.isOnCard || tile.isRefused) {
            continue;
        }

        if (tile.mesh && tile.mesh->isDone.load(std::memory_order_acquire) && !s_lacks && given < MOST_BYTES) {
            given += Give(*renderer, tile);
        }

        if (!tile.mesh && !tile.isOnCard && !tile.isRefused && meshes < most) {
            Ask(tile);
        }

        meshes += tile.mesh != nullptr;
    }
}

void CoarseGroundDraw::Unload() {
    s_main.Clear();
    TakeNotes();
    s_spread = FIRST_SPREAD;
}

CoarseGroundDraw::Counts CoarseGroundDraw::Count() {
    Counts counts;
    FarGroundRenderer* const renderer = Renderer();
    counts.tiles = static_cast<uint32_t>(s_tiles.size());

    if (renderer) {
        counts.ready = static_cast<uint32_t>(std::ranges::count_if(s_tiles, [renderer](const Tile& tile) { return tile.isOnCard && renderer->IsReady(tile.number); }));
    }

    return counts;
}

void CoarseGroundDraw::View::Clear() {
    for (const Tile& tile : this->m_tiles) {
        this->m_numbers[tile.number] = 0;
    }

    this->m_tiles.clear();
    this->m_pieces.clear();
    this->m_prepared = 0;
}

void CoarseGroundDraw::View::Choose(const C3Vector& eye, uint32_t coarser, bool isMain) {
    this->Clear();
    FarGroundRenderer* const renderer = Renderer();

    if (isMain) {
        C44Matrix projection;
        GxXformProjection(projection);
        const float across = 1.0f / projection.a0;
        const float up = 1.0f / projection.b1;
        s_spread = std::sqrt(1.0f + across * across + up * up);
    }

    if (!s_listens || !renderer || !IsWanted()) {
        return;
    }

    for (const CoarseGroundKeep::TileChoice& choice : CoarseGroundKeep::Choose({ .eye = eye, .coarser = coarser }, isMain)) {
        if (choice.choice.count && renderer->IsReady(choice.tile)) {
            this->m_tiles.push_back({ choice.tile, choice.ground, choice.choice, {}, 0.0f });
        }
    }

    // Past the most a view may have, the farthest stay what they were.
    if (this->m_tiles.size() > FAR_GROUND_MOST_TILES) {
        std::ranges::sort(this->m_tiles, {}, [&eye](const Tile& tile) { return CoarseGroundChoice::DistanceToTile(tile.number, eye); });
        this->m_tiles.resize(FAR_GROUND_MOST_TILES);
    }

    for (size_t i = 0; i < this->m_tiles.size(); i++) {
        Tile& tile = this->m_tiles[i];
        this->m_numbers[tile.number] = static_cast<uint8_t>(i + 1);
        const C3Vector corner = CoarseGroundChoice::CornerOf(tile.number);
        const CoarseGround::Square& whole = tile.ground->squares[0];
        const auto farther = [](float place, float low, float high) { return std::max(std::fabs(place - low), std::fabs(high - place)); };
        const C3Vector most(farther(eye.x, corner.x - CoarseGround::TILE, corner.x), farther(eye.y, corner.y - CoarseGround::TILE, corner.y), farther(eye.z, whole.lowest, whole.highest));
        tile.farthest = std::sqrt(most.SquaredMag());
        tile.over.fill(NO_SQUARE);

        for (const uint8_t number : tile.choice.Squares()) {
            const CoarseSquarePlace& place = COARSE_SQUARE_PLACES[number];

            for (uint32_t row = place.row / CELLS_PER_SQUARE_SIDE; row < static_cast<uint32_t>(place.row + place.side) / CELLS_PER_SQUARE_SIDE; row++) {
                std::fill_n(tile.over.begin() + row * CoarseGround::FINEST_PER_SIDE + place.column / CELLS_PER_SQUARE_SIDE, place.side / CELLS_PER_SQUARE_SIDE, number);
            }
        }
    }
}

void CoarseGroundDraw::View::Cull() {
    if (this->m_tiles.empty()) {
        return;
    }

    CWFrustum& frustum = CWorldScene::frustumStack[CWorldScene::frustumIndex];
    this->m_pieces.clear();

    for (Tile& tile : this->m_tiles) {
        const C3Vector corner = CoarseGroundChoice::CornerOf(tile.number);

        for (const uint8_t number : tile.choice.Squares()) {
            const CoarseGround::Square& square = tile.ground->squares[number];
            const CoarseSquarePlace& place = COARSE_SQUARE_PLACES[number];

            if (!tile.seen[number]) {
                const float north = corner.x - static_cast<float>(place.row) * CoarseGround::CELL;
                const float west = corner.y - static_cast<float>(place.column) * CoarseGround::CELL;
                const float side = static_cast<float>(place.side) * CoarseGround::CELL;
                const CAaBox box(C3Vector(north - side, west - side, square.lowest - CoarseGround::SKIRT_DEPTH), C3Vector(north, west, square.highest));
                tile.seen[number] = frustum.Cull(box) != WorldCull_outside;
            }

            if (tile.seen[number]) {
                this->m_pieces.push_back({ tile.number, square.firstIndex, square.indexCount + square.skirtIndexCount });
            }
        }
    }
}

bool CoarseGroundDraw::View::Replaces(const CMapChunk& chunk) {
    const uint8_t found = this->m_tiles.empty() ? uint8_t(0) : this->m_numbers[TileOf(chunk)];

    if (!found) {
        return false;
    }

    Tile& tile = this->m_tiles[found - 1];
    const uint8_t number = tile.over[PlaceOf(chunk)];

    // One that is all holes is not among the choice: the full ground draws what there is of its place.
    if (number == NO_SQUARE) {
        return false;
    }

    tile.seen.set(number);
    return true;
}

#ifdef WOWDECOMP_DEBUG_FEATURES
uint32_t CoarseGroundDraw::View::TimesCovered(const CMapChunk& chunk) const {
    const uint32_t number = TileOf(chunk);
    const Tile* const tile = this->Find(number);
    uint32_t times = 0;

    if (!tile || !this->m_prepared) {
        return 0;
    }

    const uint32_t row = PlaceOf(chunk) / CoarseGround::FINEST_PER_SIDE * CELLS_PER_SQUARE_SIDE;
    const uint32_t column = PlaceOf(chunk) % CoarseGround::FINEST_PER_SIDE * CELLS_PER_SQUARE_SIDE;

    // From what is drawn back to where it is, and not from the choice.
    for (const FarGroundPiece& piece : this->m_pieces) {
        for (uint32_t square = 0; piece.tile == number && square < CoarseGround::SQUARES; square++) {
            const CoarseSquarePlace& place = COARSE_SQUARE_PLACES[square];
            const bool covers = row >= place.row && row < static_cast<uint32_t>(place.row + place.side) && column >= place.column && column < static_cast<uint32_t>(place.column + place.side);
            const CoarseGround::Square& mesh = tile->ground->squares[square];
            times += covers && mesh.indexCount && mesh.firstIndex == piece.firstIndex;
        }
    }

    return times;
}
#endif

bool CoarseGroundDraw::View::Covers(const CMapAreaLow& area) const {
    const Tile* const tile = this->m_prepared ? this->Find(static_cast<uint32_t>(area.index.y) * TERRAIN_TILES_PER_SIDE + static_cast<uint32_t>(area.index.x)) : nullptr;
    return tile && tile->farthest < World::farClip;
}

bool CoarseGroundDraw::View::Prepare(const GroundView& view) {
    FarGroundRenderer* const renderer = Renderer();
    this->m_prepared = renderer && this->HasPieces() ? renderer->Prepare(view, this->m_pieces) : 0;
    return this->m_prepared != 0;
}

bool CoarseGroundDraw::View::Draw(bool afterPrepass) const {
    FarGroundRenderer* const renderer = Renderer();
    return renderer && this->m_prepared && renderer->Draw(this->m_prepared, afterPrepass);
}
