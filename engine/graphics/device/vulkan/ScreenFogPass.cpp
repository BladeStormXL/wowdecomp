#include "engine/graphics/device/vulkan/ScreenFogPass.h"
#include <algorithm>
#include <span>
#include <utility>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/vulkan/Buildings.h"
#include "engine/graphics/device/vulkan/GroundMemory.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

namespace GxVk {

namespace {

namespace Modern = ModernPrograms;

constexpr VkFormat GRID_FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkImageUsageFlags GRID_USAGE = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
/// The runs of a group of the largest programs.
constexpr uint32_t GROUP_RUNS = 64;
/// The largest alignment a device may ask of the offset of a storage buffer.
constexpr VkDeviceSize STORAGE_ALIGNMENT = 256;
constexpr VkDeviceSize BLOCK_ALIGNMENT = 64;

constexpr VkDeviceSize Aligned(VkDeviceSize bytes, VkDeviceSize alignment) {
    return (bytes + alignment - 1) & ~(alignment - 1);
}

/// Where the records stand: those of the steps, then the one of each stage of the draw over the screen.
constexpr VkDeviceSize STEP_BYTES = Modern::MAX_FOG_STEPS * Modern::RECORD_BYTES;
constexpr VkDeviceSize PIXEL_AT = Aligned(STEP_BYTES, STORAGE_ALIGNMENT);
constexpr VkDeviceSize VERTEX_AT = PIXEL_AT + Aligned(Modern::RECORD_BYTES, STORAGE_ALIGNMENT);
constexpr VkDeviceSize RECORD_BUFFER_BYTES = VERTEX_AT + Modern::RECORD_BYTES;
/// The blocks of a frame: the grid, the draw over the screen, then each body.
constexpr VkDeviceSize SCREEN_AT = Aligned(Modern::FOG_GRID_BYTES, BLOCK_ALIGNMENT);
constexpr VkDeviceSize BODIES_AT = SCREEN_AT + Aligned(Modern::FOG_SCREEN_BYTES, BLOCK_ALIGNMENT);
constexpr VkDeviceSize BODY_STRIDE = Aligned(Modern::FOG_BODY_BYTES, BLOCK_ALIGNMENT);

static_assert(Modern::SHARED_SET == 0 && Modern::RECORDS_SET == GXVK_RECORDS_SET && Modern::WRITTEN_SET == 3);
static_assert(Modern::RECORDS_BINDING == GXVK_PIXEL_RECORDS_BINDING && Modern::VERTEX_RECORDS_BINDING == GXVK_VERTEX_RECORDS_BINDING);

/// The card makes pictures of three dimensions of this format, filters them, and lets a program that does not name the format read and
/// write them.
bool HasGridFormat(VkPhysicalDevice device) {
    VkFormatProperties3 more = { VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3 };
    VkFormatProperties2 properties = { VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &more };
    vkGetPhysicalDeviceFormatProperties2(device, GRID_FORMAT, &properties);
    constexpr VkFormatFeatureFlags2 NEEDED = VK_FORMAT_FEATURE_2_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_2_STORAGE_READ_WITHOUT_FORMAT_BIT | VK_FORMAT_FEATURE_2_STORAGE_WRITE_WITHOUT_FORMAT_BIT
        | VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_FILTER_LINEAR_BIT | VK_FORMAT_FEATURE_2_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_2_TRANSFER_DST_BIT;
    VkImageFormatProperties limits = {};
    return (more.optimalTilingFeatures & NEEDED) == NEEDED
        && vkGetPhysicalDeviceImageFormatProperties(device, GRID_FORMAT, VK_IMAGE_TYPE_3D, VK_IMAGE_TILING_OPTIMAL, GRID_USAGE, 0, &limits) == VK_SUCCESS;
}

ScreenFogLevel::Time Now() {
    return std::chrono::steady_clock::now();
}

bool IsSame(const Modern::PictureDescription& a, const Modern::PictureDescription& b) {
    return a.picture == b.picture && a.width == b.width && a.height == b.height && a.depth == b.depth;
}

void BecomesRead(VkCommandBuffer commands, Image& image) {
    Transition(commands, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

} // namespace

void ScreenFogPass::Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_bindless = &bindless;
    this->m_programs = std::move(programs);
    this->m_maker.Create(pipelines);
}

void ScreenFogPass::Destroy() {
    if (!this->m_context) {
        return;
    }

    this->m_maker.Destroy();
    this->m_made.clear();

    for (Grid* const grid : { &this->m_grid, &this->m_kept[0], &this->m_kept[1] }) {
        this->m_context->DestroyImage(grid->image);
        *grid = {};
    }

    this->m_dither.Destroy(*this->m_context);
    this->m_context->DestroyBuffer(this->m_records);
    // Null ones are nothing to destroy. The slots go with the device.
    const VkDevice device = this->m_context->m_device;
    vkDestroyDescriptorPool(device, this->m_pool, nullptr);
    vkDestroyPipelineLayout(device, this->m_layout, nullptr);
    vkDestroyDescriptorSetLayout(device, this->m_recordsLayout, nullptr);
    vkDestroyDescriptorSetLayout(device, this->m_emptyLayout, nullptr);
    vkDestroyDescriptorSetLayout(device, this->m_writtenLayout, nullptr);
    this->m_pool = VK_NULL_HANDLE;
    this->m_layout = VK_NULL_HANDLE;
    this->m_recordsLayout = VK_NULL_HANDLE;
    this->m_emptyLayout = VK_NULL_HANDLE;
    this->m_writtenLayout = VK_NULL_HANDLE;
    this->m_isLayoutRefused = false;
    this->m_stepSets = {};
    this->m_writtenSets = {};
    this->m_screenSet = VK_NULL_HANDLE;
    this->m_records = {};
    this->m_nearestRepeat = this->m_linearClamp = 0;
    this->m_screenNames = {};
    this->m_screenPrograms = { FoundPrograms::State::Later };
    this->m_screenPipeline = VK_NULL_HANDLE;
    this->m_isScreenRefused = this->m_isRefused = this->m_isPending = this->m_isLacking = this->m_hasLooked = false;
    this->m_pictures = 0;
    this->m_isClear = false;
    this->m_keptState = {};
    this->m_isReady = false;
    this->m_preparedIn = this->m_filledIn = 0;
    this->m_level = {};
    this->m_toldLevel.reset();
    this->m_isUsed = false;
    this->m_lastUsed.reset();
    this->m_programs.reset();
    this->m_context = nullptr;
}

void ScreenFogPass::Leave() {
    if (this->m_context) {
        this->GiveBack();
        this->m_level.Forget();
        this->m_toldLevel.reset();
        this->m_isUsed = false;
        this->m_lastUsed.reset();
    }
}

void ScreenFogPass::GiveBack() {
    for (Grid* const grid : { &this->m_grid, &this->m_kept[0], &this->m_kept[1] }) {
        if (grid->slot) {
            this->m_bindless->RemoveImage(grid->slot);
        }

        if (grid->image.handle) {
            this->m_frames->Retire(grid->image);
        }

        *grid = {};
    }

    this->m_pictures = 0;
    this->m_isClear = false;
    this->m_isReady = false;
    this->m_keptState = {};
    this->m_isPending = false;
}

void ScreenFogPass::Update(std::chrono::steady_clock::time_point now) {
    if (this->m_isUsed) {
        this->m_isUsed = false;
        this->m_lastUsed = now;
    } else if (this->m_lastUsed && now - *this->m_lastUsed > KEPT_FOR) {
        this->Leave();
    }
}

ScreenFogPass::Grid& ScreenFogPass::Of(Modern::Picture picture) {
    return picture == Modern::Picture::FogGridKeptA ? this->m_kept[0] : picture == Modern::Picture::FogGridKeptB ? this->m_kept[1] : this->m_grid;
}

const char* ScreenFogPass::Lacks() const {
    const VkPhysicalDeviceLimits& limits = this->m_context->m_properties.limits;

    if (!this->m_context->m_features.storageWithoutFormat || !HasGridFormat(this->m_context->m_physicalDevice)) {
        return "pictures of three dimensions a compute program can write without their format";
    }

    if (limits.maxComputeWorkGroupInvocations < GROUP_RUNS) {
        return "room for the groups of the programs";
    }

    return nullptr;
}

bool ScreenFogPass::MakeLayout() {
    if (this->m_layout || this->m_isLayoutRefused) {
        return this->m_layout != VK_NULL_HANDLE;
    }

    const VkDevice device = this->m_context->m_device;
    // What fails here would fail again.
    this->m_isLayoutRefused = true;
    constexpr VkShaderStageFlags COMPUTE = VK_SHADER_STAGE_COMPUTE_BIT;
    const std::array<VkDescriptorSetLayoutBinding, 3> records = { {
        { Modern::RECORDS_BINDING, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, COMPUTE, nullptr },
        { Bindless::LAMPS_BINDING, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, COMPUTE, nullptr },
        { Bindless::LAMP_CELLS_BINDING, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1, COMPUTE, nullptr },
    } };
    const VkDescriptorSetLayoutBinding written = { Modern::FOG_WRITTEN_BINDING, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, COMPUTE, nullptr };

    const auto makeSet = [device](std::span<const VkDescriptorSetLayoutBinding> bindings, VkDescriptorSetLayout& layout) {
        VkDescriptorSetLayoutCreateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        return Check(vkCreateDescriptorSetLayout(device, &info, nullptr, &layout), "vkCreateDescriptorSetLayout");
    };

    if (!makeSet(records, this->m_recordsLayout) || !makeSet({}, this->m_emptyLayout) || !makeSet({ &written, 1 }, this->m_writtenLayout)) {
        return false;
    }

    constexpr uint32_t STEP_SETS = static_cast<uint32_t>(std::tuple_size_v<decltype(this->m_stepSets)>);
    constexpr std::array<VkDescriptorPoolSize, 2> SCREEN_SIZES = Bindless::RecordsPoolSizes(1);
    const std::array<VkDescriptorPoolSize, 3> sizes = { {
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 * STEP_SETS + SCREEN_SIZES[0].descriptorCount },
        { VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, STEP_SETS + SCREEN_SIZES[1].descriptorCount },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, Modern::FOG_PICTURES },
    } };
    VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pool.maxSets = STEP_SETS + Modern::FOG_PICTURES + 1;
    pool.poolSizeCount = static_cast<uint32_t>(sizes.size());
    pool.pPoolSizes = sizes.data();

    if (!Check(vkCreateDescriptorPool(device, &pool, nullptr, &this->m_pool), "vkCreateDescriptorPool")) {
        this->m_pool = VK_NULL_HANDLE;
        return false;
    }

    std::array<VkDescriptorSetLayout, STEP_SETS + Modern::FOG_PICTURES + 1> layouts;
    std::array<VkDescriptorSet, layouts.size()> sets = {};
    std::fill_n(layouts.begin(), STEP_SETS, this->m_recordsLayout);
    std::fill_n(layouts.begin() + STEP_SETS, Modern::FOG_PICTURES, this->m_writtenLayout);
    layouts.back() = this->m_bindless->RecordsSetLayout();
    VkDescriptorSetAllocateInfo allocate = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    allocate.descriptorPool = this->m_pool;
    allocate.descriptorSetCount = static_cast<uint32_t>(layouts.size());
    allocate.pSetLayouts = layouts.data();

    if (!Check(vkAllocateDescriptorSets(device, &allocate, sets.data()), "vkAllocateDescriptorSets")) {
        return false;
    }

    std::copy_n(sets.begin(), STEP_SETS, this->m_stepSets.begin());
    std::copy_n(sets.begin() + STEP_SETS, Modern::FOG_PICTURES, this->m_writtenSets.begin());
    this->m_screenSet = sets.back();
    // The first set and the push constants are those of the client's other layouts: the set stays bound.
    const VkDescriptorSetLayout all[4] = { this->m_bindless->SetLayout(), this->m_recordsLayout, this->m_emptyLayout, this->m_writtenLayout };
    const VkPushConstantRange push = Bindless::PushRange();
    VkPipelineLayoutCreateInfo layout = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    layout.setLayoutCount = 4;
    layout.pSetLayouts = all;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;

    if (!Check(vkCreatePipelineLayout(device, &layout, nullptr, &this->m_layout), "vkCreatePipelineLayout")) {
        this->m_layout = VK_NULL_HANDLE;
        return false;
    }

    this->m_isLayoutRefused = false;
    return true;
}

VkPipeline ScreenFogPass::FindPipeline(const Modern::ProgramName& name) {
    auto made = std::ranges::find(this->m_made, name, &Made::name);

    if (made == this->m_made.end()) {
        this->m_made.push_back({ name });
        made = this->m_made.end() - 1;
    }

    if (!made->pipeline && !made->isRefused) {
        const auto words = this->m_programs->Find(name);
        const std::optional<const Program*> program = !words ? std::nullopt : words->empty() ? std::optional<const Program*>(nullptr) : this->m_maker.GetProgram(*words);

        if (program && *program) {
            made->pipeline = this->m_maker.GetCompute(*program, { this->m_layout }, &made->isRefused);
        } else if (program) {
            made->isRefused = true;
        }
    }

    this->m_isRefused |= made->isRefused;
    return made->pipeline;
}

VkPipeline ScreenFogPass::FindScreenPipeline(const TargetFormats& targets) {
    const Modern::ProgramPair names = Modern::FogScreenPrograms(this->m_view.settings);

    if (names != this->m_screenNames) {
        this->m_screenNames = names;
        this->m_screenPrograms = { FoundPrograms::State::Later };
        this->m_screenPipeline = VK_NULL_HANDLE;
        this->m_isScreenRefused = false;
    }

    if (targets != this->m_screenTargets) {
        this->m_screenTargets = targets;
        this->m_screenPipeline = VK_NULL_HANDLE;
        this->m_isScreenRefused = false;
    }

    if (this->m_screenPrograms.state == FoundPrograms::State::Later) {
        this->m_screenPrograms = FindPlayerPrograms(*this->m_programs, this->m_maker, names);
    }

    if (this->m_screenPrograms.state == FoundPrograms::State::Ready && !this->m_screenPipeline && !this->m_isScreenRefused) {
        PipelineDesc desc;
        desc.vertex = this->m_screenPrograms.vertex;
        desc.pixel = this->m_screenPrograms.pixel;
        desc.records = true;
        desc.SetTargets(targets);
        desc.blend = true;
        desc.source = VK_BLEND_FACTOR_ONE;
        desc.destination = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        this->m_screenPipeline = this->m_maker.Get(desc, &this->m_isScreenRefused);
    }

    this->m_isRefused |= this->m_isScreenRefused || this->m_screenPrograms.state == FoundPrograms::State::Never;
    return this->m_screenPipeline;
}

bool ScreenFogPass::FindPipelines(const TargetFormats& targets) {
    this->m_isRefused = false;
    // All are asked for before one is waited for.
    bool isReady = this->FindScreenPipeline(targets) != VK_NULL_HANDLE;

    for (uint32_t i = 0; i < this->m_plan.stepCount; i++) {
        const Modern::ProgramName& name = this->m_plan.steps[i].program;
        isReady &= name.container.empty() || this->FindPipeline(name) != VK_NULL_HANDLE;
    }

    this->m_isPending = !isReady && !this->m_isRefused;
    return isReady;
}

void ScreenFogPass::TellLevel() {
    const std::optional<uint32_t> level = this->m_level.IsLess() ? std::optional(this->m_level.Level()) : std::nullopt;

    if (level == this->m_toldLevel) {
        return;
    }

    this->m_toldLevel = level;
    const uint32_t slices = Modern::FogSlices(this->m_level.Settings());

    if (!level) {
        CGxDevice::Log("Vulkan: the lit fog takes all of its %u slices again", slices);
    } else if (slices) {
        CGxDevice::Log("Vulkan: the lit fog takes %u slices, memory is short", slices);
    } else {
        CGxDevice::Log("Vulkan: no lit fog, memory is short");
    }
}

ScreenFogMemory ScreenFogPass::Memory() const {
    const VideoMemoryUse use = this->m_context->VideoMemoryInUse();
    ScreenFogMemory memory = { use.used, use.budget, 0, this->m_frames->IsShort() };

    for (uint32_t i = 0; i < this->m_pictures; i++) {
        memory.held += this->m_descriptions[i].bytes;
    }

    return memory;
}

bool ScreenFogPass::Holds(const Modern::FogSettings& settings) const {
    std::array<Modern::PictureDescription, Modern::FOG_PICTURES> wanted;
    const Modern::Frame& frame = this->m_view.frame.frame;
    const uint32_t count = Modern::DescribeFogPictures(settings, frame.width, frame.height, wanted);
    return count && count == this->m_pictures && std::ranges::equal(std::span(wanted).first(count), std::span(this->m_descriptions).first(count), IsSame);
}

void ScreenFogPass::ChooseLevel(const TargetFormats& targets) {
    const uint32_t level = this->m_level.Level();

    if (Modern::HasFog(this->m_level.Settings()) && !this->Holds(this->m_level.Settings())) {
        const uint32_t fitting = this->m_level.Fitting(this->Memory());

        if (fitting < level) {
            this->m_level.Take(fitting, Now());

            if (!fitting) {
                this->GiveBack();
                this->TellLevel();
            }
        }

        return;
    }

    if (!this->m_level.IsTime(Now())) {
        return;
    }

    const uint32_t fitting = this->m_level.Higher(this->Memory());

    if (fitting > level) {
        this->Plan(this->m_level.SettingsAt(fitting), this->m_view.sunMaps);

        if (this->m_plan.drawn && !this->FindPipelines(targets) && this->m_isPending) {
            return;
        }
    }

    this->m_level.Take(fitting > level && this->m_plan.drawn && !this->m_isRefused ? fitting : level, Now());
}

void ScreenFogPass::Plan(const Modern::FogSettings& settings, uint32_t sunMaps) {
    this->m_view.settings = settings;
    Modern::FogInputs inputs;
    inputs.bodies = this->m_bodies;
    inputs.sunMaps = sunMaps;
    inputs.lamps = this->m_view.lamps;
    inputs.startAgain = this->m_view.startAgain;
    this->m_plan = Modern::PlanFog(settings, this->m_view.frame, Modern::ViewOf(this->m_view.frame.frame.viewToClip), this->m_view.values, inputs, this->m_keptState);
}

bool ScreenFogPass::MakePicture(Grid& grid, const Modern::PictureDescription& description) {
    ImageDesc desc;
    desc.format = GRID_FORMAT;
    desc.width = description.width;
    desc.height = description.height;
    desc.depth = description.depth;
    desc.volume = true;
    desc.usage = GRID_USAGE;
    desc.name = "Fog grid";
    grid.image = this->m_context->CreateImage(desc);
    grid.slot = grid.image.handle ? this->m_bindless->AddImage(grid.image.view) : 0;
    return grid.slot != 0;
}

bool ScreenFogPass::MakePictures() {
    if (this->Holds(this->m_view.settings)) {
        return true;
    }

    std::array<Modern::PictureDescription, Modern::FOG_PICTURES> wanted;
    const Modern::Frame& frame = this->m_view.frame.frame;
    const uint32_t count = Modern::DescribeFogPictures(this->m_view.settings, frame.width, frame.height, wanted);

    // The sets are written again: not after a use of them in the submission being recorded.
    if (!count || this->m_filledIn == this->m_frames->Current()) {
        return false;
    }

    // The sides are under the 256 every card has.
    static_assert(Modern::FogSettings().gridWidth <= 256 && Modern::FogSettings().gridHeight <= 256);
    this->GiveBack();
    this->m_frames->Wait(this->m_frames->Current() - 1);
    bool isMade = true;

    for (uint32_t i = 0; i < count && isMade; i++) {
        Grid& grid = this->Of(wanted[i].picture);
        isMade = this->MakePicture(grid, wanted[i]);

        if (isMade) {
            grid.written = this->m_writtenSets[i];
            const VkDescriptorImageInfo image = { VK_NULL_HANDLE, grid.image.view, VK_IMAGE_LAYOUT_GENERAL };
            VkWriteDescriptorSet write = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            write.dstSet = grid.written;
            write.dstBinding = Modern::FOG_WRITTEN_BINDING;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            write.pImageInfo = &image;
            vkUpdateDescriptorSets(this->m_context->m_device, 1, &write, 0, nullptr);
        }
    }

    if (!isMade) {
        this->GiveBack();
        this->m_level.Refuse(Now());
        this->TellLevel();
        return false;
    }

    std::ranges::copy(wanted, this->m_descriptions.begin());
    this->m_pictures = count;
    this->TellLevel();
    this->Clear(this->m_frames->Uploads());
    return true;
}

void ScreenFogPass::Clear(VkCommandBuffer commands) {
    constexpr VkClearColorValue ZEROS = {};
    constexpr VkImageSubresourceRange ALL = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    Transition(commands, this->m_grid.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdClearColorImage(commands, this->m_grid.image.handle, this->m_grid.image.layout, &ZEROS, 1, &ALL);
    BecomesRead(commands, this->m_grid.image);
    this->m_isClear = true;
}

bool ScreenFogPass::Prepare(const ScreenFogView& view, const TargetFormats& targets) {
    this->m_isReady = false;
    this->m_isPending = false;

    // One view of a submission has the fog: the draws of another before it read the grid.
    if (!this->m_context || !this->m_programs || (this->m_preparedIn == this->m_frames->Current() && this->m_filledIn == this->m_preparedIn)) {
        return false;
    }

    if (!this->m_hasLooked) {
        this->m_hasLooked = true;
        const char* const lacks = this->Lacks();
        this->m_isLacking = lacks != nullptr;

        if (lacks) {
            CGxDevice::Log("Vulkan: the card has no %s, the lit fog is not drawn", lacks);
        }
    }

    if (this->m_isLacking || !this->MakeLayout()) {
        return false;
    }

    const Modern::Frame& frame = view.frame.frame;

    this->m_view = view;
    this->m_bodies.assign(view.bodies.begin(), view.bodies.end());
    // They are the caller's.
    this->m_view.bodies = {};
    this->m_view.frame.frame.fogs = {};
    this->m_view.frame.groupFogs = {};
    this->m_level.Ask(view.settings, frame.width, frame.height);
    this->ChooseLevel(targets);
    this->Plan(this->m_level.Settings(), view.sunMaps);

    if (!this->m_plan.drawn) {
        return false;
    }

    this->m_isUsed = true;

    if (!this->FindPipelines(targets) || !this->MakePictures() || !this->m_dither.Make(*this->m_context, *this->m_frames, *this->m_bindless)) {
        return false;
    }

    // New pictures hold nothing that the plan could mix with.
    if (this->m_plan.blends && !this->m_keptState.holds) {
        this->m_view.startAgain = true;
        this->Plan(this->m_view.settings, view.sunMaps);
    }

    if (!this->m_records.handle) {
        this->m_records = this->m_context->CreateBuffer(RECORD_BUFFER_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Fog records");

        if (!this->m_records.handle) {
            return false;
        }

        const std::array<VkDescriptorBufferInfo, 2> buffers = { { { this->m_records.handle, PIXEL_AT, Modern::RECORD_BYTES }, { this->m_records.handle, VERTEX_AT, Modern::RECORD_BYTES } } };
        std::array<VkWriteDescriptorSet, 2> writes = {};

        for (uint32_t i = 0; i < writes.size(); i++) {
            writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[i].dstSet = this->m_screenSet;
            writes[i].dstBinding = i ? Modern::VERTEX_RECORDS_BINDING : Modern::RECORDS_BINDING;
            writes[i].descriptorCount = 1;
            writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            writes[i].pBufferInfo = &buffers[i];
        }

        vkUpdateDescriptorSets(this->m_context->m_device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }

    if (!this->m_nearestRepeat) {
        SamplerDesc sampler;
        sampler.mag = sampler.min = VK_FILTER_NEAREST;
        sampler.wrapU = sampler.wrapV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        this->m_nearestRepeat = this->m_bindless->Sampler(sampler);
        sampler.mag = sampler.min = VK_FILTER_LINEAR;
        sampler.wrapU = sampler.wrapV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        this->m_linearClamp = this->m_bindless->Sampler(sampler);
    }

    this->m_preparedIn = this->m_frames->Current();
    this->m_isReady = true;
    return true;
}

bool ScreenFogPass::FillBlocks(const SceneOfPicture& scene, uint32_t viewDepth, uint32_t nearest) {
    const VkDeviceSize blockBytes = BODIES_AT + this->m_plan.bodyCount * BODY_STRIDE;
    const Slice slice = this->m_frames->Upload(blockBytes, BLOCK_ALIGNMENT);

    if (!slice.data) {
        return false;
    }

    const std::span<std::byte> to = std::as_writable_bytes(std::span(slice.data, static_cast<size_t>(blockBytes)));
    Modern::SceneFrame frame = scene.frame;
    frame.frame.previousGroundToView = this->m_view.frame.frame.previousGroundToView;
    frame.viewDepth = viewDepth;
    frame.nearestSampler = nearest;
    const Modern::PassView view = Modern::ViewOf(this->m_view.frame.frame.viewToClip);
    bool isFilled = Modern::FillFogGrid(frame, view, this->m_plan, this->m_view.values, this->m_view.moment, {}, to.first(Modern::FOG_GRID_BYTES))
        && Modern::FillFogScreen(this->m_plan, to.subspan(SCREEN_AT, Modern::FOG_SCREEN_BYTES));

    for (uint32_t i = 0; i < this->m_plan.bodyCount; i++) {
        const Modern::FogPlannedBody& planned = this->m_plan.bodies[i];
        isFilled = isFilled && Modern::FillFogBody(frame, planned, this->m_bodies[planned.index], this->m_view.values, this->m_view.moment, to.subspan(BODIES_AT + i * BODY_STRIDE, Modern::FOG_BODY_BYTES));
    }

    Modern::FogSlots slots;
    slots.grid = this->m_grid.slot;
    slots.keptA = this->m_kept[0].slot;
    slots.keptB = this->m_kept[1].slot;
    slots.dither = this->m_dither.Slot();
    slots.ditherSampler = this->m_nearestRepeat;
    slots.sunRamp = frame.black;
    Modern::FogBlocks blocks;
    blocks.grid = slice.address;
    blocks.sunShadows = scene.shadows;
    blocks.lightCells = scene.cells;
    blocks.unread = scene.unread;
    const VkCommandBuffer uploads = this->m_frames->Uploads();
    WaitForDraws(uploads);
    const std::span<uint8_t> steps = CopyTo(*this->m_frames, uploads, this->m_records, 0, this->m_plan.stepCount * Modern::RECORD_BYTES);
    const std::span<uint8_t> pixel = CopyTo(*this->m_frames, uploads, this->m_records, PIXEL_AT, Modern::RECORD_BYTES);
    const std::span<uint8_t> vertex = CopyTo(*this->m_frames, uploads, this->m_records, VERTEX_AT, Modern::RECORD_BYTES);

    if (steps.empty() || pixel.empty() || vertex.empty()) {
        return false;
    }

    // The place of a step in the plan is the number of its record. One without a program leaves its place as it is.
    for (uint32_t i = 0; i < this->m_plan.stepCount; i++) {
        const Modern::FogGridStep& step = this->m_plan.steps[i];
        blocks.body = slice.address + BODIES_AT + step.body * BODY_STRIDE;

        if (!step.program.container.empty()) {
            isFilled = isFilled && Modern::FillFogStepRecord(frame, slots, blocks, step, std::as_writable_bytes(steps.subspan(i * Modern::RECORD_BYTES, Modern::RECORD_BYTES)));
        }
    }

    return isFilled && Modern::FillFogScreenPixelRecord(frame, slots, slice.address + SCREEN_AT, scene.unread, std::as_writable_bytes(pixel)) && Modern::FillFogScreenVertexRecord(scene.unread, std::as_writable_bytes(vertex));
}

void ScreenFogPass::Run(VkCommandBuffer commands, const Modern::FogGridStep& step, uint32_t record) {
    Grid& written = this->Of(step.written);
    Grid& from = this->Of(step.from);

    switch (step.step) {
        case Modern::FogStep::Clear:
            this->Clear(commands);
            return;
        case Modern::FogStep::Keep: {
            Transition(commands, from.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
            Transition(commands, written.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
            VkImageCopy whole = {};
            whole.srcSubresource = whole.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            whole.extent = { this->m_plan.width, this->m_plan.height, this->m_plan.slices };
            vkCmdCopyImage(commands, from.image.handle, from.image.layout, written.image.handle, written.image.layout, 1, &whole);
            return;
        }
        case Modern::FogStep::Blend:
            BecomesRead(commands, from.image);
            BecomesRead(commands, this->m_grid.image);
            break;
        case Modern::FogStep::Global:
        case Modern::FogStep::Body:
        case Modern::FogStep::Lamps:
        case Modern::FogStep::Sum:
            break;
    }

    Transition(commands, written.image, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, this->FindPipeline(step.program));
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, this->m_layout, Modern::WRITTEN_SET, 1, &written.written, 0, nullptr);
    vkCmdPushConstants(commands, this->m_layout, Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(record), &record);
    vkCmdDispatch(commands, step.groups[0], step.groups[1], step.groups[2]);
}

bool ScreenFogPass::Fill(VkCommandBuffer commands, const SceneOfPicture* scene, uint32_t viewDepth, uint32_t nearest) {
    this->m_stepsRun = 0;

    if (!this->IsReady() || this->m_filledIn == this->m_frames->Current()) {
        return false;
    }

    bool hasPrograms = true;

    // The maps of the sun are made after Prepare. Where there was no room for them the bodies are lit all through, by other programs.
    if (scene && !scene->ways.shadowMaps && std::ranges::any_of(std::span(this->m_plan.steps).first(this->m_plan.stepCount), [](const Modern::FogGridStep& step) { return (step.reads & Modern::FOG_READS_SUN_MAPS) != 0; })) {
        this->Plan(this->m_view.settings, 0);
        hasPrograms = this->FindPipelines(this->m_screenTargets);
    }

    const bool canFill = hasPrograms && this->m_plan.bodyCount && scene && scene->lamps && scene->lampCells && this->FillBlocks(*scene, viewDepth, nearest);

    if (!canFill) {
        this->m_keptState = {};

        if (!this->m_isClear) {
            this->Clear(commands);
        }

        return false;
    }

    static_assert(std::tuple_size_v<decltype(this->m_stepSets)> > FRAMES_IN_FLIGHT);
    const VkDescriptorSet set = this->m_stepSets[this->m_frames->Current() % this->m_stepSets.size()];
    const std::array<VkDescriptorBufferInfo, 2> buffers = { { { this->m_records.handle, 0, STEP_BYTES }, { scene->lamps, 0, VK_WHOLE_SIZE } } };
    std::array<VkWriteDescriptorSet, 3> writes = {};

    for (VkWriteDescriptorSet& write : writes) {
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = set;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }

    writes[0].dstBinding = Modern::RECORDS_BINDING;
    writes[0].pBufferInfo = &buffers[0];
    writes[1].dstBinding = Bindless::LAMPS_BINDING;
    writes[1].pBufferInfo = &buffers[1];
    writes[2].dstBinding = Bindless::LAMP_CELLS_BINDING;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    writes[2].pTexelBufferView = &scene->lampCells;
    vkUpdateDescriptorSets(this->m_context->m_device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, this->m_layout, Modern::RECORDS_SET, 1, &set, 0, nullptr);

    for (uint32_t i = 0; i < this->m_plan.stepCount; i++) {
        this->Run(commands, this->m_plan.steps[i], i);
    }

    BecomesRead(commands, this->m_grid.image);
    this->m_isClear = false;
    this->m_keptState = this->m_plan.kept;
    this->m_filledIn = this->m_frames->Current();
    this->m_stepsRun = this->m_plan.stepCount;
    return true;
}

void ScreenFogPass::Draw(VkCommandBuffer commands) {
    if (!this->CanDraw()) {
        return;
    }

    const Modern::Frame& frame = this->m_view.frame.frame;
    // Clip space with y up, over a target whose first line is its top.
    const VkViewport viewport = { 0.0f, static_cast<float>(frame.height), static_cast<float>(frame.width), -static_cast<float>(frame.height), 0.0f, 1.0f };
    const VkRect2D whole = { {}, { frame.width, frame.height } };
    constexpr uint32_t RECORD = 0;
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &whole);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_screenPipeline);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_bindless->RecordsLayout(), GXVK_RECORDS_SET, 1, &this->m_screenSet, 0, nullptr);
    vkCmdPushConstants(commands, this->m_bindless->RecordsLayout(), Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(RECORD), &RECORD);
    vkCmdDraw(commands, 3, 1, 0, 0);
}

ScreenFogUse ScreenFogPass::Use() const {
    ScreenFogUse use;
    use.waiting = this->m_maker.Waiting() + (this->m_isPending ? 1 : 0);

    for (uint32_t i = 0; i < this->m_pictures; i++) {
        use.bytes += this->m_descriptions[i].bytes;
    }

    if (this->m_pictures) {
        use.slices = this->m_descriptions[0].depth;
        use.bodies = this->m_stepsRun ? this->m_plan.bodyCount : 0;
        use.steps = this->m_stepsRun;
    }

    return use;
}

} // namespace GxVk
