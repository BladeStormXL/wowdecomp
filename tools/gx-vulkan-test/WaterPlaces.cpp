// Where the programs of the water read the pictures of the screen: each pixel its own, with the viewport of the device.
#include <array>
#include <cstdio>
#include <cstring>
#include <vector>
#include "Shaders/LayerPs.h"
#include "Shaders/LayerVs.h"
#include "Shaders/ReadFromClipPs.h"
#include "Shaders/ReadFromClipVs.h"
#include "engine/graphics/device/modern-programs/Water.h"
#include "engine/graphics/device/vulkan/ViewportRect.h"
#include "engine/graphics/device/vulkan/WaterRendererVulkan.h"
#include "tools/gx-vulkan-test/Test.h"

using namespace GxVk;

namespace {

namespace Modern = ModernPrograms;

// As a screen has them, no power of two: the places are then not whole in a float.
constexpr uint32_t WIDTH = 1366;
constexpr uint32_t HEIGHT = 768;
/// Where the pixel block of the water has the way from the clip space to the pictures.
constexpr size_t TO_PICTURE_AT = 26 * 16;

struct ReadFromClip {
    std::array<float, 4> toPicture;
    uint32_t image = 0;
    uint32_t sampler = 0;
};

/// What the block of a view tells the program of the water.
std::array<float, 4> ToPicture(const Modern::WaterView& view) {
    Modern::SceneFrame frame;
    frame.frame.width = WIDTH;
    frame.frame.height = HEIGHT;
    std::array<std::byte, Modern::WATER_PIXEL_BLOCK_BYTES> block = {};
    std::array<float, 4> row = {};

    if (Modern::FillWaterPixel(frame, view, Modern::ChooseWater({}, {}, false, false), {}, {}, {}, block)) {
        memcpy(row.data(), block.data() + TO_PICTURE_AT, sizeof(row));
    }

    return row;
}

/// How many pixels of the picture come back as another one.
uint32_t CountOthers(Test& test, VkPipeline reader, const ReadFromClip& push, const std::vector<uint8_t>& picture) {
    const VkCommandBuffer commands = test.BeginPass();
    const CBoundingBox whole = { { 0.0f, 1.0f }, { 0.0f, 1.0f }, { 0.0f, 1.0f } };
    const VkViewport viewport = ViewportRect(whole, WIDTH, HEIGHT, true).ForDraws(0.0f, 1.0f);
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetPrimitiveTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, reader);
    vkCmdPushConstants(commands, test.bindless.Layout(), Bindless::PUSH_STAGES, 0, sizeof(push), &push);
    vkCmdDraw(commands, 3, 1, 0, 0);
    vkCmdEndRendering(commands);
    test.ReadBack();
    uint32_t others = 0;

    for (size_t i = 0; i < picture.size(); i += 4) {
        others += memcmp(test.readback.mapped + i, picture.data() + i, 4) != 0;
    }

    return others;
}

} // namespace

void CheckWaterPlaces(Test& test) {
    test.MakeTargets(WIDTH, HEIGHT);
    PipelineDesc desc;
    desc.vertex = test.pipelines.GetProgram(Shaders::LayerVs, sizeof(Shaders::LayerVs), "LayerVs", nullptr, 0);
    desc.pixel = test.pipelines.GetProgram(Shaders::LayerPs, sizeof(Shaders::LayerPs), "LayerPs", nullptr, 0);
    desc.colorFormat = test.desc.colorFormat;
    desc.depthFormat = test.desc.depthFormat;
    const VkPipeline writer = test.pipelines.Get(desc);
    desc.vertex = test.pipelines.GetProgram(Shaders::ReadFromClipVs, sizeof(Shaders::ReadFromClipVs), "ReadFromClipVs", nullptr, 0);
    desc.pixel = test.pipelines.GetProgram(Shaders::ReadFromClipPs, sizeof(Shaders::ReadFromClipPs), "ReadFromClipPs", nullptr, 0);
    const VkPipeline reader = test.pipelines.Get(desc);
    ImageDesc image;
    image.width = WIDTH;
    image.height = HEIGHT;
    image.format = test.desc.colorFormat;
    image.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    image.name = "Picture of the screen";
    Image screen = test.context.CreateImage(image);

    // A colour of its own for every pixel.
    VkCommandBuffer commands = test.BeginPass();
    vkCmdSetPrimitiveTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, writer);
    vkCmdDraw(commands, 3, 1, 0, 1);
    vkCmdEndRendering(commands);
    test.ReadBack();
    const std::vector<uint8_t> picture(test.readback.mapped, test.readback.mapped + size_t(WIDTH) * HEIGHT * 4);
    commands = test.frames.Commands();
    Transition(commands, screen, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageCopy region = {};
    region.srcSubresource = region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.extent = { WIDTH, HEIGHT, 1 };
    vkCmdCopyImage(commands, test.color.handle, test.color.layout, screen.handle, screen.layout, 1, &region);
    Transition(commands, screen, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    SamplerDesc nearest;
    nearest.min = nearest.mag = VK_FILTER_NEAREST;
    ReadFromClip push = { ToPicture(WaterOnTargets({})), test.bindless.AddImage(screen.view), test.bindless.Sampler(nearest) };
    const uint32_t others = CountOthers(test, reader, push, picture);
    // The same without the half pixel says that the check sees the fault.
    Modern::WaterView between = WaterOnTargets({});
    between.viewportShift = 0.0f;
    push.toPicture = ToPicture(between);
    const uint32_t othersBetween = CountOthers(test, reader, push, picture);
    printf("  %u of %u pixels of the water read another pixel, %u without the half pixel of the viewport\n", others, WIDTH * HEIGHT, othersBetween);
    Expect(writer && reader && !others, "a pixel of the water reads the pictures of the screen at its own place");
    Expect(othersBetween > WIDTH * HEIGHT / 10, "without the half pixel of the viewport it reads its neighbours");
    test.bindless.RemoveImage(push.image);
    test.frames.Retire(screen);
}
