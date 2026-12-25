// The pipelines of the game's own programs: the file of those that are known, and what the threads make of it.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/GamePipelines.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"
#include "engine/graphics/device/vulkan/ShaderPack.h"
#include "engine/graphics/device/vulkan/WorldPipelines.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "tools/gx-vulkan-test/Test.h"
#include "tools/gx-vulkan-test/TriangleSpirv.h"

using namespace GxVk;

/// Where the magic and the version of the file are, and the place of its first word.
static constexpr size_t VERSION_AT = 7;
static constexpr size_t WORDS_AT = 24;

static std::vector<uint8_t> ReadBytes(const std::string& file) {
    std::vector<uint8_t> bytes;
    FILE* stream = fopen(file.c_str(), "rb");

    for (int byte = stream ? fgetc(stream) : EOF; byte != EOF; byte = fgetc(stream)) {
        bytes.push_back(static_cast<uint8_t>(byte));
    }

    if (stream) {
        fclose(stream);
    }

    return bytes;
}

static void WriteBytes(const std::string& file, const std::vector<uint8_t>& bytes) {
    FILE* stream = fopen(file.c_str(), "wb");

    if (stream) {
        fwrite(bytes.data(), 1, bytes.size(), stream);
        fclose(stream);
    }
}

/// Writes a file of these words, whose head is right.
static void WriteWords(const std::string& file, const std::vector<uint32_t>& words) {
    const uint64_t head[2] = { words.size(), Pipelines::Hash(words.data(), words.size() * sizeof(uint32_t)) };
    std::vector<uint8_t> bytes = { 'G', 'x', 'V', 'k', 'P', 'L', '0', '3' };
    bytes.resize(WORDS_AT + words.size() * sizeof(uint32_t));
    memcpy(&bytes[8], head, sizeof(head));
    memcpy(&bytes[WORDS_AT], words.data(), words.size() * sizeof(uint32_t));
    WriteBytes(file, bytes);
}

static TargetFormats TargetsOf(const Test& test, uint32_t samples) {
    return { test.desc.colorFormat, test.desc.depthFormat, test.context.Samples(samples) };
}

/// The triangle's with one of several states, each with a pipeline of its own.
static PipelineDesc Variant(const Test& test, uint32_t number) {
    static constexpr VkBlendFactor FACTORS[] = { VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_DST_COLOR };
    PipelineDesc desc = test.desc;
    desc.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    desc.blend = true;
    desc.source = FACTORS[number / 4 % 4];
    desc.destination = FACTORS[number % 4];
    return desc;
}

static std::vector<uint32_t> FindTriangle(uint64_t hash) {
    for (const std::span<const uint32_t> words : { std::span<const uint32_t>(TRIANGLE_VERTEX), std::span<const uint32_t>(TRIANGLE_FRAGMENT) }) {
        if (Pipelines::Hash(words.data(), words.size_bytes()) == hash) {
            return { words.begin(), words.end() };
        }
    }

    return {};
}

/// Goes on with frames until the threads have nothing left to do, 5 seconds at most.
static bool Settle(GamePipelines& game, const TargetFormats& targets) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);

    while (!game.Idle() && std::chrono::steady_clock::now() < end) {
        game.Update(targets);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    const bool idle = game.Idle();
    game.Update(targets);
    return idle;
}

/// What the triangle looks like with a pipeline, all of the picture. Each vertex has two positions: a layout that takes the second
/// one draws the other half.
static std::vector<uint8_t> Picture(Test& test, VkPipeline pipeline) {
    static constexpr float VERTICES[3][6] = { { -1.0f, -1.0f, 0.5f, -1.0f, -1.0f, 0.5f }, { -1.0f, 1.0f, 0.5f, 1.0f, -1.0f, 0.5f }, { 1.0f, 1.0f, 0.5f, 1.0f, 1.0f, 0.5f } };
    static constexpr float REGISTERS[2][4] = { { 0.0f, 0.0f, 0.0f, 0.0f }, { 1.0f, 0.5f, 0.0f, 1.0f } };
    static constexpr float PIXEL[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
    const VkCommandBuffer commands = test.BeginPass();
    const Slice vertices = test.frames.Upload(sizeof(VERTICES), sizeof(VERTICES[0]));
    const Slice registers = test.frames.Upload(sizeof(REGISTERS), 16);
    const Slice pixel = test.frames.Upload(sizeof(PIXEL), 16);
    memcpy(vertices.data, VERTICES, sizeof(VERTICES));
    memcpy(registers.data, REGISTERS, sizeof(REGISTERS));
    memcpy(pixel.data, PIXEL, sizeof(PIXEL));
    const VkDeviceSize stride = sizeof(VERTICES[0]);
    Push push = {};
    push.vertexRegisters = registers.address;
    push.pixelRegisters = pixel.address;
    push.stages[0] = test.bindless.Sampler(SamplerDesc()) << GXVK_STAGE_SAMPLER_SHIFT;
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindVertexBuffers2(commands, 0, 1, &vertices.buffer, &vertices.offset, nullptr, &stride);
    vkCmdPushConstants(commands, test.bindless.Layout(), Bindless::PUSH_STAGES, 0, sizeof(push), &push);
    vkCmdDraw(commands, 3, 1, 0, 0);
    vkCmdEndRendering(commands);
    test.ReadBack();
    return { test.Pixel(0, 0), test.Pixel(0, 0) + static_cast<size_t>(test.color.width) * test.color.height * 4 };
}

/// The file alone: what is written is read, and nothing else is.
static void CheckListFile(Test& test, const std::string& file) {
    PipelineList list;
    list.backBuffer = TargetsOf(test, 4);
    list.programs = { { 0x123456789ABCDEF0, "main", {} }, { 2, "other", { 1, 0xFFFFFFFF } } };

    for (uint32_t i = 0; i < 3; i++) {
        ListedPipeline& pipeline = list.pipelines.emplace_back();
        pipeline.vertex = i & 1;
        pipeline.pixel = 1;
        pipeline.unused = 3 - i;
        pipeline.desc = Variant(test, i);
        pipeline.desc.vertex = nullptr;
        pipeline.desc.pixel = nullptr;
    }

    PipelineList read;
    const bool written = list.Write(file) && read.Read(file) && read.programs == list.programs && read.backBuffer == list.backBuffer && read.pipelines.size() == 3;
    Expect(written && read.pipelines[0].unused == 1 && read.pipelines[2].unused == 3 && read.pipelines[2].desc.destination == Variant(test, 0).destination
            && read.pipelines[1].vertex == 1 && read.pipelines[1].desc.attributeCount == 2 && read.pipelines[1].desc.attributes[1].format == test.desc.attributes[1].format,
        "a list of pipelines is read as it was written, those used last first");

    const std::vector<uint8_t> whole = ReadBytes(file);
    bool refused = whole.size() > WORDS_AT;

    // Every length it may be cut at, and a bit wrong anywhere.
    for (size_t i = 0; i < whole.size(); i++) {
        WriteBytes(file, { whole.begin(), whole.begin() + static_cast<ptrdiff_t>(i) });
        refused = refused && !read.Read(file) && read.programs.empty() && read.pipelines.empty();
        std::vector<uint8_t> damaged = whole;
        damaged[i] ^= 0x10;
        WriteBytes(file, damaged);
        refused = refused && !read.Read(file) && read.programs.empty() && read.pipelines.empty();
    }

    std::vector<uint8_t> longer = whole;
    longer.push_back(0);
    WriteBytes(file, longer);
    Expect(refused && !read.Read(file), "one that is cut, longer or damaged is as if there was none");
    std::vector<uint8_t> newer = whole;
    newer[VERSION_AT]++;
    WriteBytes(file, newer);
    Expect(!read.Read(file) && read.pipelines.empty(), "and so is one of another version");

    // Its hash is right, what it says is not: the number of its programs, then of the first pipeline a program, the samples, the
    // layout and the binding of the first attribute.
    std::vector<uint32_t> words((whole.size() - WORDS_AT) / sizeof(uint32_t));
    memcpy(words.data(), &whole[WORDS_AT], words.size() * sizeof(uint32_t));
    WriteWords(file, words);
    bool good = read.Read(file) && words[6] == 2 && words[28] == 1 && words[32] == 1 && words[43] == 0 && words[44] == 2 && (words[45] >> 8 & 0xFF) == 0;
    Expect(good, "the checks know where the words are");
    good = false;

    for (const auto& [place, word] : { std::pair<size_t, uint32_t>(6, 3), { 28, 2 }, { 32, 3 }, { 43, 2 }, { 45, words[45] | 31 << 8 } }) {
        std::vector<uint32_t> wrong = words;
        wrong[place] = word;
        WriteWords(file, wrong);
        good = good || read.Read(file);
    }

    Expect(!good, "one that names what there is not is refused");
    const auto programs = [&words](uint32_t count) {
        std::vector<uint32_t> many(words.begin(), words.begin() + 6);
        many.push_back(count);
        many.resize(many.size() + static_cast<size_t>(count) * 4 + 1);
        return many;
    };
    WriteWords(file, programs(2 * PipelineList::MOST));
    good = read.Read(file);
    WriteWords(file, programs(2 * PipelineList::MOST + 1));
    Expect(good && !read.Read(file), "and so is one with more programs than its pipelines can have");

    // The first program is of a pipeline that is too old.
    list.pipelines[0].vertex = list.pipelines[1].vertex = 1;
    list.pipelines[1].unused = PipelineList::MOST_UNUSED;
    list.pipelines[2].vertex = 0;
    list.pipelines[2].unused = PipelineList::MOST_UNUSED + 1;
    const ListedProgram left = list.programs[1];
    Expect(list.Write(file) && read.Read(file) && read.pipelines.size() == 2 && read.programs.size() == 1 && read.programs[0] == left && read.pipelines[1].vertex == 0,
        "what no session used for long is left out, with its programs");
    list.pipelines.resize(PipelineList::MOST + 5, list.pipelines[0]);
    Expect(list.Write(file) && read.Read(file) && read.pipelines.size() == PipelineList::MOST, "it has an end");
    DeleteFileA(file.c_str());
    Expect(!read.Read(file), "without a file there is no list");
}

/// What a file may say that a driver must not be given.
static void CheckRefused(Test& test) {
    const PipelineDesc desc = Variant(test, 1);
    std::vector<PipelineDesc> wrong(7, desc);
    std::swap(wrong[0].vertex, wrong[0].pixel);
    wrong[1].pixel = desc.vertex;
    wrong[2].attributes[0].offset = UINT16_MAX;
    wrong[3].attributes[1].location = desc.attributes[0].location;
    wrong[4].attributes[1].format = static_cast<VkFormat>(54321);
    wrong[5].colorFormat = static_cast<VkFormat>(54321);
    wrong[6].colorFormat = VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    const bool hasLimit = test.context.m_properties.limits.maxVertexInputAttributeOffset < UINT16_MAX;
    bool refused = true;

    for (size_t i = 0; i < wrong.size(); i++) {
        refused = refused && (!test.pipelines.CanMake(wrong[i]) || (i == 2 && !hasLimit));
    }

    Expect(test.pipelines.CanMake(desc) && refused, "a description with programs, a layout or formats that cannot be is not given to the driver");
}

/// The first session: a draw takes a linked pipeline, or waits when the GPU cannot link.
static void CheckFirstDraws(Test& test, const std::string& file) {
    const TargetFormats targets = TargetsOf(test, 1);
    GamePipelines game;
    game.Create(test.pipelines, test.frames, file.c_str(), FindTriangle);
    game.Update(targets);
    const PipelineDesc desc = Variant(test, 2 * 4);
    const VkPipeline first = game.Get(desc);
    const std::vector<uint8_t> drawn = first ? Picture(test, first) : std::vector<uint8_t>();
    const bool links = test.pipelines.LinksParts();
    const GamePipelines::Counts& counts = game.GetCounts();
    Expect(first && first == game.Get(desc) && counts.linked == links && counts.waited == !links, links ? "a first draw has a pipeline linked from its parts" : "a first draw waits for its pipeline");
    const bool settled = Settle(game, targets);
    const VkPipeline whole = game.Get(desc);
    Expect(settled && whole && (whole != first) == links && whole == test.pipelines.Get(desc), "the whole one stands for it later");
    Expect(!drawn.empty() && drawn == Picture(test, whole) && drawn[(static_cast<size_t>(test.color.height) * 3 / 4 * test.color.width + test.color.width / 4) * 4 + 2] != 0, "both draw the same picture");

    // The same programs and target with another vertex layout, then with more samples: they share the other parts.
    PipelineDesc other = desc;
    other.attributes[0].offset = 3 * sizeof(float);
    other.source = VK_BLEND_FACTOR_ZERO;
    game.Get(other);
    other.attributes[0].offset = 0;
    game.Get(other);
    other.source = desc.source;
    other.attributes[0].offset = 3 * sizeof(float);
    const std::vector<uint8_t> moved = Picture(test, game.Get(other));
    Expect(moved != drawn && moved == Picture(test, test.pipelines.Get(other)), "pipelines that share a part keep a vertex layout each");
    other.samples = test.context.Samples(4);
    Expect(game.Get(other) != VK_NULL_HANDLE, "and one of another number of samples shares it too");
    Settle(game, targets);

    // What the draw needs next was asked for ahead.
    other = desc;
    const uint32_t one = 1;
    game.Prepare(true, [&test, one] { return test.pipelines.GetProgram(TRIANGLE_FRAGMENT, sizeof(TRIANGLE_FRAGMENT), "main", &one, 1); });
    game.Prepare(true, [] { return static_cast<const Program*>(nullptr); });
    const bool made = Settle(game, targets);
    other.pixel = test.pipelines.GetProgram(TRIANGLE_FRAGMENT, sizeof(TRIANGLE_FRAGMENT), "main", &one, 1);
    Expect(made && game.Get(other) && counts.guessed == links && counts.guessedRight == links, "a part made ahead is the one a draw links");
    PipelineDesc depthOnly = desc;
    depthOnly.pixel = nullptr;
    depthOnly.colorFormat = VK_FORMAT_UNDEFINED;
    Expect(game.Get(depthOnly) != VK_NULL_HANDLE, "a draw without a pixel program has its pipeline too");
    // With threads at work.
    bool all = true;

    for (uint32_t i = 0; i < 16; i++) {
        all = game.Get(Variant(test, i)) && all;
    }

    Expect(all, "draws take many at once");
    game.Destroy();
}

/// The next ones: what the file has is made before a draw asks.
static void CheckKnown(Test& test, const std::string& file) {
    const TargetFormats targets = TargetsOf(test, 1);
    const TargetFormats smooth = TargetsOf(test, 4);
    // The sixteen, the one with another pixel program, and three with another layout, one of them with four samples.
    static constexpr uint32_t KNOWN = 20;
    PipelineList list;
    Expect(list.Read(file) && list.pipelines.size() == KNOWN && list.programs.size() == 3, "the draws' pipelines are in the file when it ends");

    {
        GamePipelines game;
        game.Create(test.pipelines, test.frames, file.c_str(), FindTriangle);
        Expect(game.Idle(), "nothing is made before there is a back buffer");
        game.Update(targets);
        bool ready = Settle(game, targets);

        for (uint32_t i = 0; i < 16; i++) {
            ready = game.Get(Variant(test, i)) && ready;
        }

        const GamePipelines::Counts& counts = game.GetCounts();
        Expect(ready && counts.known == KNOWN && counts.ready == 16 && !counts.linked && !counts.waited, "the next session makes them ahead of the draws");

        // The player changes the number of samples.
        game.Update(smooth);
        ready = Settle(game, smooth);
        PipelineDesc desc = Variant(test, 5);
        desc.samples = smooth.samples;
        Expect(ready && game.Get(desc) && counts.ready == 17, "and makes them again for another back buffer");
    }

    {
        // All but the one that had four samples are there twice. The last back buffer had four samples; this one has one, and nobody has the programs' code any more.
        GamePipelines game;
        game.Create(test.pipelines, test.frames, file.c_str(), [](uint64_t) { return std::vector<uint32_t>(); });
        game.Update(targets);
        const bool settled = Settle(game, targets);
        Expect(settled && game.GetCounts().listed == 2 * (KNOWN - 1) && game.GetCounts().known == 0 && game.Get(Variant(test, 1)), "programs that are gone are left out");
    }

    {
        GamePipelines game;
        game.Create(test.pipelines, test.frames, file.c_str(), FindTriangle);
        game.Update(targets);
        Expect(Settle(game, targets) && game.GetCounts().known == KNOWN - 1, "but stay in the file, and are made once they are found again");
    }

    // It ends while the threads work, at every moment of their work.
    for (uint32_t i = 0; i < 40; i++) {
        GamePipelines game;
        list.Write(file);
        game.Create(test.pipelines, test.frames, file.c_str(), FindTriangle);
        game.Update(i & 1 ? targets : smooth);
        std::this_thread::sleep_for(std::chrono::microseconds(i * 50));
        game.Update(i & 2 ? targets : smooth);

        if (i & 4) {
            game.Get(Variant(test, i % 16));
        }
    }

    Expect(list.Read(file) && list.pipelines.size() >= KNOWN, "it can end while they are made, and forgets none");
    std::vector<uint8_t> damaged = ReadBytes(file);
    damaged[WORDS_AT + 40] ^= 1;
    WriteBytes(file, damaged);
    GamePipelines game;
    game.Create(test.pipelines, test.frames, file.c_str(), FindTriangle);
    game.Update(targets);
    Expect(Settle(game, targets) && !game.GetCounts().listed && game.Get(Variant(test, 3)), "a damaged file is as if there was none, and draws go on");
    game.Destroy();
    Expect(list.Read(file) && list.pipelines.size() == 1, "and a good one takes its place");
}

static bool Exists(const std::string& file) {
    return GetFileAttributesA(file.c_str()) != INVALID_FILE_ATTRIBUTES;
}

/// A session that ends while the pipelines of the file are made, as when the driver crashes.
static void CheckMarker(Test& test, const std::string& file) {
    TargetFormats targets = TargetsOf(test, 1);
    const std::string markerFile = GamePipelines::MarkerOf(file);
    const uint64_t crashes = PipelineList::Identity(Variant(test, 2));
    const auto play = [&](std::initializer_list<uint32_t> draws) {
        GamePipelines game;
        game.Create(test.pipelines, test.frames, file.c_str(), FindTriangle);
        game.Update(targets);
        Settle(game, targets);

        for (const uint32_t number : draws) {
            game.Get(Variant(test, number));
        }

        return game.GetCounts();
    };
    DeleteFileA(file.c_str());
    play({ 0, 1, 2, 3 });
    PipelineList list;
    Expect(list.Read(file) && list.pipelines.size() == 4 && list.Identity(list.pipelines[0]) == PipelineList::Identity([&] {
        PipelineDesc desc = list.pipelines[0].desc;
        desc.vertex = test.desc.vertex;
        desc.pixel = test.desc.pixel;
        return desc;
    }()), "a pipeline is the same one in the file and for the draws");

    {
        ListMarker marker;
        Expect(!marker.Open(markerFile) && Exists(markerFile), "nothing is left by a session that ended");
        marker.Set(ListMarker::SLOTS - 1, crashes);
        marker.Set(0, 5);
        marker.Set(0, 0);
        ListMarker other;
        Expect(!other.Open(markerFile), "what another client makes is not what a former one left");
        // Neither takes the file away.
    }

    const GamePipelines::Counts after = play({ 0 });
    Expect(after.listed == 4 && !after.known && !Exists(markerFile), "after a session that did not end nothing is made ahead, once");
    const bool forgotten = list.Read(file) && list.pipelines.size() == 3 && std::ranges::none_of(list.pipelines, [&](const ListedPipeline& pipeline) { return list.Identity(pipeline) == crashes; });
    Expect(forgotten && list.pipelines[0].unused == 0 && list.pipelines[1].unused == 1, "what it was making is forgotten, the others stay");
    // One of them was for another number of samples, and no draw of the last session had it.
    list.pipelines[1].desc.samples = test.context.Samples(4);
    list.Write(file);
    const uint32_t made = play({ 2 }).known;
    Expect(made == 2 && !Exists(markerFile) && list.Read(file) && list.pipelines.size() == 4, "the next one makes them, but for those of another number of samples");
    const HANDLE taken = CreateFileA(markerFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    const GamePipelines::Counts beside = play({});
    CloseHandle(taken);
    Expect(beside.known == 3 && Exists(markerFile), "with another client at work they are made as well, and its marker stays");
    DeleteFileA(markerFile.c_str());

    {
        ListMarker marker;
        marker.Open(markerFile);
        SetFileAttributesA(markerFile.c_str(), FILE_ATTRIBUTE_READONLY);
        marker.Set(0, crashes);
        marker.Set(1, crashes);
        marker.Remove();
        const bool stays = Exists(markerFile);
        SetFileAttributesA(markerFile.c_str(), FILE_ATTRIBUTE_NORMAL);
        ListMarker next;
        Expect(stays && !next.Open(markerFile), "one that cannot be deleted is not that of a session that did not end");
        // This session does not end.
    }

    targets = TargetsOf(test, 4);
    const bool ignored = !play({}).known && list.Read(file) && list.pipelines.size() >= 3;
    const bool ofBackBuffer = std::ranges::all_of(list.pipelines, [&](const ListedPipeline& pipeline) { return pipeline.desc.Targets() == targets; });
    Expect(ignored && ofBackBuffer && list.backBuffer == targets && play({}).known == list.pipelines.size(), "what a session with another back buffer left alone is made for it by the next one");
}

/// The threads make whole pipelines for others too, which wait in their own way.
static void CheckOthers(Test& test, const std::string& file) {
    using Clock = std::chrono::steady_clock;
    static constexpr uint32_t MANY = 8;
    // One that nobody made before.
    const auto fresh = [&](uint32_t number) {
        PipelineDesc desc = Variant(test, number);
        desc.writeMask = 0x7;
        return desc;
    };

    {
        GamePipelines game;
        game.Create(test.pipelines, test.frames, nullptr, FindTriangle);
        game.Update(TargetsOf(test, 1));
        const Clock::time_point start = Clock::now();
        bool ready = false;

        for (uint32_t i = 0; i < MANY; i++) {
            ready = game.Ask(fresh(i), i & 1, std::chrono::seconds(60)) || ready;
        }

        // All threads have one to wait with.
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        const bool drawn = game.Get(fresh(MANY)) != VK_NULL_HANDLE;
        Expect(!ready && drawn && game.GetCounts().waited == 1, "without a free thread a first draw makes the whole of its pipeline");
        const VkPipeline finished = game.Finish(fresh(0)).value_or(VK_NULL_HANDLE);
        Expect(finished && game.Ask(fresh(0), false), "a draw that waits for one makes it, and then it is there");

        for (uint32_t i = 0; i < MANY; i++) {
            game.Forget(fresh(i));
        }

        Expect(game.Idle() || Settle(game, TargetsOf(test, 1)), "what is no longer asked for keeps no thread");
        const uint32_t made = test.pipelines.m_created;
        const PipelineDesc last = fresh(MANY + 1);

        while (!game.Ask(last, true) && Clock::now() - start < std::chrono::seconds(10)) {
            std::this_thread::yield();
        }

        Expect(game.Finish(last).value_or(VK_NULL_HANDLE) && test.pipelines.m_created == made + 1 && Clock::now() - start < std::chrono::seconds(10), "one that is asked for is made once, by a thread");
        game.Destroy();
    }

    // Those of our world programs are in the file once a draw had them.
    WorldPipeline pipeline;
    pipeline.formula = GXVK_FORMULA_BUILDING_DIFFUSE;
    pipeline.vertices = GxVBF_PNCT;
    pipeline.blend = GxBlend_Opaque;
    WorldPipeline notDrawn = pipeline;
    notDrawn.vertices = GxVBF_PNT;
    WorldPipeline tried = pipeline;
    tried.vertices = GxVBF_PCT;
    DeleteFileA(file.c_str());

    for (uint32_t run = 0; run < 2; run++) {
        GamePipelines game;
        WorldPipelines world;
        game.Create(test.pipelines, test.frames, file.c_str(), WorldPipelines::FindWords);
        world.Create(test.pipelines, game);
        world.Prepare(notDrawn);
        world.Update(TargetsOf(test, 1));
        game.Update(TargetsOf(test, 1));
        const Clock::time_point start = Clock::now();
        bool drawn = run || world.Get(pipeline, TargetsOf(test, 1));

        while (!run && !world.TryGet(tried, TargetsOf(test, 1)) && Clock::now() - start < std::chrono::seconds(5)) {
            world.Update(TargetsOf(test, 1));
        }

        drawn = Settle(game, TargetsOf(test, 1)) && drawn;
        const uint32_t known = game.GetCounts().known;
        world.Destroy();
        game.Destroy();
        PipelineList list;
        Expect(drawn && known == run * 2 && list.Read(file) && list.pipelines.size() == 2 && list.pipelines[0].unused == run,
            run ? "and are made ahead in the next session" : "the pipelines the world draws are in the file, those it only prepared are not");
    }
}

/// A driver that has no memory for a pipeline for a while.
static void CheckLack([[maybe_unused]] Test& test) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    const TargetFormats targets = TargetsOf(test, 1);
    const auto lack = [](const char* kinds) { _putenv_s("WOW_VK_NO_MEMORY", kinds); };
    // One that nobody made before.
    const auto fresh = [&](uint32_t number) {
        PipelineDesc desc = Variant(test, number);
        desc.writeMask = 0x3;
        return desc;
    };
    GamePipelines game;
    WorldPipelines world;
    game.Create(test.pipelines, test.frames, nullptr, FindTriangle);
    world.Create(test.pipelines, game);
    game.Update(targets);
    const GamePipelines::Counts& counts = game.GetCounts();
    const bool links = test.pipelines.LinksParts();

    lack("whole,parts");
    const VkPipeline none = game.Get(fresh(0));
    lack("parts");
    const VkPipeline whole = game.Get(fresh(1));
    const uint32_t linked = counts.linked;
    lack("");
    Expect(!none && whole && !linked && game.Get(fresh(2)) && counts.linked == links, "a part without memory for it is made whole, and linked once there is some");

    lack("whole");
    const VkPipeline first = links ? game.Get(fresh(3)) : VK_NULL_HANDLE;
    game.Update(targets);
    game.Ask(fresh(4), false);
    const bool settled = Settle(game, targets);
    Expect(settled && (!links || (first && game.Get(fresh(3)) == first)), "a linked pipeline is drawn while there is no memory for the whole one");
    Expect(!game.Ask(fresh(4), false) && game.Idle(), "the threads are not asked for the same one in each frame");
    lack("");
    Expect(game.Get(fresh(4)), "but the first draw has it");

    WorldPipeline pipeline;
    pipeline.formula = GXVK_FORMULA_BUILDING_DIFFUSE;
    pipeline.vertices = GxVBF_PNT;
    pipeline.blend = GxBlend_Mod;
    pipeline.shadow = true;
    WorldPipeline tried = pipeline;
    tried.blend = GxBlend_Mod2x;
    world.Update(targets);
    lack("whole");
    const bool drawn = world.Get(pipeline, targets) || world.Get(pipeline, targets) || game.Finish(fresh(5));
    bool ready = world.TryGet(tried, targets).has_value();
    world.Update(targets);
    ready = !Settle(game, targets) || world.TryGet(tried, targets).has_value() || ready;
    lack("");
    Expect(!drawn && !ready && !game.Get(fresh(0)), "without memory a draw is left out, and does not try each time");
    bool all = false;

    for (uint32_t i = 0; i < 2 * GamePipelines::LACK_FRAMES || (!all && i < 5000); i++) {
        game.Update(targets);
        world.Update(targets);
        const std::optional<VkPipeline> found = world.TryGet(tried, targets);
        all = found && *found;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    Expect(all && world.Get(pipeline, targets) && game.Get(fresh(0)) && game.Finish(fresh(5)).value_or(VK_NULL_HANDLE), "and later they all have theirs");
    world.Destroy();
    game.Destroy();

    // The ground has a thread of its own, and is drawn without what is not there.
    GroundPipelines ground;
    ground.Create(test.pipelines);
    const auto until = [&](auto done) {
        for (uint32_t i = 0; i < 5000 && !done(); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        return done();
    };
    lack("whole");
    const bool early = ground.Get(fresh(6)) != VK_NULL_HANDLE;
    const bool refused = until([&] { return !ground.Waiting(); }) && !ground.Get(fresh(6));
    lack("");
    const bool later = !ground.Get(fresh(6)) && until([&] { return ground.Get(fresh(6)) != VK_NULL_HANDLE; });
    Expect(!early && refused && later, "a pipeline of the ground is made later too");
    lack("whole");
    ground.Get(fresh(7));
    until([&] { return !ground.Waiting(); });
    ground.Destroy();
    lack("");
#endif
}

/// Two pipelines that differ in their layout alone.
static void CheckRecords(Test& test, const std::string& file) {
    const TargetFormats targets = TargetsOf(test, 1);
    PipelineDesc plain = Variant(test, 2 * 4);
    plain.writeMask = 0x5;
    PipelineDesc records = plain;
    records.records = true;
    DeleteFileA(file.c_str());

    for (uint32_t run = 0; run < 2; run++) {
        GamePipelines game;
        game.Create(test.pipelines, test.frames, file.c_str(), FindTriangle);
        game.Update(targets);
        Settle(game, targets);
        const GamePipelines::Counts& counts = game.GetCounts();
        const uint32_t known = counts.known;
        const VkPipeline first = game.Get(plain);
        const VkPipeline second = game.Get(records);
        const bool same = first && second && first != second && Picture(test, first) == Picture(test, second);
        const bool whole = Settle(game, targets) && game.Get(plain) == test.pipelines.Get(plain) && game.Get(records) == test.pipelines.Get(records) && game.Get(plain) != game.Get(records);
        Expect(same && whole && known == run * 2 && counts.linked == (run ? 0 : 2 * test.pipelines.LinksParts()),
            run ? "and both are known to the next session, each with its own" : "pipelines of the two layouts are linked and made apart");
        game.Destroy();
        PipelineList list;
        Expect(list.Read(file) && list.pipelines.size() == 2 && list.pipelines[0].desc.records != list.pipelines[1].desc.records, "the file says which layout one has");
    }
}

/// The code of a program that was translated in this session is found before it is in a file, and after.
static void CheckTranslated(const std::string& file) {
    // A vertex program of version 3.0 that hands its position on.
    static constexpr uint32_t WORDS[] = { 0xFFFE0300, 0x0200001F, 0x80000000, 0x900F0000, 0x0200001F, 0x80000000, 0xE00F0000, 0x02000001, 0xE00F0000, 0x90E40000, 0x0000FFFF };
    uint8_t code[sizeof(WORDS)];
    memcpy(code, WORDS, sizeof(WORDS));
    DeleteFileA(file.c_str());
    ShaderPack pack;
    pack.Open(file.c_str());
    Translation translation;
    std::string error;
    const bool translated = pack.Translate(code, sizeof(code), TranslateOptions(), translation, &error);
    const uint64_t hash = Pipelines::Hash(translation.spirv.data(), translation.spirv.size() * sizeof(uint32_t));
    const bool added = pack.Module(hash) == translation.spirv && pack.Module(hash + 1).empty();
    const bool saved = pack.Save() && pack.Count() == 1 && pack.Module(hash) == translation.spirv;
    Expect(translated && added && saved, "the code of a program is found by its hash before its file is written, and after");
    pack.Close();
    DeleteFileA(file.c_str());
}

/// A pipeline the driver's cache has is not linked.
static void CheckCached(Test& test) {
    const PipelineDesc desc = Variant(test, 7);
    test.pipelines.Get(desc);
    GamePipelines game;
    game.Create(test.pipelines, test.frames, nullptr, FindTriangle);
    game.Update(TargetsOf(test, 1));
    const VkPipeline pipeline = game.Get(desc);
    const GamePipelines::Counts& counts = game.GetCounts();
    const bool asks = test.context.m_features.cacheControl && test.pipelines.LinksParts();
    Expect(pipeline && counts.cached == asks && counts.linked == (!asks && test.pipelines.LinksParts()), asks ? "a first draw takes what the driver's cache has" : "without a word on the cache a first draw does as if it was empty");
}

void CheckGamePipelines(Test& test, const std::string& file) {
    CheckListFile(test, file);
    CheckRefused(test);
    // The cache of the driver may know the pipelines from another run: the checks of the links do not ask it.
    const bool cacheControl = std::exchange(test.context.m_features.cacheControl, false);
    CheckFirstDraws(test, file);
    CheckKnown(test, file);
    CheckMarker(test, file);
    CheckOthers(test, file);
    CheckLack(test);
    CheckRecords(test, file);
    CheckTranslated(file + ".pack");
    CheckCached(test);
    test.context.m_features.cacheControl = cacheControl;
    CheckCached(test);
    test.frames.Finish();
    DeleteFileA(file.c_str());
}
