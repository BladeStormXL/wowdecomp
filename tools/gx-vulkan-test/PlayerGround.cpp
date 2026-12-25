// The ground drawn by the programs of the player's files (PlayerGroundPrograms.h, TranslatedPrograms.h). The checks work on files made
// here, with small programs compiled when the test runs; with the folder of a player's files on the command line they look at those too.
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <numeric>
#include <set>
#include <string>
#include <windows.h>
#include <ankerl/unordered_dense.h>
#include <spirv/unified1/spirv.hpp11>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/vulkan/PlayerGroundPrograms.h"
#include "engine/graphics/device/vulkan/ProgramNeeds.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "tools/gx-vulkan-test/GroundScene.h"
#include "tools/modern-programs-test/Test.h"

using namespace GxVk;
using namespace GroundTest;

extern uint32_t s_logLines;

namespace {

namespace fs = std::filesystem;
using ModernPrograms::Stage;
using ModernProgramsTest::Bytes;

const char* const VERTEX = R"(
cbuffer Place : register(b3) { float4 toView[8]; float4 move; float4 colored; };
cbuffer Projection : register(b4) { float4 toClip[4]; };
struct Out { float4 position : SV_Position; float4 color : COLOR; float2 place : PLACE; };
Out main(float3 position : POSITION, float3 normal : NORMAL, float4 color : COLOR) {
    float4 ground = float4(position, 1);
    float4 view = float4(dot(toView[0], ground), dot(toView[1], ground), dot(toView[2], ground), 1);
    Out result;
    result.position = float4(dot(toClip[0], view), dot(toClip[1], view), dot(toClip[2], view), dot(toClip[3], view));
    result.color = colored.x != 0 ? color : 0.5;
    result.place = position.xy;
    return result;
}
)";

/// The first layer alone, and a blue of its own to tell the programs apart: NUMBER of a hundred.
const char* const PIXEL = R"(
cbuffer Layers : register(b1) { float4 before[13]; float4 pictureScale[16]; };
cbuffer Placement : register(b2) { float4 weightsScale; float4 corner; float4 shift[16]; };
Texture2D pictures[9] : register(t17);
SamplerState repeats : register(s0);
float4 main(float4 position : SV_Position, float4 color : COLOR, float2 place : PLACE) : SV_Target {
    float2 at = ((place - corner.xy) * pictureScale[0].xy + shift[0].xy).yx;
    return float4(pictures[1].Sample(repeats, at).rg * color.rg * 2, NUMBER / 100.0, 1);
}
)";

const char* const NEEDS_SAMPLES = "float4 main(float4 position : SV_Position, sample float4 color : COLOR, float2 place : PLACE) : SV_Target { return color; }";
const char* const NEEDS_WAVES = "float4 main(float4 position : SV_Position, float4 color : COLOR, float2 place : PLACE) : SV_Target { return WaveActiveSum(color); }";
const char* const NO_PLACE = "Texture2D image : register(t0, space1); float4 main() : SV_Target { return image.Load(int3(0, 0, 0)); }";

constexpr GroundMix MIXES[] = { GroundMix::Over, GroundMix::Weights, GroundMix::Heights };

/// Folder for all that is written, away from the caches of the client.
fs::path Work(const char* name) {
    return fs::temp_directory_path() / "GxVulkanTest" / name;
}

/** The files of a player who may have them, and may have them slowly. */
class Files {
    public:
    void Set(Stage stage, Bytes bytes) { this->m_files[TranslatedPrograms::FileName("terrain", stage)] = std::move(bytes); }

    const Bytes& Get(Stage stage) { return this->m_files[TranslatedPrograms::FileName("terrain", stage)]; }

    TranslatedPrograms::ReadFile Reader() {
        return [this](const std::string& name, size_t most, std::vector<std::byte>& bytes) {
            std::unique_lock lock(this->m_mutex);
            this->m_reads++;
            this->m_low |= GetThreadPriority(GetCurrentThread()) < THREAD_PRIORITY_NORMAL;
            this->m_changed.notify_all();
            this->m_changed.wait(lock, [this] { return this->m_open; });
            const auto found = this->m_files.find(name);
            bytes = found != this->m_files.end() && found->second.size() <= most ? found->second : Bytes();
            return !bytes.empty();
        };
    }

    /// Reads wait from now on, or go on.
    void Open(bool open) {
        const std::lock_guard lock(this->m_mutex);
        this->m_open = open;
        this->m_changed.notify_all();
    }

    bool WaitForRead() {
        std::unique_lock lock(this->m_mutex);
        return this->m_changed.wait_for(lock, std::chrono::seconds(10), [this] { return this->m_reads != 0; });
    }

    /// A read came from a thread that others go before.
    bool m_low = false;

    private:
    std::mutex m_mutex;
    std::condition_variable m_changed;
    std::map<std::string, Bytes> m_files;
    uint32_t m_reads = 0;
    bool m_open = true;
};

/// A file with a program at every entry the ground may choose, one after the other of those given.
Bytes MakeFile(Stage stage, const std::vector<Bytes>& programs) {
    std::set<uint32_t> chosen;

    for (GroundMix mix : MIXES) {
        for (uint32_t layers : { 4u, 8u }) {
            ModernPrograms::GroundPrograms ground;
            ModernPrograms::ChooseGroundPrograms({ layers, mix }, ground);
            chosen.insert(stage == Stage::Vertex ? ground.vertex.entry : ground.pixel.entry);
        }
    }

    std::vector<uint32_t> entries(*chosen.rbegin() + 1, ModernProgramsTest::NO_PROGRAM);
    uint32_t next = 0;

    for (uint32_t entry : chosen) {
        entries[entry] = next++ % static_cast<uint32_t>(programs.size());
    }

    return ModernProgramsTest::MakeContainer(programs, entries);
}

/** Small programs, compiled once. */
struct Made {
    Bytes vertex;
    /// One for each kind.
    std::vector<Bytes> pixels;
    Bytes needsSamples;
    Bytes needsWaves;
    Bytes noPlace;

    bool Compile() {
        const ModernProgramsTest::Compiler compiler(DXC_EXECUTABLE);
        std::string message;
        bool made = compiler.Compile(VERTEX, "vs_6_0", this->vertex, message);

        for (uint32_t i = 0; i < 6 && made; i++) {
            std::string source = PIXEL;
            source.replace(source.find("NUMBER"), 6, std::to_string(20 + i * 5) + ".0");
            made = compiler.Compile(source.c_str(), "ps_6_0", this->pixels.emplace_back(), message);
        }

        made = made && compiler.Compile(NEEDS_SAMPLES, "ps_6_0", this->needsSamples, message) && compiler.Compile(NEEDS_WAVES, "ps_6_0", this->needsWaves, message)
            && compiler.Compile(NO_PLACE, "ps_6_0", this->noPlace, message);

        if (!made) {
            printf("  %s\n", message.c_str());
        }

        return made;
    }

    void Give(Files& files) const {
        files.Set(Stage::Vertex, MakeFile(Stage::Vertex, { this->vertex }));
        files.Set(Stage::Pixel, MakeFile(Stage::Pixel, this->pixels));
    }
};

/** What happened until the ground was drawn by whoever draws it. */
struct Change {
    bool done = false;
    uint32_t frames = 0;
    /// How often a kind went to other programs than before.
    uint32_t changes = 0;
    /// Some chunk was neither drawn here nor given back, or both.
    bool lost = false;
    /// Of a call of Prepare, and the time until the end.
    double worst = 0.0;
    double milliseconds = 0.0;
};

/// Frames until all chunks are drawn, 20 seconds at most.
/// @param turns  each frame has a target of another size than the one before
Change WaitForChange(Scene& scene, const Camera& camera, std::span<const uint32_t> visible, std::span<const GroundKind> kinds, bool turns = false) {
    Change change;
    std::vector<Ground::DrawnBy> before;
    const Clock::time_point start = Clock::now();

    for (const GroundKind& kind : kinds) {
        before.push_back(scene.m_ground.WhoDraws(kind));
    }

    while (!change.done && change.milliseconds < 20000.0) {
        scene.m_width = turns ? 640 + change.frames % 2 * 640 : 0;
        const Clock::time_point frame = Clock::now();
        const std::span<const uint32_t> left = scene.Prepare(camera, visible);
        change.worst = std::max(change.worst, MillisecondsSince(frame));
        change.lost |= left.size() + scene.m_ground.Kept() != visible.size() || std::set<uint32_t>(left.begin(), left.end()).size() != left.size();
        change.done = left.empty();
        scene.Draw();
        scene.EndFrame();
        change.frames++;
        change.milliseconds = MillisecondsSince(start);

        for (size_t i = 0; i < kinds.size(); i++) {
            const Ground::DrawnBy now = scene.m_ground.WhoDraws(kinds[i]);
            change.changes += now != before[i];
            before[i] = now;
        }

        if (!change.done) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    scene.m_width = 0;
    return change;
}

bool AllDrawnBy(const Scene& scene, std::span<const GroundKind> kinds, Ground::DrawnBy who) {
    return std::all_of(kinds.begin(), kinds.end(), [&](const GroundKind& kind) { return scene.m_ground.WhoDraws(kind) == who; });
}

std::vector<GroundKind> AllKinds() {
    std::vector<GroundKind> kinds;

    for (GroundMix mix : MIXES) {
        kinds.push_back({ false, mix });
        kinds.push_back({ true, mix });
    }

    return kinds;
}

/// A chunk of each kind, side by side.
std::vector<uint32_t> MakeEachKind(Scene& scene) {
    std::vector<uint32_t> all;

    for (const GroundKind& kind : AllKinds()) {
        const uint32_t number = static_cast<uint32_t>(all.size());
        Source source(number, 300, 300 + number);
        source.mix = kind.mix;

        for (uint32_t layer = 0; layer < (kind.manyLayers ? 8u : 1u); layer++) {
            source.Add(scene.AddPicture(COLORS[layer]), 0);
        }

        scene.m_ground.ChunkMade(source.Chunk());
        all.push_back(number);
    }

    return all;
}

/// Both pictures of a view: how many pixels only one of them covers, how much brighter the second one is, and how far the colors are
/// apart beside that.
struct Difference {
    uint32_t places = 0;
    uint32_t covered = 0;
    double brightness = 1.0;
    double mean = 0.0;
    double worst = 0.0;
};

/// @param first  the first channel that counts: blue, green, red
Difference Compare(const std::vector<uint8_t>& own, const std::vector<uint8_t>& others, size_t first) {
    Difference difference;
    const auto isBackground = [](const uint8_t* pixel) { return pixel[0] == 255 && !pixel[1] && !pixel[2]; };
    double both = 0.0;
    double square = 0.0;

    for (size_t i = 0; i < own.size(); i += 4) {
        for (size_t channel = first; channel < 3 && !isBackground(&own[i]) && !isBackground(&others[i]); channel++) {
            both += static_cast<double>(own[i + channel]) * others[i + channel];
            square += static_cast<double>(own[i + channel]) * own[i + channel];
        }
    }

    difference.brightness = square > 0.0 ? both / square : 1.0;

    for (size_t i = 0; i < own.size(); i += 4) {
        const bool drawn = !isBackground(&own[i]);
        difference.covered += drawn;

        if (drawn == isBackground(&others[i])) {
            difference.places++;
        } else if (drawn) {
            for (size_t channel = first; channel < 3; channel++) {
                const double apart = std::fabs(own[i + channel] * difference.brightness - others[i + channel]);
                difference.mean += apart;
                difference.worst = std::max(difference.worst, apart);
            }
        }
    }

    difference.mean /= std::max(difference.covered, 1u) * static_cast<double>(3 - first);
    return difference;
}

/// With `WOW_VK_SHOTS` the pictures of the checks go to that folder, to look at.
void SaveShot(const std::string& name, const std::vector<uint8_t>& pixels) {
    const char* const folder = getenv("WOW_VK_SHOTS");

    if (!folder) {
        return;
    }

    std::ofstream file(std::string(folder) + "/" + name + ".ppm", std::ios::binary);
    file << "P6\n" << SIDE << " " << SIDE << "\n255\n";

    for (size_t i = 0; i < pixels.size(); i += 4) {
        for (size_t channel : { 2, 1, 0 }) {
            file.put(static_cast<char>(pixels[i + channel]));
        }
    }
}

/** A ground drawn twice, by our programs and by those of the files. */
class Twice {
    public:
    Twice(Test& test, std::shared_ptr<GroundPrograms> others) : m_scene(test), m_others(std::move(others)) {}

    void Check(const char* what, const Camera& camera, std::span<const uint32_t> visible, double apart) {
        this->m_scene.m_ground.SetPrograms(nullptr);
        bool drawn = this->m_scene.Show(camera, visible, VK_CULL_MODE_FRONT_BIT) == visible.size();
        const std::vector<uint8_t> own = this->m_scene.Pixels();
        this->m_scene.m_ground.SetPrograms(this->m_others);
        const Change change = WaitForChange(this->m_scene, camera, visible, {});
        drawn &= change.done && this->m_scene.Show(camera, visible, VK_CULL_MODE_FRONT_BIT) == visible.size() && !this->m_kinds.empty()
            && AllDrawnBy(this->m_scene, this->m_kinds, Ground::DrawnBy::Others);
        const std::vector<uint8_t> others = this->m_scene.Pixels();
        const Difference difference = Compare(own, others, this->m_firstChannel);
        printf("  %s: %u pixels covered, %u by one of the two alone, %.2f times as bright, else %.2f apart, %.0f at most\n", what, difference.covered, difference.places, difference.brightness, difference.mean, difference.worst);
        std::string name = what;
        std::replace_if(name.begin(), name.end(), [](char letter) { return letter == ' ' || letter == ',' || letter == ':'; }, '_');
        SaveShot(name + "-own", own);
        SaveShot(name + "-players", others);
        this->m_drawn &= drawn;
        this->m_places &= difference.covered && !difference.places;
        // The newer client has a light of its own.
        this->m_colors &= difference.mean <= apart && difference.brightness > 0.7 && difference.brightness < 1.4;
    }

    void Expected(const char* what) const {
        printf("  %s\n", what);
        Expect(this->m_drawn, "both programs draw all of it");
        Expect(this->m_places, "on the same pixels");
        Expect(this->m_colors, "in colors that agree");
    }

    Scene m_scene;
    /// Of the chunks that are looked at.
    std::vector<GroundKind> m_kinds;
    /// The small programs have a blue of their own.
    size_t m_firstChannel = 0;

    private:
    std::shared_ptr<GroundPrograms> m_others;
    bool m_drawn = true;
    bool m_places = true;
    bool m_colors = true;
};

std::shared_ptr<TranslatedPrograms> MakePrograms(Files& files, const std::string& cache = {}) {
    return std::make_shared<TranslatedPrograms>(files.Reader(), cache);
}

/// Low over the ground, from a side: hills stand in front of others.
Camera Slanted(uint32_t row, uint32_t column) {
    constexpr float LOW = 0.5f;
    constexpr float HIGH = 0.8660254f;
    Camera camera = Camera::Above(row, column);
    camera.up = { HIGH, 0.0f, LOW };
    camera.back = { -LOW, 0.0f, HIGH };
    camera.reach = 24.0f;
    return camera;
}

/// The first layer's place, colors, holes, hills, a moved origin and a moving layer: what the made-up programs draw too.
void CheckPlacesOf(Twice& twice, double apart, const char* what) {
    Scene& scene = twice.m_scene;
    twice.m_kinds = { { false, GroundMix::Weights } };
    Source source(0, 40, 900);
    source.Add(scene.AddNoise(5));
    source.layers[0].scale = 4.0f;
    source.holes = 1ull << (2 * 8 + 5) | 1ull << (7 * 8);
    scene.m_ground.ChunkMade(source.Chunk());
    const uint32_t one[1] = { 0 };
    Camera camera = Camera::Above(40, 900);
    camera.reach = 20.0f;
    twice.Check("holes", camera, one, apart);

    source.number = 1;
    source.column = 901;
    source.colors.assign(GROUND_HEIGHTS, CImVector(0x20, 0x7F, 0x50, 0xFF));

    for (uint32_t i = 0; i < 60; i++) {
        source.colors[i] = CImVector(0x7F, 0x30, 0x7F, 0xFF);
    }

    scene.m_ground.ChunkMade(source.Chunk());
    const uint32_t two[1] = { 1 };
    camera = Camera::Above(40, 901);
    twice.Check("vertex colors", camera, two, apart);

    source.number = 2;
    source.column = 902;
    source.colors.clear();
    source.holes = 0;
    source.layers[0].movementX = 0.125f;
    source.layers[0].movementY = -0.25f;
    scene.m_ground.ChunkMade(source.Chunk());
    const uint32_t three[1] = { 2 };
    camera = Camera::Above(40, 902);
    twice.Check("a layer that moves, at first", camera, three, apart);
    const std::vector<uint8_t> before = scene.Pixels();
    scene.m_time = 100001.0;
    twice.Check("a layer that moves, later", camera, three, apart);
    const bool moved = CountDifferent(before, scene.Pixels(), 8) > SIDE * SIDE / 2;

    HTEXTURE pictures[4];
    MakePictures(scene, pictures);
    std::vector<uint32_t> hills;
    const uint32_t origins = scene.m_ground.InUse().origins;

    for (uint32_t i = 0; i < 9; i++) {
        // Far from the chunks before: the origin moves with the camera.
        Source hill = MakeHills(10 + i, 700 + i / 3, 1000 + i % 3, i / 3, i % 3, pictures, 0.0f);
        hill.layers.resize(1);
        hill.weights.clear();
        hill.mix = GroundMix::Weights;
        scene.m_ground.ChunkMade(hill.Chunk());
        hills.push_back(10 + i);
    }

    twice.Check("hills far away", Slanted(701, 1001), hills, apart);
    twice.Expected(what);
    Expect(moved && scene.m_ground.InUse().origins == origins + 1, "a layer moved, and the origin once");
}

/// From the first frame to the last one before the others draw.
void CheckChange(Test& test, const Made& made) {
    Files files;
    made.Give(files);
    Scene scene(test);
    files.Open(false);
    const auto programs = MakePrograms(files);
    scene.m_ground.SetPrograms(MakePlayerGroundPrograms(programs));
    const std::vector<uint32_t> all = MakeEachKind(scene);
    const std::vector<GroundKind> kinds = AllKinds();
    const Camera camera = Camera::Above(300, 300);
    const uint32_t lines = s_logLines;
    scene.Prepare(camera, all);
    scene.EndFrame();
    bool waits = files.WaitForRead();

    for (uint32_t i = 0; i < 20; i++) {
        waits &= scene.Prepare(camera, all).size() == all.size() && AllDrawnBy(scene, kinds, Ground::DrawnBy::Nobody);
        scene.EndFrame();
    }

    Expect(waits, "while the programs are on their way every chunk is given back, and nobody has them");
    files.Open(true);
    const Change change = WaitForChange(scene, camera, all, kinds);
    Expect(change.done && !change.lost && change.changes == kinds.size() && AllDrawnBy(scene, kinds, Ground::DrawnBy::Others),
        "then each kind goes to them, once, and no chunk is ever in neither way of drawing");
    bool right = true;

    for (uint32_t i = 0; i < all.size(); i++) {
        scene.Show(Camera::Above(300, 300 + i), all);
        const uint8_t* const pixel = test.Pixel(MIDDLE, MIDDLE);
        // Few layers, then many, for each mix; the file has them in the order of their entries.
        const int32_t blue = pixel[0];
        right &= scene.Shows(MIDDLE, MIDDLE, { COLORS[0].red, COLORS[0].green, blue }) && blue >= 50 && blue <= 115;
    }

    Expect(right && programs->GetCounts().translated == 7 && s_logLines == lines, "they draw what they are for, each was translated once, and the log has nothing of it");

    // Reflections are not theirs.
    Source mirror(20, 300, 310);
    mirror.Add(scene.AddPicture(COLORS[1]));
    mirror.layers[0].reflects = true;
    scene.m_ground.ChunkMade(mirror.Chunk());
    Expect(scene.Show(Camera::Above(300, 310), { 20 }) == 1 && scene.Shows(MIDDLE, MIDDLE, COLORS[1]) && scene.m_ground.WhoDraws({ false, GroundMix::Weights, true }) == Ground::DrawnBy::Own,
        "a kind they have no program for is drawn by ours");

    // Nor are overbright layers, where they have to show.
    Source bright(21, 300, 311);
    bright.Add(scene.AddPicture(COLORS[1]));
    bright.layers[0].overbright = true;
    bright.showsOverbright = true;
    scene.m_ground.ChunkMade(bright.Chunk());
    Expect(scene.Show(Camera::Above(300, 311), { 21 }) == 1 && scene.m_ground.WhoDraws({ false, GroundMix::Weights, false, true }) == Ground::DrawnBy::Own && scene.m_ground.WhoDraws({ false, GroundMix::Weights }) == Ground::DrawnBy::Others,
        "and so is a chunk whose overbright layer has to show, which leaves the others to them");

    // Ours alone, and back: as the tools do it.
    scene.m_ground.SetPrograms(nullptr);
    const bool forced = scene.Show(camera, all) == all.size() && AllDrawnBy(scene, kinds, Ground::DrawnBy::Own) && scene.Shows(MIDDLE, MIDDLE, COLORS[0]);
    scene.m_ground.SetPrograms(MakePlayerGroundPrograms(programs));
    const Change back = WaitForChange(scene, camera, all, kinds);
    Expect(forced && back.done && !back.lost && AllDrawnBy(scene, kinds, Ground::DrawnBy::Others) && programs->GetCounts().translated == 7,
        "ours can be asked for alone, and the others come back without a translation");
}

#ifdef WOWDECOMP_DEBUG_FEATURES
/// The driver refuses the pipelines of the second view of each submission alone, which has a target of another format.
void CheckRefusedLater(Test& test, const Made& made) {
    constexpr VkFormat OTHER = VK_FORMAT_R16G16B16A16_SFLOAT;
    Files files;
    made.Give(files);
    Scene scene(test);
    const std::vector<GroundKind> kinds = AllKinds();
    const Camera camera = Camera::Above(300, 300);
    const uint32_t lines = s_logLines;
    _putenv_s("WOW_VK_REFUSE_GROUND", std::to_string(OTHER).c_str());
    scene.m_ground.SetPrograms(MakePlayerGroundPrograms(MakePrograms(files)));
    const std::vector<uint32_t> all = MakeEachKind(scene);
    const Clock::time_point start = Clock::now();
    bool lost = false;
    bool wereTheirs = false;
    bool changedWithin = false;
    bool done = false;

    while (!done && MillisecondsSince(start) < 20000.0) {
        const auto prepare = [&](VkFormat format) {
            scene.m_format = format;
            const std::span<const uint32_t> left = scene.Prepare(camera, all);
            lost |= left.size() + scene.m_ground.Kept() != all.size();
            return left.empty();
        };
        const bool first = prepare(VK_FORMAT_UNDEFINED);
        const bool theirs = AllDrawnBy(scene, kinds, Ground::DrawnBy::Others);
        wereTheirs |= theirs;
        scene.Draw();
        const bool second = prepare(OTHER);
        changedWithin |= theirs && !AllDrawnBy(scene, kinds, Ground::DrawnBy::Others);
        done = first && second && AllDrawnBy(scene, kinds, Ground::DrawnBy::Own);
        scene.EndFrame();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    scene.m_format = VK_FORMAT_UNDEFINED;
    _putenv_s("WOW_VK_REFUSE_GROUND", "");
    Expect(done && wereTheirs && !lost && !changedWithin && scene.Show(camera, all) == all.size() && scene.Shows(MIDDLE, MIDDLE, COLORS[0]) && s_logLines == lines,
        "a refusal only a second view meets gives the kinds to ours, in the next submission");
}

/// The driver refuses their pipelines, and the map draws one mix alone, as those of the stock files do.
void CheckRefusedForStock(Test& test, const Made& made) {
    Files files;
    made.Give(files);
    Scene scene(test);
    const Camera camera = Camera::Above(300, 300);
    _putenv_s("WOW_VK_REFUSE_GROUND", "all");
    scene.m_ground.SetPrograms(MakePlayerGroundPrograms(MakePrograms(files)));
    Source source(0, 300, 300);
    source.mix = GroundMix::Over;
    source.Add(scene.AddPicture(COLORS[0]), 0);
    scene.m_ground.ChunkMade(source.Chunk());
    const uint32_t chunk[] = { 0 };
    const Clock::time_point start = Clock::now();
    bool hadThem = false;

    while (scene.m_ground.HasOthersForStock() && MillisecondsSince(start) < 20000.0) {
        scene.Prepare(camera, chunk);
        hadThem |= scene.m_ground.WhoDraws({ false, GroundMix::Over }) == Ground::DrawnBy::Others;
        scene.EndFrame();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    _putenv_s("WOW_VK_REFUSE_GROUND", "");
    Expect(hadThem && !scene.m_ground.HasOthersForStock() && scene.m_ground.WhoDraws({ false, GroundMix::Weights }) == Ground::DrawnBy::Others,
        "a refusal of the one mix a stock map draws tells that its ground has no programs, though the other mix still has some");
}

/// The driver has no memory for pipelines, then it has.
void CheckNoMemory(Test& test, const Made& made) {
    Files files;
    made.Give(files);
    Scene scene(test);
    const std::vector<GroundKind> kinds = AllKinds();
    const Camera camera = Camera::Above(300, 300);
    _putenv_s("WOW_VK_NO_MEMORY", "whole");
    scene.m_ground.SetPrograms(MakePlayerGroundPrograms(MakePrograms(files)));
    const std::vector<uint32_t> all = MakeEachKind(scene);
    bool waits = true;

    for (uint32_t i = 0; i < 150; i++) {
        waits &= scene.Prepare(camera, all).size() == all.size() && std::none_of(kinds.begin(), kinds.end(), [&scene](const GroundKind& kind) { return scene.m_ground.WhoDraws(kind) == Ground::DrawnBy::Own; });
        scene.EndFrame();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    _putenv_s("WOW_VK_NO_MEMORY", "");
    const Change change = WaitForChange(scene, camera, all, kinds);
    Expect(waits && change.done && !change.lost && AllDrawnBy(scene, kinds, Ground::DrawnBy::Others), "a driver without memory for their pipelines is asked again, and does not refuse them");
}
#endif

/// Everything a player's disk may hold instead.
void CheckRefused(Test& test, const Made& made) {
    struct Case {
        const char* what;
        std::function<void(Files&)> make;
        /// There is something to say of the files, for a test.
        bool reason;
    };

    const Bytes vertices = MakeFile(Stage::Vertex, { made.vertex });
    const Bytes pixels = MakeFile(Stage::Pixel, made.pixels);

    const auto damage = [](Bytes bytes, size_t at) {
        bytes[at] ^= std::byte(0x40);
        return bytes;
    };

    // The stream every program is cut from starts there.
    uint32_t streamAt = 0;
    memcpy(&streamAt, &pixels[28], sizeof(streamAt));

    // Damage behind the digest, which only a look at all the bytes finds.
    Bytes damaged = made.pixels[0];
    damaged[damaged.size() / 2] ^= std::byte(1);
    const std::vector<Case> cases = {
        { "no file", [](Files&) {}, true },
        { "only one of the two files", [&](Files& files) { files.Set(Stage::Vertex, vertices); }, true },
        { "a file cut in its middle",
            [&](Files& files) {
                files.Set(Stage::Vertex, vertices);
                files.Set(Stage::Pixel, { pixels.begin(), pixels.begin() + static_cast<ptrdiff_t>(pixels.size() / 2) });
            },
            true },
        { "a file with a wrong start",
            [&](Files& files) {
                files.Set(Stage::Vertex, damage(vertices, 1));
                files.Set(Stage::Pixel, pixels);
            },
            true },
        { "a file with a damaged stream",
            [&](Files& files) {
                files.Set(Stage::Vertex, vertices);
                files.Set(Stage::Pixel, damage(pixels, streamAt + 20));
            },
            true },
        { "a damaged program",
            [&](Files& files) {
                files.Set(Stage::Vertex, vertices);
                files.Set(Stage::Pixel, MakeFile(Stage::Pixel, { damaged }));
            },
            true },
        { "a program that is not one", [&](Files& files) {
                files.Set(Stage::Vertex, vertices);
                files.Set(Stage::Pixel, ModernProgramsTest::Noise(5000, 3));
            },
            true },
        { "a program of the other stage",
            [&](Files& files) {
                files.Set(Stage::Vertex, vertices);
                files.Set(Stage::Pixel, MakeFile(Stage::Pixel, { made.vertex }));
            },
            true },
        { "a program that reads what we have no place for",
            [&](Files& files) {
                files.Set(Stage::Vertex, vertices);
                files.Set(Stage::Pixel, MakeFile(Stage::Pixel, { made.noPlace }));
            },
            true },
        { "a program that needs what our device does not ask for",
            [&](Files& files) {
                files.Set(Stage::Vertex, vertices);
                files.Set(Stage::Pixel, MakeFile(Stage::Pixel, { made.needsWaves }));
            },
            false },
    };

    const std::vector<GroundKind> kinds = AllKinds();
    const Camera camera = Camera::Above(300, 300);
    bool right = true;
    bool reasons = true;
    bool silent = true;

    for (const Case& given : cases) {
        Files files;
        given.make(files);
        const auto programs = MakePrograms(files);
        Scene scene(test);
        const uint32_t lines = s_logLines;
        scene.m_ground.SetPrograms(MakePlayerGroundPrograms(programs));
        const std::vector<uint32_t> all = MakeEachKind(scene);
        const Change change = WaitForChange(scene, camera, all, kinds);
        const bool drawn = change.done && !change.lost && change.changes == kinds.size() && AllDrawnBy(scene, kinds, Ground::DrawnBy::Own) && scene.Show(camera, all) == all.size()
            && scene.Shows(MIDDLE, MIDDLE, COLORS[0]);
        printf("  %s: %u frames, %.1f ms, %u changes, %s\n", given.what, change.frames, change.milliseconds, change.changes, programs->LastReason().c_str());
        right &= drawn;
        reasons &= programs->LastReason().empty() != given.reason;
        silent &= s_logLines == lines;
    }

    Expect(right, "without files that are right our own programs draw every kind");
    Expect(reasons, "a test can ask why");
    Expect(silent, "and the log says nothing of it");

#ifdef WOWDECOMP_DEBUG_FEATURES
    Files files;
    made.Give(files);
    Scene scene(test);
    const uint32_t lines = s_logLines;
    _putenv_s("WOW_VK_REFUSE_GROUND", "all");
    scene.m_ground.SetPrograms(MakePlayerGroundPrograms(MakePrograms(files)));
    const std::vector<uint32_t> all = MakeEachKind(scene);
    const Change change = WaitForChange(scene, camera, all, kinds);
    _putenv_s("WOW_VK_REFUSE_GROUND", "");
    Expect(change.done && !change.lost && AllDrawnBy(scene, kinds, Ground::DrawnBy::Own) && scene.Show(camera, all) == all.size() && scene.Shows(MIDDLE, MIDDLE, COLORS[0]) && s_logLines == lines,
        "nor when the driver refuses their pipelines");
    CheckRefusedLater(test, made);
    CheckRefusedForStock(test, made);
    CheckNoMemory(test, made);
#endif
}

std::vector<uint32_t> TranslateHere(const Bytes& program) {
    ModernPrograms::Translation translation;
    ModernPrograms::Translate(program, {}, translation, nullptr);
    return translation.spirv;
}

/// What a card must have is read from the program.
void CheckNeeds(const Made& made) {
    Features all = {};
    all.dynamicImageIndexing = true;
    Features noIndexing = all;
    noIndexing.dynamicImageIndexing = false;
    const std::vector<uint32_t> samples = TranslateHere(made.needsSamples);
    const std::vector<uint32_t> waves = TranslateHere(made.needsWaves);
    const std::vector<uint32_t> plain = TranslateHere(made.pixels[0]);
    const auto with = [](spv::Capability capability) {
        return std::vector<uint32_t>{ spv::MagicNumber, 0x10600, 0, 1, 0, 2u << 16 | static_cast<uint32_t>(spv::Op::OpCapability), static_cast<uint32_t>(capability) };
    };
    Expect(!samples.empty() && HasNeeds(all, samples) && HasNeeds(all, plain) && HasNeeds(all, with(spv::Capability::InterpolationFunction)),
        "every device has what a program needs that runs for each sample, or takes its values between the vertices where it wants");
    const std::vector<uint32_t> indexing = with(spv::Capability::SampledImageArrayDynamicIndexing);
    Expect(HasNeeds(all, indexing) && !HasNeeds(noIndexing, indexing) && HasNeeds(noIndexing, samples), "one that chooses its pictures needs a card that lets it");
    Expect(!waves.empty() && !HasNeeds(all, waves) && !HasNeeds(all, {}), "one that needs what no device of ours asks for is never made");
}

std::vector<fs::path> CacheFiles(const fs::path& folder) {
    std::vector<fs::path> files;
    std::error_code error;

    for (const fs::directory_entry& entry : fs::directory_iterator(folder, error)) {
        files.push_back(entry.path());
    }

    std::sort(files.begin(), files.end());
    return files;
}

/// Asks for all programs of the ground. @return false when one was refused
bool FindAll(TranslatedPrograms& programs, std::vector<std::vector<uint32_t>>& words) {
    std::vector<ModernPrograms::GroundProgram> asked;

    for (const GroundKind& kind : AllKinds()) {
        ModernPrograms::GroundPrograms chosen;
        ModernPrograms::ChooseGroundPrograms({ kind.manyLayers ? 8u : 4u, kind.mix }, chosen);
        asked.push_back(chosen.pixel);
        asked.push_back(chosen.vertex);
        programs.Find(chosen.vertex);
        programs.Find(chosen.pixel);
    }

    words.clear();
    const Clock::time_point start = Clock::now();

    for (const ModernPrograms::GroundProgram& program : asked) {
        std::optional<std::span<const uint32_t>> found = programs.Find(program);

        while (!found && MillisecondsSince(start) < 20000.0) {
            std::this_thread::sleep_for(std::chrono::microseconds(100));
            found = programs.Find(program);
        }

        words.emplace_back(found ? std::vector<uint32_t>(found->begin(), found->end()) : std::vector<uint32_t>());
    }

    return std::none_of(words.begin(), words.end(), [](const std::vector<uint32_t>& module) { return module.empty(); });
}

/// The header of a file of an older translation, right in every way but its version.
void MakeOlder(Bytes& file) {
    constexpr size_t VERSION_AT = 40;
    constexpr size_t HASH_AT = 56;
    constexpr size_t HEADER = 64;
    uint32_t version = 0;
    memcpy(&version, &file[VERSION_AT], sizeof(version));
    version--;
    memcpy(&file[VERSION_AT], &version, sizeof(version));
    namespace hashing = ankerl::unordered_dense::detail;
    const uint64_t parts[2] = { hashing::hash_bytes(file.data(), HASH_AT), hashing::hash_bytes(file.data() + HEADER, file.size() - HEADER) };
    const uint64_t hash = hashing::hash_bytes(parts, sizeof(parts));
    memcpy(&file[HASH_AT], &hash, sizeof(hash));
}

void Save(const fs::path& path, const Bytes& bytes) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    std::transform(bytes.begin(), bytes.end(), std::ostreambuf_iterator<char>(file), [](std::byte byte) { return static_cast<char>(byte); });
}

void CheckCache(const Made& made) {
    const fs::path folder = Work("programs") / "of" / "the ground";
    fs::remove_all(Work("programs"));
    Files files;
    made.Give(files);
    std::vector<std::vector<uint32_t>> cold;
    std::vector<std::vector<uint32_t>> words;

    // Runs all of it once more, and says what was taken from the disk and what was made.
    const auto run = [&](std::vector<std::vector<uint32_t>>& into) {
        const auto programs = MakePrograms(files, folder.string());
        FindAll(*programs, into);
        return programs->GetCounts();
    };

    TranslatedPrograms::Counts counts = run(cold);
    const std::vector<fs::path> kept = CacheFiles(folder);
    Expect(counts.translated == 7 && counts.written == 7 && !counts.fromCache && kept.size() == 7, "each translation is kept on the disk, in folders made for it");
    counts = run(words);
    Expect(counts.fromCache == 7 && !counts.translated && !counts.written && words == cold, "the next start takes them from there, word for word");

    struct Damage {
        const char* what;
        std::function<void(Bytes&)> make;
    };

    const Damage damages[] = {
        { "cut in its middle", [](Bytes& file) { file.resize(file.size() / 2); } },
        { "cut in its header", [](Bytes& file) { file.resize(20); } },
        { "empty", [](Bytes& file) { file.clear(); } },
        { "with a changed word", [](Bytes& file) { file[file.size() / 2] ^= std::byte(4); } },
        { "with a changed hash", [](Bytes& file) { file[60] ^= std::byte(4); } },
        { "that says it is larger than anything", [](Bytes& file) { memset(&file[44], 0xFF, 4); } },
        { "with something behind its end", [](Bytes& file) { file.resize(file.size() + 4); } },
        { "of an older translation", MakeOlder },
    };

    bool right = true;

    for (const Damage& damage : damages) {
        const Bytes before = ModernProgramsTest::ReadFile(kept[2]);
        Bytes file = before;
        damage.make(file);
        Save(kept[2], file);
        counts = run(words);
        const bool again = counts.translated == 1 && counts.written == 1 && counts.fromCache == 6 && words == cold && ModernProgramsTest::ReadFile(kept[2]) == before && CacheFiles(folder) == kept;
        printf("  a file %s: %s\n", damage.what, again ? "made again" : "NOT made again");
        right &= again;
    }

    Expect(right, "a file of the cache that is not right in every way is made again, in its place");

    // The file of another program under the name of this one.
    fs::copy_file(kept[1], kept[2], fs::copy_options::overwrite_existing);
    counts = run(words);
    Expect(counts.translated == 1 && words == cold, "so is one that is of another program");

    // Another one has it open, and lets nobody write to it: the cache is no reason to go without.
    fs::remove_all(folder);
    Save(folder, {});
    counts = run(words);
    Expect(counts.translated == 7 && !counts.written && words == cold, "a disk that takes nothing changes nothing");
    fs::remove_all(Work("programs"));
}

/// This program once more. @return null when it does not start
HANDLE StartSelf(const char* what, const fs::path& files, const fs::path& cache) {
    char self[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, self, sizeof(self));
    std::string command = "\"" + std::string(self) + "\" " + what + " \"" + files.string() + "\" \"" + cache.string() + "\"";
    STARTUPINFOA start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};

    if (!CreateProcessA(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &process)) {
        return nullptr;
    }

    CloseHandle(process.hThread);
    return process.hProcess;
}

/// Two clients that start at once, again and again.
void CheckTwoClients(const Made& made) {
    constexpr uint32_t ROUNDS = 12;
    constexpr uint32_t CLIENTS = 3;
    const fs::path folder = Work("two");
    fs::remove_all(folder);
    fs::create_directories(folder / "files");
    Save(folder / "files" / "vertex", MakeFile(Stage::Vertex, { made.vertex }));
    Save(folder / "files" / "pixel", MakeFile(Stage::Pixel, made.pixels));
    std::vector<std::vector<uint32_t>> right;
    uint32_t failed = 0;
    uint32_t wrong = 0;
    uint32_t left = 0;
    uint32_t missing = 0;

    for (uint32_t round = 0; round < ROUNDS; round++) {
        const fs::path cache = folder / "cache";

        // Without a cache, or with one a file of which is damaged.
        if (round % 2 == 0) {
            fs::remove_all(cache);
        } else {
            for (const fs::path& path : CacheFiles(cache)) {
                fs::resize_file(path, 100);
            }
        }

        HANDLE clients[CLIENTS] = {};

        for (HANDLE& client : clients) {
            client = StartSelf("-translate", folder / "files", cache);
        }

        for (HANDLE client : clients) {
            DWORD code = 1;

            if (client && WaitForSingleObject(client, 20000) != WAIT_OBJECT_0) {
                TerminateProcess(client, 1);
            }

            failed += !client || !GetExitCodeProcess(client, &code) || code != 0;

            if (client) {
                CloseHandle(client);
            }
        }

        // Two that write the same file may both give up: the next start makes it, and never takes a wrong one.
        Files files;
        made.Give(files);

        for (uint32_t start = 0; start < 2; start++) {
            const auto programs = MakePrograms(files, cache.string());
            std::vector<std::vector<uint32_t>> words;
            wrong += !FindAll(*programs, words) || (!right.empty() && words != right);
            right = words;
            missing += start == 0 ? programs->GetCounts().translated : 0;
            wrong += start == 1 && programs->GetCounts().fromCache != 7;
        }

        left += CacheFiles(cache).size() != 7;
    }

    printf("  %u clients: %u failed, %u starts after them wrong, %u caches with something else in them, %u programs to make again\n", ROUNDS * CLIENTS, failed, wrong, left, missing);
    Expect(!failed && !wrong && !left, "clients that start at the same time each have their programs, and leave a cache that is right");
    fs::remove_all(folder);
}

/// Changes the third word of the marker of a program, or of an older translator: it has the mark, the version, and whether it ended.
void ChangeMarker(const fs::path& marker, size_t word, uint32_t value) {
    Bytes bytes = ModernProgramsTest::ReadFile(marker);
    memcpy(&bytes[word * sizeof(value)], &value, sizeof(value));
    Save(marker, bytes);
}

/// A translator that ends the client, that never comes back, or that finds no memory.
void CheckBadTranslator(const Made& made) {
    const fs::path folder = Work("bad");
    const fs::path cache = folder / "cache";
    fs::remove_all(folder);
    fs::create_directories(folder / "files");
    Save(folder / "files" / "vertex", MakeFile(Stage::Vertex, { made.vertex }));
    Save(folder / "files" / "pixel", MakeFile(Stage::Pixel, made.pixels));
    Files files;
    made.Give(files);
    std::vector<std::vector<uint32_t>> words;

    const auto run = [&] {
        const auto programs = MakePrograms(files, cache.string());
        FindAll(*programs, words);
        return programs->GetCounts();
    };

    DWORD code = 0;
    const HANDLE client = StartSelf("-die", folder / "files", cache);
    const bool died = client && WaitForSingleObject(client, 20000) == WAIT_OBJECT_0 && GetExitCodeProcess(client, &code) && code == 7;

    if (client) {
        CloseHandle(client);
    }

    const std::vector<fs::path> left = CacheFiles(cache);
    Expect(died && left.size() == 1 && left[0].extension() == ".now", "a translator that ends the client leaves a file that says which program it was at");

    if (left.size() != 1) {
        return;
    }

    TranslatedPrograms::Counts counts = run();
    const bool once = counts.refused == 1 && counts.translated == 6 && std::count_if(words.begin(), words.end(), [](const std::vector<uint32_t>& module) { return module.empty(); }) >= 1;
    counts = run();
    Expect(once && counts.refused == 1 && counts.fromCache == 6, "that program is left alone at the next starts, the others are not");

    // What says nothing of this translator, or of a client that crashed.
    const Bytes marker = ModernProgramsTest::ReadFile(left[0]);
    ChangeMarker(left[0], 1, 0);
    counts = run();
    bool again = counts.translated == 1 && !counts.refused && !fs::exists(left[0]);
    const fs::path translation = fs::path(left[0]).replace_extension();
    fs::remove(translation);
    Save(left[0], marker);
    ChangeMarker(left[0], 2, 1);
    counts = run();
    again &= counts.translated == 1 && !counts.refused && !fs::exists(left[0]);
    fs::remove(translation);
    Save(left[0], Bytes(marker.begin(), marker.begin() + 5));
    counts = run();
    again &= counts.translated == 1 && !counts.refused && !fs::exists(left[0]);
    Expect(again, "not what an older translator left, nor what ended and could not be deleted, nor a file cut short");

    fs::remove(translation);
    Save(left[0], marker);
    const HANDLE other = CreateFileA(left[0].string().c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    counts = run();
    CloseHandle(other);
    Expect(counts.translated == 1 && !counts.refused, "nor what another client is at");
    fs::remove_all(folder);

    // There is no memory for one of the programs the first time.
    uint32_t calls = 0;
    {
        TranslatedPrograms programs(files.Reader(), cache.string(), [&calls](std::span<const std::byte> program, ModernPrograms::Translation& translation, std::string* reason) {
            if (calls++ == 2) {
                throw std::bad_alloc();
            }

            return ModernPrograms::Translate(program, {}, translation, reason);
        });
        FindAll(programs, words);
        counts = programs.GetCounts();
    }
    Expect(counts.refused == 0 && counts.translated == 7 && CacheFiles(cache).size() == 7, "a translation that finds no memory is made a little later, and is not refused");
    fs::remove_all(folder);

    // One that does not come back: the end leaves it alone.
    struct Gate {
        std::mutex mutex;
        std::condition_variable changed;
        bool begun = false;
        bool open = false;
    };

    // At once, or once the ground has gone on without them.
    for (const bool waits : { false, true }) {
        const auto gate = std::make_shared<Gate>();
        auto stuck = std::make_unique<TranslatedPrograms>(files.Reader(), cache.string(), [gate](std::span<const std::byte>, ModernPrograms::Translation&, std::string*) {
            std::unique_lock lock(gate->mutex);
            gate->begun = true;
            gate->changed.notify_all();
            gate->changed.wait(lock, [&gate] { return gate->open; });
            return false;
        });
        ModernPrograms::GroundPrograms chosen;
        ModernPrograms::ChooseGroundPrograms({ 4u, GroundMix::Over }, chosen);
        stuck->Find(chosen.vertex);
        stuck->Find(chosen.pixel);

        {
            std::unique_lock lock(gate->mutex);
            gate->changed.wait_for(lock, std::chrono::seconds(10), [&gate] { return gate->begun; });
        }

        Clock::time_point start = Clock::now();

        if (waits) {
            while (!stuck->Find(chosen.pixel) && MillisecondsSince(start) < 10000.0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }

            const double answered = MillisecondsSince(start);
            const std::optional<std::span<const uint32_t>> vertex = stuck->Find(chosen.vertex);
            Expect(answered > 4000.0 && answered < 6000.0 && vertex && vertex->empty(), "whoever waits for a translation that does not end is told that there is none after five seconds");
            start = Clock::now();
        }

        stuck.reset();
        const double waited = MillisecondsSince(start);
        printf("  the end waited %.0f ms for a translation that does not end\n", waited);
        const bool marked = CacheFiles(cache).size() == 1;

        {
            const std::lock_guard lock(gate->mutex);
            gate->open = true;
        }

        gate->changed.notify_all();

        // The thread left behind takes its file away once it does come back.
        for (uint32_t i = 0; i < 1000 && !CacheFiles(cache).empty(); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }

        Expect(marked && CacheFiles(cache).empty() && waited < (waits ? 200.0 : 2500.0), "the end of the client waits two seconds for it at most, and it leaves its mark");
    }

    fs::remove_all(folder);
}

/// Translations nobody uses any more.
void CheckOldFiles(const Made& made) {
    using std::chrono::hours;
    const fs::path cache = Work("old");
    fs::remove_all(cache);
    Files files;
    made.Give(files);
    std::vector<std::vector<uint32_t>> words;
    const auto run = [&] { return FindAll(*MakePrograms(files, cache.string()), words); };
    bool right = run();
    const std::vector<fs::path> kept = CacheFiles(cache);
    const auto now = fs::file_time_type::clock::now();
    const auto age = [&now](const fs::path& path) { return std::chrono::duration_cast<hours>(now - fs::last_write_time(path)).count(); };
    const fs::path unused = cache / "0-1-2.spv";
    const fs::path temporary = cache / "0-1-2.spv.tmp";
    const fs::path young = cache / "3-1-2.spv";

    for (const fs::path& path : { unused, temporary, young }) {
        Save(path, Bytes(10));
        fs::last_write_time(path, now - hours(24 * (path == young ? 100 : 200)));
    }

    // Used, but not for months; used some days ago.
    fs::last_write_time(kept[0], now - hours(24 * 200));
    fs::last_write_time(kept[1], now - hours(24 * 3));
    right &= run();
    const bool marked = age(kept[0]) < 1 && age(kept[1]) >= 71 && fs::exists(unused);
    // One is made again, so this run writes.
    fs::remove(kept[2]);
    right &= run();
    Expect(right && marked && !fs::exists(unused) && !fs::exists(temporary) && fs::exists(young) && CacheFiles(cache).size() == kept.size() + 1,
        "a run that writes a translation deletes those of half a year ago; a use marks a file once a week");
    fs::remove_all(cache);
}

/// What the device reads of a program before the driver does, on modules that are not whole.
void CheckInputs(const Made& made) {
    const std::vector<uint32_t> right = TranslateHere(made.vertex);
    uint32_t integers[2] = {};
    const uint32_t inputs = VertexInputs(right.data(), right.size(), "main", integers);
    uint32_t state = 7;
    const auto next = [&state] { return state = state * 1664525u + 1013904223u; };

    for (uint32_t i = 0; i < 20000; i++) {
        std::vector<uint32_t> words = right;

        for (uint32_t changes = 1 + next() % 4; changes; changes--) {
            const uint32_t value = next() >> 7;
            words[3 + (next() >> 8) % (words.size() - 3)] = value % 3 ? value % 200 : value * 97;
        }

        // At its end stands what can be read no further.
        words.resize(5 + (next() >> 8) % (words.size() - 4));
        words.shrink_to_fit();
        VertexInputs(words.data(), words.size(), "main", integers);
    }

    std::vector<uint32_t> large = right;
    large[3] = UINT32_MAX;
    // A name without an end, and an instruction without operands, at the end of the module.
    const std::vector<uint32_t> nameless = { spv::MagicNumber, 0x10600, 0, 10, 0, 4u << 16 | static_cast<uint32_t>(spv::Op::OpEntryPoint), 0, 1, 0x6E69616D };
    const std::vector<uint32_t> bare = { spv::MagicNumber, 0x10600, 0, 10, 0, 1u << 16 | static_cast<uint32_t>(spv::Op::OpTypeInt) };
    // A vector of itself.
    const std::vector<uint32_t> circle = { spv::MagicNumber, 0x10600, 0, 10, 0, 6u << 16 | static_cast<uint32_t>(spv::Op::OpEntryPoint), 0, 1, 0x6E69616D, 0, 3,
        4u << 16 | static_cast<uint32_t>(spv::Op::OpDecorate), 3, static_cast<uint32_t>(spv::Decoration::Location), 1, 4u << 16 | static_cast<uint32_t>(spv::Op::OpTypeVector), 2, 2, 4,
        4u << 16 | static_cast<uint32_t>(spv::Op::OpVariable), 2, 3, static_cast<uint32_t>(spv::StorageClass::Input) };
    Expect(inputs == 7 && !VertexInputs(large.data(), large.size(), "main", integers) && !VertexInputs(nameless.data(), nameless.size(), "main", integers)
            && !VertexInputs(bare.data(), bare.size(), "main", integers) && VertexInputs(circle.data(), circle.size(), "main", integers) == 2,
        "the inputs of a program are found, and a damaged one is read no further than it goes");
}

/// A card without something the programs need.
bool CheckPoorCard(Test& test, Files& files) {
    const auto programs = MakePrograms(files);
    const uint32_t lines = s_logLines;
    const std::vector<GroundKind> kinds = AllKinds();
    const Camera camera = Camera::Above(300, 300);
    Scene scene(test);
    scene.m_ground.SetPrograms(MakePlayerGroundPrograms(programs));
    const std::vector<uint32_t> all = MakeEachKind(scene);
    const Change change = WaitForChange(scene, camera, all, kinds);
    return change.done && !change.lost && AllDrawnBy(scene, kinds, Ground::DrawnBy::Own) && scene.Show(camera, all) == all.size() && scene.Shows(MIDDLE, MIDDLE, COLORS[0])
        && programs->GetCounts().refused == 0 && s_logLines == lines;
}

/// The device goes, the ground is cleared and the client ends while a program is on its way.
void CheckLeaving(Test& test, const Made& made) {
    const Camera camera = Camera::Above(300, 300);
    const std::vector<GroundKind> kinds = AllKinds();

    {
        Files files;
        made.Give(files);
        files.Open(false);
        const auto programs = MakePrograms(files);
        Scene scene(test);
        scene.m_ground.SetPrograms(MakePlayerGroundPrograms(programs));
        std::vector<uint32_t> all = MakeEachKind(scene);
        scene.Prepare(camera, all);
        scene.EndFrame();
        bool right = files.WaitForRead();
        scene.m_ground.Clear();
        right &= !scene.m_ground.InUse().places;
        all = MakeEachKind(scene);
        scene.EndFrame();
        const Clock::time_point start = Clock::now();
        scene.m_ground.Destroy();
        scene.MakeGround();
        const double waited = MillisecondsSince(start);
        all = MakeEachKind(scene);
        right &= scene.Prepare(camera, all).size() == all.size();
        scene.EndFrame();
        files.Open(true);
        const Change change = WaitForChange(scene, camera, all, kinds);
        Expect(right && change.done && !change.lost && AllDrawnBy(scene, kinds, Ground::DrawnBy::Others) && programs->GetCounts().translated == 7,
            "a ground that is cleared, then loses its device, has the programs that were on their way");
        // And once more with all of them there.
        scene.m_ground.Destroy();
        scene.MakeGround();
        all = MakeEachKind(scene);
        const Change again = WaitForChange(scene, camera, all, kinds);
        Expect(again.done && AllDrawnBy(scene, kinds, Ground::DrawnBy::Others) && programs->GetCounts().translated == 7, "a lost device has nothing translated again");
        printf("  a new device while a file is read: %.1f ms\n", waited);
        scene.m_ground.Clear();
        Expect(AllDrawnBy(scene, kinds, Ground::DrawnBy::Others), "nor does a cleared ground change who draws");
    }

    // The end of the client, once the first one is made: the others are not.
    const fs::path folder = Work("end");
    fs::remove_all(folder);
    Files files;
    made.Give(files);
    files.Open(false);
    auto programs = MakePrograms(files, folder.string());

    for (const GroundKind& kind : kinds) {
        ModernPrograms::GroundPrograms chosen;
        ModernPrograms::ChooseGroundPrograms({ kind.manyLayers ? 8u : 4u, kind.mix }, chosen);
        programs->Find(chosen.pixel);
    }

    const bool reading = files.WaitForRead();
    std::thread later([&files] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        files.Open(true);
    });
    const Clock::time_point start = Clock::now();
    programs.reset();
    const double waited = MillisecondsSince(start);
    later.join();
    printf("  the end waited %.1f ms for a file that took 50, and %zu of 6 programs were made\n", waited, CacheFiles(folder).size());
    Expect(reading && CacheFiles(folder).size() <= 1, "the end of the client waits for the program under way alone");
    fs::remove_all(folder);
}

/// Every pair of programs, each mix, holes, colors and light, on the player's own files.
void CheckFolder(Test& test, Files& files) {
    const auto programs = MakePrograms(files);
    const auto others = MakePlayerGroundPrograms(programs);

    {
        Twice twice(test, others);
        CheckPlacesOf(twice, 1.0, "one layer, with the programs of the player");
    }

    {
        Twice twice(test, others);
        Scene& scene = twice.m_scene;
        uint32_t number = 0;

        for (GroundMix mix : MIXES) {
            for (uint32_t layers = 1; layers <= GROUND_MAX_LAYERS; layers++) {
                static constexpr const char* NAMES[3] = { "over each other", "by their weights", "by their heights" };
                Source source(number, 500 + static_cast<uint32_t>(mix), 500 + layers);
                Noise noise = { number + 3 };
                source.mix = mix;

                for (uint32_t layer = 0; layer < layers; layer++) {
                    source.Add(scene.AddPicture(COLORS[layer], 0));
                    source.layers.back().heights = scene.AddNoise(layer + 20);
                    source.layers.back().heightScale = 2.0f;
                    source.layers.back().heightOffset = 0.25f;
                }

                // Their sum is the whole at most, as in a file.
                for (size_t place = 0; place < source.weights.size(); place++) {
                    source.weights[place] = static_cast<uint8_t>(noise.Next() * 255.0f / static_cast<float>(layers));
                }

                source.holes = 1ull << number;
                scene.m_ground.ChunkMade(source.Chunk());
                twice.m_kinds = { { layers > GXVK_GROUND_LAYERS_PER_SET, mix } };
                const std::string what = std::to_string(layers) + " layers " + NAMES[static_cast<uint32_t>(mix)];
                const uint32_t one[1] = { number++ };
                twice.Check(what.c_str(), Camera::Above(source.row, source.column), one, 1.5);
            }
        }

        twice.Expected("each number of layers and each mix");
    }

    {
        // Each layer alone: which picture goes with which weights.
        Twice twice(test, others);
        Scene& scene = twice.m_scene;
        uint32_t number = 0;

        for (uint32_t layers : { 4u, 5u, 8u }) {
            for (uint32_t alone = 0; alone < layers; alone++) {
                Source source(number, 500, 500 + number);
                source.mix = GroundMix::Heights;

                for (uint32_t layer = 0; layer < layers; layer++) {
                    source.Add(scene.AddPicture(COLORS[layer]), layer == alone ? 255 : 0);
                }

                scene.m_ground.ChunkMade(source.Chunk());
                twice.m_kinds = { { layers > GXVK_GROUND_LAYERS_PER_SET, source.mix } };
                const uint32_t one[1] = { number++ };
                const std::string what = "layer " + std::to_string(alone) + " of " + std::to_string(layers);
                twice.Check(what.c_str(), Camera::Above(source.row, source.column), one, 1.5);
            }
        }

        twice.Expected("each layer alone");
    }

    {
        Twice twice(test, others);
        Scene& scene = twice.m_scene;
        Source shadowed(0, 40, 902);
        shadowed.Add(scene.AddPicture({ 200, 100, 50 }));
        shadowed.bakedShadow.resize(GROUND_SQUARE_BYTES);

        for (uint32_t i = 0; i < GROUND_SQUARE_BYTES; i++) {
            shadowed.bakedShadow[i] = i / GROUND_SQUARE_SIDE < GROUND_SQUARE_SIDE / 2 ? 0 : 255;
        }

        scene.m_ground.ChunkMade(shadowed.Chunk());
        twice.m_kinds = { { false, GroundMix::Weights } };
        const uint32_t one[1] = { 0 };
        // The same sun for both: ours reads the record of the light, theirs the light of the place.
        LightGpu light = MakeSun();
        scene.SetLight(light);
        GroundLight& place = scene.m_placeLight;
        place.sunDirection = { light.sunDirection[0], light.sunDirection[1], light.sunDirection[2] };
        place.sunColour = { 0.5f, 0.5f, 0.5f };
        place.skyAmbient = place.horizonAmbient = place.groundAmbient = { 0.3f, 0.3f, 0.3f };
        twice.Check("the sun, and a baked shadow", Camera::Above(40, 902), one, 1.5);
        const uint8_t* const north = test.Pixel(MIDDLE, 40);
        const uint8_t* const south = test.Pixel(MIDDLE, 200);
        printf("  in the shadow %u %u %u, in the light %u %u %u\n", north[2], north[1], north[0], south[2], south[1], south[0]);
        const bool darker = north[2] + 10 < south[2];
        HTEXTURE pictures[4];
        MakePictures(scene, pictures);
        std::vector<uint32_t> hills;

        for (uint32_t i = 0; i < 9; i++) {
            scene.m_ground.ChunkMade(MakeHills(10 + i, 700 + i / 3, 1000 + i % 3, i / 3, i % 3, pictures, 0.0f).Chunk());
            hills.push_back(10 + i);
        }

        twice.m_kinds = { { false, GroundMix::Heights } };
        twice.Check("hills in the sun", Slanted(701, 1001), hills, 1.5);
        // Only theirs read the shadows and the lamps from pictures of the screen.
        scene.SetShadow(701, 1001, 4, { 0, 255, 0, 255, 255, 0, 255, 0, 0, 255, 0, 255, 255, 0, 255, 0 });
        twice.Check("hills with shadows", Slanted(701, 1001), hills, 1.5);

        for (uint32_t i = 0; i < 4; i++) {
            LocalLightGpu lamp = {};
            lamp.position[0] = -8.0f - 6.0f * static_cast<float>(i);
            lamp.position[1] = -4.0f - 9.0f * static_cast<float>(i);
            lamp.position[2] = 4.0f;
            lamp.color[i % 3] = 2.0f;
            lamp.color[1] = 1.0f;
            lamp.attenuation[1] = 0.7f;
            lamp.attenuation[2] = 0.03f;
            scene.m_locals.push_back(lamp);
        }

        twice.Check("hills with shadows and lamps", Slanted(701, 1001), hills, 1.5);
        twice.Expected("light and shadow");
        Expect(darker, "the baked shadow is where it is with ours");
    }
}

/// How long it takes until the player's programs draw, and what the main thread has of it.
void CheckTimes(Test& test, Files& files, const char* what) {
    const fs::path folder = Work("times");
    fs::remove_all(folder);
    const std::vector<GroundKind> kinds = AllKinds();
    const Camera camera = Camera::Above(300, 300);

    for (const char* start : { "cold", "warm" }) {
        const auto programs = MakePrograms(files, folder.string());
        Scene scene(test);
        scene.m_ground.SetPrograms(nullptr);
        const std::vector<uint32_t> all = MakeEachKind(scene);
        scene.WaitForPipelines(camera, all);
        double still = 0.0;

        for (uint32_t i = 0; i < 200; i++) {
            const Clock::time_point frame = Clock::now();
            scene.Prepare(camera, all);
            still = std::max(still, MillisecondsSince(frame));
            scene.EndFrame();
        }

        scene.m_ground.SetPrograms(MakePlayerGroundPrograms(programs));
        const Change change = WaitForChange(scene, camera, all, kinds);
        const TranslatedPrograms::Counts counts = programs->GetCounts();
        printf("  %s, %s: %.1f ms until they draw, %.1f ms of the thread for %u translated and %u kept ones; the longest Prepare %.3f ms, %.3f ms before\n", what, start, change.milliseconds,
            counts.milliseconds, counts.translated, counts.fromCache, change.worst, still);
        Expect(change.done && !change.lost && AllDrawnBy(scene, kinds, Ground::DrawnBy::Others) && counts.translated == (start[0] == 'c' ? 7 : 0), "all kinds are drawn by the programs of the files");
    }

    fs::remove_all(folder);
}

/** Other programs, and which size of the target the blocks of each chunk have. */
class Watched final : public GroundPrograms {
    public:
    explicit Watched(std::shared_ptr<GroundPrograms> programs) : m_programs(std::move(programs)) {}

    Sizes BlockSizes() const override { return this->m_programs->BlockSizes(); }
    Found Find(Pipelines& pipelines, const GroundKind& kind) override { return this->m_programs->Find(pipelines, kind); }
    void FillView(const GroundFrame& frame, std::span<uint8_t> to) const override { this->m_programs->FillView(frame, to); }

    void FillLayers(const GroundFrame& frame, const GroundChunkValues& chunk, std::span<uint8_t> to) const override {
        this->m_widths[{ chunk.row, chunk.column }] = frame.view.width;
        this->m_written++;
        this->m_programs->FillLayers(frame, chunk, to);
    }

    void FillPlacement(const GroundFrame& frame, const GroundChunkValues& chunk, std::span<uint8_t> to) const override { this->m_programs->FillPlacement(frame, chunk, to); }
    std::array<float, 4> CornerRow(const C3Vector& origin, const GroundChunkValues& chunk) const override { return this->m_programs->CornerRow(origin, chunk); }

    void FillPixelRecord(const GroundFrame& frame, const GroundChunkValues& chunk, const GroundAddresses& blocks, std::span<uint8_t> to) const override {
        this->m_programs->FillPixelRecord(frame, chunk, blocks, to);
    }

    void FillVertexRecord(const GroundFrame& frame, const GroundChunkValues& chunk, const GroundAddresses& blocks, std::span<uint8_t> to) const override {
        this->m_programs->FillVertexRecord(frame, chunk, blocks, to);
    }

    bool AllHave(uint32_t width, size_t chunks) const {
        return this->m_widths.size() == chunks && std::all_of(this->m_widths.begin(), this->m_widths.end(), [width](const auto& chunk) { return chunk.second == width; });
    }

    mutable std::map<std::pair<uint32_t, uint32_t>, uint32_t> m_widths;
    mutable uint32_t m_written = 0;

    private:
    std::shared_ptr<GroundPrograms> m_programs;
};

/// As many as the farthest view shows, by both programs.
void CheckManyChunks(Test& test, Files& files, const char* what) {
    constexpr uint32_t ROWS = 64;
    constexpr uint32_t COLUMNS = 63;
    constexpr uint32_t COUNT = ROWS * COLUMNS;
    constexpr uint32_t FRAMES = 40;
    Scene scene(test);
    scene.SetLight(MakeSun());
    HTEXTURE pictures[4];
    MakePictures(scene, pictures);
    std::vector<uint32_t> all(COUNT);
    std::iota(all.begin(), all.end(), 0);
    const uint32_t slots = test.bindless.RunSlotsLeft();

    for (uint32_t i = 0; i < COUNT; i++) {
        scene.m_ground.ChunkMade(MakeHills(i, 480 + i / COLUMNS, 480 + i % COLUMNS, i / COLUMNS, i % COLUMNS, pictures, 0.0f).Chunk());

        if (i % 256 == 255) {
            test.frames.Submit();
        }
    }

    if (slots < COUNT * GXVK_GROUND_SLOTS_FEW_LAYERS) {
        all.resize(slots / GXVK_GROUND_SLOTS_FEW_LAYERS);
    }

    Camera camera = Camera::Above(480 + ROWS / 2, 480 + COLUMNS / 2);
    camera.reach = CHUNK * ROWS / 2.0f;
    const GroundKind kinds[1] = { { false, GroundMix::Heights } };
    const auto programs = MakePrograms(files);
    const char* const names[2] = { "ours", what };

    for (uint32_t run = 0; run < 2; run++) {
        scene.m_ground.SetPrograms(run ? MakePlayerGroundPrograms(programs) : nullptr);
        const Change change = WaitForChange(scene, camera, all, kinds);
        double prepared = 0.0;
        double card = 0.0;
        uint32_t count = 0;

        for (uint32_t i = 0; i < FRAMES; i++) {
            Clock::time_point start = Clock::now();
            scene.Prepare(camera, all);
            prepared += MillisecondsSince(start);
            count = scene.Draw(VK_CULL_MODE_FRONT_BIT);
            start = Clock::now();
            scene.EndFrame();
            card += MillisecondsSince(start);
        }

        // Once more from the start, with targets of two sizes that take turns.
        const auto watched = run ? std::make_shared<Watched>(MakePlayerGroundPrograms(programs)) : nullptr;
        scene.m_ground.SetPrograms(watched);
        const Change turns = WaitForChange(scene, camera, all, kinds, true);
        bool right = turns.done && !turns.lost && (!watched || watched->AllHave(640 + (turns.frames - 1) % 2 * 640, all.size()));
        const uint32_t written = watched ? watched->m_written : 0;
        const uint32_t records = scene.m_ground.InUse().recordsWritten;
        double longest = 0.0;

        for (uint32_t i = 0; i < 4; i++) {
            scene.m_width = 700 + i;
            const Clock::time_point start = Clock::now();
            right &= scene.Prepare(camera, all).empty() && (!watched || watched->AllHave(scene.m_width, all.size()));
            longest = std::max(longest, MillisecondsSince(start));
            scene.Draw(VK_CULL_MODE_FRONT_BIT);
            scene.EndFrame();
        }

        scene.m_width = 0;
        right &= scene.m_ground.InUse().recordsWritten == records;
        printf("  the size of the target changes each frame: drawn after %u frames, the longest Prepare %.2f ms; then %.2f ms\n", turns.frames, turns.worst, longest);
        Expect(right && (!watched || (written < 2 * all.size() + 1 && watched->m_written == written + 4 * all.size())), "chunks written ahead stay written when the target has another size, and are drawn with the right one");

        printf("  %u chunks, %s: drawn after %u frames and %.0f ms, the longest Prepare %.2f ms; then %.3f ms to prepare, %.2f ms for the card and the wait, %.1f MB\n", count, names[run],
            change.frames, change.milliseconds, change.worst, prepared / FRAMES, card / FRAMES, static_cast<double>(scene.m_ground.InUse().bytes) / (1024.0 * 1024.0));
        Expect(change.done && !change.lost && count == all.size() && scene.m_ground.WhoDraws(kinds[0]) == (run ? Ground::DrawnBy::Others : Ground::DrawnBy::Own),
            run ? "thousands of chunks go to the programs of the files, all at once" : "thousands of chunks are drawn by ours");
    }
}

} // namespace

void CheckPlayerGround(Test& test, const char* folder) {
    if (!test.bindless.RunSlotsLeft()) {
        printf("skipped: the programs of the player's files, without slots for the pictures of the ground\n");
        return;
    }

    Made made;
    Expect(made.Compile(), "the small programs of this test are compiled");

    if (made.noPlace.empty()) {
        return;
    }

    CheckNeeds(made);
    CheckInputs(made);
    CheckCache(made);
    CheckOldFiles(made);
    CheckBadTranslator(made);
    CheckTwoClients(made);
    Files files;
    made.Give(files);
    Files players;

    for (Stage stage : { Stage::Vertex, Stage::Pixel }) {
        players.Set(stage, folder ? ModernProgramsTest::ReadFile(fs::path(folder) / TranslatedPrograms::FileName("terrain", stage)) : Bytes());
    }

    if (!HasNeeds(test.context.m_features, TranslateHere(made.pixels[0]))) {
        Expect(CheckPoorCard(test, files) && (!folder || CheckPoorCard(test, players)), "on a card without what the programs of the files need ours draw, and nothing is said");
        printf("skipped: the ground drawn by programs from files, on this card\n");
        return;
    }

    CheckChange(test, made);
    CheckRefused(test, made);
    CheckLeaving(test, made);
    Expect(!files.m_low, "files are read by a thread nobody goes before");

    {
        Twice twice(test, MakePlayerGroundPrograms(MakePrograms(files)));
        twice.m_firstChannel = 1;
        CheckPlacesOf(twice, 1.0, "one layer, with the small programs");
    }

    CheckTimes(test, files, "small programs");
    CheckManyChunks(test, files, "the small programs");

    if (!folder) {
        printf("skipped: no folder of a player's files on the command line\n");
        return;
    }

    CheckFolder(test, players);
    CheckTimes(test, players, "the programs of the player");
    CheckManyChunks(test, players, "those of the player");
}

int TranslateOnly(const char* files, const char* cache) {
    Files given;
    given.Set(Stage::Vertex, ModernProgramsTest::ReadFile(fs::path(files) / "vertex"));
    given.Set(Stage::Pixel, ModernProgramsTest::ReadFile(fs::path(files) / "pixel"));
    const auto kept = MakePrograms(given, cache);
    const auto here = MakePrograms(given);
    std::vector<std::vector<uint32_t>> words;
    std::vector<std::vector<uint32_t>> right;
    return FindAll(*kept, words) && FindAll(*here, right) && words == right ? 0 : 1;
}

int TranslateAndDie(const char* files, const char* cache) {
    Files given;
    given.Set(Stage::Vertex, ModernProgramsTest::ReadFile(fs::path(files) / "vertex"));
    given.Set(Stage::Pixel, ModernProgramsTest::ReadFile(fs::path(files) / "pixel"));
    TranslatedPrograms programs(given.Reader(), cache, [](std::span<const std::byte>, ModernPrograms::Translation&, std::string*) {
        TerminateProcess(GetCurrentProcess(), 7);
        return false;
    });
    std::vector<std::vector<uint32_t>> words;
    FindAll(programs, words);
    return 0;
}
