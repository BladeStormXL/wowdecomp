#include "engine/graphics/device/vulkan/BendingPass.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <utility>
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/vulkan/GroundMemory.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

namespace GxVk {

namespace {

namespace Modern = ModernPrograms;

constexpr VkFormat HEIGHTS_FORMAT = VK_FORMAT_R16_SFLOAT;
/// How far to the right and down the viewport of the draw over the screen moves it, as that of every draw of the client does.
constexpr float VIEWPORT_SHIFT = 0.5f;
/// Records of a stage: four views of a submission.
constexpr uint32_t MOST_RECORDS = 4 * (BendingPass::MOST_TEXTURES + 1) + 1;
constexpr VkDeviceSize STORAGE_ALIGNMENT = 256;
constexpr VkDeviceSize BLOCK_ALIGNMENT = 64;
/// Memory that was refused is asked for again this many submissions later, twice as many after each refusal, up to the last number.
constexpr uint64_t REFUSED_SUBMISSIONS = 60;
constexpr uint64_t MOST_REFUSED_SUBMISSIONS = 60 * 64;
/// The pixels of the heights around the particles that the draw over the screen may read: the neighbours, and those of its filter.
constexpr float BOX_MARGIN = 2.0f;
/// A pixel of a back buffer, whatever the order of its colours.
constexpr uint64_t COLOUR_BYTES = 4;

constexpr VkDeviceSize Aligned(VkDeviceSize bytes, VkDeviceSize alignment) {
    return (bytes + alignment - 1) & ~(alignment - 1);
}

constexpr VkDeviceSize RECORDS_OF_STAGE = Aligned(MOST_RECORDS * Modern::RECORD_BYTES, STORAGE_ALIGNMENT);
/// Where the blocks of a view stand, one after the other, then zeros for what no program reads.
constexpr VkDeviceSize SURFACE_AT = Aligned(Modern::BEND_PLACES_BYTES, BLOCK_ALIGNMENT);
constexpr VkDeviceSize SCREEN_AT = SURFACE_AT + Aligned(Modern::BEND_SURFACE_BYTES, BLOCK_ALIGNMENT);
constexpr VkDeviceSize APPLY_VERTEX_AT = SCREEN_AT + Aligned(Modern::BEND_SCREEN_BYTES, BLOCK_ALIGNMENT);
constexpr VkDeviceSize APPLY_PIXEL_AT = APPLY_VERTEX_AT + Aligned(Modern::BEND_APPLY_VERTEX_BYTES, BLOCK_ALIGNMENT);
constexpr VkDeviceSize PROJECTION_AT = APPLY_PIXEL_AT + Aligned(Modern::BEND_APPLY_PIXEL_BYTES, BLOCK_ALIGNMENT);
constexpr VkDeviceSize SCENE_AT = PROJECTION_AT + Aligned(Modern::PROJECTION_BYTES, BLOCK_ALIGNMENT);
constexpr VkDeviceSize ZEROS_AT = SCENE_AT + Aligned(Modern::BUILDING_SCENE_BYTES, BLOCK_ALIGNMENT);
/// The longest block of the other programs.
constexpr VkDeviceSize ZERO_BYTES = 4096;
constexpr VkDeviceSize BLOCKS_BYTES = ZEROS_AT + ZERO_BYTES;

static_assert(Modern::RECORDS_SET == GXVK_RECORDS_SET && Modern::RECORDS_BINDING == GXVK_PIXEL_RECORDS_BINDING && Modern::VERTEX_RECORDS_BINDING == GXVK_VERTEX_RECORDS_BINDING);

/**
 * The pixels of the scene that these particles may change: around their corners, or all where one is beside or behind the eye.
 *
 * @param margin  in pixels of the scene
 * @return without a width when there are none
 */
VkRect2D BoxOf(std::span<const Modern::BendVertex> vertices, const Modern::Matrix& viewToClip, const BendingScene& scene, float margin) {
    constexpr float NEAREST = 1.0e-4f;
    const std::array<float, 16>& m = viewToClip.m;
    const VkViewport& viewport = scene.viewport;
    float left = static_cast<float>(scene.width);
    float top = static_cast<float>(scene.height);
    float right = 0.0f;
    float bottom = 0.0f;

    for (const Modern::BendVertex& vertex : vertices) {
        const auto [x, y, z] = vertex.place;
        const float w = x * m[3] + y * m[7] + z * m[11] + m[15];

        // A place that is no number does not say where its triangle is.
        if (!(w > NEAREST)) {
            left = top = 0.0f;
            right = static_cast<float>(scene.width);
            bottom = static_cast<float>(scene.height);
            break;
        }

        const float across = viewport.x + ((x * m[0] + y * m[4] + z * m[8] + m[12]) / w + 1.0f) * 0.5f * viewport.width;
        const float down = viewport.y + ((x * m[1] + y * m[5] + z * m[9] + m[13]) / w + 1.0f) * 0.5f * viewport.height;
        left = std::min(left, across);
        right = std::max(right, across);
        top = std::min(top, down);
        bottom = std::max(bottom, down);
    }

    // Two numbers along an axis, held to the picture and to the scissor.
    const auto within = [margin](float first, float last, int32_t from, uint32_t extent, uint32_t size) {
        const int32_t least = std::clamp(from, 0, static_cast<int32_t>(size));
        const int32_t most = std::clamp(from + static_cast<int32_t>(extent), least, static_cast<int32_t>(size));
        const auto held = [&](float place) { return static_cast<int32_t>(std::clamp(place, static_cast<float>(least), static_cast<float>(most))); };
        return std::pair(held(std::floor(first - margin)), held(std::ceil(last + margin)));
    };
    const auto [x0, x1] = within(left, right, scene.scissor.offset.x, scene.scissor.extent.width, scene.width);
    const auto [y0, y1] = within(top, bottom, scene.scissor.offset.y, scene.scissor.extent.height, scene.height);

    if (x1 <= x0 || y1 <= y0) {
        return {};
    }

    return { { x0, y0 }, { static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0) } };
}

/// The pixels of a picture of half the size that a box of the whole one touches.
VkRect2D HalfOf(const VkRect2D& box) {
    const int32_t right = box.offset.x + static_cast<int32_t>(box.extent.width);
    const int32_t bottom = box.offset.y + static_cast<int32_t>(box.extent.height);
    const VkOffset2D from = { box.offset.x / 2, box.offset.y / 2 };
    return { from, { static_cast<uint32_t>((right + 1) / 2 - from.x), static_cast<uint32_t>((bottom + 1) / 2 - from.y) } };
}

} // namespace

void BendingPass::Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_bindless = &bindless;
    this->m_programs = std::move(programs);
    this->m_maker.Create(pipelines);
}

void BendingPass::Destroy() {
    if (!this->m_context) {
        return;
    }

    this->m_maker.Destroy();
    this->m_made.clear();

    // The slots go with the device.
    for (Picture* const picture : { &this->m_heights, &this->m_copy }) {
        this->m_context->DestroyImage(picture->image);
        *picture = {};
    }

    this->m_context->DestroyBuffer(this->m_records);
    // A null one is nothing to destroy.
    vkDestroyDescriptorPool(this->m_context->m_device, this->m_pool, nullptr);
    this->m_records = {};
    this->m_pool = VK_NULL_HANDLE;
    this->m_set = VK_NULL_HANDLE;
    this->m_isPending = false;
    this->m_submission = 0;
    this->m_vertices = {};
    this->m_drawn.clear();
    this->m_refusedIn = 0;
    this->m_isUsed = false;
    this->m_lastUsed.reset();
    this->m_programs.reset();
    this->m_context = nullptr;
}

void BendingPass::Release(Picture& picture) {
    if (picture.slot) {
        this->m_bindless->RemoveImage(picture.slot);
    }

    if (picture.image.handle) {
        this->m_frames->Retire(picture.image);
    }

    picture = {};
}

void BendingPass::Leave() {
    if (this->m_context) {
        this->Release(this->m_heights);
        this->Release(this->m_copy);
        this->m_isUsed = false;
        this->m_lastUsed.reset();
    }
}

void BendingPass::Update(std::chrono::steady_clock::time_point now) {
    if (this->m_isUsed) {
        this->m_isUsed = false;
        this->m_lastUsed = now;
    } else if (this->m_lastUsed && now - *this->m_lastUsed > KEPT_FOR) {
        this->Leave();
    }
}

uint64_t BendingPass::Bytes() const {
    constexpr uint64_t HEIGHT_BYTES = 2;
    const auto pixels = [](const Picture& picture) { return static_cast<uint64_t>(picture.image.width) * picture.image.height; };
    return pixels(this->m_heights) * HEIGHT_BYTES + pixels(this->m_copy) * COLOUR_BYTES;
}

BendingPass::Made BendingPass::FindPipeline(const Modern::ProgramPair& names, const TargetFormats& targets, bool isHeights) {
    auto made = std::ranges::find_if(this->m_made, [&](const Made& one) { return one.names == names && one.targets == targets; });

    if (made == this->m_made.end()) {
        this->m_made.push_back({ names, targets });
        made = this->m_made.end() - 1;
    }

    if (made->pipeline || made->isRefused) {
        return *made;
    }

    if (made->found.state == FoundPrograms::State::Later) {
        made->found = FindPlayerPrograms(*this->m_programs, this->m_maker, names);
        made->isRefused = made->found.state == FoundPrograms::State::Never;
    }

    if (made->found.state != FoundPrograms::State::Ready) {
        return *made;
    }

    PipelineDesc desc;
    desc.vertex = made->found.vertex;
    desc.pixel = made->found.pixel;
    desc.records = true;
    desc.SetTargets(targets);

    if (isHeights) {
        desc.attributeCount = 6;
        desc.attributes[0] = { 0, 0, offsetof(Modern::BendVertex, place), VK_FORMAT_R32G32B32_SFLOAT };
        desc.attributes[1] = { 1, 0, offsetof(Modern::BendVertex, colour), VK_FORMAT_R32G32B32A32_SFLOAT };
        desc.attributes[2] = { 2, 0, offsetof(Modern::BendVertex, first), VK_FORMAT_R32G32_SFLOAT };
        desc.attributes[3] = { 3, 0, offsetof(Modern::BendVertex, second), VK_FORMAT_R32G32_SFLOAT };
        desc.attributes[4] = { 4, 0, offsetof(Modern::BendVertex, third), VK_FORMAT_R32G32_SFLOAT };
        desc.attributes[5] = { 5, 0, offsetof(Modern::BendVertex, unread), VK_FORMAT_R32G32_SFLOAT };
        desc.blend = true;
        desc.source = VK_BLEND_FACTOR_SRC_ALPHA;
        desc.destination = VK_BLEND_FACTOR_ONE;
    } else {
        // The alpha that is there is kept.
        desc.writeMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    }

    made->pipeline = this->m_maker.Get(desc, &made->isRefused);
    return *made;
}

BendingPass::State BendingPass::FindBoth(const Modern::BendChoice& choice, const TargetFormats& targets, std::array<VkPipeline, 2>& pipelines) {
    this->m_isPending = false;

    if (!this->m_context || !this->m_programs || !choice.drawn) {
        return State::Never;
    }

    // Without a picture of the depth the heights are tested against the buffer of the scene, which then has to have one sample a pixel as they do.
    if (!choice.readsDepth && (targets.depth == VK_FORMAT_UNDEFINED || targets.samples != VK_SAMPLE_COUNT_1_BIT)) {
        return State::Never;
    }

    const TargetFormats heights = { HEIGHTS_FORMAT, choice.readsDepth ? VK_FORMAT_UNDEFINED : targets.depth };
    // Both are asked for before one is looked at.
    const Made first = this->FindPipeline(choice.heights, heights, true);
    const Made second = this->FindPipeline(choice.apply, targets, false);
    pipelines = { first.pipeline, second.pipeline };

    if (first.isRefused || second.isRefused) {
        return State::Never;
    }

    this->m_isPending = !first.pipeline || !second.pipeline;
    return this->m_isPending ? State::Loading : State::Ready;
}

BendingPass::State BendingPass::Find(const Modern::BendSettings& settings, const Modern::BendHas& has, const TargetFormats& targets) {
    std::array<VkPipeline, 2> pipelines;
    return this->FindBoth(Modern::ChooseBending(settings, has), targets, pipelines);
}

bool BendingPass::MakeRecords() {
    if (this->m_set) {
        return true;
    }

    const VkDevice device = this->m_context->m_device;

    if (!this->m_records.handle) {
        this->m_records = this->m_context->CreateBuffer(2 * RECORDS_OF_STAGE, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Bending records");

        if (!this->m_records.handle) {
            return false;
        }
    }

    if (!this->m_pool) {
        constexpr std::array<VkDescriptorPoolSize, 2> SIZES = Bindless::RecordsPoolSizes(1);
        VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        pool.maxSets = 1;
        pool.poolSizeCount = static_cast<uint32_t>(SIZES.size());
        pool.pPoolSizes = SIZES.data();

        if (!Check(vkCreateDescriptorPool(device, &pool, nullptr, &this->m_pool), "vkCreateDescriptorPool")) {
            this->m_pool = VK_NULL_HANDLE;
            return false;
        }
    }

    const VkDescriptorSetLayout setLayout = this->m_bindless->RecordsSetLayout();
    VkDescriptorSetAllocateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    info.descriptorPool = this->m_pool;
    info.descriptorSetCount = 1;
    info.pSetLayouts = &setLayout;

    if (!Check(vkAllocateDescriptorSets(device, &info, &this->m_set), "vkAllocateDescriptorSets")) {
        this->m_set = VK_NULL_HANDLE;
        return false;
    }

    // These programs read no lamp: the bindings of the lamps stay as they are.
    const VkDescriptorBufferInfo buffers[2] = { { this->m_records.handle, 0, RECORDS_OF_STAGE }, { this->m_records.handle, RECORDS_OF_STAGE, RECORDS_OF_STAGE } };
    constexpr uint32_t BINDINGS[2] = { GXVK_PIXEL_RECORDS_BINDING, GXVK_VERTEX_RECORDS_BINDING };
    VkWriteDescriptorSet writes[2] = {};

    for (uint32_t i = 0; i < 2; i++) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = this->m_set;
        writes[i].dstBinding = BINDINGS[i];
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[i].pBufferInfo = &buffers[i];
    }

    vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
    return true;
}

bool BendingPass::MakePictures(const BendingScene& scene) {
    ImageDesc heights;
    heights.format = HEIGHTS_FORMAT;
    heights.width = this->m_heightsSize.width;
    heights.height = this->m_heightsSize.height;
    heights.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    heights.name = "Bending heights";
    ImageDesc copy;
    copy.format = scene.targets.color;
    copy.width = scene.width;
    copy.height = scene.height;
    copy.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    copy.name = "Bending scene copy";
    const std::pair<Picture*, const ImageDesc*> wanted[] = { { &this->m_heights, &heights }, { &this->m_copy, &copy } };
    const auto isGood = [](const Picture& picture, const ImageDesc& desc) { return picture.slot && picture.image.format == desc.format && picture.image.width == desc.width && picture.image.height == desc.height; };

    if (std::ranges::all_of(wanted, [&](const auto& one) { return isGood(*one.first, *one.second); })) {
        return true;
    }

    if (this->m_refusedIn && this->m_frames->Current() < this->m_refusedIn + this->m_refusedFor) {
        return false;
    }

    uint64_t bytes = 0;

    for (const auto& [picture, desc] : wanted) {
        if (!isGood(*picture, *desc)) {
            // What was drawn with the former one keeps it until its submission has run.
            this->Release(*picture);
            bytes += desc == &heights ? this->m_heightsSize.bytes : COLOUR_BYTES * desc->width * desc->height;
        }
    }

    // On a full card they would be in the memory of the system: slower than it is worth.
    const VideoMemoryUse use = this->m_context->VideoMemoryInUse();
    bool isMade = !use.budget || use.used + bytes <= use.budget;

    for (const auto& [picture, desc] : wanted) {
        if (isMade && !picture->slot) {
            picture->image = this->m_context->CreateImage(*desc);
            picture->slot = picture->image.handle ? this->m_bindless->AddImage(picture->image.view) : 0;
            isMade = picture->slot != 0;
        }
    }

    if (!isMade) {
        this->Leave();
        this->m_refusedFor = this->m_refusedIn ? std::min(this->m_refusedFor * 2, MOST_REFUSED_SUBMISSIONS) : REFUSED_SUBMISSIONS;
        this->m_refusedIn = this->m_frames->Current();
        return false;
    }

    this->m_refusedIn = 0;
    return true;
}

bool BendingPass::Prepare(const Modern::BendSettings& settings, const Modern::BendHas& has, const BendingPicture& picture) {
    this->m_drawn.clear();

    if (picture.draws.empty() || picture.vertices.empty()) {
        return false;
    }

    this->m_choice = Modern::ChooseBending(settings, has);
    this->m_heightsSize = Modern::DescribeHeights(this->m_choice, picture.scene.width, picture.scene.height);

    if (!this->m_heightsSize.width || this->FindBoth(this->m_choice, picture.scene.targets, this->m_pipelines) != State::Ready) {
        return false;
    }

    this->m_scene = picture.scene;
    this->m_box = BoxOf(picture.vertices, picture.frame.frame.viewToClip, picture.scene, this->m_choice.halfHeights ? 2.0f * BOX_MARGIN : BOX_MARGIN);

    if (!this->m_box.extent.width || !this->MakePictures(picture.scene)) {
        return false;
    }

    this->m_isUsed = true;
    return this->MakeRecords() && this->Fill(picture);
}

bool BendingPass::Fill(const BendingPicture& picture) {
    if (this->m_submission != this->m_frames->Current()) {
        this->m_submission = this->m_frames->Current();
        this->m_nextRecord = 1;
        this->m_waited = false;
    }

    std::vector<Modern::BendTexture> textures;

    for (const BendingDraw& draw : picture.draws) {
        const auto isSame = [&](const Modern::BendTexture& one) { return one.picture == draw.texture.picture && one.clampU == draw.texture.clampU && one.clampV == draw.texture.clampV; };
        const uint32_t texture = static_cast<uint32_t>(std::ranges::find_if(textures, isSame) - textures.begin());

        if (!draw.vertexCount || texture == MOST_TEXTURES) {
            continue;
        }

        if (texture == textures.size()) {
            textures.push_back(draw.texture);
        }

        const uint32_t record = this->m_nextRecord + texture;
        Drawn* const last = this->m_drawn.empty() ? nullptr : &this->m_drawn.back();

        // The heights are added up: emitters of one texture that follow each other are one draw.
        if (last && last->record == record && last->firstVertex + last->vertexCount == draw.firstVertex) {
            last->vertexCount += draw.vertexCount;
        } else {
            this->m_drawn.push_back({ record, draw.firstVertex, draw.vertexCount });
        }
    }

    // One for each texture, then the one of the draw over the screen.
    const uint32_t count = static_cast<uint32_t>(textures.size()) + 1;

    if (textures.empty() || this->m_nextRecord + count > MOST_RECORDS) {
        return false;
    }

    const Slice blocks = this->m_frames->Upload(BLOCKS_BYTES, BLOCK_ALIGNMENT);
    this->m_vertices = this->m_frames->Upload(picture.vertices.size_bytes(), sizeof(Modern::BendVertex));

    if (!blocks.data || !this->m_vertices.data) {
        return false;
    }

    if (!this->m_waited) {
        this->m_waited = true;
        WaitForDraws(this->m_frames->Uploads());
    }

    memcpy(this->m_vertices.data, picture.vertices.data(), picture.vertices.size_bytes());
    const VkDeviceSize recordsAt = this->m_nextRecord * Modern::RECORD_BYTES;
    const uint32_t recordBytes = count * static_cast<uint32_t>(Modern::RECORD_BYTES);
    const std::span<uint8_t> pixelRecords = CopyTo(*this->m_frames, this->m_frames->Uploads(), this->m_records, recordsAt, recordBytes);
    const std::span<uint8_t> vertexRecords = CopyTo(*this->m_frames, this->m_frames->Uploads(), this->m_records, RECORDS_OF_STAGE + recordsAt, recordBytes);

    if (pixelRecords.empty() || vertexRecords.empty()) {
        return false;
    }

    const std::span<std::byte> to = std::as_writable_bytes(std::span(blocks.data, BLOCKS_BYTES));
    std::ranges::fill(to.subspan(ZEROS_AT, ZERO_BYTES), std::byte(0));
    const Modern::BendValues values;
    const BendingScene& scene = picture.scene;
    bool isFilled = Modern::FillBendPlaces(to.first(Modern::BEND_PLACES_BYTES)) && Modern::FillBendSurface(values, to.subspan(SURFACE_AT, Modern::BEND_SURFACE_BYTES))
        && Modern::FillBendScreen(this->m_heightsSize, to.subspan(SCREEN_AT, Modern::BEND_SCREEN_BYTES))
        && Modern::FillBendApplyVertex(scene.width, scene.height, VIEWPORT_SHIFT, to.subspan(APPLY_VERTEX_AT, Modern::BEND_APPLY_VERTEX_BYTES))
        && Modern::FillBendApplyPixel(this->m_heightsSize, values, to.subspan(APPLY_PIXEL_AT, Modern::BEND_APPLY_PIXEL_BYTES))
        && Modern::FillProjection(picture.frame, to.subspan(PROJECTION_AT, Modern::PROJECTION_BYTES)) && Modern::FillBuildingScene(picture.frame, to.subspan(SCENE_AT, Modern::BUILDING_SCENE_BYTES));
    Modern::BendBlocks places;
    places.places = blocks.address;
    places.surface = blocks.address + SURFACE_AT;
    places.screen = blocks.address + SCREEN_AT;
    places.applyVertex = blocks.address + APPLY_VERTEX_AT;
    places.applyPixel = blocks.address + APPLY_PIXEL_AT;
    places.scene = blocks.address + SCENE_AT;
    places.projection = blocks.address + PROJECTION_AT;
    places.unread = blocks.address + ZEROS_AT;

    for (uint32_t i = 0; i < count; i++) {
        const std::span<std::byte> pixel = std::as_writable_bytes(pixelRecords.subspan(i * Modern::RECORD_BYTES, Modern::RECORD_BYTES));
        const std::span<std::byte> vertex = std::as_writable_bytes(vertexRecords.subspan(i * Modern::RECORD_BYTES, Modern::RECORD_BYTES));

        if (i < textures.size()) {
            isFilled &= Modern::FillBendHeightsPixelRecord(picture.frame, this->m_choice, textures[i], places, pixel) && Modern::FillBendHeightsVertexRecord(picture.frame, places, vertex);
        } else {
            isFilled &= Modern::FillBendApplyPixelRecord(picture.frame, this->m_copy.slot, this->m_heights.slot, places, pixel) && Modern::FillBendApplyVertexRecord(picture.frame, places, vertex);
        }
    }

    this->m_applyRecord = this->m_nextRecord + count - 1;
    this->m_nextRecord += count;
    return isFilled;
}

void BendingPass::DrawHeights(VkCommandBuffer commands, const BendingDepth& depth) {
    Image& heights = this->m_heights.image;
    const bool isTested = !this->m_choice.readsDepth && depth.image;
    Transition(commands, heights, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo colour = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    colour.imageView = heights.targetViews[0];
    colour.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    // All of it: the draw over the screen looks where its rays land.
    colour.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo tests = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };

    if (isTested) {
        Transition(commands, *depth.image, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        tests.imageView = depth.image->targetViews[depth.layer];
        tests.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        tests.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        tests.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }

    VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    rendering.renderArea.extent = { heights.width, heights.height };
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &colour;
    rendering.pDepthAttachment = isTested ? &tests : nullptr;
    vkCmdBeginRendering(commands, &rendering);

    // The viewport of the scene, brought to the size of the heights.
    const float across = static_cast<float>(heights.width) / static_cast<float>(this->m_scene.width);
    const float down = static_cast<float>(heights.height) / static_cast<float>(this->m_scene.height);
    VkViewport viewport = this->m_scene.viewport;
    viewport.x *= across;
    viewport.width *= across;
    viewport.y *= down;
    viewport.height *= down;
    const VkRect2D scissor = this->m_choice.halfHeights ? HalfOf(this->m_box) : this->m_box;
    const float blend[4] = {};
    constexpr VkDeviceSize STRIDE = sizeof(Modern::BendVertex);
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
    vkCmdSetCullMode(commands, VK_CULL_MODE_NONE);
    vkCmdSetPrimitiveTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    vkCmdSetDepthTestEnable(commands, isTested);
    vkCmdSetDepthWriteEnable(commands, VK_FALSE);
    vkCmdSetDepthCompareOp(commands, VK_COMPARE_OP_LESS_OR_EQUAL);
    vkCmdSetDepthBiasEnable(commands, VK_FALSE);
    vkCmdSetDepthBias(commands, 0.0f, 0.0f, 0.0f);
    vkCmdSetBlendConstants(commands, blend);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_bindless->RecordsLayout(), GXVK_RECORDS_SET, 1, &this->m_set, 0, nullptr);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_pipelines[0]);
    vkCmdBindVertexBuffers2(commands, 0, 1, &this->m_vertices.buffer, &this->m_vertices.offset, nullptr, &STRIDE);

    for (const Drawn& drawn : this->m_drawn) {
        vkCmdPushConstants(commands, this->m_bindless->RecordsLayout(), Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(drawn.record), &drawn.record);
        vkCmdDraw(commands, drawn.vertexCount, 1, drawn.firstVertex, 0);
    }

    vkCmdEndRendering(commands);
    Transition(commands, heights, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void BendingPass::CopyScene(VkCommandBuffer commands, Image& source, uint32_t layer) {
    Image& copy = this->m_copy.image;
    Transition(commands, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    Transition(commands, copy, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    // A ray that lands outside of the particles is not followed: nothing is read beside the box.
    VkImageCopy region = {};
    region.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, layer, 1 };
    region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.srcOffset = region.dstOffset = { this->m_box.offset.x, this->m_box.offset.y, 0 };
    region.extent = { this->m_box.extent.width, this->m_box.extent.height, 1 };
    vkCmdCopyImage(commands, source.handle, source.layout, copy.handle, copy.layout, 1, &region);
    Transition(commands, copy, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void BendingPass::Apply(VkCommandBuffer commands) {
    // Clip space with y up, over a target whose first line is its top.
    const float height = static_cast<float>(this->m_scene.height);
    const VkViewport viewport = { VIEWPORT_SHIFT, height + VIEWPORT_SHIFT, static_cast<float>(this->m_scene.width), -height, 0.0f, 1.0f };
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &this->m_box);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_bindless->RecordsLayout(), GXVK_RECORDS_SET, 1, &this->m_set, 0, nullptr);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_pipelines[1]);
    vkCmdPushConstants(commands, this->m_bindless->RecordsLayout(), Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(this->m_applyRecord), &this->m_applyRecord);
    vkCmdDraw(commands, 3, 1, 0, 0);
}

} // namespace GxVk
