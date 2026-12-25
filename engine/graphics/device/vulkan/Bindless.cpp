#include "engine/graphics/device/vulkan/Bindless.h"
#include <algorithm>
#include <cstring>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"

namespace GxVk {

static constexpr uint32_t IMAGE_BINDING = 0;
static constexpr uint32_t SAMPLER_BINDING = 1;
static constexpr VkPipelineStageFlags2 SHADER_STAGES = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
static constexpr uint32_t VENDOR_NVIDIA = 0x10DE;

/**
 * The LOD bias of an anisotropic sampler. NVIDIA's Direct3D 9 driver takes a slightly finer mip as soon as anisotropy is on,
 * its Vulkan driver does not: without this, floors, ground and cut-out leaves come out softer than with Direct3D 9. The values
 * are measured, in the 1/256 steps of the hardware; 8x and 16x share theirs. Other vendors were not measured and get none.
 */
static float AnisotropyBias(uint32_t vendor, float anisotropy) {
    if (vendor != VENDOR_NVIDIA || anisotropy < 2.0f) {
        return 0.0f;
    }

    return anisotropy < 4.0f ? -42.0f / 256.0f : anisotropy < 8.0f ? -54.0f / 256.0f : -64.0f / 256.0f;
}

bool Bindless::Create(Context& context, Frames& frames) {
    this->m_context = &context;
    this->m_frames = &frames;

    VkPhysicalDeviceVulkan12Properties v12 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES };
    VkPhysicalDeviceProperties2 properties = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
    properties.pNext = &v12;
    vkGetPhysicalDeviceProperties2(context.m_physicalDevice, &properties);
    this->m_samplerCapacity = std::min({ MAX_SAMPLERS, v12.maxDescriptorSetUpdateAfterBindSamplers, v12.maxPerStageDescriptorUpdateAfterBindSamplers,
        properties.properties.limits.maxSamplerAllocationCount });
    // The specification grants 500000 of them. Single images come first: the runs have what a smaller card leaves.
    this->m_imageCapacity = std::min(MAX_IMAGES, context.m_maxImageSlots);
    uint32_t runImages = std::min(MAX_RUN_IMAGES, context.m_maxImageSlots - this->m_imageCapacity);
    this->m_samplers.reserve(64);

    // Only the ground of the newer maps wants runs: a driver that refuses the long table, whatever its limits say, is fine without.
    if (runImages && !this->CreateSet(runImages)) {
        CGxDevice::Log("Vulkan: no table of %u images, the ground of the newer maps goes without", this->m_imageCapacity + runImages);
        runImages = 0;
    }

    if (!runImages && !this->CreateSet(0)) {
        this->Destroy();
        return false;
    }

    this->m_runs.Create(this->m_imageCapacity, runImages);

    ImageDesc desc;
    desc.format = VK_FORMAT_B8G8R8A8_UNORM;
    desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    desc.name = "White";
    this->m_white = context.CreateImage(desc);
    desc.name = "Black";
    this->m_black = context.CreateImage(desc);
    this->m_zeros = context.CreateBuffer(ZERO_BYTES, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Zeros");

    if (!this->m_white.handle || !this->m_black.handle || !this->m_zeros.handle) {
        this->Destroy();
        return false;
    }

    VkCommandBuffer uploads = frames.Uploads();
    vkCmdFillBuffer(uploads, this->m_zeros.handle, 0, ZERO_BYTES, 0);

    // In the order of their slots.
    for (Image* image : { &this->m_white, &this->m_black }) {
        const float level = image == &this->m_white ? 1.0f : 0.0f;
        const VkClearColorValue color = { { level, level, level, 1.0f } };
        const VkImageSubresourceRange range = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        Transition(uploads, *image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        vkCmdClearColorImage(uploads, image->handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &range);
        Transition(uploads, *image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, SHADER_STAGES, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        this->AddImage(image->view);
    }

    return true;
}

bool Bindless::CreateSet(uint32_t runImages) {
    const VkDevice device = this->m_context->m_device;

    if (runImages && this->m_context->Refuses("Runs of images")) {
        return false;
    }

    // One array for each kind. Shaders declare binding 0 several times over, as 2D and as cube images: the type of a
    // slot's view is the draw's business. The slots for the runs are there from the start, since every pipeline is made for the
    // size of the set: until there is a ground that wants them they are descriptors nobody writes.
    VkDescriptorSetLayoutBinding bindings[2] = {};
    bindings[0] = { IMAGE_BINDING, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, this->m_imageCapacity + runImages, VK_SHADER_STAGE_ALL, nullptr };
    bindings[1] = { SAMPLER_BINDING, VK_DESCRIPTOR_TYPE_SAMPLER, this->m_samplerCapacity, VK_SHADER_STAGE_ALL, nullptr };
    constexpr VkDescriptorBindingFlags FLAGS = VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT | VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT
        | VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT;
    const VkDescriptorBindingFlags flags[2] = { FLAGS, FLAGS };
    VkDescriptorSetLayoutBindingFlagsCreateInfo bindingFlags = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO };
    bindingFlags.bindingCount = 2;
    bindingFlags.pBindingFlags = flags;
    VkDescriptorSetLayoutCreateInfo setLayout = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    setLayout.pNext = &bindingFlags;
    setLayout.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    setLayout.bindingCount = 2;
    setLayout.pBindings = bindings;

    if (runImages) {
        VkDescriptorSetLayoutSupport support = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_SUPPORT };
        vkGetDescriptorSetLayoutSupport(device, &setLayout, &support);

        if (!support.supported) {
            return false;
        }
    }

    if (!Check(vkCreateDescriptorSetLayout(device, &setLayout, nullptr, &this->m_setLayout), "vkCreateDescriptorSetLayout")) {
        return false;
    }

    const VkPushConstantRange push = { PUSH_STAGES, 0, sizeof(Push) };
    VkPipelineLayoutCreateInfo layout = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &this->m_setLayout;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;

    if (!Check(vkCreatePipelineLayout(device, &layout, nullptr, &this->m_layout), "vkCreatePipelineLayout") || !this->CreateRecordsLayout()) {
        this->DestroySet();
        return false;
    }

    const VkDescriptorPoolSize sizes[2] = {
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, this->m_imageCapacity + runImages },
        { VK_DESCRIPTOR_TYPE_SAMPLER, this->m_samplerCapacity },
    };
    VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pool.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    pool.maxSets = 1;
    pool.poolSizeCount = 2;
    pool.pPoolSizes = sizes;

    if (!Check(vkCreateDescriptorPool(device, &pool, nullptr, &this->m_pool), "vkCreateDescriptorPool")) {
        this->DestroySet();
        return false;
    }

    VkDescriptorSetAllocateInfo allocate = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    allocate.descriptorPool = this->m_pool;
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &this->m_setLayout;

    if (!Check(vkAllocateDescriptorSets(device, &allocate, &this->m_set), "vkAllocateDescriptorSets")) {
        this->DestroySet();
        return false;
    }

    return true;
}

void Bindless::DestroySet() {
    const VkDevice device = this->m_context->m_device;
    // Null ones are nothing to destroy.
    vkDestroyDescriptorPool(device, this->m_pool, nullptr);
    vkDestroyPipelineLayout(device, this->m_layout, nullptr);
    vkDestroyDescriptorSetLayout(device, this->m_setLayout, nullptr);
    vkDestroyPipelineLayout(device, this->m_recordsLayout, nullptr);
    vkDestroyDescriptorSetLayout(device, this->m_recordsSetLayout, nullptr);
    vkDestroyDescriptorSetLayout(device, this->m_emptySetLayout, nullptr);
    vkDestroyDescriptorSetLayout(device, this->m_writtenSetLayout, nullptr);
    this->m_set = VK_NULL_HANDLE;
    this->m_pool = VK_NULL_HANDLE;
    this->m_layout = VK_NULL_HANDLE;
    this->m_setLayout = VK_NULL_HANDLE;
    this->m_recordsLayout = VK_NULL_HANDLE;
    this->m_recordsSetLayout = VK_NULL_HANDLE;
    this->m_emptySetLayout = VK_NULL_HANDLE;
    this->m_writtenSetLayout = VK_NULL_HANDLE;
}

bool Bindless::CreateRecordsLayout() {
    constexpr VkShaderStageFlags STAGES = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    const VkDescriptorSetLayoutBinding bindings[] = {
        { GXVK_PIXEL_RECORDS_BINDING, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, STAGES, nullptr },
        { COUNT_BINDING, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { LAMPS_BINDING, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { LAMP_CELLS_BINDING, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { GXVK_VERTEX_RECORDS_BINDING, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, STAGES, nullptr },
    };
    VkDescriptorSetLayoutCreateInfo setLayout = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    setLayout.bindingCount = static_cast<uint32_t>(std::size(bindings));
    setLayout.pBindings = bindings;

    if (!Check(vkCreateDescriptorSetLayout(this->m_context->m_device, &setLayout, nullptr, &this->m_recordsSetLayout), "vkCreateDescriptorSetLayout")) {
        return false;
    }

    const VkDescriptorSetLayoutBinding written = { WRITTEN_COUNT_BINDING, VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo writtenLayout = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    writtenLayout.bindingCount = 1;
    writtenLayout.pBindings = &written;
    const VkDescriptorSetLayoutCreateInfo emptyLayout = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };

    if (!Check(vkCreateDescriptorSetLayout(this->m_context->m_device, &emptyLayout, nullptr, &this->m_emptySetLayout), "vkCreateDescriptorSetLayout")
        || !Check(vkCreateDescriptorSetLayout(this->m_context->m_device, &writtenLayout, nullptr, &this->m_writtenSetLayout), "vkCreateDescriptorSetLayout")) {
        return false;
    }

    static_assert(GXVK_RECORDS_SET == 1 && WRITTEN_SET == 3);
    const VkDescriptorSetLayout sets[4] = { this->m_setLayout, this->m_recordsSetLayout, this->m_emptySetLayout, this->m_writtenSetLayout };
    const VkPushConstantRange push = { PUSH_STAGES, 0, sizeof(Push) };
    VkPipelineLayoutCreateInfo layout = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    layout.setLayoutCount = 4;
    layout.pSetLayouts = sets;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;
    return Check(vkCreatePipelineLayout(this->m_context->m_device, &layout, nullptr, &this->m_recordsLayout), "vkCreatePipelineLayout");
}

void Bindless::Destroy() {
    if (!this->m_context) {
        return;
    }

    const VkDevice device = this->m_context->m_device;
    vkDeviceWaitIdle(device);

    for (const auto& [desc, sampler] : this->m_samplers) {
        vkDestroySampler(device, sampler, nullptr);
    }

    this->DestroySet();
    this->m_context->DestroyImage(this->m_white);
    this->m_context->DestroyImage(this->m_black);
    this->m_context->DestroyBuffer(this->m_zeros);
    *this = Bindless();
}

uint32_t Bindless::AddImage(VkImageView view) {
    uint32_t slot = 0;

    if (!this->m_freeSlots.empty() && this->m_frames->Done(this->m_freeSlots.front().submission)) {
        slot = this->m_freeSlots.front().slot;
        this->m_freeSlots.pop_front();
    } else if (this->m_imageCount < this->m_imageCapacity) {
        slot = this->m_imageCount++;
    } else {
        if (!this->m_full) {
            this->m_full = true;
            CGxDevice::Log("Vulkan: all %u image slots are taken, the images that follow are white", this->m_imageCapacity);
        }

        return 0;
    }

    const VkDescriptorImageInfo image = { VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    this->WriteImages(slot, { &image, 1 });
    return slot;
}

void Bindless::WriteImages(uint32_t first, std::span<const VkDescriptorImageInfo> views) {
    VkWriteDescriptorSet write = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    write.dstSet = this->m_set;
    write.dstBinding = IMAGE_BINDING;
    write.dstArrayElement = first;
    write.descriptorCount = static_cast<uint32_t>(views.size());
    write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    write.pImageInfo = views.data();
    vkUpdateDescriptorSets(this->m_context->m_device, 1, &write, 0, nullptr);
}

void Bindless::ReplaceImage(uint32_t slot, VkImageView view) {
    this->m_frames->Wait(this->m_frames->Current() - 1);
    const VkDescriptorImageInfo image = { VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    this->WriteImages(slot, { &image, 1 });
}

void Bindless::RemoveImage(uint32_t slot) {
    if (slot) {
        this->m_freeSlots.push_back({ this->m_frames->Current(), slot });
    }
}

uint32_t Bindless::AddRun(std::span<const VkDescriptorImageInfo> views) {
    const uint32_t count = static_cast<uint32_t>(views.size());
    const uint32_t first = this->m_runs.Take(count, *this->m_frames);

    if (first) {
        this->WriteImages(first, views);
    }

    return first;
}

void Bindless::RemoveRun(uint32_t first, uint32_t count) {
    this->m_runs.Free(first, count, *this->m_frames);
}

uint32_t Bindless::Sampler(const SamplerDesc& desc) {
    // A few dozen at most: a walk over them beats a hash.
    for (uint32_t i = 0; i < this->m_samplers.size(); i++) {
        if (this->m_samplers[i].first == desc) {
            return i;
        }
    }

    if (this->m_samplers.size() >= this->m_samplerCapacity) {
        return 0;
    }

    const float anisotropy = std::min(static_cast<float>(desc.anisotropy), this->m_context->m_properties.limits.maxSamplerAnisotropy);
    VkSamplerCreateInfo info = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    info.magFilter = desc.mag;
    info.minFilter = desc.min;
    info.mipmapMode = desc.mips ? desc.mip : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = desc.wrapU;
    info.addressModeV = desc.wrapV;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.anisotropyEnable = anisotropy > 1.0f;
    info.maxAnisotropy = std::max(anisotropy, 1.0f);
    info.mipLodBias = AnisotropyBias(this->m_context->m_properties.vendorID, anisotropy);
    info.compareEnable = desc.compare;
    info.compareOp = desc.compare ? VK_COMPARE_OP_LESS_OR_EQUAL : VK_COMPARE_OP_NEVER;
    // 0.25 and not 0: at 0 every sample counts as magnified, and the minification filter is never used.
    info.maxLod = desc.mips ? VK_LOD_CLAMP_NONE : 0.25f;
    info.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    VkSampler sampler = VK_NULL_HANDLE;

    if (!Check(vkCreateSampler(this->m_context->m_device, &info, nullptr, &sampler), "vkCreateSampler")) {
        return 0;
    }

    const uint32_t slot = static_cast<uint32_t>(this->m_samplers.size());
    this->m_samplers.emplace_back(desc, sampler);
    VkDescriptorImageInfo image = {};
    image.sampler = sampler;
    VkWriteDescriptorSet write = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    write.dstSet = this->m_set;
    write.dstBinding = SAMPLER_BINDING;
    write.dstArrayElement = slot;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    write.pImageInfo = &image;
    vkUpdateDescriptorSets(this->m_context->m_device, 1, &write, 0, nullptr);
    return slot;
}

void Bindless::Bind(VkCommandBuffer commands) const {
    const VkDeviceSize zero = 0;
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->m_layout, 0, 1, &this->m_set, 0, nullptr);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, this->m_layout, 0, 1, &this->m_set, 0, nullptr);
    vkCmdBindVertexBuffers2(commands, ZERO_BINDING, 1, &this->m_zeros.handle, &zero, nullptr, &zero);
}

} // namespace GxVk
