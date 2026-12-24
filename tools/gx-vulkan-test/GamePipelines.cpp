// The pipelines of the game's own programs: the file of those that are known, and what the threads make of it.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/GamePipelines.h"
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

    // Its hash is right, what it says is not.
    list.pipelines[0].pixel = 2;
    bool good = list.Write(file) && read.Read(file);
    list.pipelines[0].pixel = 1;
    list.pipelines[0].desc.samples = static_cast<VkSampleCountFlagBits>(3);
    good = good || (list.Write(file) && read.Read(file));
    list.pipelines[0].desc.samples = VK_SAMPLE_COUNT_1_BIT;
    list.pipelines[0].desc.attributes[0].binding = 31;
    good = good || (list.Write(file) && read.Read(file));
    Expect(!good, "one that names what there is not is refused");
    list.pipelines[0].desc = Variant(test, 0);
    list.pipelines.resize(PipelineList::MOST + 5, list.pipelines[0]);
    Expect(list.Write(file) && read.Read(file) && read.pipelines.size() == PipelineList::MOST, "it has an end");
    DeleteFileA(file.c_str());
    Expect(!read.Read(file), "without a file there is no list");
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
    // The cache of the driver may know the pipelines from another run: the checks of the links do not ask it.
    const bool cacheControl = std::exchange(test.context.m_features.cacheControl, false);
    CheckFirstDraws(test, file);
    CheckKnown(test, file);
    CheckCached(test);
    test.context.m_features.cacheControl = cacheControl;
    CheckCached(test);
    test.frames.Finish();
    DeleteFileA(file.c_str());
}
