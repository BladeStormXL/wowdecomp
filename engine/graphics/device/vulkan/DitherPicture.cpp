#include "engine/graphics/device/vulkan/DitherPicture.h"
#include <cstring>

namespace GxVk {

bool DitherPicture::Make(Context& context, Frames& frames, Bindless& bindless) {
    if (this->m_slot) {
        return true;
    }

    if (!this->m_image.handle) {
        ImageDesc desc;
        desc.format = VK_FORMAT_R8G8B8A8_UNORM;
        desc.width = desc.height = SIZE;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        desc.name = "Dither";
        this->m_image = context.CreateImage(desc);
    }

    const Slice slice = this->m_image.handle ? frames.Upload(SIZE * SIZE * 4, 16) : Slice();

    if (!slice.data) {
        return false;
    }

    // Steps by two numbers without a common measure: the values are spread evenly in every small square of texels, and no row or
    // column of a table shows.
    constexpr double ACROSS = 0.7548776662466927;
    constexpr double DOWN = 0.5698402909980532;

    for (uint32_t y = 0; y < SIZE; y++) {
        for (uint32_t x = 0; x < SIZE; x++) {
            const double sum = x * ACROSS + y * DOWN;
            const double part = sum - static_cast<double>(static_cast<uint32_t>(sum));
            const uint8_t value = static_cast<uint8_t>(part * 255.0 + 0.5);
            const uint8_t texel[4] = { value, value, value, 255 };
            memcpy(slice.data + (y * SIZE + x) * sizeof(texel), texel, sizeof(texel));
        }
    }

    const VkCommandBuffer uploads = frames.Uploads();
    VkBufferImageCopy region = {};
    region.bufferOffset = slice.offset;
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { SIZE, SIZE, 1 };
    Transition(uploads, this->m_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdCopyBufferToImage(uploads, slice.buffer, this->m_image.handle, this->m_image.layout, 1, &region);
    Transition(uploads, this->m_image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    this->m_slot = bindless.AddImage(this->m_image.view);
    return this->m_slot != 0;
}

void DitherPicture::Destroy(Context& context) {
    context.DestroyImage(this->m_image);
    this->m_slot = 0;
}

} // namespace GxVk
