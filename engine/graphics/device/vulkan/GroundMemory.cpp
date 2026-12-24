#include "engine/graphics/device/vulkan/GroundMemory.h"
#include <algorithm>
#include "engine/graphics/device/GroundRenderer.h"

namespace GxVk {

void WaitForWrites(VkCommandBuffer commands) {
    VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    barrier.dstStageMask = barrier.srcStageMask;
    barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
}

void WaitForDraws(VkCommandBuffer commands) {
    VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
}

std::span<uint8_t> CopyTo(Frames& frames, VkCommandBuffer commands, const Buffer& buffer, VkDeviceSize offset, uint32_t bytes) {
    const Slice slice = frames.Upload(bytes, 16);

    if (!slice.data || !buffer.handle) {
        return {};
    }

    const VkBufferCopy region = { slice.offset, offset, bytes };
    vkCmdCopyBuffer(commands, slice.buffer, buffer.handle, 1, &region);
    return { slice.data, bytes };
}

bool CardArray::Reserve(Context& context, Frames& frames, uint32_t count, uint32_t most) {
    if (count <= this->m_capacity) {
        return true;
    }

    if (count > most || this->m_refusedIn == frames.Current()) {
        return false;
    }

    const uint32_t capacity = std::min(std::max({ count, this->m_capacity * 2, FIRST_CAPACITY }), most);
    Buffer buffer = context.CreateBuffer(static_cast<VkDeviceSize>(capacity) * this->m_itemBytes, this->m_usage | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        BufferMemory::Device, this->m_name);

    if (!buffer.handle) {
        this->m_refusedIn = frames.Current();
        return false;
    }

    if (this->m_buffer.handle) {
        // Some of the items may have been written in this very submission, and some of the copies may be written again in it.
        const VkCommandBuffer uploads = frames.Uploads();
        const VkBufferCopy all = { 0, 0, this->m_buffer.size };
        WaitForWrites(uploads);
        vkCmdCopyBuffer(uploads, this->m_buffer.handle, buffer.handle, 1, &all);
        WaitForWrites(uploads);
        frames.Retire(this->m_buffer);
    }

    this->m_buffer = buffer;
    this->m_capacity = capacity;
    return true;
}

void CardArray::Destroy(Context& context) {
    context.DestroyBuffer(this->m_buffer);
    this->m_capacity = 0;
    this->m_refusedIn = 0;
}

void CardArray::Retire(Frames& frames) {
    frames.Retire(this->m_buffer);
    this->m_capacity = 0;
}

void GroundSquares::Create(Context& context, Frames& frames) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_pageSquares = std::min(256u, context.m_properties.limits.maxImageArrayLayers);
    this->m_numbers.Create(1, MOST_PAGES * this->m_pageSquares);
}

void GroundSquares::Destroy() {
    for (Page& page : this->m_pages) {
        for (VkImageView view : page.views) {
            vkDestroyImageView(this->m_context->m_device, view, nullptr);
        }

        this->m_context->DestroyImage(page.image);
    }

    *this = GroundSquares();
}

void GroundSquares::Retire() {
    for (Page& page : this->m_pages) {
        for (VkImageView view : page.views) {
            this->m_frames->Retire(view);
        }

        this->m_frames->Retire(page.image);
    }

    this->m_pages.clear();
    this->m_numbers.Create(1, MOST_PAGES * this->m_pageSquares);
}

uint32_t GroundSquares::Take() {
    const uint32_t square = this->m_numbers.Take(1, *this->m_frames);

    if (!square || (square - 1) / this->m_pageSquares < this->m_pages.size()) {
        return square;
    }

    // The numbers are given from the lowest, and one without a page goes back at once: so this one is in the next page.
    if (this->m_refusedIn != this->m_frames->Current()) {
        if (this->AddPage()) {
            return square;
        }

        this->m_refusedIn = this->m_frames->Current();
    }

    this->m_numbers.Return(square, 1);
    return 0;
}

void GroundSquares::Free(uint32_t square) {
    this->m_numbers.Free(square, 1, *this->m_frames);
}

bool GroundSquares::AddPage() {
    ImageDesc desc;
    desc.format = VK_FORMAT_R8G8B8A8_UNORM;
    desc.width = GROUND_SQUARE_SIDE;
    desc.height = GROUND_SQUARE_SIDE;
    desc.layers = this->m_pageSquares;
    desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    desc.name = "Ground weights";
    Page page;
    page.image = this->m_context->CreateImage(desc);
    bool complete = page.image.handle != VK_NULL_HANDLE;

    for (uint32_t layer = 0; layer < this->m_pageSquares && complete; layer++) {
        VkImageViewCreateInfo info = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        info.image = page.image.handle;
        info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        info.format = desc.format;
        info.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, layer, 1 };
        VkImageView view = VK_NULL_HANDLE;
        complete = Check(vkCreateImageView(this->m_context->m_device, &info, nullptr, &view), "vkCreateImageView");
        page.views.push_back(view);
    }

    if (!complete) {
        for (VkImageView view : page.views) {
            vkDestroyImageView(this->m_context->m_device, view, nullptr);
        }

        this->m_context->DestroyImage(page.image);
        return false;
    }

    Transition(this->m_frames->Uploads(), page.image, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    this->m_pages.push_back(std::move(page));
    return true;
}

bool GroundSquares::Fill(uint32_t square, const std::span<const uint8_t> (&channels)[4], const uint8_t (&missing)[4]) {
    const Slice slice = this->m_frames->Upload(GROUND_SQUARE_BYTES * 4, 16);

    if (!slice.data) {
        return false;
    }

    const uint8_t* from[4];
    size_t step[4];

    for (uint32_t i = 0; i < 4; i++) {
        from[i] = channels[i].empty() ? &missing[i] : channels[i].data();
        step[i] = channels[i].empty() ? 0 : 1;
    }

    // A row apart, then copied: the memory of the card is written from its start to its end.
    uint8_t* to = slice.data;

    for (size_t row = 0; row < GROUND_SQUARE_SIDE; row++) {
        uint8_t texels[GROUND_SQUARE_SIDE * 4];

        for (size_t i = 0; i < 4; i++) {
            const uint8_t* const line = from[i] + row * GROUND_SQUARE_SIDE * step[i];

            for (size_t place = 0; place < GROUND_SQUARE_SIDE; place++) {
                texels[place * 4 + i] = line[place * step[i]];
            }
        }

        to = std::copy(std::begin(texels), std::end(texels), to);
    }

    VkBufferImageCopy region = {};
    region.bufferOffset = slice.offset;
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, (square - 1) % this->m_pageSquares, 1 };
    region.imageExtent = { GROUND_SQUARE_SIDE, GROUND_SQUARE_SIDE, 1 };
    vkCmdCopyBufferToImage(this->m_frames->Uploads(), slice.buffer, this->m_pages[(square - 1) / this->m_pageSquares].image.handle, VK_IMAGE_LAYOUT_GENERAL, 1, &region);
    return true;
}

VkDescriptorImageInfo GroundSquares::View(uint32_t square) const {
    return { VK_NULL_HANDLE, this->m_pages[(square - 1) / this->m_pageSquares].views[(square - 1) % this->m_pageSquares], VK_IMAGE_LAYOUT_GENERAL };
}

VkDeviceSize GroundSquares::Bytes() const {
    return static_cast<VkDeviceSize>(this->m_pages.size()) * this->m_pageSquares * GROUND_SQUARE_BYTES * 4;
}

} // namespace GxVk
