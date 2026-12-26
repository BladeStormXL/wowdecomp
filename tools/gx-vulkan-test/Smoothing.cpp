// The smoothing of the edges (SmoothingPass.h). The checks work on files made here, with small programs that hand what they find from
// one step to the next as those of a player's files do; with the folder of a player's files on the command line these smooth an edge too.
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <thread>
#include "engine/graphics/device/modern-programs/EdgeSmoothing.h"
#include "engine/graphics/device/vulkan/SmoothingPass.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "tools/gx-vulkan-test/Test.h"
#include "tools/modern-programs-test/Test.h"

using namespace GxVk;

namespace {

namespace Modern = ModernPrograms;
using Modern::SmoothingStage;
using ModernProgramsTest::Bytes;

/// The red pixels go into the first list.
const char* const FIND = R"(
Texture2D<float4> picture : register(t0);
RWTexture2D<uint> edges : register(u1);
RWStructuredBuffer<uint> candidates : register(u2);
RWStructuredBuffer<uint> counters : register(u6);
[numthreads(16, 16, 1)]
void main(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID) {
    uint2 size;
    picture.GetDimensions(size.x, size.y);
    if (any(thread.xy >= 14)) return;
    for (uint i = 0; i < 4; i++) {
        uint2 at = group.xy * 28 + thread.xy * 2 + uint2(i & 1, i >> 1);
        if (any(at >= size)) continue;
        if (!(i & 1)) edges[uint2(at.x / 2, at.y)] = 5;
        if (picture.Load(int3(at, 0)).r > 0.5) {
            uint place;
            InterlockedAdd(counters[0], 1, place);
            candidates[place] = at.x | at.y << 14;
        }
    }
}
)";

const char* const COUNT = R"(
RWStructuredBuffer<uint> candidates : register(u2);
RWStructuredBuffer<uint> squares : register(u3);
RWStructuredBuffer<uint> counters : register(u6);
RWStructuredBuffer<uint> groups : register(u7);
[numthreads(1, 1, 1)]
void main(uint3 group : SV_GroupID) {
    uint length, stride;
    if (group.x == 1) {
        candidates.GetDimensions(length, stride);
        counters[4] = min(counters[0], length);
        groups[0] = (counters[4] + 127) / 128;
        groups[1] = groups[2] = 1;
    } else if (group.y == 1) {
        squares.GetDimensions(length, stride);
        counters[5] = min(counters[1], length);
        groups[0] = (counters[5] + 31) / 32;
        groups[1] = groups[2] = 1;
    }
}
)";

const char* const FOLLOW = R"(
RWTexture2D<uint> edges : register(u1);
RWStructuredBuffer<uint> candidates : register(u2);
RWStructuredBuffer<uint> squares : register(u3);
RWStructuredBuffer<uint2> mixes : register(u4);
RWStructuredBuffer<uint> counters : register(u6);
[numthreads(128, 1, 1)]
void main(uint3 number : SV_DispatchThreadID) {
    if (number.x >= counters[4]) return;
    uint at = candidates[number.x];
    if (edges[uint2((at & 0x3FFF) / 2, at >> 14)] != 5) return;
    uint place;
    InterlockedAdd(counters[1], 1, place);
    squares[place] = at;
    mixes[place] = uint2(at, 7);
}
)";

/// What came through all of it becomes green.
const char* const MIX = R"(
RWTexture2D<unorm float4> picture : register(u0);
RWStructuredBuffer<uint> squares : register(u3);
RWStructuredBuffer<uint2> mixes : register(u4);
RWStructuredBuffer<uint> counters : register(u6);
[numthreads(32, 1, 1)]
void main(uint3 number : SV_DispatchThreadID) {
    if (number.x >= counters[5]) return;
    uint at = squares[number.x];
    if (mixes[number.x].x == at && mixes[number.x].y == 7) picture[uint2(at & 0x3FFF, at >> 14)] = float4(0, 1, 0, 0);
}
)";

using Files = std::map<std::string, Bytes>;
using Pixels = std::vector<uint32_t>;

/// As B8G8R8A8.
constexpr uint32_t RED = 0xFFFF0000;
constexpr uint32_t GREEN = 0x0000FF00;
constexpr uint32_t GRAY = 0xFF404040;

/// A file for each program of the default settings.
bool MakeFiles(Files& files) {
    const ModernProgramsTest::Compiler compiler(DXC_EXECUTABLE);
    const Modern::SmoothingPlan plan = Modern::PlanSmoothing({}, 64, 64);

    for (uint32_t i = 0; i < plan.stepCount; i++) {
        const Modern::SmoothingStep& step = plan.steps[i];
        const char* const source = step.stage == SmoothingStage::FindEdges ? FIND : step.stage == SmoothingStage::FollowShapes ? FOLLOW : step.stage == SmoothingStage::Mix ? MIX : COUNT;
        const std::string name = TranslatedPrograms::FileName(step.program.container, step.program.stage);

        if (step.stage == SmoothingStage::Clear || files.contains(name)) {
            continue;
        }

        Bytes program;
        std::string message;

        if (!compiler.Compile(source, "cs_6_0", program, message)) {
            printf("  %s\n", message.c_str());
            return false;
        }

        std::vector<uint32_t> entries(step.program.entry + 1, ModernProgramsTest::NO_PROGRAM);
        entries[step.program.entry] = 0;
        files[name] = ModernProgramsTest::MakeContainer({ program }, entries);
    }

    return true;
}

std::shared_ptr<TranslatedPrograms> MakePrograms(Files files) {
    return std::make_shared<TranslatedPrograms>([files = std::move(files)](const std::string& name, size_t most, std::vector<std::byte>& bytes) {
        const auto found = files.find(name);
        bytes = found != files.end() && found->second.size() <= most ? found->second : Bytes();
        return !bytes.empty();
    }, std::string());
}

/** A picture, and what smooths it. */
class Smoothed {
    public:
    Smoothed(Test& test, Files files) : m_test(test) {
        this->m_pass.Create(test.context, test.frames, test.bindless, test.pipelines, MakePrograms(std::move(files)));
    }

    ~Smoothed() {
        this->m_test.frames.Finish();
        this->m_pass.Destroy();
        this->Drop();
    }

    void MakePicture(uint32_t width, uint32_t height) {
        this->m_test.frames.Finish();
        this->Drop();
        ImageDesc desc;
        desc.format = VK_FORMAT_B8G8R8A8_UNORM;
        desc.width = width;
        desc.height = height;
        desc.usage = SmoothingPass::PICTURE_USAGE | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        desc.name = "Picture to smooth";
        this->m_picture = this->m_test.context.CreateImage(desc);
        this->m_readback = this->m_test.context.CreateBuffer(static_cast<VkDeviceSize>(width) * height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Readback, "Smoothed pixels");
    }

    /// Frames until the pass can draw or has nothing on its way, 20 seconds at most.
    bool WaitUntilReady(const Modern::SmoothingSettings& settings = {}) {
        for (uint32_t i = 0; i < 20000; i++) {
            if (this->m_pass.Prepare(settings, this->m_picture)) {
                return true;
            }

            if (!this->m_pass.Waiting()) {
                return false;
            }

            this->m_test.frames.Submit();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        return false;
    }

    /// Two frames in a row, the second one with the parts the first one leaves. @return the pixels of the second
    Pixels Smooth(const Pixels& pixels) {
        Pixels result;

        for (uint32_t frame = 0; frame < 2; frame++) {
            const bool isReady = this->m_pass.Prepare({}, this->m_picture);
            const VkCommandBuffer commands = this->m_test.frames.Commands();
            const VkDeviceSize bytes = pixels.size() * sizeof(uint32_t);
            const Slice slice = this->m_test.frames.Upload(bytes, 16);
            memcpy(slice.data, pixels.data(), bytes);
            VkBufferImageCopy region = {};
            region.bufferOffset = slice.offset;
            region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            region.imageExtent = { this->m_picture.width, this->m_picture.height, 1 };
            Transition(commands, this->m_picture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
            vkCmdCopyBufferToImage(commands, slice.buffer, this->m_picture.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

            if (isReady) {
                this->m_pass.Draw(commands, this->m_picture);
            }

            Transition(commands, this->m_picture, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);

            if (frame == 0) {
                this->m_test.frames.Submit();
                continue;
            }

            region.bufferOffset = 0;
            vkCmdCopyImageToBuffer(commands, this->m_picture.handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, this->m_readback.handle, 1, &region);
            VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
            VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
            dependency.memoryBarrierCount = 1;
            dependency.pMemoryBarriers = &barrier;
            vkCmdPipelineBarrier2(commands, &dependency);
            this->m_test.frames.Finish();
            result.resize(pixels.size());
            memcpy(result.data(), this->m_readback.mapped, bytes);
        }

        return result;
    }

    SmoothingPass m_pass;
    Image m_picture;

    private:
    void Drop() {
        this->m_test.context.DestroyImage(this->m_picture);
        this->m_test.context.DestroyBuffer(this->m_readback);
    }

    Test& m_test;
    Buffer m_readback;
};

/// A red rectangle on gray becomes green, and nothing else changes.
bool IsRectangleSmoothed(Smoothed& smoothed) {
    const uint32_t width = smoothed.m_picture.width;
    const uint32_t height = smoothed.m_picture.height;
    Pixels pixels(static_cast<size_t>(width) * height, GRAY);
    Pixels wanted = pixels;

    // Up to the last pixel of the picture, and few enough for the shortest list.
    for (uint32_t y = height - height / 4; y < height; y++) {
        for (uint32_t x = width - width / 4; x < width; x++) {
            pixels[y * width + x] = RED;
            wanted[y * width + x] = GREEN;
        }
    }

    return smoothed.Smooth(pixels) == wanted;
}

void CheckMadePrograms(Test& test, const Files& files) {
    Smoothed smoothed(test, files);
    smoothed.MakePicture(97, 61);
    Expect(!smoothed.m_pass.Prepare({ Modern::SMOOTHING_OFF }, smoothed.m_picture) && !smoothed.m_pass.Waiting() && !smoothed.m_pass.Bytes(), "with the smoothing off nothing is asked for and nothing is made");
    Expect(smoothed.WaitUntilReady(), "the programs that smooth are made from files");
    const uint64_t bytes = smoothed.m_pass.Bytes();
    Expect(bytes >= Modern::SmoothingBytes({}, 97, 61) && bytes < Modern::SmoothingBytes({}, 97, 61) + 4096, "the smoothing takes the bytes of its parts");
    Expect(IsRectangleSmoothed(smoothed), "each step finds what the one before it left, and only what was found is written");
    smoothed.MakePicture(320, 200);
    Expect(smoothed.m_pass.Prepare({}, smoothed.m_picture) && smoothed.m_pass.Bytes() > bytes && IsRectangleSmoothed(smoothed), "and so in a picture of another size");

    // More than the lists hold: the programs write behind their ends.
    const Pixels all = smoothed.Smooth(Pixels(320 * 200, RED));
    const bool isKnown = std::ranges::all_of(all, [](uint32_t pixel) { return pixel == RED || pixel == GREEN; });
    Expect(isKnown && std::ranges::count(all, GREEN) != 0 && !test.frames.Lost(), "lists that are too short lose some of it, and nothing else");
    Expect(IsRectangleSmoothed(smoothed), "and the next picture is right again");
    smoothed.m_pass.Leave();
    Expect(!smoothed.m_pass.Bytes(), "the memory of the smoothing is given back");
    test.frames.Submit();
    Expect(smoothed.m_pass.Prepare({}, smoothed.m_picture) && IsRectangleSmoothed(smoothed), "and taken again");
    const auto now = std::chrono::steady_clock::now();
    smoothed.m_pass.Update(now);
    smoothed.m_pass.Update(now + SmoothingPass::KEPT_FOR / 2);
    const bool isKept = smoothed.m_pass.Bytes() != 0;
    smoothed.m_pass.Update(now + SmoothingPass::KEPT_FOR * 2);
    Expect(isKept && !smoothed.m_pass.Bytes(), "it goes some seconds after the last picture");
    test.frames.Submit();
    const bool isMade = smoothed.m_pass.Prepare({}, smoothed.m_picture) && smoothed.m_pass.Bytes();
    smoothed.m_pass.Update(now);
    smoothed.m_pass.Update(now + SmoothingPass::KEPT_FOR * 2);
    Expect(isMade && !smoothed.m_pass.Bytes(), "also when the only picture was the one it was made for");
}

/// White above a line that climbs slowly, black below: the stairs of the line get grays, and the rest stays.
void CheckPlayersPrograms(Test& test, const std::filesystem::path& folder) {
    Files files;
    const Modern::SmoothingPlan plan = Modern::PlanSmoothing({}, 256, 128);

    for (uint32_t i = 0; i < plan.stepCount; i++) {
        if (plan.steps[i].stage != SmoothingStage::Clear) {
            const std::string name = TranslatedPrograms::FileName(plan.steps[i].program.container, plan.steps[i].program.stage);
            files[name] = ModernProgramsTest::ReadFile(folder / name);
        }
    }

    Smoothed smoothed(test, files);
    smoothed.MakePicture(256, 128);
    Pixels pixels(256 * 128, 0xFF000000);

    for (uint32_t y = 0; y < 128; y++) {
        for (uint32_t x = 0; x < 256; x++) {
            pixels[y * 256 + x] = y < 40 + x / 8 ? 0xFFFFFFFF : 0xFF000000;
        }
    }

    Expect(smoothed.WaitUntilReady(), "the programs of the player's files that smooth are made");
    const Pixels result = smoothed.Smooth(pixels);
    uint32_t grays = 0;
    uint32_t others = 0;

    for (uint32_t y = 0; y < 128; y++) {
        for (uint32_t x = 0; x < 256; x++) {
            const uint32_t blue = result[y * 256 + x] & 0xFF;
            const bool isBeside = y + 1 >= 40 + x / 8 && y <= 40 + x / 8;
            grays += isBeside && blue > 8 && blue < 247;
            others += !isBeside && result[y * 256 + x] != pixels[y * 256 + x];
        }
    }

    printf("  the edge of a player's programs: %u pixels between black and white, %u changed elsewhere\n", grays, others);
    Expect(grays > 100 && others < 16, "they smooth the stairs of a line, and leave the rest");
}

} // namespace

void CheckSmoothing(Test& test, const char* folder) {
    {
        SmoothingPass pass;
        pass.Create(test.context, test.frames, test.bindless, test.pipelines, nullptr);
        const char* const lacks = pass.Lacks(VK_FORMAT_B8G8R8A8_UNORM, 1920, 1080);
        const Features had = test.context.m_features;
        test.context.m_features.storageWithoutFormat = false;
        Expect(pass.Lacks(VK_FORMAT_B8G8R8A8_UNORM, 1920, 1080), "a card that cannot write a picture without its format does not smooth");
        test.context.m_features = had;
        test.context.m_features.boundedBuffers = test.context.m_features.boundedPipelines = false;
        Expect(pass.Lacks(VK_FORMAT_B8G8R8A8_UNORM, 1920, 1080), "nor does one without bounds for its buffers");
        test.context.m_features = had;
        pass.Destroy();

        if (lacks) {
            printf("skipped: the smoothing of the edges, there is no %s\n", lacks);
            return;
        }
    }

    {
        Smoothed smoothed(test, {});
        smoothed.MakePicture(64, 64);
        Expect(!smoothed.WaitUntilReady() && !smoothed.m_pass.Waiting() && !smoothed.m_pass.Bytes(), "without the files nothing is smoothed, and no memory is taken");
    }

    Files files;
    Expect(MakeFiles(files), "the small programs that smooth are compiled");
    CheckMadePrograms(test, files);

    if (folder) {
        CheckPlayersPrograms(test, folder);
    }
}
