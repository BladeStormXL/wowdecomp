#include "engine/graphics/device/vulkan/SunMaps.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <Shaders/SunMapPs.h>
#include <Shaders/SunMapVs.h>
#include "engine/graphics/device/world-programs/SunMapsPush.h"

namespace GxVk {

namespace {

namespace Modern = ModernPrograms;

/// A picture of one layer would not be one of layers for the programs.
constexpr uint32_t LEAST_LAYERS = 2;
/// The programs read this many texels around a point.
constexpr float READ_AROUND = 3.0f;

/** Three rows of four: each gives a number of a place from its three numbers and 1. */
struct Affine {
    std::array<std::array<double, 4>, 3> rows = {};
};

Affine RowsOf(const Modern::Matrix& matrix) {
    Affine affine;

    for (uint32_t row = 0; row < 3; row++) {
        for (uint32_t i = 0; i < 4; i++) {
            affine.rows[row][i] = static_cast<double>(matrix.m[i * 4 + row]);
        }
    }

    return affine;
}

/// The way back. That of one that has none is full of numbers that are not finite.
Affine Back(const Affine& way) {
    const auto& a = way.rows;
    const auto minor = [&a](uint32_t row, uint32_t column) {
        const uint32_t row1 = (row + 1) % 3;
        const uint32_t row2 = (row + 2) % 3;
        const uint32_t column1 = (column + 1) % 3;
        const uint32_t column2 = (column + 2) % 3;
        return a[row1][column1] * a[row2][column2] - a[row1][column2] * a[row2][column1];
    };
    const double determinant = a[0][0] * minor(0, 0) + a[0][1] * minor(0, 1) + a[0][2] * minor(0, 2);
    Affine back;

    for (uint32_t row = 0; row < 3; row++) {
        for (uint32_t column = 0; column < 3; column++) {
            back.rows[row][column] = minor(column, row) / determinant;
            back.rows[row][3] -= back.rows[row][column] * a[column][3];
        }
    }

    return back;
}

std::array<double, 3> Through(const Affine& way, double x, double y, double z) {
    std::array<double, 3> place = {};

    for (uint32_t row = 0; row < 3; row++) {
        place[row] = way.rows[row][0] * x + way.rows[row][1] * y + way.rows[row][2] * z + way.rows[row][3];
    }

    return place;
}

/// First `first`, then `second`.
Affine Joined(const Affine& first, const Affine& second) {
    Affine joined;

    for (uint32_t row = 0; row < 3; row++) {
        for (uint32_t i = 0; i < 4; i++) {
            joined.rows[row][i] = i == 3 ? second.rows[row][3] : 0.0;

            for (uint32_t k = 0; k < 3; k++) {
                joined.rows[row][i] += second.rows[row][k] * first.rows[k][i];
            }
        }
    }

    return joined;
}

VkRect2D All(const Image& picture) {
    return { { 0, 0 }, { picture.width, picture.height } };
}

bool IsEmpty(const VkRect2D& area) {
    return !area.extent.width || !area.extent.height;
}

VkRect2D Both(const VkRect2D& a, const VkRect2D& b) {
    if (IsEmpty(a) || IsEmpty(b)) {
        return IsEmpty(a) ? b : a;
    }

    const int32_t left = std::min(a.offset.x, b.offset.x);
    const int32_t top = std::min(a.offset.y, b.offset.y);
    const int64_t right = std::max<int64_t>(a.offset.x + static_cast<int64_t>(a.extent.width), b.offset.x + static_cast<int64_t>(b.extent.width));
    const int64_t bottom = std::max<int64_t>(a.offset.y + static_cast<int64_t>(a.extent.height), b.offset.y + static_cast<int64_t>(b.extent.height));
    return { { left, top }, { static_cast<uint32_t>(right - left), static_cast<uint32_t>(bottom - top) } };
}

VkRect2D Common(const VkRect2D& a, const VkRect2D& b) {
    const int64_t left = std::max(a.offset.x, b.offset.x);
    const int64_t top = std::max(a.offset.y, b.offset.y);
    const int64_t right = std::min<int64_t>(a.offset.x + static_cast<int64_t>(a.extent.width), b.offset.x + static_cast<int64_t>(b.extent.width));
    const int64_t bottom = std::min<int64_t>(a.offset.y + static_cast<int64_t>(a.extent.height), b.offset.y + static_cast<int64_t>(b.extent.height));

    if (right <= left || bottom <= top) {
        return {};
    }

    return { { static_cast<int32_t>(left), static_cast<int32_t>(top) }, { static_cast<uint32_t>(right - left), static_cast<uint32_t>(bottom - top) } };
}

/// The texels of one map that see what another one holds, all of them where that is not known.
VkRect2D FindSeen(const Affine& fromOther, uint32_t size) {
    const VkRect2D all = { { 0, 0 }, { size, size } };
    std::array<double, 2> least = { 1.0, 1.0 };
    std::array<double, 2> most = { -1.0, -1.0 };

    for (uint32_t corner = 0; corner < 8; corner++) {
        const std::array<double, 3> place = Through(fromOther, corner & 1 ? 1.0 : -1.0, corner & 2 ? 1.0 : -1.0, corner & 4 ? 1.0 : 0.0);

        for (uint32_t axis = 0; axis < 2; axis++) {
            if (!std::isfinite(place[axis])) {
                return all;
            }

            least[axis] = std::min(least[axis], place[axis]);
            most[axis] = std::max(most[axis], place[axis]);
        }
    }

    const auto texel = [size](double place, double around) { return static_cast<int32_t>(std::clamp((place * 0.5 + 0.5) * size + around, 0.0, static_cast<double>(size))); };
    const int32_t left = texel(least[0], -1.0);
    const int32_t top = texel(least[1], -1.0);
    const int32_t right = texel(most[0], 2.0);
    const int32_t bottom = texel(most[1], 2.0);
    return right > left && bottom > top ? VkRect2D{ { left, top }, { static_cast<uint32_t>(right - left), static_cast<uint32_t>(bottom - top) } } : VkRect2D{};
}

/// The distance along the view up to which all that is in sight is in a map.
float FindFarthest(const Modern::Frame& frame, const Affine& toMap, float size) {
    const std::array<float, 16>& view = frame.groundToView.m;
    const std::array<float, 16>& clip = frame.viewToClip.m;
    // It turns and moves: what brings a place back is its other side.
    const auto toGround = [&view](const std::array<double, 3>& way, uint32_t axis) {
        return way[0] * static_cast<double>(view[axis * 4]) + way[1] * static_cast<double>(view[axis * 4 + 1]) + way[2] * static_cast<double>(view[axis * 4 + 2]);
    };
    const std::array<double, 3> back = { -static_cast<double>(view[12]), -static_cast<double>(view[13]), -static_cast<double>(view[14]) };
    const std::array<double, 3> eye = Through(toMap, toGround(back, 0), toGround(back, 1), toGround(back, 2));
    const double edge = 1.0 - static_cast<double>(2.0f * READ_AROUND / size);
    double farthest = std::numeric_limits<float>::max();

    for (uint32_t corner = 0; corner < 4; corner++) {
        const double x = ((corner & 1 ? 1.0 : -1.0) * static_cast<double>(clip[11]) - static_cast<double>(clip[8])) / static_cast<double>(clip[0]);
        const double y = ((corner & 2 ? 1.0 : -1.0) * static_cast<double>(clip[11]) - static_cast<double>(clip[9])) / static_cast<double>(clip[5]);
        const std::array<double, 3> way = { x, y, 1.0 };
        const std::array<double, 3> end = Through(toMap, toGround(way, 0) + toGround(back, 0), toGround(way, 1) + toGround(back, 1), toGround(way, 2) + toGround(back, 2));

        for (uint32_t axis = 0; axis < 2; axis++) {
            const double step = end[axis] - eye[axis];
            const double room = step > 0.0 ? edge - eye[axis] : edge + eye[axis];
            farthest = std::abs(eye[axis]) < edge ? std::min(farthest, room / std::max(std::abs(step), 1.0e-9)) : 0.0;
        }
    }

    // No number is no map.
    return farthest > 0.0 ? static_cast<float>(farthest) : 0.0f;
}

} // namespace

void SunMaps::Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& programs, GroundPipelines& pipelines) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_bindless = &bindless;
    this->m_programs = &programs;
    this->m_pipelines = &pipelines;
}

void SunMaps::Destroy() {
    if (this->m_context) {
        this->m_context->DestroyImage(this->m_picture);
    }

    this->m_slot = 0;
    this->m_layers = {};
    this->m_usedIn = this->m_refusedIn = 0;
    this->m_view = {};
    this->m_hasWork = false;
    this->m_pipeline = VK_NULL_HANDLE;
    this->m_context = nullptr;
}

void SunMaps::Leave() {
    if (this->m_picture.handle) {
        this->m_bindless->RemoveImage(this->m_slot);
        this->m_frames->Retire(this->m_picture);
        this->m_picture = {};
    }

    this->m_slot = 0;
    this->m_layers = {};
    this->m_hasWork = false;
}

bool SunMaps::Takes(uint32_t layer, uint32_t map) const {
    return !this->m_view.isWhole && (map < layer || (this->m_view.isFirstForMoving && !layer && map == 1));
}

bool SunMaps::Prepare(const SunMapsView& view) {
    this->m_hasWork = false;
    this->m_work = {};
    this->m_view = view;
    this->m_view.count = std::min(view.count, SunMapsView::MOST);

    for (uint32_t i = 0; i < this->m_view.count; i++) {
        const Image* const image = view.images[i];

        if (!image || !image->handle || image->format != this->m_context->m_depthFormat || image->width != view.images[0]->width || image->height != image->width) {
            this->m_view.count = 0;
        }
    }

    const uint64_t submission = this->m_frames->Current();

    if (!this->m_view.count) {
        if (this->m_usedIn + KEPT_FOR < submission) {
            this->Leave();
        }

        return false;
    }

    const uint32_t size = view.images[0]->width;
    const uint32_t layers = std::max(this->m_view.count, LEAST_LAYERS);
    this->m_usedIn = submission;

    if (this->m_picture.handle && (this->m_picture.width != size || this->m_picture.layers != layers)) {
        this->Leave();
    }

    if (!this->m_picture.handle) {
        if (this->m_refusedIn && this->m_refusedIn + KEPT_FOR > submission) {
            return false;
        }

        ImageDesc desc;
        desc.format = this->m_context->m_depthFormat;
        desc.width = desc.height = size;
        desc.layers = layers;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        desc.name = "Building sun maps";
        this->m_picture = this->m_context->CreateImage(desc);
        this->m_slot = this->m_picture.handle ? this->m_bindless->AddImage(this->m_picture.view) : 0;

        if (!this->m_slot) {
            this->Leave();
            this->m_refusedIn = submission;
            return false;
        }
    }

    if (!this->m_pipeline) {
        PipelineDesc desc;
        desc.vertex = this->m_programs->GetProgram(Shaders::SunMapVs, sizeof(Shaders::SunMapVs), "SunMapVs", nullptr, 0);
        desc.pixel = this->m_programs->GetProgram(Shaders::SunMapPs, sizeof(Shaders::SunMapPs), "SunMapPs", nullptr, 0);
        desc.depthFormat = this->m_picture.format;
        this->m_pipeline = desc.vertex && desc.pixel ? this->m_pipelines->Get(desc) : VK_NULL_HANDLE;
    }

    if (!this->m_pipeline) {
        // Read all the same, with no map in it.
        this->m_view.count = 0;
        this->m_hasWork = this->m_picture.layout == VK_IMAGE_LAYOUT_UNDEFINED;
        return true;
    }

    for (uint32_t i = 0; i < this->m_view.count; i++) {
        Layer& layer = this->m_layers[i];
        const Affine toLayer = RowsOf(this->m_view.toMap[i]);
        std::array<Source, SunMapsView::MOST> sources;
        VkRect2D others = {};

        for (uint32_t map = 0; map < this->m_view.count; map++) {
            if (map == i || this->Takes(i, map)) {
                sources[map] = { this->m_view.images[map]->number, this->m_view.images[map]->writes };
            }

            if (this->Takes(i, map)) {
                others = Both(others, FindSeen(Joined(Back(RowsOf(this->m_view.toMap[map])), toLayer), size));
            }
        }

        if (sources != layer.sources) {
            this->m_work[i] = { true, sources[i] == layer.sources[i] ? Both(others, layer.others) : All(this->m_picture) };
            this->m_work[i].wanted = !IsEmpty(this->m_work[i].area);
            this->m_hasWork |= this->m_work[i].wanted;
            layer.sources = sources;
            layer.others = others;
        }
    }

    return true;
}

void SunMaps::Draw(VkCommandBuffer commands) {
    if (!this->m_hasWork) {
        return;
    }

    this->m_hasWork = false;
    constexpr VkPipelineStageFlags2 DEPTH_STAGES = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    const auto toRead = [commands](Image& image) {
        Transition(commands, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    };
    const std::span<const Work> works = std::span(this->m_work).first(this->m_view.count);
    const uint32_t size = this->m_picture.width;
    Transition(commands, this->m_picture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);

    for (uint32_t i = 0; i < works.size(); i++) {
        const VkRect2D& area = works[i].area;

        if (works[i].wanted) {
            Image& map = *this->m_view.images[i];
            Transition(commands, map, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
            VkImageCopy copy = {};
            copy.srcSubresource = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1 };
            copy.dstSubresource = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, i, 1 };
            copy.srcOffset = copy.dstOffset = { area.offset.x, area.offset.y, 0 };
            copy.extent = { area.extent.width, area.extent.height, 1 };
            vkCmdCopyImage(commands, map.handle, map.layout, this->m_picture.handle, this->m_picture.layout, 1, &copy);
            this->m_texels += static_cast<uint64_t>(area.extent.width) * area.extent.height;
        }
    }

    for (uint32_t i = 0; i < works.size(); i++) {
        toRead(*this->m_view.images[i]);
    }

    Transition(commands, this->m_picture, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, DEPTH_STAGES, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

    if (this->m_pipeline) {
        const VkViewport viewport = { 0.0f, 0.0f, static_cast<float>(size), static_cast<float>(size), 0.0f, 1.0f };
        const float blend[4] = {};
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_pipeline);
        vkCmdSetViewport(commands, 0, 1, &viewport);
        vkCmdSetCullMode(commands, VK_CULL_MODE_NONE);
        vkCmdSetPrimitiveTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
        vkCmdSetDepthTestEnable(commands, VK_TRUE);
        vkCmdSetDepthWriteEnable(commands, VK_TRUE);
        vkCmdSetDepthCompareOp(commands, VK_COMPARE_OP_LESS);
        vkCmdSetDepthBiasEnable(commands, VK_FALSE);
        vkCmdSetDepthBias(commands, 0.0f, 0.0f, 0.0f);
        vkCmdSetBlendConstants(commands, blend);
    }

    for (uint32_t i = 0; i < works.size(); i++) {
        const bool isLast = i + 1 == works.size();

        if (!works[i].wanted || (!isLast && IsEmpty(this->m_layers[i].others))) {
            continue;
        }

        VkRenderingAttachmentInfo depth = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        depth.imageView = this->m_picture.targetViews[i];
        depth.imageLayout = this->m_picture.layout;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
        rendering.renderArea = works[i].area;
        rendering.layerCount = 1;
        rendering.pDepthAttachment = &depth;
        vkCmdBeginRendering(commands, &rendering);
        const Affine toLayer = RowsOf(this->m_view.toMap[i]);
        const Affine fromLayer = Back(toLayer);

        for (uint32_t map = 0; map < works.size(); map++) {
            if (!this->Takes(i, map)) {
                continue;
            }

            const Affine toMap = RowsOf(this->m_view.toMap[map]);
            const Affine fromMap = Joined(Back(toMap), toLayer);
            const VkRect2D area = Common(FindSeen(fromMap, size), works[i].area);

            if (IsEmpty(area)) {
                continue;
            }

            // Two maps drawn at two times have not quite the same light: the middle of their depth stands for all of it.
            const Affine seen = Joined(fromLayer, toMap);
            const auto row = [&seen](uint32_t axis, float4& to) {
                const std::array<double, 4>& from = seen.rows[axis];
                to[0] = static_cast<float>(from[0]);
                to[1] = static_cast<float>(from[1]);
                to[2] = static_cast<float>(from[3] + 0.5 * from[2]);
                to[3] = 0.0f;
            };
            SunMapsPush push = {};
            row(0, push.across);
            row(1, push.down);
            std::ranges::transform(fromMap.rows[2], std::begin(push.depth), [](double value) { return static_cast<float>(value); });
            push.image = this->m_view.slots[map];
            push.size = static_cast<float>(size);
            vkCmdSetScissor(commands, 0, 1, &area);
            vkCmdPushConstants(commands, this->m_bindless->Layout(), Bindless::PUSH_STAGES, 0, sizeof(push), &push);
            vkCmdDraw(commands, 3, 1, 0, 0);
            this->m_texels += static_cast<uint64_t>(area.extent.width) * area.extent.height;
        }

        if (isLast) {
            // Past the last map the programs read its border.
            VkClearAttachment clear = {};
            clear.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            clear.clearValue.depthStencil = { 1.0f, 0 };
            const int32_t end = static_cast<int32_t>(size) - 1;
            const VkRect2D sides[] = { { { 0, 0 }, { size, 1 } }, { { 0, end }, { size, 1 } }, { { 0, 0 }, { 1, size } }, { { end, 0 }, { 1, size } } };

            for (const VkRect2D& side : sides) {
                const VkClearRect rect = { Common(side, works[i].area), 0, 1 };

                if (!IsEmpty(rect.rect)) {
                    vkCmdClearAttachments(commands, 1, &clear, 1, &rect);
                }
            }
        }

        vkCmdEndRendering(commands);
    }

    toRead(this->m_picture);
}

Modern::BuildingShadows SunMaps::Shadows(const Modern::Frame& frame) const {
    Modern::BuildingShadows shadows;

    if (!this->m_slot) {
        return shadows;
    }

    shadows.count = this->m_view.count;
    shadows.size = static_cast<float>(this->m_picture.width);

    for (uint32_t i = 0; i < shadows.count; i++) {
        shadows.maps[i].toMap = this->m_view.toMap[i];
        const float given = this->m_view.farthest[i];
        shadows.maps[i].farthest = given > 0.0f ? given : FindFarthest(frame, RowsOf(this->m_view.toMap[i]), shadows.size);
    }

    return shadows;
}

VkDeviceSize SunMaps::Bytes() const {
    VkMemoryRequirements needed = {};

    if (this->m_picture.handle) {
        vkGetImageMemoryRequirements(this->m_context->m_device, this->m_picture.handle, &needed);
    }

    return needed.size;
}

} // namespace GxVk
