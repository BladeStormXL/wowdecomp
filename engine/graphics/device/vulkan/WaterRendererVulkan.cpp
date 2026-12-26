#include "engine/graphics/device/vulkan/WaterRendererVulkan.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/vulkan/Bindless.h"
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/device/vulkan/GroundMemory.h"
#include "engine/graphics/device/vulkan/ScreenFogRendererVulkan.h"
#include "engine/graphics/device/vulkan/ScreenPassRendererVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

using namespace GxVk;

namespace {

namespace Modern = ModernPrograms;

/// Records of a stage: the views of a submission share them. A place of meshes is 534 yards wide, so a view has some hundreds at most.
constexpr uint32_t MOST_RECORDS = 2048;
constexpr VkDeviceSize RECORDS_OF_STAGE = MOST_RECORDS * Modern::RECORD_BYTES;
/// Blocks start at multiples of this.
constexpr VkDeviceSize BLOCK_ALIGNMENT = 64;
/// The depth of the flat picture: the greatest number of its format.
constexpr float FAR_DEPTH = 65504.0f;

constexpr VkDeviceSize Aligned(VkDeviceSize bytes) {
    return (bytes + BLOCK_ALIGNMENT - 1) & ~(BLOCK_ALIGNMENT - 1);
}

static_assert(Modern::RECORDS_SET == GXVK_RECORDS_SET && Modern::RECORDS_BINDING == GXVK_PIXEL_RECORDS_BINDING && Modern::VERTEX_RECORDS_BINDING == GXVK_VERTEX_RECORDS_BINDING);
// The largest alignment a device may ask of the offset of a storage buffer.
static_assert(RECORDS_OF_STAGE % 256 == 0);
static_assert(Aligned(Modern::WATER_VERTEX_BLOCK_BYTES) == Modern::WATER_VERTEX_BLOCK_BYTES && Aligned(Modern::WATER_PIXEL_BLOCK_BYTES) == Modern::WATER_PIXEL_BLOCK_BYTES);

/// The blocks all parts of a view share: its fogs, the size of its screen, and zeros for the light and for what no program reads.
constexpr VkDeviceSize SCREEN_AT = Aligned(Modern::BUILDING_SCENE_BYTES);
constexpr VkDeviceSize ZEROS_AT = SCREEN_AT + Aligned(Modern::SCREEN_BYTES);
/// The longest block of the other programs.
constexpr VkDeviceSize ZERO_BYTES = 4096;
constexpr VkDeviceSize SHARED_BYTES = ZEROS_AT + ZERO_BYTES;

} // namespace

void WaterRendererVulkan::Create() {
    this->m_maker.Create(this->m_device.m_pipelines);
    this->m_created = true;
}

void WaterRendererVulkan::Destroy() {
    if (!this->m_created) {
        return;
    }

    Context& context = this->m_device.m_vk;
    this->m_maker.Destroy();
    vkDestroyDescriptorPool(context.m_device, this->m_pool, nullptr);
    context.DestroyBuffer(this->m_records);

    for (Image* const image : { &this->m_black, &this->m_far, &this->m_flatWaves, &this->m_copy }) {
        context.DestroyImage(*image);
    }

    this->m_pool = VK_NULL_HANDLE;
    this->m_set = VK_NULL_HANDLE;
    this->m_setRecords = VK_NULL_HANDLE;
    this->m_blackSlot = this->m_farSlot = this->m_flatWavesSlot = this->m_copySlot = 0;
    this->m_made.clear();
    this->m_abovePrograms = { FoundPrograms::State::Later };
    this->m_drawn.clear();
    this->m_submission = 0;
    this->m_needsCopy = false;
    this->m_unusedSince.reset();
    this->m_copyUnusedSince.reset();
    this->m_created = false;
}

void WaterRendererVulkan::ReleaseCopy() {
    if (this->m_copySlot) {
        this->m_device.m_bindless.RemoveImage(this->m_copySlot);
        this->m_copySlot = 0;
    }

    if (this->m_copy.handle) {
        this->m_device.m_frames.Retire(this->m_copy);
        this->m_copy = {};
    }
}

void WaterRendererVulkan::Update() {
    constexpr std::chrono::seconds KEEP_UNUSED(10);

    if (!this->m_created) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const auto isOld = [&](bool isUsed, bool isHeld, std::optional<std::chrono::steady_clock::time_point>& since) {
        if (isUsed || !isHeld) {
            since.reset();
            return false;
        }

        since = since.value_or(now);
        return now - *since >= KEEP_UNUSED;
    };

    if (isOld(this->m_isCopyUsed, this->m_copy.handle != VK_NULL_HANDLE, this->m_copyUnusedSince)) {
        this->ReleaseCopy();
    }

    if (isOld(this->m_isUsed, this->m_records.handle != VK_NULL_HANDLE, this->m_unusedSince)) {
        this->m_device.m_frames.Retire(this->m_records);
        this->m_records = {};
        this->m_drawn.clear();
    }

    this->m_isUsed = this->m_isCopyUsed = false;
}

bool WaterRendererVulkan::HasPrograms() {
    JOBS_ASSERT_SERIAL();

    if (this->m_created && this->m_device.m_context && this->m_device.m_translated && this->m_abovePrograms.state == FoundPrograms::State::Later) {
        this->m_abovePrograms = FindPlayerPrograms(*this->m_device.m_translated, this->m_maker, Modern::ChooseWater({}, {}, true, false).programs);
    }

    return this->m_abovePrograms.state == FoundPrograms::State::Ready;
}

VkPipeline WaterRendererVulkan::FindPipeline(const Modern::ProgramPair& names, const TargetFormats& targets) {
    auto made = std::ranges::find_if(this->m_made, [&](const Made& one) { return one.names == names && one.targets == targets; });

    if (made == this->m_made.end()) {
        this->m_made.push_back({ names, targets });
        made = this->m_made.end() - 1;
    }

    if (made->pipeline || made->isRefused) {
        return made->pipeline;
    }

    if (made->found.state == FoundPrograms::State::Later) {
        made->found = FindPlayerPrograms(*this->m_device.m_translated, this->m_maker, names);
        made->isRefused = made->found.state == FoundPrograms::State::Never;
    }

    if (made->found.state != FoundPrograms::State::Ready) {
        return VK_NULL_HANDLE;
    }

    PipelineDesc desc;
    desc.vertex = made->found.vertex;
    desc.pixel = made->found.pixel;
    desc.records = true;
    desc.attributeCount = 4;
    desc.attributes[0] = { 0, 0, offsetof(Modern::WaterVertex, place), VK_FORMAT_R32G32B32_SFLOAT };
    desc.attributes[1] = { 1, 0, offsetof(Modern::WaterVertex, colour), VK_FORMAT_R32G32B32A32_SFLOAT };
    desc.attributes[2] = { 2, 0, offsetof(Modern::WaterVertex, coordinates), VK_FORMAT_R32G32_SFLOAT };
    desc.attributes[3] = { 3, 0, offsetof(Modern::WaterVertex, depth), VK_FORMAT_R32G32_SFLOAT };
    desc.SetTargets(targets);
    desc.blend = true;
    desc.source = VK_BLEND_FACTOR_SRC_ALPHA;
    desc.destination = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    // The alpha that is there is kept.
    desc.writeMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    made->pipeline = this->m_maker.Get(desc, &made->isRefused);
    return made->pipeline;
}

bool WaterRendererVulkan::MakeFlatPictures() {
    struct Flat {
        Image& image;
        uint32_t& slot;
        const char* name;
        VkClearColorValue value;
    };

    const Flat flats[] = {
        { this->m_black, this->m_blackSlot, "Water black", {} },
        { this->m_far, this->m_farSlot, "Water far depth", { { FAR_DEPTH, FAR_DEPTH, FAR_DEPTH, FAR_DEPTH } } },
        { this->m_flatWaves, this->m_flatWavesSlot, "Water without waves", { { 0.5f, 0.5f, 1.0f, 1.0f } } },
    };

    for (const Flat& flat : flats) {
        if (!flat.image.handle) {
            ImageDesc desc;
            desc.format = VK_FORMAT_R16G16B16A16_SFLOAT;
            desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            desc.name = flat.name;
            flat.image = this->m_device.m_vk.CreateImage(desc);

            if (!flat.image.handle) {
                return false;
            }

            const VkCommandBuffer uploads = this->m_device.m_frames.Uploads();
            const VkImageSubresourceRange all = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            Transition(uploads, flat.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
            vkCmdClearColorImage(uploads, flat.image.handle, flat.image.layout, &flat.value, 1, &all);
            Transition(uploads, flat.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        }

        if (!flat.slot) {
            flat.slot = this->m_device.m_bindless.AddImage(flat.image.view);
        }

        if (!flat.slot) {
            return false;
        }
    }

    return true;
}

bool WaterRendererVulkan::MakeRecords() {
    const VkDevice device = this->m_device.m_vk.m_device;

    if (!this->m_records.handle) {
        this->m_records = this->m_device.m_vk.CreateBuffer(2 * RECORDS_OF_STAGE, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Water records");

        if (!this->m_records.handle) {
            return false;
        }

        // The handle may be that of the buffer before.
        this->m_setRecords = VK_NULL_HANDLE;
    }

    if (this->m_setRecords) {
        return true;
    }

    // The set of the buffer before is done with: nothing was drawn with it for as long as it takes to give the buffer back.
    if (!this->m_set) {
        constexpr std::array<VkDescriptorPoolSize, 2> SIZES = Bindless::RecordsPoolSizes(1);
        VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        pool.maxSets = 1;
        pool.poolSizeCount = static_cast<uint32_t>(SIZES.size());
        pool.pPoolSizes = SIZES.data();

        if (!this->m_pool && !Check(vkCreateDescriptorPool(device, &pool, nullptr, &this->m_pool), "vkCreateDescriptorPool")) {
            this->m_pool = VK_NULL_HANDLE;
            return false;
        }

        const VkDescriptorSetLayout setLayout = this->m_device.m_bindless.RecordsSetLayout();
        VkDescriptorSetAllocateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        info.descriptorPool = this->m_pool;
        info.descriptorSetCount = 1;
        info.pSetLayouts = &setLayout;

        if (!Check(vkAllocateDescriptorSets(device, &info, &this->m_set), "vkAllocateDescriptorSets")) {
            this->m_set = VK_NULL_HANDLE;
            return false;
        }
    }

    // The programs of the water read no lamp: the bindings of these stay as they are.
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
    this->m_setRecords = this->m_records.handle;
    return true;
}

bool WaterRendererVulkan::CanCopy() const {
    const CGxDeviceVulkan::Targets& targets = this->m_device.m_targets;
    return targets.color.image && (targets.color.image == &this->m_device.m_color || targets.samples == VK_SAMPLE_COUNT_1_BIT);
}

bool WaterRendererVulkan::MakeCopy(bool isHalf) {
    const CGxDeviceVulkan::Targets& targets = this->m_device.m_targets;
    ImageDesc desc;
    desc.format = targets.color.image->format;
    desc.width = isHalf ? std::max(targets.width / 2, 1u) : targets.width;
    desc.height = isHalf ? std::max(targets.height / 2, 1u) : targets.height;
    desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    desc.name = "Water scene copy";

    if (this->m_copySlot && this->m_copy.format == desc.format && this->m_copy.width == desc.width && this->m_copy.height == desc.height) {
        return true;
    }

    this->ReleaseCopy();
    this->m_copy = this->m_device.m_vk.CreateImage(desc);
    this->m_copySlot = this->m_copy.handle ? this->m_device.m_bindless.AddImage(this->m_copy.view) : 0;
    return this->m_copySlot != 0;
}

uint32_t WaterRendererVulkan::FindSlot(CGxTex* texture) {
    const CGxDeviceVulkan::Texture* const data = texture ? this->m_device.ITexture(texture) : nullptr;

    if (texture) {
        texture->m_lastUsed.store(this->m_device.m_videoMemory.clock, std::memory_order_relaxed);
    }

    return data ? data->slot : 0;
}

uint32_t WaterRendererVulkan::Prepare(const WaterPicture& picture) {
    JOBS_ASSERT_SERIAL();
    WorldRendererVulkan& world = *this->m_device.m_world;
    this->m_drawn.assign(picture.parts.size(), {});
    this->m_needsCopy = false;

    if (picture.parts.empty() || !this->m_created || !this->m_device.m_context || !this->m_device.m_translated || !world.CanRecord() || !this->m_device.m_targets.color.image) {
        return 0;
    }

    if (this->m_submission != this->m_device.m_frames.Current()) {
        this->m_submission = this->m_device.m_frames.Current();
        // 0 stands for no record.
        this->m_nextRecord = 1;
        this->m_waited = false;
    }

    this->m_targets = world.CurrentFormats();
    const ScreenPassRendererVulkan::ViewDepth depth = this->m_device.m_screenPasses->FindViewDepth();
    Modern::WaterHas has;
    has.viewDepth = depth.picture != 0;
    has.sceneCopy = this->CanCopy();
    const bool hasFogs = !picture.frame.frame.fogs.empty();
    std::array<Modern::WaterChoice, 2> choices;
    std::array<bool, 2> isUsed = {};
    std::array<VkPipeline, 2> pipelines = {};

    for (const WaterPart& part : picture.parts) {
        isUsed[part.under] = true;
    }

    const auto choose = [&] {
        for (uint32_t under = 0; under < choices.size(); under++) {
            choices[under] = isUsed[under] ? Modern::ChooseWater(picture.settings, has, hasFogs, under != 0) : Modern::WaterChoice();
        }
    };

    choose();

    // All are asked for, whatever becomes of the first.
    for (uint32_t under = 0; under < choices.size(); under++) {
        pipelines[under] = choices[under].drawn ? this->FindPipeline(choices[under].programs, this->m_targets) : VK_NULL_HANDLE;
        // One that cannot be drawn asks for no copy.
        isUsed[under] = pipelines[under] != VK_NULL_HANDLE;
    }

    if ((!isUsed[0] && !isUsed[1]) || !this->MakeFlatPictures() || !this->MakeRecords()) {
        return 0;
    }

    choose();
    const auto wantsCopy = [](const Modern::WaterPlan& plan) { return plan.count && plan.steps[0] == Modern::WaterStep::CopyScene; };
    const Modern::WaterPlan plan = Modern::PlanWater(choices);
    bool needsCopy = wantsCopy(plan);

    if (needsCopy && !this->MakeCopy(plan.halfCopy)) {
        has.sceneCopy = needsCopy = false;
        choose();
    }

    this->m_frame = picture.frame;
    this->m_frame.frame.viewToClip = TurnOver(this->m_frame.frame.viewToClip);
    this->m_frame.frame.width = this->m_device.m_targets.width;
    this->m_frame.frame.height = this->m_device.m_targets.height;
    this->m_frame.frame.layerSampler = world.MaterialSampler(true, true);
    this->m_frame.frame.clampSampler = world.GroundSampler(false);
    this->m_frame.frame.fogGrid = this->m_blackSlot;
    this->m_hasLitFog = false;

    if (picture.hasLitFog) {
        Modern::BuildingQuality reads;
        reads.fogGrid = false;
        this->m_device.m_screenFog->Give(this->m_frame, reads);
        this->m_hasLitFog = reads.fogGrid;
    }

    this->m_frame.black = this->m_blackSlot;
    this->m_frame.viewDepth = depth.picture;
    this->m_frame.nearestSampler = depth.picture ? depth.sampler : this->m_frame.frame.clampSampler;

    for (size_t i = 0; i < picture.parts.size(); i++) {
        const WaterPart& part = picture.parts[i];
        const CGxDeviceVulkan::BufferPlace vertices = this->m_device.IBufPlace(part.vertices);
        const CGxDeviceVulkan::BufferPlace indices = this->m_device.IBufPlace(part.indices);

        if (pipelines[part.under] && vertices.buffer && indices.buffer && part.indexCount) {
            this->m_drawn[i] = { pipelines[part.under], 0, vertices.buffer, indices.buffer, static_cast<int32_t>(vertices.offset / Modern::WATER_VERTEX_BYTES), static_cast<uint32_t>(indices.offset / sizeof(uint16_t)), part.indexCount };
        }
    }

    const bool isFilled = this->Fill(picture, choices);
    // The lists of fogs are the caller's.
    this->m_frame.frame.fogs = {};
    this->m_frame.groupFogs = {};

    if (!isFilled) {
        this->m_drawn.clear();
        return 0;
    }

    const uint32_t count = static_cast<uint32_t>(std::ranges::count_if(this->m_drawn, [](const Drawn& drawn) { return drawn.record != 0; }));
    this->m_needsCopy = needsCopy && count;
    this->m_isUsed |= count != 0;
    this->m_isCopyUsed |= this->m_needsCopy;
    return count;
}

bool WaterRendererVulkan::Fill(const WaterPicture& picture, const std::array<Modern::WaterChoice, 2>& choices) {
    /// The number of a block or of a record, from 0.
    constexpr uint32_t NONE = ~0u;
    const size_t placeCount = picture.places.size();
    std::vector<uint32_t> vertexBlocks(picture.looks.size() * placeCount, NONE);
    std::vector<uint32_t> pixelBlocks(picture.looks.size() * 2, NONE);
    std::vector<uint32_t> records(vertexBlocks.size() * 2, NONE);
    std::vector<Modern::WaterPictures> pictures(picture.looks.size());
    uint32_t vertexCount = 0;
    uint32_t pixelCount = 0;
    uint32_t recordCount = 0;

    for (size_t i = 0; i < pictures.size(); i++) {
        const WaterLook& look = picture.looks[i];
        pictures[i].waves = this->FindSlot(look.waves);
        pictures[i].hasWaves = pictures[i].waves != 0;
        pictures[i].foam = this->FindSlot(look.foam);
        pictures[i].hasFoam = pictures[i].foam != 0;
    }

    for (size_t i = 0; i < picture.parts.size(); i++) {
        const WaterPart& part = picture.parts[i];
        Drawn& drawn = this->m_drawn[i];

        // A picture on its way: the part is left to the caller.
        if (!drawn.pipeline || !pictures[part.look].hasWaves || (picture.looks[part.look].foam && !pictures[part.look].hasFoam)) {
            drawn = {};
            continue;
        }

        const size_t at = part.look * placeCount + part.place;
        uint32_t& record = records[2 * at + part.under];

        if (record == NONE) {
            if (this->m_nextRecord + recordCount >= MOST_RECORDS) {
                drawn = {};
                continue;
            }

            record = recordCount++;

            if (vertexBlocks[at] == NONE) {
                vertexBlocks[at] = vertexCount++;
            }

            if (pixelBlocks[2 * part.look + part.under] == NONE) {
                pixelBlocks[2 * part.look + part.under] = pixelCount++;
            }
        }

        drawn.record = this->m_nextRecord + record;
    }

    if (!recordCount) {
        return true;
    }

    const VkDeviceSize pixelsAt = SHARED_BYTES + vertexCount * Modern::WATER_VERTEX_BLOCK_BYTES;
    const VkDeviceSize bytes = pixelsAt + pixelCount * Modern::WATER_PIXEL_BLOCK_BYTES;
    const Slice slice = this->m_device.m_frames.Upload(bytes, BLOCK_ALIGNMENT);

    if (!slice.data) {
        return false;
    }

    const std::span<std::byte> to = std::as_writable_bytes(std::span(slice.data, bytes));
    std::ranges::fill(to.subspan(ZEROS_AT, ZERO_BYTES), std::byte(0));
    bool isFilled = Modern::FillBuildingScene(this->m_frame, to.first(Modern::BUILDING_SCENE_BYTES)) && Modern::FillScreen(this->m_frame, to.subspan(SCREEN_AT, Modern::SCREEN_BYTES));
    Modern::WaterView view = picture.view;
    view.clipUpIsPictureTop = false;
    view.fogGrid = this->m_hasLitFog;

    for (size_t i = 0; i < vertexBlocks.size(); i++) {
        if (vertexBlocks[i] != NONE) {
            const WaterLook& look = picture.looks[i / placeCount];
            isFilled &= Modern::FillWaterVertex(this->m_frame, view, picture.places[i % placeCount], look.liquid, look.values, picture.moment, to.subspan(SHARED_BYTES + vertexBlocks[i] * Modern::WATER_VERTEX_BLOCK_BYTES, Modern::WATER_VERTEX_BLOCK_BYTES));
        }
    }

    for (size_t i = 0; i < pixelBlocks.size(); i++) {
        if (pixelBlocks[i] != NONE) {
            const WaterLook& look = picture.looks[i / 2];
            Modern::WaterLight light = picture.light;

            if (look.hasOneColour) {
                light.riverClose = light.riverFar;
                light.oceanClose = light.oceanFar;
            }

            isFilled &= Modern::FillWaterPixel(this->m_frame, view, choices[i % 2], look.liquid, look.values, light, to.subspan(pixelsAt + pixelBlocks[i] * Modern::WATER_PIXEL_BLOCK_BYTES, Modern::WATER_PIXEL_BLOCK_BYTES));
        }
    }

    if (!this->m_waited) {
        this->m_waited = true;
        WaitForDraws(this->m_device.m_frames.Uploads());
    }

    Frames& frames = this->m_device.m_frames;
    const VkDeviceSize recordsAt = this->m_nextRecord * Modern::RECORD_BYTES;
    const uint32_t recordBytes = recordCount * static_cast<uint32_t>(Modern::RECORD_BYTES);
    const std::span<uint8_t> pixelRecords = CopyTo(frames, frames.Uploads(), this->m_records, recordsAt, recordBytes);
    const std::span<uint8_t> vertexRecords = CopyTo(frames, frames.Uploads(), this->m_records, RECORDS_OF_STAGE + recordsAt, recordBytes);

    if (!isFilled || pixelRecords.empty() || vertexRecords.empty()) {
        return false;
    }

    Modern::WaterSlots slots;
    slots.sceneCopy = this->m_copySlot;
    slots.farDepth = this->m_farSlot;
    slots.flatWaves = this->m_flatWavesSlot;

    for (size_t i = 0; i < records.size(); i++) {
        if (records[i] == NONE) {
            continue;
        }

        const size_t look = i / 2 / placeCount;
        Modern::WaterBlocks blocks;
        blocks.vertex = slice.address + SHARED_BYTES + vertexBlocks[i / 2] * Modern::WATER_VERTEX_BLOCK_BYTES;
        blocks.pixel = slice.address + pixelsAt + pixelBlocks[2 * look + i % 2] * Modern::WATER_PIXEL_BLOCK_BYTES;
        blocks.scene = slice.address;
        blocks.screen = slice.address + SCREEN_AT;
        blocks.light = blocks.unread = slice.address + ZEROS_AT;
        const size_t at = records[i] * Modern::RECORD_BYTES;
        isFilled &= Modern::FillWaterPixelRecord(this->m_frame, choices[i % 2], slots, pictures[look], blocks, std::as_writable_bytes(pixelRecords.subspan(at, Modern::RECORD_BYTES)))
            && Modern::FillWaterVertexRecord(blocks, this->m_frame, std::as_writable_bytes(vertexRecords.subspan(at, Modern::RECORD_BYTES)));
    }

    this->m_nextRecord += recordCount;
    return isFilled;
}

bool WaterRendererVulkan::CanDraw(uint32_t part) const {
    return part < this->m_drawn.size() && this->m_drawn[part].record && this->m_device.m_context && this->m_submission == this->m_device.m_frames.Current() && this->m_targets == this->m_device.m_world->CurrentFormats();
}

void WaterRendererVulkan::CopyScene() {
    JOBS_ASSERT_SERIAL();

    if (!this->m_needsCopy || !this->m_copy.handle || !this->CanCopy()) {
        return;
    }

    CGxDeviceVulkan& device = this->m_device;
    const CGxDeviceVulkan::Target& target = device.m_targets.color;
    const bool isBackBuffer = target.image == &device.m_color;
    device.IPassEnd();
    Image& source = isBackBuffer ? device.IBackBufferSource() : *target.image;
    const uint32_t layer = isBackBuffer ? 0 : target.layer;
    const VkCommandBuffer commands = device.m_frames.Commands();
    Transition(commands, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    Transition(commands, this->m_copy, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    const uint32_t width = device.m_targets.width;
    const uint32_t height = device.m_targets.height;
    const VkImageSubresourceLayers from = { VK_IMAGE_ASPECT_COLOR_BIT, 0, layer, 1 };
    const VkImageSubresourceLayers into = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };

    if (this->m_copy.width == width && this->m_copy.height == height) {
        VkImageCopy region = {};
        region.srcSubresource = from;
        region.dstSubresource = into;
        region.extent = { width, height, 1 };
        vkCmdCopyImage(commands, source.handle, source.layout, this->m_copy.handle, this->m_copy.layout, 1, &region);
    } else {
        VkImageBlit region = {};
        region.srcSubresource = from;
        region.srcOffsets[1] = { static_cast<int32_t>(width), static_cast<int32_t>(height), 1 };
        region.dstSubresource = into;
        region.dstOffsets[1] = { static_cast<int32_t>(this->m_copy.width), static_cast<int32_t>(this->m_copy.height), 1 };
        vkCmdBlitImage(commands, source.handle, source.layout, this->m_copy.handle, this->m_copy.layout, 1, &region, VK_FILTER_LINEAR);
    }

    Transition(commands, this->m_copy, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void WaterRendererVulkan::Draw() {
    JOBS_ASSERT_SERIAL();
    const auto isDrawn = [](const Drawn& drawn) { return drawn.record != 0; };

    if (this->m_submission != this->m_device.m_frames.Current() || std::ranges::none_of(this->m_drawn, isDrawn) || this->m_targets != this->m_device.m_world->CurrentFormats()) {
        return;
    }

    const VkCommandBuffer commands = this->m_device.m_frames.Commands();
    WorldPipeline states;
    states.culling = 0;
    states.depthTest = true;
    states.depthWrite = false;

    if (!this->m_device.m_world->BeginStates(commands, states)) {
        return;
    }

    const VkPipelineLayout layout = this->m_device.m_bindless.RecordsLayout();
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, GXVK_RECORDS_SET, 1, &this->m_set, 0, nullptr);
    Drawn bound;

    for (const Drawn& drawn : this->m_drawn) {
        if (!drawn.record) {
            continue;
        }

        if (drawn.pipeline != bound.pipeline) {
            vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, drawn.pipeline);
        }

        if (drawn.vertices != bound.vertices) {
            constexpr VkDeviceSize OFFSET = 0;
            constexpr VkDeviceSize STRIDE = Modern::WATER_VERTEX_BYTES;
            vkCmdBindVertexBuffers2(commands, 0, 1, &drawn.vertices, &OFFSET, nullptr, &STRIDE);
        }

        if (drawn.indices != bound.indices) {
            vkCmdBindIndexBuffer(commands, drawn.indices, 0, VK_INDEX_TYPE_UINT16);
        }

        if (drawn.record != bound.record) {
            vkCmdPushConstants(commands, layout, Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(drawn.record), &drawn.record);
        }

        vkCmdDrawIndexed(commands, drawn.indexCount, 1, drawn.firstIndex, drawn.firstVertex, 0);
        bound = drawn;

#ifdef WOWDECOMP_DEBUG_FEATURES
        GxPerfAdd(GxPerf_Batches, 1);
        GxPerfAdd(GxPerf_Primitives, drawn.indexCount / 3);
#endif
    }

    // The next draw of anything else binds its own.
    CGxDeviceVulkan::DrawState& state = *this->m_device.m_drawState;
    CGxDeviceVulkan::DrawState::Bound& known = state.bound;
    known.pipeline = VK_NULL_HANDLE;
    std::ranges::fill(known.vertexBuffers, VkBuffer(VK_NULL_HANDLE));
    known.indexBuffer = VK_NULL_HANDLE;
    known.world = {};
    state.pushMin = 0;
    state.pushMax = sizeof(Push);
}
