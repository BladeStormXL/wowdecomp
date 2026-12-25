#include "engine/graphics/device/vulkan/GroundLighting.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <Shaders/GroundLampsPs.h>
#include <Shaders/GroundLampsVs.h>
#include <Shaders/GroundShadowPs.h>
#include <Shaders/GroundShadowVs.h>

namespace GxVk {

namespace {

constexpr const char* NAMES[GroundLighting::PICTURES] = { "Ground shadow picture", "Ground lamp picture" };

/// What a picture has where nothing is said: all of the light arrives, and there is no lamp.
constexpr VkClearColorValue NOTHING[GroundLighting::PICTURES] = { { { 1.0f, 1.0f, 0.0f, 1.0f } }, { { 0.0f, 0.0f, 0.0f, 1.0f } } };

/// Of a picture, for one of the view.
uint32_t PictureSide(uint32_t side, float scale, uint32_t most) {
    const float scaled = std::round(static_cast<float>(side) * scale);
    return static_cast<uint32_t>(std::clamp(scaled, 1.0f, static_cast<float>(most)));
}

} // namespace

void GroundLighting::Create(Context& context, Frames& frames, Pipelines& programs, GroundPipelines& pipelines, VkPipelineLayout layout) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_programs = &programs;
    this->m_pipelines = &pipelines;
    this->m_layout = layout;
    // Half the memory where the card draws into it. Every card has the other.
    constexpr VkFormatFeatureFlags NEEDED = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    const bool hasSmall = (context.ImageFeatures(VK_FORMAT_B10G11R11_UFLOAT_PACK32, "R11G11B10") & NEEDED) == NEEDED;
    this->m_lampFormat = hasSmall ? VK_FORMAT_B10G11R11_UFLOAT_PACK32 : VK_FORMAT_R16G16B16A16_SFLOAT;
}

void GroundLighting::Destroy() {
    if (!this->m_context) {
        return;
    }

    for (State& state : this->m_pictures) {
        this->m_context->DestroyImage(state.image);
        state = {};
    }

    this->m_context->DestroyImage(this->m_depth);
    this->m_refused = 0;
    this->m_hasWork = false;
    this->m_context = nullptr;
}

void GroundLighting::Leave(Image& image) {
    if (image.handle) {
        this->m_frames->Retire(image);
        image = {};
    }
}

void GroundLighting::Release() {
    for (State& state : this->m_pictures) {
        this->Leave(state.image);
        state = {};
    }

    this->Leave(this->m_depth);
    this->m_refused = 0;
    this->m_hasWork = false;
}

VkFormat GroundLighting::Format(uint32_t picture) const {
    return picture == Shadow ? VK_FORMAT_R8G8_UNORM : this->m_lampFormat;
}

VkPipeline GroundLighting::FindPipeline(uint32_t picture) {
    PipelineDesc desc;

    if (picture == Shadow) {
        desc.vertex = this->m_programs->GetProgram(Shaders::GroundShadowVs, sizeof(Shaders::GroundShadowVs), "GroundShadowVs", nullptr, 0);
        desc.pixel = this->m_programs->GetProgram(Shaders::GroundShadowPs, sizeof(Shaders::GroundShadowPs), "GroundShadowPs", nullptr, 0);
    } else {
        desc.vertex = this->m_programs->GetProgram(Shaders::GroundLampsVs, sizeof(Shaders::GroundLampsVs), "GroundLampsVs", nullptr, 0);
        desc.pixel = this->m_programs->GetProgram(Shaders::GroundLampsPs, sizeof(Shaders::GroundLampsPs), "GroundLampsPs", nullptr, 0);
    }

    if (!desc.vertex || !desc.pixel) {
        return VK_NULL_HANDLE;
    }

    desc.attributeCount = 2;
    desc.attributes[0] = { GXVK_GROUND_POSITION, 0, offsetof(GroundVertexGpu, x), VK_FORMAT_R32G32B32_SFLOAT };
    desc.attributes[1] = { GXVK_GROUND_NORMAL, 0, offsetof(GroundVertexGpu, normal), VK_FORMAT_R8G8B8A8_SNORM };
    desc.colorFormat = this->Format(picture);
    desc.depthFormat = this->m_context->m_depthFormat;
    return this->m_pipelines->Get(desc);
}

void GroundLighting::MakeImages(uint32_t width, uint32_t height, double time) {
    const auto isOther = [width, height](const Image& image) { return image.handle && (image.width != width || image.height != height); };
    const auto make = [this, width, height](Image& image, VkFormat format, VkImageUsageFlags usage, const char* name) {
        if (image.handle || this->m_refused) {
            return;
        }

        ImageDesc desc;
        desc.format = format;
        desc.width = width;
        desc.height = height;
        desc.usage = usage;
        desc.name = name;
        image = this->m_context->CreateImage(desc);

        if (!image.handle) {
            this->m_refused = REFUSED_VIEWS;
        }
    };

    if (this->m_refused) {
        this->m_refused--;
    }

    if (isOther(this->m_depth)) {
        this->Leave(this->m_depth);
    }

    bool hasUse = false;

    for (uint32_t i = 0; i < PICTURES; i++) {
        State& state = this->m_pictures[i];

        if (isOther(state.image) || time - state.lastWanted > KEPT_SECONDS) {
            this->Leave(state.image);
        }

        hasUse |= state.image.handle || state.wanted || state.wantedNext;

        if (state.wanted || state.wantedNext) {
            make(this->m_depth, this->m_context->m_depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, "Ground lighting depth");
        }

        // One without a depth would have nobody to draw it.
        if ((state.wanted || state.wantedNext) && this->m_depth.handle && !state.image.handle) {
            make(state.image, this->Format(i), VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, NAMES[i]);
            state.flat = false;
        }

        state.wantedNext = false;
    }

    if (!hasUse) {
        this->Leave(this->m_depth);
    }
}

void GroundLighting::Prepare(const GroundLightingView& view, std::span<const GroundLightingChunk> chunks, bool first) {
    this->m_hasWork = false;

    // A window that is minimised has no size: what there is stays for when it is back.
    if (!this->m_context || !view.width || !view.height) {
        return;
    }

    this->m_pictures[Shadow].wanted = view.hasShadow && !chunks.empty();
    this->m_pictures[Lamps].wanted = view.hasLamps && !chunks.empty();
    bool draws = false;

    for (State& state : this->m_pictures) {
        // The time that starts again is earlier than the last one.
        state.lastWanted = state.wanted ? view.time : std::min(state.lastWanted, view.time);
    }

    if (first) {
        const uint32_t most = this->m_context->m_properties.limits.maxImageDimension2D;
        this->MakeImages(PictureSide(view.width, view.scale, most), PictureSide(view.height, view.scale, most), view.time);
    }

    for (uint32_t i = 0; i < PICTURES; i++) {
        State& state = this->m_pictures[i];
        state.wantedNext |= state.wanted && !state.image.handle && !first;
        // Asked for while there is no image too: it is ready when there is one.
        state.pipeline = state.wanted ? this->FindPipeline(i) : VK_NULL_HANDLE;
        state.pipeline = state.image.handle ? state.pipeline : VK_NULL_HANDLE;
        draws |= state.pipeline != VK_NULL_HANDLE;
    }

    if (draws) {
        const VkDeviceSize commandBytes = chunks.size() * sizeof(VkDrawIndexedIndirectCommand);
        this->m_commands = this->m_frames->Upload(commandBytes, 16);
        const Slice places = this->m_frames->Upload(chunks.size() * sizeof(GroundLightingDraw), 16);

        if (this->m_commands.data && places.data) {
            uint8_t* command = this->m_commands.data;
            uint8_t* place = places.data;

            for (const GroundLightingChunk& chunk : chunks) {
                const VkDrawIndexedIndirectCommand draw = { chunk.indexCount, 1, chunk.firstIndex, chunk.firstVertex, 0 };
                const GroundLightingDraw values = { { chunk.middle[0], chunk.middle[1], chunk.middle[2] }, 0 };
                memcpy(command, &draw, sizeof(draw));
                memcpy(place, &values, sizeof(values));
                command += sizeof(draw);
                place += sizeof(values);
            }

            this->m_push = {};
            this->m_push.view = view.view;
            this->m_push.tables.address = view.tables;
            this->m_push.draws.address = places.address;
            std::copy(view.shift.begin(), view.shift.end(), this->m_push.shift);
            this->m_push.light = view.light;
            this->m_push.lampsOfChunk = std::min(view.lampsOfChunk, static_cast<uint32_t>(GXVK_GROUND_MOST_LAMPS));
            this->m_chunks = static_cast<uint32_t>(chunks.size());
            this->m_width = static_cast<float>(view.width);
            this->m_height = static_cast<float>(view.height);
        } else {
            for (State& state : this->m_pictures) {
                state.pipeline = VK_NULL_HANDLE;
            }
        }
    }

    for (const State& state : this->m_pictures) {
        this->m_hasWork |= state.image.handle && (state.pipeline || !state.flat);
    }
}

void GroundLighting::DrawPicture(VkCommandBuffer commands, uint32_t picture, bool clearsDepth, bool keepsDepth) {
    State& state = this->m_pictures[picture];
    Transition(commands, state.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo color = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = state.image.targetViews[0];
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = NOTHING[picture];
    VkRenderingAttachmentInfo depth = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };

    if (state.pipeline) {
        Transition(commands, this->m_depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        depth.imageView = this->m_depth.targetViews[0];
        depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depth.loadOp = clearsDepth ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        depth.storeOp = keepsDepth ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.clearValue.depthStencil = { 1.0f, 0 };
    }

    VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    rendering.renderArea.extent = { state.image.width, state.image.height };
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    rendering.pDepthAttachment = state.pipeline ? &depth : nullptr;
    vkCmdBeginRendering(commands, &rendering);

    if (state.pipeline) {
        constexpr uint32_t COMMAND_BYTES = sizeof(VkDrawIndexedIndirectCommand);
        const uint32_t most = this->m_context->m_properties.limits.maxDrawIndirectCount;
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, state.pipeline);
        vkCmdSetScissor(commands, 0, 1, &rendering.renderArea);
        vkCmdSetDepthWriteEnable(commands, clearsDepth);

        for (uint32_t done = 0; done < this->m_chunks;) {
            const uint32_t count = std::min(this->m_chunks - done, most);
            vkCmdPushConstants(commands, this->m_layout, Bindless::PUSH_STAGES, offsetof(GroundLightingPush, firstDraw), sizeof(done), &done);
            vkCmdDrawIndexedIndirect(commands, this->m_commands.buffer, this->m_commands.offset + static_cast<VkDeviceSize>(done) * COMMAND_BYTES, count, COMMAND_BYTES);
            done += count;
        }
    }

    vkCmdEndRendering(commands);
    Transition(commands, state.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    state.flat = !state.pipeline;
    (state.pipeline ? this->m_drawn : this->m_cleared)++;
}

void GroundLighting::Draw(VkCommandBuffer commands, const VkViewport& viewport, VkBuffer vertices, VkBuffer indices) {
    if (!this->m_hasWork) {
        return;
    }

    this->m_hasWork = false;
    const bool drawsShadow = this->m_pictures[Shadow].pipeline;
    const bool drawsLamps = this->m_pictures[Lamps].pipeline;

    if (drawsShadow || drawsLamps) {
        // Where a pixel of the view reads the picture.
        const Image& image = this->m_pictures[drawsShadow ? Shadow : Lamps].image;
        const float across = static_cast<float>(image.width) / this->m_width;
        const float down = static_cast<float>(image.height) / this->m_height;
        const VkViewport place = { viewport.x * across, viewport.y * down, viewport.width * across, viewport.height * down, viewport.minDepth, viewport.maxDepth };
        const VkDeviceSize offset = 0;
        const VkDeviceSize stride = sizeof(GroundVertexGpu);
        const float blend[4] = {};
        vkCmdSetViewport(commands, 0, 1, &place);
        // The side the ground shows.
        vkCmdSetCullMode(commands, VK_CULL_MODE_FRONT_BIT);
        vkCmdSetPrimitiveTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
        vkCmdSetDepthTestEnable(commands, VK_TRUE);
        vkCmdSetDepthCompareOp(commands, VK_COMPARE_OP_LESS_OR_EQUAL);
        vkCmdSetDepthBiasEnable(commands, VK_FALSE);
        vkCmdSetDepthBias(commands, 0.0f, 0.0f, 0.0f);
        vkCmdSetBlendConstants(commands, blend);
        vkCmdBindVertexBuffers2(commands, 0, 1, &vertices, &offset, nullptr, &stride);
        vkCmdBindIndexBuffer(commands, indices, 0, VK_INDEX_TYPE_UINT16);
        vkCmdPushConstants(commands, this->m_layout, Bindless::PUSH_STAGES, 0, sizeof(this->m_push), &this->m_push);
    }

    for (uint32_t i = 0; i < PICTURES; i++) {
        const State& state = this->m_pictures[i];

        if (state.image.handle && (state.pipeline || !state.flat)) {
            // The second one has the depth of the first.
            this->DrawPicture(commands, i, i == Shadow || !drawsShadow, i == Shadow && drawsLamps);
        }
    }
}

VkDeviceSize GroundLighting::Bytes() const {
    VkDeviceSize bytes = 0;

    for (const Image* image : { &this->m_pictures[Shadow].image, &this->m_pictures[Lamps].image, &this->m_depth }) {
        if (image->handle) {
            VkMemoryRequirements needed;
            vkGetImageMemoryRequirements(this->m_context->m_device, image->handle, &needed);
            bytes += needed.size;
        }
    }

    return bytes;
}

} // namespace GxVk
