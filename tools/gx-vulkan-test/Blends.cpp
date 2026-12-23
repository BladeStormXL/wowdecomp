// One pipeline whose program says what it hides of what is below, instead of one for each blend.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "Shaders/LayerJoinedPs.h"
#include "Shaders/LayerPs.h"
#include "Shaders/LayerVs.h"
#include "tools/gx-vulkan-test/Test.h"

using namespace GxVk;

static constexpr uint32_t LAYERS = 64;
/// ADDS of Blends.hlsl.
static constexpr uint32_t ADDS = 0x10000;

/// Layers that hide and layers that add, in no order.
static std::vector<uint8_t> DrawLayers(Test& test, VkPipeline over, VkPipeline add) {
    const VkCommandBuffer commands = test.BeginPass();
    vkCmdSetPrimitiveTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);

    for (uint32_t i = 0; i < LAYERS; i++) {
        const bool adds = (i * 2654435761u >> 28) & 1;
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, adds ? add : over);
        vkCmdDraw(commands, 3, 1, 0, i | (adds ? ADDS : 0));
    }

    vkCmdEndRendering(commands);
    test.ReadBack();
    return { test.Pixel(0, 0), test.Pixel(0, test.color.height) };
}

void CheckBlends(Test& test) {
    if (!test.context.m_features.dualSourceBlend) {
        puts("  this GPU has no blend of two sources");
        return;
    }

    PipelineDesc desc;
    desc.vertex = test.pipelines.GetProgram(Shaders::LayerVs, sizeof(Shaders::LayerVs), "LayerVs", nullptr, 0);
    desc.pixel = test.pipelines.GetProgram(Shaders::LayerPs, sizeof(Shaders::LayerPs), "LayerPs", nullptr, 0);
    desc.colorFormat = test.desc.colorFormat;
    desc.depthFormat = test.desc.depthFormat;
    desc.blend = true;
    desc.source = VK_BLEND_FACTOR_SRC_ALPHA;
    desc.destination = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    const VkPipeline over = test.pipelines.Get(desc);
    desc.destination = VK_BLEND_FACTOR_ONE;
    const VkPipeline add = test.pipelines.Get(desc);
    desc.destination = VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR;
    desc.pixel = test.pipelines.GetProgram(Shaders::LayerJoinedPs, sizeof(Shaders::LayerJoinedPs), "LayerJoinedPs", nullptr, 0);
    const VkPipeline joined = test.pipelines.Get(desc);

    const std::vector<uint8_t> two = DrawLayers(test, over, add);
    const std::vector<uint8_t> one = DrawLayers(test, joined, joined);
    int32_t most = 0;
    size_t apart = 0;

    for (size_t i = 0; i < two.size(); i++) {
        const int32_t difference = abs(two[i] - one[i]);
        most = std::max(most, difference);
        apart += difference != 0;
    }

    printf("  %u layers: %zu of %zu channels apart, by %d at most\n", LAYERS, apart, two.size(), most);
    Expect(most <= 1, "one pipeline of two sources gives the picture of two blends");
}
