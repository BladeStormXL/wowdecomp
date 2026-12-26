#include "engine/graphics/device/vulkan/SmoothingPass.h"
#include <algorithm>
#include <span>
#include <string>
#include "engine/graphics/device/vulkan/GroundMemory.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"

namespace GxVk {

namespace {

namespace Modern = ModernPrograms;
using Modern::SmoothingPart;
using Modern::SmoothingStage;

/// One whole number of 8 bits without a sign.
constexpr VkFormat EDGES_FORMAT = VK_FORMAT_R8_UINT;
/// Zeros behind the record, for the blocks no program reads.
constexpr uint32_t UNREAD_BYTES = 256;
constexpr uint32_t RECORD_BUFFER_BYTES = Modern::RECORD_BYTES + UNREAD_BYTES;
/// The runs of the largest group, that of the step that finds the edges. Vulkan promises half of it.
constexpr uint32_t GROUP_RUNS = 256;
/// The buffers and the images one program is given beside the shared set. Vulkan promises four of each.
constexpr uint32_t STORAGE_BUFFERS = Modern::SMOOTHING_PARTS - 2 + 1;
constexpr uint32_t STORAGE_IMAGES = 2;
/// Memory that was refused is asked for again this many submissions later, twice as many after each refusal, up to the last number.
constexpr uint64_t REFUSED_SUBMISSIONS = 60;
constexpr uint64_t MOST_REFUSED_SUBMISSIONS = 60 * 64;

constexpr size_t At(SmoothingPart part) {
    return static_cast<size_t>(part);
}

/// An image of this format can be read and written by a program that does not name the format.
bool IsWrittenWithoutFormat(VkPhysicalDevice device, VkFormat format) {
    VkFormatProperties3 more = { VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3 };
    VkFormatProperties2 properties = { VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &more };
    vkGetPhysicalDeviceFormatProperties2(device, format, &properties);
    constexpr VkFormatFeatureFlags2 NEEDED = VK_FORMAT_FEATURE_2_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_2_STORAGE_READ_WITHOUT_FORMAT_BIT | VK_FORMAT_FEATURE_2_STORAGE_WRITE_WITHOUT_FORMAT_BIT;
    return (more.optimalTilingFeatures & NEEDED) == NEEDED;
}

void WaitFor(VkCommandBuffer commands, VkPipelineStageFlags2 stages, VkAccessFlags2 written, VkPipelineStageFlags2 next, VkAccessFlags2 used) {
    VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    barrier.srcStageMask = stages;
    barrier.srcAccessMask = written;
    barrier.dstStageMask = next;
    barrier.dstAccessMask = used;
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
}

} // namespace

void SmoothingPass::Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_bindless = &bindless;
    this->m_programs = std::move(programs);
    this->m_maker.Create(pipelines);
}

void SmoothingPass::Destroy() {
    if (!this->m_context) {
        return;
    }

    this->m_maker.Destroy();
    this->m_made.clear();
    const VkDevice device = this->m_context->m_device;

    for (Buffer& buffer : this->m_buffers) {
        this->m_context->DestroyBuffer(buffer);
    }

    this->m_context->DestroyBuffer(this->m_record);
    this->m_context->DestroyImage(this->m_edges);
    // Null ones are nothing to destroy. The slot goes with the device.
    vkDestroyDescriptorPool(device, this->m_pool, nullptr);
    vkDestroyPipelineLayout(device, this->m_layout, nullptr);
    vkDestroyDescriptorSetLayout(device, this->m_recordLayout, nullptr);
    vkDestroyDescriptorSetLayout(device, this->m_emptyLayout, nullptr);
    vkDestroyDescriptorSetLayout(device, this->m_partsLayout, nullptr);
    this->m_pool = VK_NULL_HANDLE;
    this->m_layout = VK_NULL_HANDLE;
    this->m_recordLayout = VK_NULL_HANDLE;
    this->m_emptyLayout = VK_NULL_HANDLE;
    this->m_partsLayout = VK_NULL_HANDLE;
    this->m_recordSet = VK_NULL_HANDLE;
    this->m_partsSet = VK_NULL_HANDLE;
    this->m_isLayoutRefused = false;
    this->m_plan = {};
    this->m_planPipelines = {};
    this->m_planWidth = 0;
    this->m_planHeight = 0;
    this->m_isPending = false;
    this->m_slot = 0;
    this->m_picture = 0;
    this->m_bytes = 0;
    this->m_refusedIn = 0;
    this->m_drawnIn = 0;
    this->m_lastAsked.reset();
    this->m_asked = false;
    this->m_programs.reset();
    this->m_context = nullptr;
}

void SmoothingPass::Leave() {
    if (!this->m_context) {
        return;
    }

    if (this->m_slot) {
        this->m_bindless->RemoveImage(this->m_slot);
    }

    for (Buffer& buffer : this->m_buffers) {
        if (buffer.handle) {
            this->m_frames->Retire(buffer);
            buffer = {};
        }
    }

    if (this->m_record.handle) {
        this->m_frames->Retire(this->m_record);
        this->m_record = {};
    }

    if (this->m_edges.handle) {
        this->m_frames->Retire(this->m_edges);
        this->m_edges = {};
    }

    this->m_slot = 0;
    this->m_picture = 0;
    this->m_bytes = 0;
    this->m_isPending = false;
    this->m_asked = false;
    this->m_lastAsked.reset();
}

void SmoothingPass::Update(std::chrono::steady_clock::time_point now) {
    if (this->m_asked) {
        this->m_asked = false;
        this->m_lastAsked = now;
    } else if (this->m_lastAsked && now - *this->m_lastAsked > KEPT_FOR) {
        this->Leave();
    }
}

const char* SmoothingPass::Lacks(VkFormat format, uint32_t width, uint32_t height) const {
    const Features& features = this->m_context->m_features;
    const VkPhysicalDeviceLimits& limits = this->m_context->m_properties.limits;

    if (!features.storageWithoutFormat || !IsWrittenWithoutFormat(this->m_context->m_physicalDevice, format) || !IsWrittenWithoutFormat(this->m_context->m_physicalDevice, EDGES_FORMAT)) {
        return "pictures a compute program can write without their format";
    }

    if (!features.boundedPipelines && !features.boundedBuffers) {
        return "bounds for what a program writes in a buffer (robustBufferAccess)";
    }

    if (limits.maxComputeWorkGroupInvocations < GROUP_RUNS || limits.maxPerStageDescriptorStorageBuffers < STORAGE_BUFFERS || limits.maxPerStageDescriptorStorageImages < STORAGE_IMAGES) {
        return "room for the groups or the buffers of the programs";
    }

    std::array<Modern::SmoothingPartDescription, Modern::SMOOTHING_OWN_PARTS> parts;
    const uint32_t count = Modern::DescribeSmoothingParts({}, width, height, parts);

    for (uint32_t i = 0; i < count; i++) {
        if (!parts[i].picture && parts[i].bytes > limits.maxStorageBufferRange) {
            return "a buffer large enough for a picture of this size";
        }
    }

    return nullptr;
}

bool SmoothingPass::MakeLayout() {
    if (this->m_partsSet || this->m_isLayoutRefused) {
        return this->m_partsSet != VK_NULL_HANDLE;
    }

    const VkDevice device = this->m_context->m_device;
    // What fails here would fail again.
    this->m_isLayoutRefused = true;
    const VkDescriptorSetLayoutBinding record = { Modern::RECORDS_BINDING, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    std::array<VkDescriptorSetLayoutBinding, Modern::SMOOTHING_PARTS> parts;

    for (uint32_t i = 0; i < parts.size(); i++) {
        const bool isImage = i == At(SmoothingPart::Colour) || i == At(SmoothingPart::Edges);
        parts[i] = { i, isImage ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    }

    const auto makeSet = [device](std::span<const VkDescriptorSetLayoutBinding> bindings, VkDescriptorSetLayout& layout) {
        VkDescriptorSetLayoutCreateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        return Check(vkCreateDescriptorSetLayout(device, &info, nullptr, &layout), "vkCreateDescriptorSetLayout");
    };

    if (!makeSet({ &record, 1 }, this->m_recordLayout) || !makeSet({}, this->m_emptyLayout) || !makeSet(parts, this->m_partsLayout)) {
        return false;
    }

    // The first set and the push constants are those of the client's other layouts: the set stays bound.
    static_assert(Modern::SHARED_SET == 0 && Modern::RECORDS_SET == 1 && Modern::WRITTEN_SET == 3);
    const VkDescriptorSetLayout sets[4] = { this->m_bindless->SetLayout(), this->m_recordLayout, this->m_emptyLayout, this->m_partsLayout };
    const VkPushConstantRange push = Bindless::PushRange();
    VkPipelineLayoutCreateInfo layout = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    layout.setLayoutCount = 4;
    layout.pSetLayouts = sets;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;

    if (!Check(vkCreatePipelineLayout(device, &layout, nullptr, &this->m_layout), "vkCreatePipelineLayout")) {
        return false;
    }

    const VkDescriptorPoolSize sizes[2] = { { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, STORAGE_BUFFERS }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, STORAGE_IMAGES } };
    VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pool.maxSets = 2;
    pool.poolSizeCount = 2;
    pool.pPoolSizes = sizes;

    if (!Check(vkCreateDescriptorPool(device, &pool, nullptr, &this->m_pool), "vkCreateDescriptorPool")) {
        return false;
    }

    const VkDescriptorSetLayout own[2] = { this->m_recordLayout, this->m_partsLayout };
    VkDescriptorSet made[2] = {};
    VkDescriptorSetAllocateInfo allocate = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    allocate.descriptorPool = this->m_pool;
    allocate.descriptorSetCount = 2;
    allocate.pSetLayouts = own;

    if (!Check(vkAllocateDescriptorSets(device, &allocate, made), "vkAllocateDescriptorSets")) {
        return false;
    }

    this->m_recordSet = made[0];
    this->m_partsSet = made[1];
    this->m_isLayoutRefused = false;
    return true;
}

VkPipeline SmoothingPass::FindPipeline(const Modern::ProgramName& name) {
    auto made = std::ranges::find(this->m_made, name, &Made::name);

    if (made == this->m_made.end()) {
        this->m_made.push_back({ name });
        made = this->m_made.end() - 1;
    }

    if (made->pipeline || made->isRefused) {
        return made->pipeline;
    }

    const auto words = this->m_programs->Find(name);

    if (!words) {
        return VK_NULL_HANDLE;
    }

    const std::optional<const Program*> program = words->empty() ? std::optional<const Program*>(nullptr) : this->m_maker.GetProgram(*words);

    if (!program) {
        return VK_NULL_HANDLE;
    }

    if (!*program) {
        made->isRefused = true;
        return VK_NULL_HANDLE;
    }

    made->pipeline = this->m_maker.GetCompute(*program, { this->m_layout, true }, &made->isRefused);
    return made->pipeline;
}

bool SmoothingPass::HasPipelines(const Modern::SmoothingSettings& settings, uint32_t width, uint32_t height) {
    this->m_isPending = false;

    if (!this->m_context || !this->m_programs || !Modern::HasSmoothing(settings, width, height) || !this->MakeLayout()) {
        return false;
    }

    if (settings != this->m_planSettings || width != this->m_planWidth || height != this->m_planHeight) {
        this->m_plan = Modern::PlanSmoothing(settings, width, height);
        this->m_planPipelines = {};
        this->m_planSettings = settings;
        this->m_planWidth = width;
        this->m_planHeight = height;
    }

    bool isReady = this->m_plan.drawn;
    bool isRefused = false;

    // All are asked for before one is waited for.
    for (uint32_t i = 0; i < this->m_plan.stepCount; i++) {
        const Modern::SmoothingStep& step = this->m_plan.steps[i];

        if (step.stage != SmoothingStage::Clear && !this->m_planPipelines[i]) {
            this->m_planPipelines[i] = this->FindPipeline(step.program);
            isReady &= this->m_planPipelines[i] != VK_NULL_HANDLE;
            isRefused |= std::ranges::find(this->m_made, step.program, &Made::name)->isRefused;
        }
    }

    this->m_isPending = !isReady && !isRefused;
    return isReady;
}

bool SmoothingPass::MakeParts(const Image& picture) {
    if (this->m_picture == picture.number) {
        return true;
    }

    // The sets are written again: not after a use of them in the submission being recorded.
    if (this->m_drawnIn == this->m_frames->Current() || (this->m_refusedIn && this->m_frames->Current() < this->m_refusedIn + this->m_refusedFor)) {
        return false;
    }

    this->Leave();
    this->m_frames->Wait(this->m_frames->Current() - 1);
    std::array<Modern::SmoothingPartDescription, Modern::SMOOTHING_OWN_PARTS> parts;
    const uint32_t count = Modern::DescribeSmoothingParts(this->m_planSettings, picture.width, picture.height, parts);
    bool isMade = count == parts.size();

    for (uint32_t i = 0; isMade && i < count; i++) {
        const Modern::SmoothingPartDescription& part = parts[i];
        const std::string name(part.name);

        if (part.picture) {
            ImageDesc desc;
            desc.format = EDGES_FORMAT;
            desc.width = part.width;
            desc.height = part.height;
            desc.usage = VK_IMAGE_USAGE_STORAGE_BIT;
            desc.name = name.c_str();
            this->m_edges = this->m_context->CreateImage(desc);
            isMade = this->m_edges.handle != VK_NULL_HANDLE;
        } else {
            // A buffer of its own each: a program that writes behind the end of its list then reaches no other part.
            const VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | (part.part == SmoothingPart::Counters ? VK_BUFFER_USAGE_TRANSFER_DST_BIT : 0)
                | (part.part == SmoothingPart::Groups ? VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT : 0);
            Buffer& buffer = this->m_buffers[At(part.part)];
            buffer = this->m_context->CreateBuffer(part.bytes, usage, BufferMemory::Device, name.c_str());
            isMade = buffer.handle != VK_NULL_HANDLE;
        }

        this->m_bytes += part.bytes;
    }

    if (isMade) {
        this->m_record = this->m_context->CreateBuffer(RECORD_BUFFER_BYTES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Smoothing record");
        this->m_slot = this->m_record.handle ? this->m_bindless->AddImage(picture.view) : 0;
        this->m_bytes += RECORD_BUFFER_BYTES;
    }

    const std::span<uint8_t> record = this->m_slot ? CopyTo(*this->m_frames, this->m_frames->Uploads(), this->m_record, 0, RECORD_BUFFER_BYTES) : std::span<uint8_t>();

    if (!record.empty()) {
        std::ranges::fill(record, uint8_t(0));
        isMade = Modern::FillSmoothingRecord(this->m_slot, this->m_record.address + Modern::RECORD_BYTES, 0, std::as_writable_bytes(record.first(Modern::RECORD_BYTES)));
    }

    if (!isMade || record.empty()) {
        this->Leave();
        this->m_refusedFor = this->m_refusedIn ? std::min(this->m_refusedFor * 2, MOST_REFUSED_SUBMISSIONS) : REFUSED_SUBMISSIONS;
        this->m_refusedIn = this->m_frames->Current();
        return false;
    }

    this->m_refusedIn = 0;
    this->m_picture = picture.number;
    this->WriteSets(picture);
    return true;
}

void SmoothingPass::WriteSets(const Image& picture) {
    const VkDescriptorBufferInfo record = { this->m_record.handle, 0, Modern::RECORD_BYTES };
    const VkDescriptorImageInfo images[2] = { { VK_NULL_HANDLE, picture.view, VK_IMAGE_LAYOUT_GENERAL }, { VK_NULL_HANDLE, this->m_edges.view, VK_IMAGE_LAYOUT_GENERAL } };
    std::array<VkDescriptorBufferInfo, Modern::SMOOTHING_PARTS> buffers = {};
    std::array<VkWriteDescriptorSet, Modern::SMOOTHING_PARTS + 1> writes = {};

    for (uint32_t i = 0; i < Modern::SMOOTHING_PARTS; i++) {
        const bool isImage = i == At(SmoothingPart::Colour) || i == At(SmoothingPart::Edges);
        VkWriteDescriptorSet& write = writes[i];
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = this->m_partsSet;
        write.dstBinding = i;
        write.descriptorCount = 1;

        if (isImage) {
            write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            write.pImageInfo = &images[i == At(SmoothingPart::Colour) ? 0 : 1];
        } else {
            // The programs ask for the length: it is the one that was described.
            buffers[i] = { this->m_buffers[i].handle, 0, this->m_buffers[i].size };
            write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            write.pBufferInfo = &buffers[i];
        }
    }

    VkWriteDescriptorSet& last = writes.back();
    last.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    last.dstSet = this->m_recordSet;
    last.dstBinding = Modern::RECORDS_BINDING;
    last.descriptorCount = 1;
    last.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    last.pBufferInfo = &record;
    vkUpdateDescriptorSets(this->m_context->m_device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
}

bool SmoothingPass::Prepare(const Modern::SmoothingSettings& settings, const Image& picture) {
    if (!this->HasPipelines(settings, picture.width, picture.height) || !picture.view || picture.samples != VK_SAMPLE_COUNT_1_BIT || picture.layers != 1) {
        return false;
    }

    if (!this->MakeParts(picture)) {
        return false;
    }

    // Only now: parts that are made anew forget when the former ones were asked for.
    this->m_asked = true;
    return true;
}

void SmoothingPass::Draw(VkCommandBuffer commands, Image& picture) {
    constexpr VkPipelineStageFlags2 PROGRAMS = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    constexpr VkAccessFlags2 USED = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    const auto buffer = [this](SmoothingPart part) { return this->m_buffers[At(part)].handle; };

    if (picture.number != this->m_picture) {
        return;
    }

    this->m_drawnIn = this->m_frames->Current();
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, this->m_layout, Modern::RECORDS_SET, 1, &this->m_recordSet, 0, nullptr);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, this->m_layout, Modern::WRITTEN_SET, 1, &this->m_partsSet, 0, nullptr);
    constexpr uint32_t RECORD = 0;
    vkCmdPushConstants(commands, this->m_layout, Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(RECORD), &RECORD);
    // The frame before works in the same parts.
    WaitFor(commands, PROGRAMS | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT, VK_ACCESS_2_SHADER_WRITE_BIT, PROGRAMS | VK_PIPELINE_STAGE_2_CLEAR_BIT, USED | VK_ACCESS_2_TRANSFER_WRITE_BIT);
    Transition(commands, this->m_edges, VK_IMAGE_LAYOUT_GENERAL, PROGRAMS, USED);

    for (uint32_t i = 0; i < this->m_plan.stepCount; i++) {
        const Modern::SmoothingStep& step = this->m_plan.steps[i];

        if (step.stage == SmoothingStage::Clear) {
            vkCmdFillBuffer(commands, buffer(SmoothingPart::Counters), 0, VK_WHOLE_SIZE, 0);
            WaitFor(commands, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, PROGRAMS, USED);
            continue;
        }

        if (step.writes & Modern::PartBit(SmoothingPart::Colour)) {
            Transition(commands, picture, VK_IMAGE_LAYOUT_GENERAL, PROGRAMS, USED);
        } else if (step.reads & Modern::PartBit(SmoothingPart::Colour)) {
            Transition(commands, picture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, PROGRAMS, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        }

        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, this->m_planPipelines[i]);

        if (step.indirect) {
            vkCmdDispatchIndirect(commands, buffer(SmoothingPart::Groups), 0);
        } else {
            vkCmdDispatch(commands, step.groups[0], step.groups[1], step.groups[2]);
        }

        if (i + 1 < this->m_plan.stepCount) {
            WaitFor(commands, PROGRAMS, VK_ACCESS_2_SHADER_WRITE_BIT, PROGRAMS | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT, USED | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT);
        }
    }
}

} // namespace GxVk
