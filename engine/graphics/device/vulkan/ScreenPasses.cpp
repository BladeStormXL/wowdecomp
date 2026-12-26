#include "engine/graphics/device/vulkan/ScreenPasses.h"
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <numeric>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/vulkan/GroundMemory.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

namespace GxVk {

namespace {

namespace Modern = ModernPrograms;

/// The records of the draws, the same number for both stages: those of the occlusion, the one of the mask, then one a lamp.
constexpr uint32_t MASK_RECORD = Modern::MAX_OCCLUSION_DRAWS;
constexpr uint32_t FIRST_LAMP_RECORD = MASK_RECORD + 1;
constexpr uint32_t RECORDS = FIRST_LAMP_RECORD + ScreenPasses::MOST_LAMPS;
constexpr VkDeviceSize STAGE_BYTES = static_cast<VkDeviceSize>(RECORDS) * Modern::RECORD_BYTES;

/// Zeros, for the registers no program of the passes reads.
constexpr uint32_t UNREAD_BYTES = 256;

// The places of what the programs read of the two sets.
static_assert(Modern::RECORDS_SET == GXVK_RECORDS_SET && Modern::RECORDS_BINDING == GXVK_PIXEL_RECORDS_BINDING && Modern::VERTEX_RECORDS_BINDING == GXVK_VERTEX_RECORDS_BINDING);
static_assert(Modern::RECORD_NUMBER_PUSH_OFFSET == 0);
static_assert(Modern::PREPASS_DEPTH_TARGET == 0 && Modern::PREPASS_NORMALS_TARGET == 1);
static_assert(Modern::OCCLUSION_LAYERS <= 1 + MORE_COLOR_TARGETS);
static_assert(Modern::OCCLUSION_COUNT_READ_BINDING == Bindless::COUNT_BINDING && Modern::WRITTEN_SET == Bindless::WRITTEN_SET && Modern::OCCLUSION_COUNT_WRITTEN_BINDING == Bindless::WRITTEN_COUNT_BINDING);

/// One whole number of 32 bits without a sign.
constexpr VkFormat COUNT_FORMAT = VK_FORMAT_R32_UINT;

VkFormat FormatOf(Modern::PictureFormat format) {
    switch (format) {
        case Modern::PictureFormat::R32Float:
            return VK_FORMAT_R32_SFLOAT;
        case Modern::PictureFormat::R16Float:
            return VK_FORMAT_R16_SFLOAT;
        case Modern::PictureFormat::RG16Float:
            return VK_FORMAT_R16G16_SFLOAT;
        case Modern::PictureFormat::R8:
            return VK_FORMAT_R8_UNORM;
        case Modern::PictureFormat::RG8:
            return VK_FORMAT_R8G8_UNORM;
        case Modern::PictureFormat::RGBA8:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case Modern::PictureFormat::RGBA16Float:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case Modern::PictureFormat::B10G11R11Float:
            return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    }

    return VK_FORMAT_UNDEFINED;
}

bool IsSame(const Modern::PictureDescription& a, const Modern::PictureDescription& b) {
    return a.picture == b.picture && a.format == b.format && a.width == b.width && a.height == b.height && a.levels == b.levels && a.layers == b.layers;
}

/// A level and a layer of a picture become a target: what they held is lost unless their layout until now is said, and whoever read them is
/// waited for.
void BecomeTarget(VkCommandBuffer commands, VkImage image, uint32_t level, uint32_t layer, VkImageLayout from = VK_IMAGE_LAYOUT_UNDEFINED) {
    VkImageMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.oldLayout = from;
    barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, level, 1, layer, 1 };
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
}

/// What was drawn into it is read by the pixels that follow.
void BecomeRead(VkCommandBuffer commands, VkImage image, uint32_t level, uint32_t layer) {
    VkImageMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, level, 1, layer, 1 };
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
}

/// A picture nobody has drawn into yet is read as it is: what it holds is not known, and nothing is taken from it.
void BecomeReadWhole(VkCommandBuffer commands, const Image& image) {
    VkImageMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image.handle;
    barrier.subresourceRange = { image.aspect, 0, image.mips, 0, image.layers };
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
}

/**
 * Debug feature: with WOW_VK_REFUSE_PASSES set to a number, every draw of the passes whose count is a multiple of it is refused, as
 * when the memory of a frame is full.
 */
bool IsRefusedForTools() {
#ifdef WOWDECOMP_DEBUG_FEATURES
    static const int s_every = [] {
        const char* const value = getenv("WOW_VK_REFUSE_PASSES");
        return value ? atoi(value) : 0;
    }();
    static int s_count = 0;
    return s_every > 0 && ++s_count % s_every == 0;
#else
    return false;
#endif
}

/// Clip space with y up, as the programs of the passes have it, over a target whose first line is its top.
VkViewport TurnedViewport(uint32_t width, uint32_t height) {
    return { 0.0f, static_cast<float>(height), static_cast<float>(width), -static_cast<float>(height), 0.0f, 1.0f };
}

/// Left, bottom, right and top, -1 to 1 across and up the screen.
using ScreenPart = std::array<float, 4>;

bool Meet(const ScreenPart& a, const ScreenPart& b) {
    return a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3];
}

/// Widens a part of the screen by the ball around who carries a lamp. @return false when nothing of them is on the screen
bool AddBearer(const Modern::SceneFrame& frame, const Modern::PassView& view, const Modern::Lamp& lamp, std::optional<ScreenPart>& part) {
    Modern::Lamp ball;
    ball.place = lamp.bearerPlace;
    ball.end = lamp.bearerReach;
    Modern::PlacedLamp placed;

    if (Modern::PlaceLamp(frame, view, ball, placed) != Modern::LampOnScreen::Drawn) {
        return false;
    }

    const ScreenPart& own = placed.rectangle;
    part = part ? ScreenPart{ std::min((*part)[0], own[0]), std::min((*part)[1], own[1]), std::max((*part)[2], own[2]), std::max((*part)[3], own[3]) } : own;
    return true;
}

/// The pixels of a part of a picture whose first line is its top, with one more on each side for what is filtered.
VkRect2D PixelsOf(const ScreenPart& part, uint32_t width, uint32_t height) {
    const auto pixel = [](float along, uint32_t size, float more) {
        return static_cast<int32_t>(std::clamp((along * 0.5f + 0.5f) * static_cast<float>(size) + more, 0.0f, static_cast<float>(size)));
    };
    const int32_t left = pixel(part[0], width, -1.0f);
    const int32_t top = pixel(-part[3], height, -1.0f);
    const int32_t right = pixel(part[2], width, 2.0f);
    const int32_t bottom = pixel(-part[1], height, 2.0f);
    return { { left, top }, { static_cast<uint32_t>(right - left), static_cast<uint32_t>(bottom - top) } };
}

} // namespace

ScreenPasses::ScreenPasses() = default;

ScreenPasses::~ScreenPasses() {
    this->Destroy();
}

void ScreenPasses::Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_bindless = &bindless;
    this->m_programs = std::move(programs);
    this->m_maker.Create(pipelines);
    constexpr VkFormatFeatureFlags NEEDED = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    this->m_hasPackedLight = (context.ImageFeatures(VK_FORMAT_B10G11R11_UFLOAT_PACK32, "R11G11B10") & NEEDED) == NEEDED;
    constexpr VkFormatFeatureFlags COUNTED = VK_FORMAT_FEATURE_UNIFORM_TEXEL_BUFFER_BIT | VK_FORMAT_FEATURE_STORAGE_TEXEL_BUFFER_BIT;
    VkFormatProperties count = {};
    vkGetPhysicalDeviceFormatProperties(context.m_physicalDevice, COUNT_FORMAT, &count);
    this->m_hasCount = (count.bufferFeatures & COUNTED) == COUNTED;
}

void ScreenPasses::Destroy() {
    if (!this->m_context) {
        return;
    }

    this->m_maker.Destroy();
    const VkDevice device = this->m_context->m_device;

    for (PictureState& state : this->m_pictures) {
        for (const VkImageView view : state.levels) {
            vkDestroyImageView(device, view, nullptr);
        }

        this->m_context->DestroyImage(state.image);
        state = {};
    }

    this->m_context->DestroyImage(this->m_bearerLight.image);
    this->m_bearerLight = {};
    this->m_bearersIn = 0;
    this->m_isBearerLightUsed = false;
    this->m_context->DestroyImage(this->m_ownDepth);
    this->m_context->DestroyImage(this->m_noMaps);
    this->m_context->DestroyBuffer(this->m_records);
    // Null ones are nothing to destroy.
    vkDestroyBufferView(device, this->m_countView, nullptr);
    this->m_context->DestroyBuffer(this->m_count);
    vkDestroyDescriptorPool(device, this->m_writtenPool, nullptr);

    if (this->m_pool) {
        vkDestroyDescriptorPool(device, this->m_pool, nullptr);
    }

    // The slots go with the device.
    this->m_pairs.clear();
    this->m_made.clear();
    this->m_records = {};
    this->m_count = {};
    this->m_countView = VK_NULL_HANDLE;
    this->m_writtenPool = VK_NULL_HANDLE;
    this->m_writtenSet = VK_NULL_HANDLE;
    this->m_pool = VK_NULL_HANDLE;
    this->m_set = VK_NULL_HANDLE;
    this->m_isSetWritten = false;
    this->m_noMapsSlot = 0;
    this->m_maskSlot = 0;
    this->m_lightSlot = 0;
    this->m_shownMask = VK_NULL_HANDLE;
    this->m_shownLight = VK_NULL_HANDLE;
    this->m_nearestSampler = 0;
    this->m_isReady = false;
    this->m_preparedIn = 0;
    this->m_refusedIn = 0;
    this->m_drawnIn = 0;
    this->m_rewrittenIn = 0;
    this->m_lastAsked.reset();
    this->m_asked = false;
    this->m_context = nullptr;
}

void ScreenPasses::LeavePicture(PictureState& state) {
    if (state.slot) {
        this->m_bindless->RemoveImage(state.slot);
    }

    for (const uint32_t slot : state.levelSlots) {
        this->m_bindless->RemoveImage(slot);
    }

    for (const VkImageView view : state.levels) {
        this->m_frames->Retire(view);
    }

    if (state.image.handle) {
        this->m_frames->Retire(state.image);
    }

    state = {};
}

void ScreenPasses::LeavePictures() {
    this->m_isPending = false;
    // Before the images go: the slots the colours read show them.
    this->Show(false);

    for (PictureState& state : this->m_pictures) {
        this->LeavePicture(state);
    }

    this->LeavePicture(this->m_bearerLight);
    this->m_bearersIn = 0;

    if (this->m_ownDepth.handle) {
        this->m_frames->Retire(this->m_ownDepth);
        this->m_ownDepth = {};
    }

    this->m_isReady = false;
}

void ScreenPasses::Update(std::chrono::steady_clock::time_point now) {
    if (!this->m_context) {
        return;
    }

    if (this->m_isBearerLightUsed) {
        this->m_isBearerLightUsed = false;
        this->m_bearerLightUsed = now;
    } else if (this->m_bearerLight.image.handle && now - this->m_bearerLightUsed > KEPT_FOR) {
        this->LeavePicture(this->m_bearerLight);
        this->m_bearersIn = 0;
    }

    if (this->m_asked) {
        this->m_asked = false;
        this->m_lastAsked = now;
    } else if (this->m_lastAsked && now - *this->m_lastAsked > KEPT_FOR) {
        this->m_lastAsked.reset();
        this->LeavePictures();

        if (this->m_records.handle) {
            // The set names it until the next one is written there.
            this->m_frames->Retire(this->m_records);
            this->m_records = {};
            this->m_isSetWritten = false;
        }
    }
}

Modern::PassSettings ScreenPasses::Possible(Modern::PassSettings settings) const {
    if (settings.ssao > 3 && !this->m_hasCount) {
        if (!this->m_hasSaidNoCount) {
            this->m_hasSaidNoCount = true;
            CGxDevice::Log("Vulkan: the card has no buffer of whole numbers a pixel program can write, the occlusion is drawn at level 3 in place of %u", settings.ssao);
        }

        settings.ssao = 3;
    }

    settings.ssao = std::min(settings.ssao, 4u);
    settings.ssaoBlur = std::min(settings.ssaoBlur, 2u);
    settings.shadowMaps = std::min(settings.shadowMaps, Modern::MAX_SHADOW_MAPS);

    if (settings.lightFormat == Modern::LightImageFormat::Packed && !this->m_hasPackedLight) {
        settings.lightFormat = Modern::LightImageFormat::Float16;
    }

    settings.motion = false;
    return settings;
}

TargetFormats ScreenPasses::PrepassFormats() const {
    TargetFormats formats;
    formats.color = this->Of(Modern::Picture::LinearDepth).image.format;
    formats.more[0] = this->Of(Modern::Picture::Normals).image.format;
    formats.depth = this->m_context->m_depthFormat;
    return formats;
}

VkClearColorValue ScreenPasses::PrepassClear(uint32_t target) {
    const Modern::PictureDescription description = Modern::DescribePicture(target == Modern::PREPASS_DEPTH_TARGET ? Modern::Picture::LinearDepth : Modern::Picture::Normals, {});
    return { { description.neutral[0], description.neutral[1], description.neutral[2], description.neutral[3] } };
}

bool ScreenPasses::MakePicture(PictureState& state, const Modern::PictureDescription& description) {
    ImageDesc desc;
    desc.format = FormatOf(description.format);
    desc.width = description.width;
    desc.height = description.height;
    desc.mips = description.levels;
    desc.layers = description.layers;
    desc.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
#ifdef WOWDECOMP_DEBUG_FEATURES
    desc.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
#endif
    desc.name = "Screen pass picture";
    state.image = this->m_context->CreateImage(desc);
    state.description = description;

    if (!state.image.handle) {
        return false;
    }

    state.slot = this->m_bindless->AddImage(state.image.view);
    bool isMade = state.slot != 0;

    for (uint32_t level = 0; isMade && description.levels > 1 && level < description.levels; level++) {
        VkImageViewCreateInfo info = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        info.image = state.image.handle;
        info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        info.format = desc.format;
        info.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, level, 1, 0, 1 };
        VkImageView view = VK_NULL_HANDLE;
        isMade = Check(vkCreateImageView(this->m_context->m_device, &info, nullptr, &view), "vkCreateImageView");

        if (isMade) {
            state.levels.push_back(view);
            state.levelSlots.push_back(this->m_bindless->AddImage(view));
            isMade = state.levelSlots.back() != 0;
        }
    }

    if (isMade) {
        // Its slots are named by records before its first draw.
        BecomeReadWhole(this->m_frames->Uploads(), state.image);
    }

    return isMade;
}

bool ScreenPasses::MakeBearerLight() {
    const Modern::PictureDescription& wanted = this->Of(Modern::Picture::LightImage).description;

    if (this->m_bearerLight.image.handle && IsSame(this->m_bearerLight.description, wanted)) {
        return true;
    }

    this->LeavePicture(this->m_bearerLight);

    if (this->m_refusedIn == this->m_frames->Current()) {
        return false;
    }

    if (!this->MakePicture(this->m_bearerLight, wanted)) {
        this->LeavePicture(this->m_bearerLight);
        this->m_refusedIn = this->m_frames->Current();
        return false;
    }

    return true;
}

bool ScreenPasses::MakePictures(uint32_t width, uint32_t height, VkSampleCountFlagBits samples) {
    std::array<Modern::PictureDescription, Modern::PICTURES> wanted;
    const uint32_t count = Modern::DescribePictures(this->m_settings, width, height, wanted);
    std::array<const Modern::PictureDescription*, Modern::PICTURES> byPicture = {};

    for (uint32_t i = 0; i < count; i++) {
        byPicture[static_cast<size_t>(wanted[i].picture)] = &wanted[i];
    }

    const bool needsDepth = count && samples != VK_SAMPLE_COUNT_1_BIT;
    bool changes = this->m_ownDepth.handle && (!needsDepth || this->m_ownDepth.width != width || this->m_ownDepth.height != height);
    bool lacks = needsDepth && !this->m_ownDepth.handle;

    for (uint32_t i = 0; i < Modern::PICTURES; i++) {
        const PictureState& state = this->m_pictures[i];
        const bool isOther = state.image.handle && (!byPicture[i] || !IsSame(state.description, *byPicture[i]));
        changes |= isOther;
        lacks |= byPicture[i] && (!state.image.handle || isOther);
    }

    if (!changes && !lacks) {
        return count != 0;
    }

    if (this->m_refusedIn == this->m_frames->Current()) {
        return false;
    }

    // What the colours read may be among them.
    this->Show(false);

    if (changes && this->m_ownDepth.handle) {
        this->m_frames->Retire(this->m_ownDepth);
        this->m_ownDepth = {};
    }

    bool isMade = true;

    for (uint32_t i = 0; i < Modern::PICTURES; i++) {
        PictureState& state = this->m_pictures[i];

        if (state.image.handle && (!byPicture[i] || !IsSame(state.description, *byPicture[i]))) {
            this->LeavePicture(state);
        }

        if (isMade && byPicture[i] && !state.image.handle && !this->MakePicture(state, *byPicture[i])) {
            this->LeavePicture(state);
            isMade = false;
        }
    }

    if (isMade && needsDepth && !this->m_ownDepth.handle) {
        ImageDesc desc;
        desc.format = this->m_context->m_depthFormat;
        desc.width = width;
        desc.height = height;
        desc.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        desc.name = "Prepass depth";
        this->m_ownDepth = this->m_context->CreateImage(desc);
        isMade = this->m_ownDepth.handle != VK_NULL_HANDLE;
    }

    if (!isMade) {
        this->m_refusedIn = this->m_frames->Current();
    }

    return isMade && count != 0;
}

bool ScreenPasses::MakeCount() {
    if (!this->m_hasCount || this->m_writtenSet) {
        return true;
    }

    const VkDevice device = this->m_context->m_device;

    if (!this->m_count.handle) {
        constexpr VkBufferUsageFlags USAGE = VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        this->m_count = this->m_context->CreateBuffer(Modern::OCCLUSION_COUNT_BYTES, USAGE, BufferMemory::Device, "Occlusion count");
    }

    if (this->m_count.handle && !this->m_countView) {
        VkBufferViewCreateInfo view = { VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO };
        view.buffer = this->m_count.handle;
        view.format = COUNT_FORMAT;
        view.range = VK_WHOLE_SIZE;

        if (!Check(vkCreateBufferView(device, &view, nullptr, &this->m_countView), "vkCreateBufferView")) {
            this->m_countView = VK_NULL_HANDLE;
        }
    }

    if (this->m_countView && !this->m_writtenPool) {
        const VkDescriptorPoolSize size = { VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1 };
        VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        pool.maxSets = 1;
        pool.poolSizeCount = 1;
        pool.pPoolSizes = &size;

        if (!Check(vkCreateDescriptorPool(device, &pool, nullptr, &this->m_writtenPool), "vkCreateDescriptorPool")) {
            this->m_writtenPool = VK_NULL_HANDLE;
        }
    }

    if (!this->m_writtenPool) {
        return false;
    }

    const VkDescriptorSetLayout setLayout = this->m_bindless->WrittenSetLayout();
    VkDescriptorSetAllocateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    info.descriptorPool = this->m_writtenPool;
    info.descriptorSetCount = 1;
    info.pSetLayouts = &setLayout;

    if (!Check(vkAllocateDescriptorSets(device, &info, &this->m_writtenSet), "vkAllocateDescriptorSets")) {
        this->m_writtenSet = VK_NULL_HANDLE;
        return false;
    }

    VkWriteDescriptorSet written = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    written.dstSet = this->m_writtenSet;
    written.dstBinding = Bindless::WRITTEN_COUNT_BINDING;
    written.descriptorCount = 1;
    written.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER;
    written.pTexelBufferView = &this->m_countView;
    vkUpdateDescriptorSets(device, 1, &written, 0, nullptr);
    return true;
}

void ScreenPasses::CountBecomes(VkCommandBuffer commands, CountUse from, CountUse to) {
    constexpr VkPipelineStageFlags2 STAGES[] = { VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT };
    constexpr VkAccessFlags2 ACCESSES[] = { VK_ACCESS_2_SHADER_READ_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT };
    VkBufferMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2 };
    barrier.srcStageMask = STAGES[static_cast<size_t>(from)];
    barrier.srcAccessMask = ACCESSES[static_cast<size_t>(from)];
    barrier.dstStageMask = STAGES[static_cast<size_t>(to)];
    barrier.dstAccessMask = ACCESSES[static_cast<size_t>(to)];
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = this->m_count.handle;
    barrier.size = VK_WHOLE_SIZE;
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.bufferMemoryBarrierCount = 1;
    dependency.pBufferMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
}

bool ScreenPasses::MakeCommon() {
    if (this->m_isSetWritten) {
        return true;
    }

    if (this->m_refusedIn == this->m_frames->Current()) {
        return false;
    }

    if (!this->m_nearestSampler) {
        SamplerDesc sampler;
        this->m_linearSampler = this->m_bindless->Sampler(sampler);
        sampler.wrapU = sampler.wrapV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        this->m_repeatSampler = this->m_bindless->Sampler(sampler);
        sampler.mag = sampler.min = VK_FILTER_NEAREST;
        sampler.wrapU = sampler.wrapV = VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
        this->m_mirrorSampler = this->m_bindless->Sampler(sampler);
        sampler.wrapU = sampler.wrapV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        this->m_nearestSampler = this->m_bindless->Sampler(sampler);
        this->m_maskSlot = this->m_bindless->AddImage(this->m_bindless->WhiteView());
        this->m_lightSlot = this->m_bindless->AddImage(this->m_bindless->BlackView());
    }

    if (!this->m_noMaps.handle) {
        ImageDesc desc;
        desc.format = this->m_context->m_depthFormat;
        desc.layers = 2;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        desc.name = "No sun maps";
        this->m_noMaps = this->m_context->CreateImage(desc);

        if (this->m_noMaps.handle) {
            BecomeReadWhole(this->m_frames->Uploads(), this->m_noMaps);
            this->m_noMapsSlot = this->m_bindless->AddImage(this->m_noMaps.view);
        }
    }

    if (!this->m_records.handle) {
        this->m_records = this->m_context->CreateBuffer(2 * STAGE_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Screen pass records");
    }

    if (!this->m_pool && this->m_records.handle) {
        constexpr std::array<VkDescriptorPoolSize, 2> SIZES = Bindless::RecordsPoolSizes(1);
        VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        pool.maxSets = 1;
        pool.poolSizeCount = static_cast<uint32_t>(SIZES.size());
        pool.pPoolSizes = SIZES.data();

        if (!Check(vkCreateDescriptorPool(this->m_context->m_device, &pool, nullptr, &this->m_pool), "vkCreateDescriptorPool")) {
            this->m_pool = VK_NULL_HANDLE;
        }
    }

    const bool hasAll = this->m_maskSlot && this->m_lightSlot && this->m_noMapsSlot && this->m_records.handle && this->m_pool && this->MakeCount();

    if (hasAll) {
        const VkDescriptorSetLayout setLayout = this->m_bindless->RecordsSetLayout();
        VkDescriptorSetAllocateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
        info.descriptorPool = this->m_pool;
        info.descriptorSetCount = 1;
        info.pSetLayouts = &setLayout;

        if (this->m_set || Check(vkAllocateDescriptorSets(this->m_context->m_device, &info, &this->m_set), "vkAllocateDescriptorSets")) {
            const VkDescriptorBufferInfo buffers[2] = { { this->m_records.handle, 0, STAGE_BYTES }, { this->m_records.handle, STAGE_BYTES, STAGE_BYTES } };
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

            vkUpdateDescriptorSets(this->m_context->m_device, 2, writes, 0, nullptr);

            if (this->m_countView) {
                VkWriteDescriptorSet read = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
                read.dstSet = this->m_set;
                read.dstBinding = Bindless::COUNT_BINDING;
                read.descriptorCount = 1;
                read.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
                read.pTexelBufferView = &this->m_countView;
                vkUpdateDescriptorSets(this->m_context->m_device, 1, &read, 0, nullptr);
            }

            this->m_isSetWritten = true;
        } else {
            this->m_set = VK_NULL_HANDLE;
        }
    }

    if (!this->m_isSetWritten) {
        this->m_refusedIn = this->m_frames->Current();
    }

    return this->m_isSetWritten;
}

VkPipeline ScreenPasses::FindPipeline(const Modern::ProgramPair& names, std::span<const VkFormat> formats, bool isLamp) {
    std::array<VkFormat, 1 + MORE_COLOR_TARGETS> all = {};
    std::ranges::copy(formats, all.begin());
    auto made = std::ranges::find_if(this->m_made, [&](const Made& one) { return one.names == names && one.formats == all && one.isLamp == isLamp; });

    if (made == this->m_made.end()) {
        this->m_made.push_back({ names, all, isLamp });
        made = this->m_made.end() - 1;
    }

    if (made->pipeline || made->isRefused) {
        return made->pipeline;
    }

    auto pair = std::ranges::find(this->m_pairs, names, &Pair::names);

    if (pair == this->m_pairs.end()) {
        this->m_pairs.push_back({ names });
        pair = this->m_pairs.end() - 1;
    }

    if (pair->found.state == FoundPrograms::State::Later) {
        pair->found = FindPlayerPrograms(*this->m_programs, this->m_maker, names);
    }

    made->isRefused = pair->found.state == FoundPrograms::State::Never;

    if (pair->found.state != FoundPrograms::State::Ready) {
        return VK_NULL_HANDLE;
    }

    PipelineDesc desc;
    desc.vertex = pair->found.vertex;
    desc.pixel = pair->found.pixel;
    desc.records = true;
    desc.colorFormat = all[0];
    std::copy(all.begin() + 1, all.end(), desc.moreColors.begin());

    if (isLamp) {
        desc.attributeCount = 2;
        desc.attributes[0] = { static_cast<uint8_t>(Modern::LIGHT_IMAGE_PLACE_LOCATION), 0, 0, VK_FORMAT_R32G32B32_SFLOAT };
        desc.attributes[1] = { static_cast<uint8_t>(Modern::LIGHT_IMAGE_RAY_LOCATION), 0, 3 * sizeof(float), VK_FORMAT_R32G32B32_SFLOAT };
        desc.blend = true;
        desc.source = VK_BLEND_FACTOR_ONE;
        desc.destination = VK_BLEND_FACTOR_ONE;
    }

    made->pipeline = this->m_maker.Get(desc, &made->isRefused);
    return made->pipeline;
}

VkPipeline ScreenPasses::FindPipeline(const Modern::OcclusionDraw& draw) {
    std::array<VkFormat, Modern::OCCLUSION_LAYERS> formats = {};

    for (uint32_t i = 0; i < draw.targetCount; i++) {
        formats[i] = this->Of(draw.targets[i].picture).image.format;
    }

    return this->FindPipeline(draw.programs, std::span(formats).first(draw.targetCount), false);
}

void ScreenPasses::Show(bool pictures) {
    if (!this->m_maskSlot) {
        return;
    }

    const PictureState& mask = this->Of(Modern::Picture::ShadowMask);
    const PictureState& light = this->Of(Modern::Picture::LightImage);
    const VkImageView maskView = pictures && mask.image.handle ? mask.image.view : VK_NULL_HANDLE;
    const VkImageView lightView = pictures && light.image.handle ? light.image.view : VK_NULL_HANDLE;

    if (maskView != this->m_shownMask) {
        this->m_shownMask = maskView;
        this->m_bindless->ReplaceImage(this->m_maskSlot, maskView ? maskView : this->m_bindless->WhiteView());
    }

    if (lightView != this->m_shownLight) {
        this->m_shownLight = lightView;
        this->m_bindless->ReplaceImage(this->m_lightSlot, lightView ? lightView : this->m_bindless->BlackView());
    }
}

bool ScreenPasses::Prepare(const Modern::PassSettings& settings, uint32_t width, uint32_t height, VkSampleCountFlagBits samples) {
    this->m_isReady = false;
    this->m_isPending = false;

    if (!this->m_context || !this->m_programs || !Modern::NeedsPrepass(settings, width, height)) {
        return false;
    }

    this->m_asked = true;
    this->m_settings = settings;
    this->m_preparedIn = this->m_frames->Current();

    if (!this->MakeCommon() || !this->MakePictures(width, height, samples)) {
        this->Show(false);
        return false;
    }

    bool isReady = true;
    this->m_planned = Modern::PlanOcclusion(settings, width, height, this->m_plan);

    for (uint32_t i = 0; i < this->m_planned; i++) {
        this->m_planPipelines[i] = this->FindPipeline(this->m_plan[i]);
        isReady &= this->m_planPipelines[i] != VK_NULL_HANDLE;
    }

    this->m_maskPipeline = VK_NULL_HANDLE;
    this->m_lampPipeline = VK_NULL_HANDLE;

    if (Modern::NeedsShadowMask(settings, width, height)) {
        const VkFormat format = this->Of(Modern::Picture::ShadowMask).image.format;
        this->m_maskPipeline = this->FindPipeline(Modern::ShadowMaskPrograms(), { &format, 1 }, false);
        isReady &= this->m_maskPipeline != VK_NULL_HANDLE;
    }

    if (settings.localLights) {
        const VkFormat format = this->Of(Modern::Picture::LightImage).image.format;
        this->m_lampPipeline = this->FindPipeline(Modern::LightImagePrograms(), { &format, 1 }, true);
        isReady &= this->m_lampPipeline != VK_NULL_HANDLE;
    }

    this->m_isReady = isReady;
    this->Show(isReady);
    this->m_isPending = !isReady && std::ranges::none_of(this->m_made, &Made::isRefused);
    return isReady;
}

void ScreenPasses::Hold() {
    this->m_isReady = false;
    this->Show(false);
}

void ScreenPasses::PrepassBecomesTarget(VkCommandBuffer commands, bool again) {
    // A target that is drawn into again was one already.
    const VkImageLayout from = again ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    BecomeTarget(commands, this->LinearDepth().handle, 0, 0, from);
    BecomeTarget(commands, this->Normals().handle, 0, 0, from);
}

void ScreenPasses::PrepassBecomesRead(VkCommandBuffer commands) {
    BecomeRead(commands, this->LinearDepth().handle, 0, 0);
    BecomeRead(commands, this->Normals().handle, 0, 0);
}

void ScreenPasses::DepthBecomesTarget(VkCommandBuffer commands) {
    BecomeTarget(commands, this->LinearDepth().handle, 0, 0, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void ScreenPasses::DepthBecomesRead(VkCommandBuffer commands) {
    BecomeRead(commands, this->LinearDepth().handle, 0, 0);
}

ScreenPasses::Target ScreenPasses::TargetOf(const Modern::PictureTarget& target) {
    const PictureState& state = this->Of(target.picture);
    return { state.image.handle, state.levels.empty() ? state.image.targetViews[target.layer] : state.levels[target.level], target.level, target.layer };
}

Modern::PassSlots ScreenPasses::Slots() const {
    Modern::PassSlots slots;
    slots.normals = this->Of(Modern::Picture::Normals).slot;
    slots.occlusion = this->Of(Modern::Picture::Occlusion).slot;
    slots.workA = this->Of(Modern::Picture::OcclusionWorkA).slot;
    slots.workB = this->Of(Modern::Picture::OcclusionWorkB).slot;
    slots.layers = this->Of(Modern::Picture::OcclusionLayers).slot;
    slots.importanceA = this->Of(Modern::Picture::OcclusionImportanceA).slot;
    slots.importanceB = this->Of(Modern::Picture::OcclusionImportanceB).slot;
    slots.mirrorSampler = this->m_mirrorSampler;

    for (uint32_t i = 0; i < Modern::OCCLUSION_LAYERS; i++) {
        const PictureState& half = this->m_pictures[static_cast<size_t>(Modern::Picture::HalfDepth0) + i];
        slots.halfDepth[i] = half.slot;

        for (uint32_t level = 0; level < slots.halfDepthLevel[i].size() && level < half.levelSlots.size(); level++) {
            slots.halfDepthLevel[i][level] = half.levelSlots[level];
        }
    }

    return slots;
}

std::span<uint8_t> ScreenPasses::WriteRecord(uint32_t number, bool vertex) {
    const VkCommandBuffer uploads = this->m_frames->Uploads();

    if (this->m_rewrittenIn != this->m_frames->Current()) {
        this->m_rewrittenIn = this->m_frames->Current();
        WaitForDraws(uploads);
    }

    return CopyTo(*this->m_frames, uploads, this->m_records, (vertex ? STAGE_BYTES : 0) + static_cast<VkDeviceSize>(number) * Modern::RECORD_BYTES, Modern::RECORD_BYTES);
}

void ScreenPasses::DrawOver(VkCommandBuffer commands, std::span<const Target> targets, uint32_t width, uint32_t height, VkPipeline pipeline, uint32_t record) {
    std::array<VkRenderingAttachmentInfo, 1 + MORE_COLOR_TARGETS> colors = {};

    for (size_t i = 0; i < targets.size(); i++) {
        BecomeTarget(commands, targets[i].image, targets[i].level, targets[i].layer);
        colors[i] = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        colors[i].imageView = targets[i].view;
        colors[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colors[i].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colors[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }

    VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    rendering.renderArea.extent = { width, height };
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = static_cast<uint32_t>(targets.size());
    rendering.pColorAttachments = colors.data();
    const VkViewport viewport = TurnedViewport(width, height);
    vkCmdBeginRendering(commands, &rendering);
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &rendering.renderArea);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdPushConstants(commands, this->m_bindless->RecordsLayout(), Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(record), &record);
    vkCmdDraw(commands, 3, 1, 0, 0);
    vkCmdEndRendering(commands);

    for (const Target& target : targets) {
        BecomeRead(commands, target.image, target.level, target.layer);
    }
}

void ScreenPasses::DrawLamps(VkCommandBuffer commands, const PictureState& state, const Slice& rectangles, std::span<const uint32_t> lamps, const VkRect2D& part) {
    BecomeTarget(commands, state.image.handle, 0, 0);
    VkRenderingAttachmentInfo color = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = state.image.targetViews[0];
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    rendering.renderArea.extent = { state.image.width, state.image.height };
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    vkCmdBeginRendering(commands, &rendering);

    if (!lamps.empty()) {
        const VkViewport viewport = TurnedViewport(state.image.width, state.image.height);
        const VkDeviceSize stride = Modern::LIGHT_IMAGE_VERTEX_BYTES;
        vkCmdSetViewport(commands, 0, 1, &viewport);
        vkCmdSetScissor(commands, 0, 1, &part);
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_lampPipeline);
        vkCmdBindVertexBuffers2(commands, 0, 1, &rectangles.buffer, &rectangles.offset, nullptr, &stride);

        for (const uint32_t lamp : lamps) {
            const uint32_t record = FIRST_LAMP_RECORD + lamp;
            vkCmdPushConstants(commands, this->m_bindless->RecordsLayout(), Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(record), &record);
            vkCmdDraw(commands, Modern::LIGHT_IMAGE_VERTICES, 1, lamp * Modern::LIGHT_IMAGE_VERTICES, 0);
        }
    }

    vkCmdEndRendering(commands);
    BecomeRead(commands, state.image.handle, 0, 0);
}

void ScreenPasses::Fill(VkCommandBuffer commands, Modern::Picture picture, float value) {
    const PictureState& state = this->Of(picture);

    if (!state.image.handle) {
        return;
    }

    BecomeTarget(commands, state.image.handle, 0, 0);
    VkRenderingAttachmentInfo color = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = state.image.targetViews[0];
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = { { value, value, value, value } };
    VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    rendering.renderArea.extent = { state.image.width, state.image.height };
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    vkCmdBeginRendering(commands, &rendering);
    vkCmdEndRendering(commands);
    BecomeRead(commands, state.image.handle, 0, 0);
}

void ScreenPasses::FillUndrawn(VkCommandBuffer commands, bool mask, bool light) {
    if (mask && this->m_maskPipeline) {
        this->Fill(commands, Modern::Picture::ShadowMask, 1.0f);
    }

    if (light && this->m_lampPipeline) {
        this->Fill(commands, Modern::Picture::LightImage, 0.0f);
    }
}

bool ScreenPasses::Draw(VkCommandBuffer commands, const ScreenPassView& view) {
    this->m_counts = {};
    this->m_bearersIn = 0;

    if (!this->IsReady()) {
        return false;
    }

    // A second view of the submission: the pictures are those of the first one, which this one must not read.
    if (this->m_drawnIn == this->m_frames->Current()) {
        this->FillUndrawn(commands, true, true);
        return false;
    }

    const std::span<const Modern::Lamp> lamps = view.lamps.first(std::min<size_t>(view.lamps.size(), this->m_lampPipeline ? MOST_LAMPS : 0));
    constexpr uint32_t COMMON_BYTES = UNREAD_BYTES + Modern::OCCLUSION_LAYERS * static_cast<uint32_t>(Modern::OCCLUSION_BYTES) + static_cast<uint32_t>(Modern::SHADOW_MASK_BYTES + Modern::SHADOW_MASK_CLOUDS_BYTES + Modern::SHADOW_MASK_VIEW_BYTES + Modern::LIGHT_IMAGE_SCREEN_BYTES);
    static_assert(Modern::OCCLUSION_BYTES % 16 == 0 && Modern::SHADOW_MASK_BYTES % 16 == 0 && Modern::SHADOW_MASK_CLOUDS_BYTES % 16 == 0 && Modern::SHADOW_MASK_VIEW_BYTES % 16 == 0 && Modern::LIGHT_IMAGE_LAMP_BYTES % 16 == 0);
    const Slice common = this->m_frames->Upload(COMMON_BYTES, 16);
    const Slice lampBlocks = lamps.empty() ? Slice() : this->m_frames->Upload(lamps.size() * Modern::LIGHT_IMAGE_LAMP_BYTES, 16);
    const Slice rectangles = lamps.empty() ? Slice() : this->m_frames->Upload(lamps.size() * Modern::LIGHT_IMAGE_RECTANGLE_BYTES, 16);

    if (!common.data || (!lamps.empty() && (!lampBlocks.data || !rectangles.data)) || IsRefusedForTools()) {
        // The colours of this frame read the pictures all the same.
        this->FillUndrawn(commands, true, true);
        return false;
    }

    this->m_drawnIn = this->m_frames->Current();
    Modern::SceneFrame frame = view.frame;
    frame.viewDepth = this->Of(Modern::Picture::LinearDepth).slot;
    frame.nearestSampler = this->m_nearestSampler;
    frame.frame.clampSampler = this->m_linearSampler;
    frame.frame.layerSampler = this->m_repeatSampler;
    frame.black = Bindless::BLACK_SLOT;
    frame.white = 0;
    frame.frame.shadowMask = this->m_maskSlot;
    frame.frame.light0 = this->m_lightSlot;
    Modern::SunShadows shadows = view.shadows;

    if (!frame.shadowMaps || !shadows.count) {
        frame.shadowMaps = this->m_noMapsSlot;
        shadows.count = 0;
    }

    const Modern::PassSlots slots = this->Slots();
    const std::span<std::byte> blocks = std::as_writable_bytes(std::span(common.data, COMMON_BYTES));
    uint32_t offset = 0;
    const auto take = [&](size_t bytes) {
        const uint32_t at = offset;
        offset += static_cast<uint32_t>(bytes);
        return at;
    };
    const uint32_t unread = take(UNREAD_BYTES);
    std::memset(common.data + unread, 0, UNREAD_BYTES);
    std::array<uint32_t, Modern::OCCLUSION_LAYERS> quarters;

    for (uint32_t i = 0; i < Modern::OCCLUSION_LAYERS; i++) {
        quarters[i] = take(Modern::OCCLUSION_BYTES);

        if (this->m_planned) {
            Modern::FillOcclusion(frame, view.view, this->m_settings, view.occlusion, i, blocks.subspan(quarters[i], Modern::OCCLUSION_BYTES));
        }
    }

    Modern::ShadowMaskBlocks maskBlocks;
    maskBlocks.unread = common.address + unread;
    const uint32_t mask = take(Modern::SHADOW_MASK_BYTES);
    const uint32_t clouds = take(Modern::SHADOW_MASK_CLOUDS_BYTES);
    const uint32_t maskView = take(Modern::SHADOW_MASK_VIEW_BYTES);
    const uint32_t screen = take(Modern::LIGHT_IMAGE_SCREEN_BYTES);
    maskBlocks.mask = common.address + mask;
    maskBlocks.clouds = common.address + clouds;
    maskBlocks.view = common.address + maskView;
    bool isWritten = true;

    for (uint32_t i = 0; i < this->m_planned; i++) {
        const std::span<uint8_t> pixel = this->WriteRecord(i, false);
        const std::span<uint8_t> vertex = this->WriteRecord(i, true);
        isWritten = isWritten && !pixel.empty() && !vertex.empty() && Modern::FillOcclusionRecord(frame, slots, this->m_plan[i], common.address + quarters[this->m_plan[i].quarter], common.address + unread, std::as_writable_bytes(pixel))
            && Modern::FillOcclusionRecord(frame, slots, this->m_plan[i], common.address + quarters[this->m_plan[i].quarter], common.address + unread, std::as_writable_bytes(vertex));
    }

    if (this->m_maskPipeline) {
        Modern::PassSlots maskSlots = slots;

        // Without an occlusion nothing is in the way.
        if (!this->m_planned) {
            maskSlots.occlusion = 0;
        }

        const std::span<uint8_t> pixel = this->WriteRecord(MASK_RECORD, false);
        const std::span<uint8_t> vertex = this->WriteRecord(MASK_RECORD, true);
        isWritten = isWritten && !pixel.empty() && !vertex.empty() && Modern::FillShadowMask(frame, this->m_settings, shadows, blocks.subspan(mask, Modern::SHADOW_MASK_BYTES))
            && Modern::FillShadowMaskClouds(blocks.subspan(clouds, Modern::SHADOW_MASK_CLOUDS_BYTES)) && Modern::FillShadowMaskView(view.view, blocks.subspan(maskView, Modern::SHADOW_MASK_VIEW_BYTES))
            && Modern::FillShadowMaskPixelRecord(frame, maskSlots, maskBlocks, std::as_writable_bytes(pixel)) && Modern::FillShadowMaskVertexRecord(maskBlocks, std::as_writable_bytes(vertex));
    }

    uint32_t lampCount = 0;
    // The parts of the screen the drawn lamps light, and the one that holds who carries one of them.
    std::array<ScreenPart, MOST_LAMPS> parts;
    std::array<bool, MOST_LAMPS> isCarried;
    std::optional<ScreenPart> bearers;

    if (this->m_lampPipeline) {
        isWritten = isWritten && Modern::FillLightImageScreen(blocks.subspan(screen, Modern::LIGHT_IMAGE_SCREEN_BYTES));

        for (const Modern::Lamp& lamp : lamps) {
            Modern::PlacedLamp placed;

            if (!isWritten || Modern::PlaceLamp(frame, view.view, lamp, placed) != Modern::LampOnScreen::Drawn) {
                continue;
            }

            const std::span<std::byte> block = std::as_writable_bytes(std::span(lampBlocks.data, lamps.size() * Modern::LIGHT_IMAGE_LAMP_BYTES)).subspan(lampCount * Modern::LIGHT_IMAGE_LAMP_BYTES, Modern::LIGHT_IMAGE_LAMP_BYTES);
            const std::span<std::byte> rectangle = std::as_writable_bytes(std::span(rectangles.data, lamps.size() * Modern::LIGHT_IMAGE_RECTANGLE_BYTES)).subspan(lampCount * Modern::LIGHT_IMAGE_RECTANGLE_BYTES, Modern::LIGHT_IMAGE_RECTANGLE_BYTES);

            if (!Modern::FillLightImageLamp(lamp, placed, block) || !Modern::FillLightImageRectangle(view.view, placed, rectangle)) {
                continue;
            }

            const std::span<uint8_t> pixel = this->WriteRecord(FIRST_LAMP_RECORD + lampCount, false);
            const std::span<uint8_t> vertex = this->WriteRecord(FIRST_LAMP_RECORD + lampCount, true);
            isWritten = isWritten && !pixel.empty() && !vertex.empty()
                && Modern::FillLightImagePixelRecord(frame, slots, lampBlocks.address + lampCount * Modern::LIGHT_IMAGE_LAMP_BYTES, common.address + unread, std::as_writable_bytes(pixel))
                && Modern::FillLightImageVertexRecord(common.address + screen, common.address + unread, std::as_writable_bytes(vertex));

            if (!isWritten) {
                continue;
            }

            parts[lampCount] = placed.rectangle;
            isCarried[lampCount] = lamp.bearerReach > 0.0f && AddBearer(frame, view.view, lamp, bearers);
            lampCount++;
        }
    }

    const float blend[4] = {};
    vkCmdSetCullMode(commands, VK_CULL_MODE_NONE);
    vkCmdSetPrimitiveTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    vkCmdSetDepthTestEnable(commands, VK_FALSE);
    vkCmdSetDepthWriteEnable(commands, VK_FALSE);
    vkCmdSetDepthCompareOp(commands, VK_COMPARE_OP_ALWAYS);
    vkCmdSetDepthBiasEnable(commands, VK_FALSE);
    vkCmdSetDepthBias(commands, 0.0f, 0.0f, 0.0f);
    vkCmdSetBlendConstants(commands, blend);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_bindless->RecordsLayout(), GXVK_RECORDS_SET, 1, &this->m_set, 0, nullptr);

    for (uint32_t i = 0; isWritten && i < this->m_planned; i++) {
        const Modern::OcclusionDraw& draw = this->m_plan[i];
        std::array<Target, Modern::OCCLUSION_LAYERS> targets;

        for (uint32_t target = 0; target < draw.targetCount; target++) {
            targets[target] = this->TargetOf(draw.targets[target]);
        }

        if (draw.writesCount) {
            // The count starts at nothing in every frame.
            this->CountBecomes(commands, CountUse::Read, CountUse::Cleared);
            vkCmdFillBuffer(commands, this->m_count.handle, 0, VK_WHOLE_SIZE, 0);
            this->CountBecomes(commands, CountUse::Cleared, CountUse::Written);
            vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_bindless->RecordsLayout(), Bindless::WRITTEN_SET, 1, &this->m_writtenSet, 0, nullptr);
        }

        this->DrawOver(commands, std::span(targets).first(draw.targetCount), draw.width, draw.height, this->m_planPipelines[i], i);

        if (draw.writesCount) {
            this->CountBecomes(commands, CountUse::Written, CountUse::Read);
        }

        this->m_counts.occlusionDraws++;
    }

    if (this->m_maskPipeline) {
        const PictureState& state = this->Of(Modern::Picture::ShadowMask);
        const Target target = { state.image.handle, state.image.targetViews[0] };

        if (isWritten) {
            this->DrawOver(commands, { &target, 1 }, state.image.width, state.image.height, this->m_maskPipeline, MASK_RECORD);
            this->m_counts.maskDraws++;
        } else {
            this->FillUndrawn(commands, true, false);
        }
    }

    if (this->m_lampPipeline) {
        // The numbers of the lamps to draw.
        std::array<uint32_t, MOST_LAMPS> drawn;
        std::iota(drawn.begin(), drawn.end(), 0u);
        const PictureState& state = this->Of(Modern::Picture::LightImage);
        this->DrawLamps(commands, state, rectangles, std::span(drawn).first(isWritten ? lampCount : 0), { {}, { state.image.width, state.image.height } });
        this->m_counts.lamps = lampCount;

        if (isWritten && bearers) {
            uint32_t others = 0;

            for (uint32_t i = 0; i < lampCount; i++) {
                if (!isCarried[i] && Meet(parts[i], *bearers)) {
                    drawn[others++] = i;
                }
            }

            if (!others) {
                this->m_bearerSlot = Bindless::BLACK_SLOT;
                this->m_bearersIn = this->m_frames->Current();
            } else if (this->MakeBearerLight()) {
                this->DrawLamps(commands, this->m_bearerLight, rectangles, std::span(drawn).first(others), PixelsOf(*bearers, state.image.width, state.image.height));
                this->m_bearerSlot = this->m_bearerLight.slot;
                this->m_bearersIn = this->m_frames->Current();
                this->m_isBearerLightUsed = true;
                this->m_counts.bearerLamps = others;
            }
        }
    }

    return isWritten;
}

VkDeviceSize ScreenPasses::Bytes() const {
    VkDeviceSize bytes = this->m_records.size;

    for (const PictureState& state : this->m_pictures) {
        bytes += state.image.handle ? state.description.bytes : 0;
    }

    bytes += this->m_bearerLight.image.handle ? this->m_bearerLight.description.bytes : 0;

    for (const Image* image : { &this->m_ownDepth, &this->m_noMaps }) {
        if (image->handle) {
            VkMemoryRequirements needed;
            vkGetImageMemoryRequirements(this->m_context->m_device, image->handle, &needed);
            bytes += needed.size;
        }
    }

    return bytes;
}

} // namespace GxVk

#ifdef WOWDECOMP_DEBUG_FEATURES

namespace GxVk {

void ScreenPasses::CopyForTools(VkCommandBuffer commands, ModernPrograms::Picture picture, Image& to) {
    const PictureState& state = this->Of(picture);

    if (!state.image.handle || to.samples != VK_SAMPLE_COUNT_1_BIT) {
        return;
    }

    VkImageMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = state.image.handle;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
    Transition(commands, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageBlit blit = {};
    blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    blit.srcOffsets[1] = { static_cast<int32_t>(state.image.width), static_cast<int32_t>(state.image.height), 1 };
    blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    blit.dstOffsets[1] = { static_cast<int32_t>(to.width), static_cast<int32_t>(to.height), 1 };
    vkCmdBlitImage(commands, state.image.handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    vkCmdPipelineBarrier2(commands, &dependency);
}

} // namespace GxVk

#endif
