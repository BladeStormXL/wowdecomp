// Checks the coarse ground of a newer map: that its file is read right, that a damaged one is refused or harmless, that skirts hang under every edge of
// every square, and that the squares a view shows cover each tile once, at levels that follow the distance.
//
//   CoarseGroundTest [folder with _lod.adt files] [seconds of damaged copies]
//
// Returns 0 when every check holds, 1 when one fails.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <set>
#include <source_location>
#include <string>
#include <utility>
#include <vector>
#include <windows.h>
#include "engine/models/DetailLevels.h"
#include "game/world/buildings/BuildingChunks.h"
#include "game/world/terrain/CoarseGround.h"
#include "game/world/terrain/CoarseGroundChoice.h"

namespace {

using Ground = CoarseGround;
using namespace CoarseGroundChoice;

constexpr uint32_t CORNERS_PER_SIDE = Ground::CORNERS_PER_SIDE;

uint32_t s_checks = 0;
uint32_t s_failed = 0;

bool Expect(bool right, const char* what, std::source_location where = std::source_location::current()) {
    s_checks++;

    if (!right && s_failed++ < 40) {
        printf("FAILED line %u: %s\n", static_cast<unsigned>(where.line()), what);
    }

    return right;
}

/** A file that is written a chunk at a time. */
struct FileMaker {
    std::vector<std::byte> bytes;

    template <class T>
    void Put(const T& value) {
        const size_t at = this->bytes.size();
        this->bytes.resize(at + sizeof(T));
        memcpy(this->bytes.data() + at, &value, sizeof(T));
    }

    template <class T>
    void Chunk(uint32_t tag, const std::vector<T>& list) {
        this->Put(tag);
        this->Put(static_cast<uint32_t>(list.size() * sizeof(T)));

        for (const T& value : list) {
            this->Put(value);
        }
    }
};

struct MadeLevel {
    float number;
    uint32_t first;
    uint32_t count;
    uint32_t skirtCount;
    uint32_t firstSkirt;
};

struct MadeSquare {
    uint32_t first;
    uint32_t count;
    uint32_t zero[2];
    uint16_t quarters[4];
};

/// What of the tile is written wrong.
struct Wrong {
    bool version = false;
    bool turned = false;
    bool twice = false;
    bool shared = false;
    bool outside = false;
    bool past = false;
    bool noNumber = false;
    bool liquidCorner = false;
    bool shortMap = false;
    /// These two are no fault: a tile may have one map of its liquids alone, or none.
    bool noDepths = false;
    bool noWetCells = false;
};

/// A slope with waves.
float HeightAt(float row, float column) {
    return 100.0f - row * 0.5f + 7.0f * std::sin(column * 0.37f) + 3.0f * std::cos(row * 0.21f);
}

/// The hole of the tile: the cells of the first square of the finest level.
constexpr uint32_t HOLE_SIDE = 16;

/** A tile whose level n is a grid of 16 x 16 cells a square, less in the coarser ones than there are places. */
std::vector<std::byte> MakeFile(const Wrong& wrong = {}) {
    std::vector<float> heights;

    for (uint32_t i = 0; i < Ground::CORNERS; i++) {
        heights.push_back(HeightAt(static_cast<float>(i / CORNERS_PER_SIDE), static_cast<float>(i % CORNERS_PER_SIDE)));
    }

    for (uint32_t i = 0; i < Ground::PLACES - Ground::CORNERS; i++) {
        heights.push_back(HeightAt(static_cast<float>(i / Ground::CELLS_PER_SIDE) + 0.5f, static_cast<float>(i % Ground::CELLS_PER_SIDE) + 0.5f));
    }

    if (wrong.noNumber) {
        heights[77] = NAN;
    }

    std::vector<uint16_t> indices;
    std::vector<MadeLevel> levels;
    std::vector<MadeSquare> squares(Ground::SQUARES);

    for (uint32_t number = 0; number < Ground::SQUARES; number++) {
        const CoarseSquarePlace& place = COARSE_SQUARE_PLACES[number];
        MadeSquare& square = squares[number];

        if (levels.size() + place.level != Ground::LEVELS + 1) {
            levels.push_back({ static_cast<float>(2 << place.level), static_cast<uint32_t>(indices.size()), 0, 0, 0 });
        }

        square = { static_cast<uint32_t>(indices.size()), 0, {}, {} };
        const uint32_t step = 1u << (place.level - 1);

        for (uint32_t row = place.row; row < static_cast<uint32_t>(place.row) + place.side; row += step) {
            for (uint32_t column = place.column; column < static_cast<uint32_t>(place.column) + place.side; column += step) {
                if (row < HOLE_SIDE && column < HOLE_SIDE) {
                    continue;
                }

                const auto corner = [&](uint32_t down, uint32_t right) { return static_cast<uint16_t>((row + down * step) * CORNERS_PER_SIDE + column + right * step); };
                const uint16_t cell[4] = { corner(0, 0), corner(0, 1), corner(1, 0), corner(1, 1) };

                if (step == 1) {
                    // Around the middle.
                    const uint16_t middle = static_cast<uint16_t>(Ground::CORNERS + row * Ground::CELLS_PER_SIDE + column);
                    indices.insert(indices.end(), { cell[0], cell[2], middle, cell[2], cell[3], middle, cell[3], cell[1], middle, cell[1], cell[0], middle });
                } else {
                    indices.insert(indices.end(), { cell[0], cell[2], cell[3], cell[0], cell[3], cell[1] });
                }
            }
        }

        square.count = static_cast<uint32_t>(indices.size()) - square.first;
        levels.back().count += square.count;

        for (uint32_t quarter = 0; quarter < 4; quarter++) {
            square.quarters[quarter] = number < Ground::FIRST_OF_FINEST ? static_cast<uint16_t>(number * 4 + 1 + quarter) : 0xFFFF;
        }
    }

    if (wrong.turned) {
        std::swap(indices[0], indices[1]);
    }

    if (wrong.outside) {
        indices[squares[84].first] = 0;
    }

    if (wrong.past) {
        indices[squares[84].first] = 0xFFFF;
    }

    if (wrong.twice) {
        squares[3].quarters[1] = squares[3].quarters[0];
    }

    if (wrong.shared) {
        for (uint32_t number = Ground::FIRST_OF_FINEST; number < Ground::SQUARES; number++) {
            squares[number].first = squares[Ground::FIRST_OF_FINEST + 1].first;
            squares[number].count = levels.back().count - levels.back().count % 3;
        }
    }

    FileMaker file;
    file.Chunk(ChunkTag("MVER"), std::vector<uint32_t>{ wrong.version ? 17u : 18u });
    file.Chunk(ChunkTag("MLHD"), std::vector<uint32_t>(7));
    file.Chunk(ChunkTag("MLVH"), heights);
    file.Chunk(ChunkTag("MLLL"), levels);
    file.Chunk(ChunkTag("MLND"), squares);
    file.Chunk(ChunkTag("MLVI"), indices);
    file.Chunk(ChunkTag("MLSI"), std::vector<uint16_t>{});

    // The first map in one run of a value and one of single ones, the second in one run.
    std::vector<uint8_t> maps = { 7, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    const size_t depthsAt = maps.size();
    if (!wrong.noDepths) {
        maps.insert(maps.end(), { 0xBF, 0xF0, 9, 0, 16 });

        for (uint8_t i = 0; i < 16; i++) {
            maps.push_back(i);
        }
    }

    maps[4] = static_cast<uint8_t>(maps.size() - depthsAt);

    if (!wrong.noWetCells) {
        maps.insert(maps.end(), { 0x88, static_cast<uint8_t>(wrong.shortMap ? 0x01 : 0x00), 0xFF, 0 });
        maps[6] = 3;
    }

    file.Chunk(ChunkTag("MLLD"), maps);
    file.Chunk(ChunkTag("MLLN"), std::vector<uint32_t>{ 0, 6, 1, 42u << 16 | 5, 0xFFFFFFFF, 0xFFFFFFFF });
    file.Chunk(ChunkTag("MLLI"), std::vector<uint16_t>{ 0, 2, 1, 1, 2, static_cast<uint16_t>(wrong.liquidCorner ? 4 : 3) });
    file.Chunk(ChunkTag("MLLV"), std::vector<float>{ 0, 0, 5, Ground::TILE, 0, 5, 0, Ground::TILE, 5, Ground::TILE, Ground::TILE, 5 });
    return file.bytes;
}

/** Bytes that end where no memory is: a read past their end stops the program. */
class GuardedBytes {
    public:
    explicit GuardedBytes(Bytes bytes) : m_size(bytes.size()) {
        const size_t room = (m_size + PAGE - 1) / PAGE * PAGE;
        m_memory = static_cast<std::byte*>(VirtualAlloc(nullptr, room + PAGE, MEM_RESERVE, PAGE_NOACCESS));

        if (!m_memory || (room && !VirtualAlloc(m_memory, room, MEM_COMMIT, PAGE_READWRITE))) {
            printf("no memory\n");
            exit(1);
        }

        m_first = m_memory + room - m_size;
        std::ranges::copy(bytes, m_first);
    }

    GuardedBytes(const GuardedBytes&) = delete;
    GuardedBytes& operator=(const GuardedBytes&) = delete;

    ~GuardedBytes() {
        VirtualFree(m_memory, 0, MEM_RELEASE);
    }

    std::span<std::byte> All() {
        return { m_first, m_size };
    }

    private:
    static constexpr size_t PAGE = 4096;
    std::byte* m_memory = nullptr;
    std::byte* m_first = nullptr;
    size_t m_size = 0;
};

struct Place {
    uint32_t row;
    uint32_t column;

    auto operator<=>(const Place&) const = default;
};

Place CornerPlace(uint16_t corner) {
    return { corner / CORNERS_PER_SIDE, corner % CORNERS_PER_SIDE };
}

/// All that a reader promises of a ground, for one made here or not.
bool CheckGround(const Ground& ground) {
    bool right = Expect(ground.heights.size() == Ground::PLACES, "a height for each place");

    for (uint32_t number = 0; number < Ground::SQUARES && right; number++) {
        const Ground::Square& square = ground.squares[number];
        const CoarseSquarePlace& place = COARSE_SQUARE_PLACES[number];
        right = Expect(square.indexCount % 3 == 0 && square.skirtIndexCount % 6 == 0 && static_cast<uint64_t>(square.firstIndex) + square.indexCount + square.skirtIndexCount <= ground.indices.size() && square.lowest <= square.highest, "a square with its lists") && right;

        if (!right) {
            break;
        }

        const std::span<const uint16_t> triangles = std::span(ground.indices).subspan(square.firstIndex, square.indexCount);
        const std::span<const uint16_t> skirts = std::span(ground.indices).subspan(square.firstIndex + square.indexCount, square.skirtIndexCount);
        std::multiset<std::pair<uint16_t, uint16_t>> edges;

        for (size_t i = 0; i < triangles.size(); i++) {
            const uint16_t from = triangles[i];
            const uint16_t to = triangles[i % 3 == 2 ? i - 2 : i + 1];
            right = right && from < Ground::PLACES && ground.heights[from] >= square.lowest && ground.heights[from] <= square.highest;

            if (from >= Ground::CORNERS || to >= Ground::CORNERS) {
                continue;
            }

            const Place a = CornerPlace(from);
            const Place b = CornerPlace(to);
            const uint32_t lastRow = place.row + place.side;
            const uint32_t lastColumn = place.column + place.side;

            if ((a.row == b.row && (a.row == place.row || a.row == lastRow)) || (a.column == b.column && (a.column == place.column || a.column == lastColumn))) {
                edges.emplace(from, to);
            }
        }

        Expect(right, "the triangles of a square are its places, within its heights");

        for (size_t i = 0; i < skirts.size() && right; i += 6) {
            const uint16_t from = skirts[i + 5];
            const uint16_t to = skirts[i + 2];
            const auto isUnder = [&](uint16_t under, uint16_t corner) { return under >= Ground::PLACES && under - Ground::PLACES < ground.skirtPlaces.size() && ground.skirtPlaces[under - Ground::PLACES] == corner; };
            right = isUnder(skirts[i], from) && isUnder(skirts[i + 1], to) && skirts[i + 3] == skirts[i] && skirts[i + 4] == to;
            const auto edge = edges.find({ from, to });
            right = right && edge != edges.end();

            if (right) {
                edges.erase(edge);
            }
        }

        right = Expect(right && edges.empty(), "a skirt under every edge of a square, and nowhere else") && right;
    }

    for (const Ground::Liquid& liquid : ground.liquids) {
        right = right && static_cast<uint64_t>(liquid.firstIndex) + liquid.indexCount <= ground.liquidIndices.size() && static_cast<uint64_t>(liquid.firstVertex) + liquid.vertexCount <= ground.liquidVertices.size();

        for (uint32_t i = 0; i < liquid.indexCount && right; i++) {
            right = ground.liquidIndices[liquid.firstIndex + i] < liquid.vertexCount;
        }
    }

    const size_t cells = Ground::CELLS_PER_SIDE * Ground::CELLS_PER_SIDE;
    right = right && (ground.liquidDepths.empty() || ground.liquidDepths.size() == cells) && (ground.wetCells.empty() || ground.wetCells.size() == cells / 8);
    return Expect(right, "liquids that are whole");
}

void CheckReader() {
    ReadReport report;
    const std::vector<std::byte> file = MakeFile();
    GuardedBytes guarded(file);
    const std::unique_ptr<Ground> ground = ReadCoarseGround(guarded.All(), report);

    if (!Expect(ground && !report.reason && !report.unknownChunk && !report.unreadChunk, "the tile is read")) {
        printf("    %s\n", report.reason ? report.reason : "a chunk left aside");
        return;
    }

    CheckGround(*ground);
    Expect(ground->squares[Ground::FIRST_OF_FINEST].indexCount == 0 && ground->squares[Ground::FIRST_OF_FINEST].skirtIndexCount == 0, "a square that is all holes has nothing");
    Expect(ground->squares[84].indexCount == 16 * 16 * 12 && ground->squares[84].skirtIndexCount == 64 * 6, "a square of the finest level");
    Expect(ground->squares[0].indexCount == (16 * 16 - 4) * 6, "the whole tile");
    Expect(ground->liquids.size() == 1 && ground->liquids[0].type == 5 && ground->liquids[0].object == 42 && ground->liquids[0].indexCount == 6 && ground->liquids[0].vertexCount == 4, "the liquid");
    Expect(ground->liquidDepths.size() == 128 * 128 && ground->liquidDepths[0] == 9 && ground->liquidDepths[16367] == 9 && ground->liquidDepths[16368] == 0 && ground->liquidDepths[16383] == 15, "the first map");
    Expect(ground->wetCells.size() == 2048 && std::ranges::all_of(ground->wetCells, [](uint8_t cells) { return cells == 0xFF; }), "the second map");

    const std::pair<Wrong, const char*> WRONGS[] = {
        { { .version = true }, "another version" },
        { { .turned = true }, "a triangle that turns the wrong way" },
        { { .twice = true }, "a square twice" },
        { { .shared = true }, "shared triangles" },
        { { .outside = true }, "a triangle out of its square" },
        { { .past = true }, "a corner that is no place" },
        { { .noNumber = true }, "a height that is no number" },
        { { .liquidCorner = true }, "a corner of a liquid that is not there" },
        { { .shortMap = true }, "a map with too much" },
    };

    for (const auto& [wrong, what] : WRONGS) {
        GuardedBytes bad(MakeFile(wrong));
        Expect(!ReadCoarseGround(bad.All(), report) && report.reason, what);
    }

    Expect(!ReadCoarseGround({}, report) && report.reason, "an empty file");

    for (const bool noDepths : { false, true }) {
        for (const bool noWetCells : { false, true }) {
            GuardedBytes bytes(MakeFile({ .noDepths = noDepths, .noWetCells = noWetCells }));
            const std::unique_ptr<Ground> read = ReadCoarseGround(bytes.All(), report);
            Expect(read && !report.reason && !report.unreadChunk && read->liquidDepths.empty() == noDepths && read->wetCells.empty() == noWetCells && read->liquids.size() == 1, "a map of the liquids that is not there");
        }
    }
}

void Damage(std::span<std::byte> bytes, std::mt19937& random) {
    const uint32_t count = 1 + random() % 4;

    for (uint32_t i = 0; i < count; i++) {
        // The heads of the chunks and the short lists are where the damage does the most.
        const size_t room = random() % 2 ? bytes.size() : std::min<size_t>(bytes.size(), 64);
        const size_t at = random() % room;
        static constexpr uint32_t VALUES[] = { 0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0xFFFF, 0x7FC00000 };
        const uint32_t value = random() % 3 ? static_cast<uint32_t>(random()) : VALUES[random() % std::size(VALUES)];
        const size_t size = std::min<size_t>(1u << (random() % 3), bytes.size() - at);
        memcpy(bytes.data() + at, &value, size);
    }
}

/// Where the lists of the file begin, for damage in each of them.
std::vector<std::pair<size_t, size_t>> FindChunks(Bytes file) {
    std::vector<std::pair<size_t, size_t>> chunks;
    WalkChunks(file, [&](uint32_t, Bytes bytes) { chunks.emplace_back(static_cast<size_t>(bytes.data() - file.data()), bytes.size()); });
    return chunks;
}

void CheckDamaged(const std::vector<std::vector<std::byte>>& files, uint32_t seconds) {
    std::mt19937 random(20261226);
    uint32_t copies = 0;
    uint32_t accepted = 0;
    size_t most = 0;
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);

    while (std::chrono::steady_clock::now() < end) {
        const std::vector<std::byte>& file = files[random() % files.size()];
        Bytes part = file;

        if (random() % 4 == 0) {
            part = part.first(random() % part.size());
        }

        GuardedBytes copy(part);

        if (random() % 2) {
            Damage(copy.All(), random);
        }

        if (const auto chunks = FindChunks(file); random() % 4) {
            const auto [at, size] = chunks[random() % chunks.size()];

            if (size && at + size <= copy.All().size()) {
                Damage(copy.All().subspan(at, size), random);
            }
        }

        ReadReport report;
        const std::unique_ptr<Ground> ground = ReadCoarseGround(copy.All(), report);
        copies++;
        accepted += ground != nullptr;
        Expect(ground != nullptr || report.reason != nullptr, "a reason for each refusal");

        if (ground) {
            most = std::max(most, ground->MemorySize());

            if (!CheckGround(*ground)) {
                return;
            }
        }
    }

    printf("damaged copies: %u, %u of them read, %zu bytes at most\n", copies, accepted, most);
}

/// Which of the 64 finest squares a square covers.
FullSquares Covered(uint32_t number) {
    if (number >= Ground::FIRST_OF_FINEST) {
        return FullSquareOf(COARSE_SQUARE_PLACES[number]);
    }

    FullSquares covered = NO_FULL_SQUARE;

    for (uint32_t quarter = 1; quarter <= 4; quarter++) {
        covered |= Covered(number * 4 + quarter);
    }

    return covered;
}

/// The squares of a choice cover the tile once; what is all holes at its level is left out.
bool CoversOnce(const Ground& ground, const Choice& choice) {
    FullSquares covered = choice.full;

    for (const uint8_t number : choice.Squares()) {
        if (covered & Covered(number)) {
            return false;
        }

        covered |= Covered(number);
    }

    for (uint32_t number = 0; number < Ground::SQUARES; number++) {
        covered |= ground.squares[number].indexCount ? NO_FULL_SQUARE : Covered(number);
    }

    return covered == ALL_FULL_SQUARES;
}

void CheckChoice() {
    ReadReport report;
    const std::unique_ptr<Ground> ground = ReadCoarseGround(MakeFile(), report);

    if (!Expect(ground != nullptr, "the tile is read")) {
        return;
    }

    const DetailLevels::Values& values = DetailLevels::Defaults();
    const C3Vector corner = CornerOf(31 * 64 + 31);
    Expect(std::fabs(corner.x - Ground::TILE) < 0.01f && std::fabs(corner.y - Ground::TILE) < 0.01f && DistanceToTile(31 * 64 + 31, { 10.0f, 10.0f, 0.0f }) == 0.0f && std::fabs(DistanceToTile(31 * 64 + 31, { -30.0f, -40.0f, 0.0f }) - 50.0f) < 0.01f, "where a tile is");

    const auto viewAt = [&](float north) { return DetailLevels::View{ .eye = { corner.x + north, corner.y - Ground::TILE / 2, 60.0f } }; };
    const Choice inside = Choose(values, viewAt(-100.0f), corner, *ground, ALL_FULL_SQUARES, nullptr);
    Expect(inside.full == ALL_FULL_SQUARES && inside.count == 0, "near, all is the full ground");
    const Choice late = Choose(values, viewAt(-100.0f), corner, *ground, NO_FULL_SQUARE, nullptr);
    Expect(late.full == NO_FULL_SQUARE && late.count == 63 && std::ranges::all_of(late.Squares(), [](uint8_t number) { return number >= Ground::FIRST_OF_FINEST; }), "the finest squares stand in for a full tile that is not there, but for the hole");
    const Choice farAway = Choose(values, viewAt(7000.0f), corner, *ground, ALL_FULL_SQUARES, nullptr);
    Expect(farAway.full == NO_FULL_SQUARE && farAway.count == 1 && farAway.squares[0] == 0, "far away, all is one square");
    const Choice between = Choose(values, viewAt(400.0f), corner, *ground, ALL_FULL_SQUARES, nullptr);
    Expect(between.full != NO_FULL_SQUARE && between.full != ALL_FULL_SQUARES && between.count > 0 && CoversOnce(*ground, between), "between, both");
    const DetailLevels::View mirror = { .eye = viewAt(-100.0f).eye, .coarser = 1 };
    Expect(Choose(values, mirror, corner, *ground, ALL_FULL_SQUARES, nullptr).full == NO_FULL_SQUARE, "a coarser view takes no full ground");

    std::mt19937 random(7);
    std::uniform_real_distribution<float> place(-9000.0f, 9000.0f);
    Whole whole;
    bool covers = true;
    bool follows = true;
    bool stays = true;

    for (uint32_t i = 0; i < 20000; i++) {
        const DetailLevels::View view = { .eye = { corner.x + place(random) * (i % 3 ? 0.1f : 1.0f), corner.y + place(random) * (i % 3 ? 0.1f : 1.0f), place(random) * 0.05f }, .coarser = i % 5 ? 0u : 1u };
        const FullSquares there = (static_cast<uint64_t>(random()) << 32 | random()) | (i % 2 ? ALL_FULL_SQUARES : NO_FULL_SQUARE);
        const Choice fresh = Choose(values, view, corner, *ground, there, nullptr);
        const Choice kept = Choose(values, view, corner, *ground, there, &whole);
        const Whole before = whole;
        const Choice again = Choose(values, view, corner, *ground, there, &whole);
        covers = covers && CoversOnce(*ground, fresh) && CoversOnce(*ground, kept) && (fresh.full & ~there) == 0 && (kept.full & ~there) == 0;
        stays = stays && whole == before && again.full == kept.full && std::ranges::equal(again.Squares(), kept.Squares());

        for (const uint8_t number : fresh.Squares()) {
            // No square is coarser than its nearest place asks for.
            const CoarseSquarePlace& at = COARSE_SQUARE_PLACES[number];
            const float x = std::max({ corner.x - static_cast<float>(at.row + at.side) * Ground::CELL - view.eye.x, view.eye.x - (corner.x - static_cast<float>(at.row) * Ground::CELL), 0.0f });
            const float y = std::max({ corner.y - static_cast<float>(at.column + at.side) * Ground::CELL - view.eye.y, view.eye.y - (corner.y - static_cast<float>(at.column) * Ground::CELL), 0.0f });
            const float z = std::max({ ground->squares[number].lowest - view.eye.z, view.eye.z - ground->squares[number].highest, 0.0f });
            const uint32_t level = DetailLevels::GroundLevel(values, view, std::sqrt(x * x + y * y + z * z), 0);
            follows = follows && (level >= at.level || (at.level == 1 && !(there & Covered(number))));
        }
    }

    Expect(covers, "a choice covers its tile once");
    Expect(follows, "no level is coarser than the distance asks for");
    Expect(stays, "a view that does not move changes nothing");

    std::vector<uint32_t> tiles;
    FindTiles({ 0.0f, 0.0f, 0.0f }, 600.0f, tiles);
    Expect(tiles.size() == 12 && std::ranges::is_sorted(tiles, {}, [](uint32_t tile) { return DistanceToTile(tile, { 0.0f, 0.0f, 0.0f }); }), "the tiles around a place, the nearest first");
    FindTiles({ 0.0f, 0.0f, 0.0f }, 1e9f, tiles);
    Expect(tiles.size() == 4096, "all of the map");
    FindTiles({ NAN, 0.0f, 0.0f }, 600.0f, tiles);
    Expect(tiles.empty(), "none around no place");
}

void CheckFolder(const std::filesystem::path& folder, std::vector<std::vector<std::byte>>& samples) {
    struct Tile {
        uint32_t number;
        std::unique_ptr<Ground> ground;
    };

    std::vector<Tile> tiles;
    size_t memory = 0;
    size_t bytes = 0;
    double readSeconds = 0.0;

    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder)) {
        const std::string name = entry.path().filename().string();
        unsigned column = 0;
        unsigned row = 0;
        const size_t digits = name.find('_');

        if (!name.ends_with("_lod.adt") || digits == std::string::npos || sscanf(name.c_str() + digits, "_%u_%u_lod.adt", &column, &row) != 2) {
            continue;
        }

        std::vector<char> text(static_cast<size_t>(entry.file_size()));
        std::ifstream(entry.path(), std::ios::binary).read(text.data(), static_cast<std::streamsize>(text.size()));
        std::vector<std::byte> file(text.size());
        memcpy(file.data(), text.data(), text.size());
        ReadReport report;
        const auto start = std::chrono::steady_clock::now();
        std::unique_ptr<Ground> ground = ReadCoarseGround(file, report);
        readSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

        if (!Expect(ground && !report.unknownChunk && !report.unreadChunk, "a file of the folder is read, all of it")) {
            printf("    %s: %s\n", name.c_str(), report.reason ? report.reason : "a chunk left aside");
            continue;
        }

        CheckGround(*ground);
        memory += ground->MemorySize();
        bytes += file.size();
        tiles.push_back({ row * 64 + column, std::move(ground) });

        if (samples.size() < 12) {
            samples.push_back(std::move(file));
        }
    }

    if (!Expect(!tiles.empty(), "files in the folder")) {
        return;
    }

    printf("%zu tiles: %.1f MB of files, %.1f MB of memory, %.2f ms to read one\n", tiles.size(), static_cast<double>(bytes) / 1e6, static_cast<double>(memory) / 1e6, readSeconds * 1000.0 / static_cast<double>(tiles.size()));
    const DetailLevels::Values& values = DetailLevels::Defaults();

    // From above the middle of the tile in the middle of the list, what a whole turn shows.
    const Tile& middle = tiles[tiles.size() / 2];
    const C3Vector corner = CornerOf(middle.number);
    const DetailLevels::View view = { .eye = { corner.x - Ground::TILE / 2, corner.y - Ground::TILE / 2, middle.ground->squares[0].highest + 20.0f } };

    for (const float reach : { 1583.0f, 3000.0f, 10000.0f }) {
        uint64_t triangles = 0;
        uint64_t squares = 0;
        uint64_t full = 0;
        uint32_t within = 0;
        size_t held = 0;
        uint32_t kept = 0;
        size_t keptBytes = 0;

        // What is kept once the eye came from anywhere: a tile is dropped one tile farther than it is asked for.
        for (const Tile& tile : tiles) {
            if (DistanceToTile(tile.number, view.eye) <= reach + Ground::TILE) {
                kept++;
                keptBytes += tile.ground->MemorySize();
            }
        }

        const auto start = std::chrono::steady_clock::now();

        for (const Tile& tile : tiles) {
            if (DistanceToTile(tile.number, view.eye) > reach) {
                continue;
            }

            const Choice choice = Choose(values, view, CornerOf(tile.number), *tile.ground, ALL_FULL_SQUARES, nullptr);
            Expect(CoversOnce(*tile.ground, choice), "a choice covers its tile once");
            within++;
            held += tile.ground->MemorySize();
            squares += choice.count;
            full += static_cast<uint64_t>(std::popcount(choice.full));

            for (const uint8_t number : choice.Squares()) {
                triangles += (tile.ground->squares[number].indexCount + tile.ground->squares[number].skirtIndexCount) / 3;
            }
        }

        const double microseconds = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
        printf("within %5.0f yards: %u tiles, %.1f MB (at most %u kept, %.1f MB), %llu squares, %llu triangles with their skirts, full ground in %llu squares (%llu triangles), chosen in %.0f us\n", static_cast<double>(reach), within, static_cast<double>(held) / 1e6, kept, static_cast<double>(keptBytes) / 1e6,
            static_cast<unsigned long long>(squares), static_cast<unsigned long long>(triangles), static_cast<unsigned long long>(full), static_cast<unsigned long long>(full * 1024), microseconds);
    }
}

} // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    std::vector<std::vector<std::byte>> samples = { MakeFile(), MakeFile({ .noDepths = true }) };
    CheckReader();
    CheckChoice();

    if (argc > 1) {
        CheckFolder(argv[1], samples);
    }

    CheckDamaged(samples, argc > 2 ? static_cast<uint32_t>(strtoul(argv[2], nullptr, 10)) : 2);
    printf("%u checks, %u failed\n", s_checks, s_failed);
    return s_failed ? 1 : 0;
}
