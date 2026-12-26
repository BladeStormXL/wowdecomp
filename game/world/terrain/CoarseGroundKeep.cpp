#include "game/world/terrain/CoarseGroundKeep.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include "engine/base/Jobs.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/IConsole.h"
#include "engine/services/JobThreads.h"
#include "engine/storm/storm.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/terrain/CMapChunk.h"

namespace {

/// How much farther than where it is asked for a tile is dropped: one that comes and goes at the edge is not read again and again.
constexpr float MARGIN = CoarseGround::TILE;
/// How far the eye goes, in yards, before the tiles around it are searched again once all of them were asked for.
constexpr float SEARCH_STEP = 16.0f;
/// Choosing takes a microsecond or so a tile.
constexpr uint32_t TILES_PER_JOB = 8;
constexpr uint32_t CHUNKS_PER_SQUARE_SIDE = MAP_CHUNKS_PER_AREA_AXIS / CoarseGround::FINEST_PER_SIDE;

/// A tile that is read. The job has its own hold of it, so the main thread may leave it at any time.
struct Load {
    uint32_t tile = 0;
    std::string name;
    std::atomic<bool> dropped = false;
    std::unique_ptr<CoarseGround> ground;
    bool isThere = false;
    ReadReport report;
};

enum class State : uint8_t {
    Unasked,
    Asked,
    Ready,
    /// It has no file, or one that was refused. It is not asked for again on this map.
    Without,
};

struct Tile {
    uint32_t number = 0;
    std::unique_ptr<CoarseGround> ground;
    CoarseGroundChoice::Whole whole;
};

CoarseGroundListener* s_listener;
std::array<State, TERRAIN_TILES_PER_MAP> s_states;
std::vector<std::shared_ptr<Load>> s_loads;
std::vector<Tile> s_tiles;
std::vector<uint32_t> s_near;
/// Which of s_tiles a view may show.
std::vector<uint32_t> s_shown;
std::vector<CoarseGroundKeep::TileChoice> s_choices;
/// What the listener said last; less than 0 for nothing at all.
float s_reach = -1.0f;

/// Where, and for which reach, there was nothing left to ask for.
struct Searched {
    C3Vector eye;
    float reach = 0.0f;
};

std::optional<Searched> s_searched;

std::mutex s_doneMutex;
std::vector<std::shared_ptr<Load>> s_done;

std::array<char, 5> TagText(uint32_t tag) {
    return { static_cast<char>(tag >> 24), static_cast<char>(tag >> 16), static_cast<char>(tag >> 8), static_cast<char>(tag), 0 };
}

void Read(Load& load) {
    // A damaged archive costs this tile its coarse ground, and nothing more.
    const SFileFailingReads failing;
    SFileImpl* file = nullptr;

    if (load.dropped || !SFileOpenFile(load.name.c_str(), &file)) {
        return;
    }

    load.isThere = true;
    const uint32_t size = SFileGetFileSize(file, nullptr);
    const auto bytes = std::make_unique_for_overwrite<std::byte[]>(size ? size : 1);
    const bool wasRead = SFileReadFile(file, bytes.get(), size, nullptr, nullptr, 0) != 0;
    SFileCloseFile(file);

    if (wasRead) {
        load.ground = ReadCoarseGround(Bytes(bytes.get(), size), load.report);
    } else {
        load.report.reason = "the file could not be read";
    }
}

void Ask(uint32_t tile) {
    char name[256];

    if (!CMap::TileFileName(static_cast<int32_t>(tile % TERRAIN_TILES_PER_SIDE), static_cast<int32_t>(tile / TERRAIN_TILES_PER_SIDE), CMap::TILE_FILE_COARSE_GROUND, name, sizeof(name))) {
        s_states[tile] = State::Without;
        return;
    }

    auto load = std::make_shared<Load>();
    load->tile = tile;
    load->name = name;
    s_states[tile] = State::Asked;
    s_loads.push_back(load);
    JobThreads::Run([load] {
        Read(*load);

        // Under the lock: DropAll marks what is dropped, then empties the list under the same one, so nothing comes after it.
        const std::lock_guard lock(s_doneMutex);

        if (!load->dropped) {
            s_done.push_back(load);
        }
    });
}

void Take(Load& load) {
    std::erase_if(s_loads, [&](const std::shared_ptr<Load>& other) { return other.get() == &load; });

    if (load.dropped) {
        return;
    }

    if (!load.ground) {
        s_states[load.tile] = State::Without;

        // A map may name a file the client does not have: that tile is then as it always was.
        if (load.isThere) {
            ConsoleWriteA("Coarse ground refused: %s: %s", ERROR_COLOR, load.name.c_str(), load.report.reason);
        }

        return;
    }

    if (const uint32_t aside = load.report.unknownChunk ? load.report.unknownChunk : load.report.unreadChunk) {
        ConsoleWriteA("Coarse ground with a chunk that %s: %s: %s", WARNING_COLOR, load.report.unknownChunk ? "no reader knows" : "is not read yet", load.name.c_str(), TagText(aside).data());
    }

    s_states[load.tile] = State::Ready;
    s_tiles.push_back({ .number = load.tile, .ground = std::move(load.ground), .whole = {} });
    s_listener->TileMade(load.tile, *s_tiles.back().ground);
}

void TakeDone() {
    std::vector<std::shared_ptr<Load>> done;

    {
        const std::lock_guard lock(s_doneMutex);
        done.swap(s_done);
    }

    for (const std::shared_ptr<Load>& load : done) {
        Take(*load);
    }
}

void DropAll() {
    // What is read now ends by itself, and is then left.
    for (const std::shared_ptr<Load>& load : s_loads) {
        load->dropped = true;
    }

    s_loads.clear();
    s_choices.clear();

    {
        const std::lock_guard lock(s_doneMutex);
        s_done.clear();
    }

    for (const Tile& tile : s_tiles) {
        s_listener->TileGone(tile.number);
    }

    s_tiles.clear();
    s_states.fill(State::Unasked);
    s_searched.reset();
    s_reach = -1.0f;
}

/// All the tiles around were asked for, and the eye is still about there.
bool IsSearched(const C3Vector& eye) {
    if (!s_searched || s_searched->reach != s_reach) {
        return false;
    }

    const float x = eye.x - s_searched->eye.x;
    const float y = eye.y - s_searched->eye.y;
    return x * x + y * y <= SEARCH_STEP * SEARCH_STEP;
}

/// Where the chunks of the full ground of a tile are there.
CoarseGroundChoice::FullSquares FullThere(uint32_t tile) {
    const CMapArea* const area = CMap::GetArea(static_cast<int32_t>(tile % TERRAIN_TILES_PER_SIDE), static_cast<int32_t>(tile / TERRAIN_TILES_PER_SIDE));

    if (!area || !area->tile) {
        return CoarseGroundChoice::NO_FULL_SQUARE;
    }

    CoarseGroundChoice::FullSquares there = CoarseGroundChoice::ALL_FULL_SQUARES;

    for (uint32_t i = 0; i < MAP_CHUNKS_PER_AREA_AXIS * MAP_CHUNKS_PER_AREA_AXIS; i++) {
        if (!area->chunkTable[i]) {
            const uint32_t row = i / MAP_CHUNKS_PER_AREA_AXIS / CHUNKS_PER_SQUARE_SIDE;
            const uint32_t column = i % MAP_CHUNKS_PER_AREA_AXIS / CHUNKS_PER_SQUARE_SIDE;
            there &= ~(CoarseGroundChoice::FullSquares(1) << (row * CoarseGround::FINEST_PER_SIDE + column));
        }
    }

    return there;
}

} // namespace

void CoarseGroundKeep::Listen(CoarseGroundListener* listener) {
    if (listener == s_listener) {
        return;
    }

    DropAll();
    s_listener = listener;
}

void CoarseGroundKeep::Update(const C3Vector& eye) {
    if (!s_listener || !CMap::s_map.filesByNumber) {
        return;
    }

    TakeDone();
    s_reach = s_listener->Reach();

    std::erase_if(s_tiles, [&](const Tile& tile) {
        if (CoarseGroundChoice::DistanceToTile(tile.number, eye) <= s_reach + MARGIN) {
            return false;
        }

        s_listener->TileGone(tile.number);
        s_states[tile.number] = State::Unasked;
        return true;
    });

    std::erase_if(s_loads, [&](const std::shared_ptr<Load>& load) {
        if (CoarseGroundChoice::DistanceToTile(load->tile, eye) <= s_reach + MARGIN) {
            return false;
        }

        load->dropped = true;
        s_states[load->tile] = State::Unasked;
        return true;
    });

    // The full tiles are made by the same threads: a few at a time, or one that is wanted now would wait behind many far ones.
    const size_t most = std::max(JobThreads::Count(), 1u);

    if (s_loads.size() >= most || IsSearched(eye)) {
        return;
    }

    CoarseGroundChoice::FindTiles(eye, s_reach, s_near);

    for (const uint32_t tile : s_near) {
        if (s_loads.size() >= most) {
            s_searched.reset();
            return;
        }

        if (s_states[tile] == State::Unasked && CMap::s_map.tiles[tile]) {
            Ask(tile);
        }
    }

    s_searched = { .eye = eye, .reach = s_reach };
}

void CoarseGroundKeep::Unload() {
    DropAll();
}

std::span<const CoarseGroundKeep::TileChoice> CoarseGroundKeep::Choose(const DetailLevels::View& view, bool isMain) {
    s_shown.clear();

    for (uint32_t i = 0; i < s_tiles.size(); i++) {
        if (CoarseGroundChoice::DistanceToTile(s_tiles[i].number, view.eye) <= s_reach) {
            s_shown.push_back(i);
        }
    }

    s_choices.resize(s_shown.size());
    const DetailLevels::Values& values = DetailLevels::Read();

    Jobs::For(static_cast<uint32_t>(s_shown.size()), TILES_PER_JOB, [&](uint32_t begin, uint32_t end) {
        for (uint32_t i = begin; i < end; i++) {
            Tile& tile = s_tiles[s_shown[i]];
            s_choices[i] = { tile.number, tile.ground.get(), CoarseGroundChoice::Choose(values, view, CoarseGroundChoice::CornerOf(tile.number), *tile.ground, FullThere(tile.number), isMain ? &tile.whole : nullptr) };
        }
    });

    return s_choices;
}

CoarseGroundKeep::Counts CoarseGroundKeep::Count() {
    Counts counts;
    counts.tiles = static_cast<uint32_t>(s_tiles.size());
    counts.waiting = static_cast<uint32_t>(s_loads.size());
    counts.without = static_cast<uint32_t>(std::ranges::count(s_states, State::Without));

    for (const Tile& tile : s_tiles) {
        counts.bytes += tile.ground->MemorySize();
    }

    return counts;
}
