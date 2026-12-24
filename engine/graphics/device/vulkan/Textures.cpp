#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
#include "engine/graphics/device/gpu-resources/Blit.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/GxPerf.h"

// Between two passes every texture is in its read layout, except the current targets. So binding one records nothing.
//
// A texture's texels are written in the uploads, which run before the draws of the submission, as long as no draw of the
// submission has read it. After that, new texels have to come in order: a whole new content takes a new image, and a part
// is copied between two passes.

/// How a texture format of the game is stored in an image.
struct TexelFormat {
    VkFormat format;
    /// The bytes of a texel, or of a block of 4x4, in the image.
    uint32_t bytes;
    bool compressed;
    /// 16 bits in the game, B8G8R8A8 in the image.
    bool expand;
};

/// D24X8 is the device's depth format.
static constexpr TexelFormat s_texelFormats[GxTexFormats_Last] = {
    { VK_FORMAT_UNDEFINED, 0, false, false },
    { VK_FORMAT_R8G8B8A8_UNORM, 4, false, false },
    { VK_FORMAT_B8G8R8A8_UNORM, 4, false, false },
    { VK_FORMAT_B8G8R8A8_UNORM, 4, false, true },
    { VK_FORMAT_B8G8R8A8_UNORM, 4, false, true },
    { VK_FORMAT_B8G8R8A8_UNORM, 4, false, true },
    { VK_FORMAT_BC1_RGBA_UNORM_BLOCK, 8, true, false },
    { VK_FORMAT_BC2_UNORM_BLOCK, 16, true, false },
    { VK_FORMAT_BC3_UNORM_BLOCK, 16, true, false },
    { VK_FORMAT_R8G8_SNORM, 2, false, false },
    { VK_FORMAT_R16G16_SFLOAT, 4, false, false },
    { VK_FORMAT_R32_SFLOAT, 4, false, false },
    { VK_FORMAT_UNDEFINED, 0, false, false },
    { VK_FORMAT_BC5_UNORM_BLOCK, 16, true, false },
};

/// The names of the formats in the log.
static constexpr const char* s_formatNames[GxTexFormats_Last] = { "", "Abgr8888", "Argb8888", "Argb4444", "Argb1555", "Rgb565", "Dxt1", "Dxt3", "Dxt5", "Uv88", "Gr1616F", "R32F", "D24X8", "Bc5" };

/// The formats the game draws into.
static constexpr EGxTexFormat s_targetFormats[] = { GxTex_Argb8888, GxTex_Rgb565, GxTex_Gr1616F, GxTex_R32F, GxTex_D24X8 };

/// How each filter of the game samples: linear within a mip, whether mips are read, linear between mips.
struct FilterMode {
    bool linear;
    bool mips;
    bool mipLinear;
};

static constexpr FilterMode s_filterModes[GxTexFilters_Last] = {
    { false, false, false },
    { true, false, false },
    { false, true, false },
    { true, true, false },
    { true, true, true },
    { true, true, true },
};

static constexpr VkPipelineStageFlags2 SAMPLING_STAGES = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

/// The filter (3 bits), the two wraps, the anisotropy (5 bits) and the comparison.
static constexpr uint32_t SAMPLER_KEYS = 1 << 11;
static constexpr uint32_t MAX_ANISOTROPY = 31;
static constexpr uint16_t SAMPLER_UNKNOWN = 0xFFFF;

struct CGxDeviceVulkan::TextureState {
    /// The copies of the texture being filled, and the buffer of each. Kept to not allocate for each texture.
    std::vector<VkBufferImageCopy> copies;
    std::vector<VkBuffer> buffers;
    std::vector<uint8_t> scratch;
    uint16_t samplers[SAMPLER_KEYS];
    /// The word of a stage without a texture.
    uint32_t emptyWord = 0;
    /// A draw is asking for a texture: the render states are being sent.
    bool binding = false;
};

bool CGxDeviceVulkan::ICreateTextureState() {
    this->m_textureState = new TextureState;
    std::fill_n(this->m_textureState->samplers, SAMPLER_KEYS, SAMPLER_UNKNOWN);
    this->m_textureState->emptyWord = this->m_bindless.Sampler({}) << GXVK_STAGE_SAMPLER_SHIFT;
    return true;
}

void CGxDeviceVulkan::IDestroyTextureState() {
    if (!this->m_textureState) {
        return;
    }

    this->IReleaseTextures();
    delete this->m_textureState;
    this->m_textureState = nullptr;
}

// The four channels of a texel at once: each 16 bit value is spread over a B8G8R8A8 word, then each channel is widened
// to 8 bits, rounded as the GPU converts it. No branch and no table, so the compiler vectorises them.

static void ExpandArgb4444(const uint16_t* source, uint32_t* dest, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        uint32_t v = source[i];
        v = (v & 0xF) | (v & 0xF0) << 4 | (v & 0xF00) << 8 | (v & 0xF000) << 12;
        dest[i] = v | v << 4;
    }
}

static inline uint32_t Widen5(uint32_t v) {
    return (v * 527 + 23) >> 6;
}

static inline uint32_t Widen6(uint32_t v) {
    return (v * 259 + 33) >> 6;
}

static void ExpandArgb1555(const uint16_t* source, uint32_t* dest, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        uint32_t v = source[i];
        dest[i] = Widen5(v & 31) | Widen5((v >> 5) & 31) << 8 | Widen5((v >> 10) & 31) << 16 | (0 - (v >> 15)) << 24;
    }
}

static void ExpandRgb565(const uint16_t* source, uint32_t* dest, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        uint32_t v = source[i];
        dest[i] = Widen5(v & 31) | Widen6((v >> 5) & 63) << 8 | Widen5(v >> 11) << 16 | 0xFF000000;
    }
}

static void ExpandRows(EGxTexFormat format, const uint8_t* source, uint32_t sourceStride, uint8_t* dest, uint32_t destStride, uint32_t width, uint32_t height) {
    for (uint32_t y = 0; y < height; y++, source += sourceStride, dest += destStride) {
        const uint16_t* from = reinterpret_cast<const uint16_t*>(source);
        uint32_t* to = reinterpret_cast<uint32_t*>(dest);

        if (format == GxTex_Argb4444) {
            ExpandArgb4444(from, to, width);
        } else if (format == GxTex_Argb1555) {
            ExpandArgb1555(from, to, width);
        } else {
            ExpandRgb565(from, to, width);
        }
    }
}

/**
 * Writes a rectangle of texels as the image stores them.
 *
 * @param rows  the rows of the image: of blocks for a compressed format
 */
static void WriteTexels(std::vector<uint8_t>& scratch, const CGxTex* texId, const uint8_t* source, uint32_t sourceStride, uint8_t* dest, uint32_t destStride, uint32_t width, uint32_t height, uint32_t rowBytes, uint32_t rows) {
    const TexelFormat& format = s_texelFormats[texId->m_format];

    if (!sourceStride) {
        // An atlas without the texture it waits for: it gives one texel, for any size.
        for (uint32_t y = 0; y < rows; y++) {
            memset(dest + y * destStride, 0, rowBytes);
        }
    } else if (texId->m_dataFormat != texId->m_format) {
        C2iVector size;
        size.x = static_cast<int32_t>(width);
        size.y = static_cast<int32_t>(height);
        BlitFormat from = GxGetBlitFormat(texId->m_dataFormat);
        BlitFormat to = GxGetBlitFormat(texId->m_format);

        if (format.expand) {
            // Through the 16 bits the game asked for: the same loss of precision, and an opaque alpha for Rgb565.
            uint32_t stride = ((width + 3) & ~3u) * 2;
            scratch.assign(static_cast<size_t>(stride) * ((height + 3) & ~3u), 0);
            Blit(size, BlitAlpha_0, source, sourceStride, from, scratch.data(), stride, to);
            ExpandRows(texId->m_format, scratch.data(), stride, dest, destStride, width, height);
        } else if (!Blit(size, BlitAlpha_0, source, sourceStride, from, dest, destStride, to)) {
            for (uint32_t y = 0; y < rows; y++) {
                memset(dest + y * destStride, 0, rowBytes);
            }
        }
    } else if (format.expand) {
        ExpandRows(texId->m_format, source, sourceStride, dest, destStride, width, height);
    } else if (sourceStride == rowBytes && destStride == rowBytes) {
        memcpy(dest, source, static_cast<size_t>(rowBytes) * rows);
    } else {
        for (uint32_t y = 0; y < rows; y++) {
            memcpy(dest + y * destStride, source + static_cast<size_t>(y) * sourceStride, rowBytes);
        }
    }
}

/**
 * What an image like this one of a texture is made from.
 */
static GxVk::ImageDesc Twin(const GxVk::Image& image) {
    GxVk::ImageDesc desc;
    desc.format = image.format;
    desc.width = image.width;
    desc.height = image.height;
    desc.mips = image.mips;
    desc.cube = image.layers > 1;
    desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    desc.texture = true;
    desc.name = "Texture";
    return desc;
}

void CGxDeviceVulkan::IImageClear(VkCommandBuffer commands, GxVk::Image& image) {
    GxVk::Transition(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageSubresourceRange range = { image.aspect, 0, image.mips, 0, image.layers };

    if (image.aspect & VK_IMAGE_ASPECT_DEPTH_BIT) {
        VkClearDepthStencilValue value = { 1.0f, 0 };
        vkCmdClearDepthStencilImage(commands, image.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
    } else {
        VkClearColorValue value = {};
        vkCmdClearColorImage(commands, image.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
    }
}

void CGxDeviceVulkan::ITexFinish(VkCommandBuffer commands, Texture& texture) {
    GxVk::Image& image = texture.image;

    if (texture.generateMips && image.mips > 1) {
        GxVk::Transition(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);

        VkImageMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image.handle;
        barrier.subresourceRange = { image.aspect, 0, 1, 0, image.layers };
        VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
        dependency.imageMemoryBarrierCount = 1;
        dependency.pImageMemoryBarriers = &barrier;

        int32_t width = static_cast<int32_t>(image.width);
        int32_t height = static_cast<int32_t>(image.height);

        for (uint32_t mip = 1; mip <= image.mips; mip++) {
            // Each mip is read once it is written; the last one only follows the others into the same layout.
            barrier.subresourceRange.baseMipLevel = mip - 1;
            vkCmdPipelineBarrier2(commands, &dependency);

            if (mip == image.mips) {
                break;
            }

            int32_t nextWidth = std::max(width >> 1, 1);
            int32_t nextHeight = std::max(height >> 1, 1);
            VkImageBlit blit = {};
            blit.srcSubresource = { image.aspect, mip - 1, 0, image.layers };
            blit.srcOffsets[1] = { width, height, 1 };
            blit.dstSubresource = { image.aspect, mip, 0, image.layers };
            blit.dstOffsets[1] = { nextWidth, nextHeight, 1 };
            vkCmdBlitImage(commands, image.handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
            width = nextWidth;
            height = nextHeight;
        }

        image.layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        image.stages = VK_PIPELINE_STAGE_2_BLIT_BIT;
        image.access = VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT;
    }

    GxVk::Transition(commands, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, SAMPLING_STAGES, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void CGxDeviceVulkan::ISetFormatCaps() {
    constexpr VkFormatFeatureFlags READ = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    VkFormatFeatureFlags features[GxTexFormats_Last] = {};

    for (uint32_t i = GxTex_Unknown + 1; i < GxTexFormats_Last; i++) {
        features[i] = this->m_vk.ImageFeatures(i == GxTex_D24X8 ? this->m_vk.m_depthFormat : s_texelFormats[i].format, s_formatNames[i]);
        // The shadow map of floats is compared in the shader: it is read without a filter, and nothing blends with it. The
        // one of depth can do without: see ISampler.
        const VkFormatFeatureFlags uses = i == GxTex_R32F || i == GxTex_D24X8 ? READ : READ | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        this->m_caps.m_texFmt[i] = (features[i] & uses) == uses;
        this->m_caps.m_rttFormat[i] = 0;

        if (!this->m_caps.m_texFmt[i]) {
            CGxDevice::Log("Vulkan: this GPU has no textures of format %s", s_formatNames[i]);
        }
    }

    this->m_caps.m_texFmt[GxTex_Unknown] = 0;
    this->m_caps.m_rttFormat[GxTex_Unknown] = 0;

    for (EGxTexFormat format : s_targetFormats) {
        const VkFormatFeatureFlags uses = format == GxTex_D24X8 ? VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT
            : format == GxTex_R32F ? VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT
            : VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT;
        this->m_caps.m_rttFormat[format] = this->m_caps.m_texFmt[format] && (features[format] & uses) == uses;
    }
}

void CGxDeviceVulkan::ITexCreate(CGxTex* texId) {
    if (!this->m_textureState) {
        return;
    }

    this->ITexRelease(texId);

    uint32_t width;
    uint32_t height;
    uint32_t baseMip;
    uint32_t mipCount;
    this->ITexWHDStartEnd(texId, width, height, baseMip, mipCount);

    bool depth = texId->m_format == GxTex_D24X8;
    const TexelFormat& format = s_texelFormats[texId->m_format];
    bool target = depth || texId->m_flags.m_renderTarget;
    bool generateMips = texId->m_flags.m_generateMipMaps && !depth && !format.compressed;

    GxVk::ImageDesc desc;
    desc.texture = !target;
    desc.format = depth ? this->m_vk.m_depthFormat : format.format;
    desc.width = std::max(width, 1u);
    desc.height = std::max(height, 1u);
    desc.mips = depth ? 1 : mipCount - baseMip;
    desc.cube = texId->m_target == GxTex_CubeMap;
    desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    desc.name = target ? "Render target" : "Texture";

    if (depth) {
        desc.usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    } else if (target) {
        desc.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    }

    if (generateMips) {
        // The game counts one mip for these: the others belong to the device.
        desc.mips = 1;

        for (uint32_t size = std::max(desc.width, desc.height); size > 1; size >>= 1) {
            desc.mips++;
        }
    }

    if (desc.format == VK_FORMAT_UNDEFINED) {
        return;
    }

    GxVk::Image image = this->m_vk.CreateImage(desc);

    if (!image.handle) {
        return;
    }

    Texture* texture = new Texture;
    texture->image = image;
    texture->slot = this->m_bindless.AddImage(image.view);
    texture->owner = texId;
    texture->generateMips = generateMips;
    texId->m_apiSpecificData = texture;
    texId->m_needsCreation = 0;
    this->ITexPlaced(texId);

    if (target) {
        // The game may sample it before it draws into it.
        IImageClear(this->m_frames.Uploads(), texture->image);
        GxVk::Transition(this->m_frames.Uploads(), texture->image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, SAMPLING_STAGES, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
}

CGxDeviceVulkan::Texture* CGxDeviceVulkan::ITexReady(CGxTex* texId) {
    if (texId->m_needsCreation || !texId->m_apiSpecificData) {
        this->ITexCreate(texId);
    }

    return texId->m_needsCreation ? nullptr : static_cast<Texture*>(texId->m_apiSpecificData);
}

/**
 * Asks the game for the texels of what changed, and records their copy.
 */
bool CGxDeviceVulkan::ITexUpload(CGxTex* texId) {
    Texture& texture = *static_cast<Texture*>(texId->m_apiSpecificData);
    TextureState& state = *this->m_textureState;
    const TexelFormat& format = s_texelFormats[texId->m_format];

    // Taken from the state while they are in use: the game's function could fill another texture.
    std::vector<VkBufferImageCopy> copies;
    std::vector<VkBuffer> buffers;
    copies.swap(state.copies);
    buffers.swap(state.buffers);
    copies.clear();
    buffers.clear();

    uint32_t texelStrideInBytes = 0;
    const void* texels = nullptr;

    if (texId->m_userFunc) {
        texId->m_userFunc(GxTex_Lock, texId->m_width, texId->m_height, 0, 0, texId->m_userArg, texelStrideInBytes, texels);
    }

    uint32_t width;
    uint32_t height;
    uint32_t baseMip;
    uint32_t mipCount;
    this->ITexWHDStartEnd(texId, width, height, baseMip, mipCount);

    bool readOnly = !texId->m_flags.m_renderTarget && format.format != VK_FORMAT_UNDEFINED;
    bool compressedData = GxTexIsCompressed(texId->m_dataFormat);
    // A new image has no texels: what the game does not give is zero, as in a new Direct3D texture.
    bool empty = texture.image.layout == VK_IMAGE_LAYOUT_UNDEFINED;
    bool whole = true;
    bool memory = true;
    uint32_t faceCount = texId->m_target == GxTex_CubeMap ? GxTexCubeFaces_Last : 1;

    for (uint32_t face = 0; face < faceCount; face++) {
        uint32_t mipWidth = std::max(width, 1u);
        uint32_t mipHeight = std::max(height, 1u);
        uint32_t level = 0;

        for (uint32_t mip = baseMip; mip != mipCount; mip++, level++, mipWidth = std::max(mipWidth >> 1, 1u), mipHeight = std::max(mipHeight >> 1, 1u)) {
            texels = nullptr;

            if (texId->m_userFunc) {
                texId->m_userFunc(GxTex_Latch, mipWidth, mipHeight, face, mip, texId->m_userArg, texelStrideInBytes, texels);
            }

            if (!readOnly || level >= texture.image.mips) {
                continue;
            }

            uint32_t left = 0;
            uint32_t top = 0;
            uint32_t right = mipWidth;
            uint32_t bottom = mipHeight;

            if (texels) {
                left = static_cast<uint32_t>(std::max(texId->m_updateRect.minX, 0)) >> mip;
                top = static_cast<uint32_t>(std::max(texId->m_updateRect.minY, 0)) >> mip;
                right = std::max(left + 1, static_cast<uint32_t>(std::max(texId->m_updateRect.maxX, 0)) >> mip);
                bottom = std::max(top + 1, static_cast<uint32_t>(std::max(texId->m_updateRect.maxY, 0)) >> mip);

                if (format.compressed || compressedData) {
                    left &= ~3u;
                    top &= ~3u;
                    right = (right + 3) & ~3u;
                    bottom = (bottom + 3) & ~3u;
                }

                right = std::min(right, mipWidth);
                bottom = std::min(bottom, mipHeight);

                if (left >= right || top >= bottom) {
                    whole = false;

                    if (!empty) {
                        continue;
                    }

                    texels = nullptr;
                }
            } else {
                whole = false;

                if (!empty) {
                    continue;
                }
            }

            bool covers = !left && !top && right == mipWidth && bottom == mipHeight;
            whole &= covers;

            // What is copied: the rectangle, or the whole mip when the rest of it has no texels yet.
            uint32_t copyLeft = empty ? 0 : left;
            uint32_t copyTop = empty ? 0 : top;
            uint32_t copyWidth = empty ? mipWidth : right - left;
            uint32_t copyHeight = empty ? mipHeight : bottom - top;
            uint32_t block = format.compressed ? 4 : 1;
            uint32_t pitch = (copyWidth + block - 1) / block * format.bytes;
            uint32_t rows = (copyHeight + block - 1) / block;
            GxVk::Slice slice = this->m_frames.Upload(static_cast<VkDeviceSize>(pitch) * rows, 16);

            if (!slice.data) {
                memory = false;
                whole = false;
                continue;
            }

            if (!texels || !covers) {
                if (empty) {
                    memset(slice.data, 0, static_cast<size_t>(pitch) * rows);
                }
            }

            if (texels) {
                const uint8_t* source = static_cast<const uint8_t*>(texels);

                if (!texId->m_flags.m_bit15) {
                    if (compressedData) {
                        source += s_texFormatBytesPerBlock[texId->m_dataFormat] * (left >> 2) + static_cast<size_t>(texelStrideInBytes) * (top >> 2);
                    } else {
                        source += ((left * s_texFormatBitDepth[texId->m_dataFormat]) >> 3) + static_cast<size_t>(texelStrideInBytes) * top;
                    }
                }

                uint8_t* dest = slice.data + (top - copyTop) / block * static_cast<size_t>(pitch) + (left - copyLeft) / block * format.bytes;
                uint32_t rowBytes = (right - left + block - 1) / block * format.bytes;
                WriteTexels(state.scratch, texId, source, texelStrideInBytes, dest, pitch, right - left, bottom - top, rowBytes, (bottom - top + block - 1) / block);
            }

            VkBufferImageCopy copy = {};
            copy.bufferOffset = slice.offset;
            copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, face, 1 };
            copy.imageOffset = { static_cast<int32_t>(copyLeft), static_cast<int32_t>(copyTop), 0 };
            copy.imageExtent = { copyWidth, copyHeight, 1 };
            copies.push_back(copy);
            buffers.push_back(slice.buffer);
        }
    }

    if (texId->m_userFunc) {
        texels = nullptr;
        texId->m_userFunc(GxTex_Unlock, texId->m_width, texId->m_height, 0, 0, texId->m_userArg, texelStrideInBytes, texels);
    }

    // A new image gets all its mips or none: one without texels would show what its memory held.
    if (empty && !memory) {
        copies.clear();
        buffers.clear();
    }

    if (!copies.empty()) {
        bool inOrder = !empty && texture.lastUse == this->m_frames.Current();

        if (inOrder && whole) {
            const GxVk::Image image = this->m_vk.CreateImage(Twin(texture.image));

            if (image.handle) {
                this->ITexReplaceImage(texId, image);
                texture.lastUse = 0;
                inOrder = false;
            }
        }

        if (inOrder && this->m_inPass) {
            this->IPassEnd();
        }

        VkCommandBuffer commands = inOrder ? this->m_frames.Commands() : this->m_frames.Uploads();
        GxVk::Transition(commands, texture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);

        for (size_t first = 0; first < copies.size();) {
            size_t end = first + 1;

            while (end < copies.size() && buffers[end] == buffers[first]) {
                end++;
            }

            vkCmdCopyBufferToImage(commands, buffers[first], texture.image.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(end - first), &copies[first]);
            first = end;
        }

        this->ITexFinish(commands, texture);
    }

    copies.swap(state.copies);
    buffers.swap(state.buffers);
    return memory;
}

void CGxDeviceVulkan::ITexMarkAsUpdated(CGxTex* texId) {
    if (!texId->m_needsUpdate || !this->m_context || !this->m_textureState) {
        return;
    }

    Texture* texture = this->ITexReady(texId);

    if (!texture) {
        return;
    }

    if (texId->m_userFunc || texture->image.layout == VK_IMAGE_LAYOUT_UNDEFINED) {
        // The texture stays to be updated: it asks for its texels again when it is next set, or with the next command buffer.
        if (!this->ITexUpload(texId)) {
            return;
        }
    }

    CGxDevice::ITexMarkAsUpdated(texId);
}

CGxDeviceVulkan::Texture* CGxDeviceVulkan::ITexture(CGxTex* texId) {
    if (texId->m_needsUpdate && this->m_textureState) {
        this->m_textureState->binding = true;
        this->ITexMarkAsUpdated(texId);
        this->m_textureState->binding = false;
    }

    Texture* texture = static_cast<Texture*>(texId->m_apiSpecificData);

    if (!texture || texture->image.layout == VK_IMAGE_LAYOUT_UNDEFINED) {
        return nullptr;
    }

#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature: the 0.5.3 performance counters (GxPerf.h; 0.5.3 CGxDevice::ITexBind).
    if (GxPerfTexBind(texId)) {
        GxPerfAdd(GxPerf_TexBindBytes, this->ITexBitsSize(texId, 0xFFFFFFFF, 0xFFFFFFFF));
    }
#endif

    texture->lastUse = this->m_frames.Current();
    return texture;
}

uint32_t CGxDeviceVulkan::ITexStageWord(CGxTex* texId) {
    TextureState& state = *this->m_textureState;
    Texture* texture = texId ? this->ITexture(texId) : nullptr;

    if (texId) {
        texId->m_lastUsed.store(this->m_videoMemory.clock, std::memory_order_relaxed);
    }

    // Direct3D leaves reading the target being drawn undefined, and Vulkan forbids it. The game only leaves such a
    // texture bound to a stage nothing reads; DeviceSetRenderTarget has the stage ask again when that changes.
    if (!texture || this->ITargetIsCurrent(texture->image)) {
        return state.emptyWord;
    }

    if (texId->m_needsFlagUpdate) {
        texId->m_needsFlagUpdate = 0;
        texture->stageWord = 0;
    }

    if (!texture->stageWord) {
        const CGxTexFlags& flags = texId->m_flags;
        uint32_t filter = flags.m_filter < GxTexFilters_Last ? flags.m_filter : GxTex_Linear;
        bool compare = texId->m_format == GxTex_D24X8;
        uint32_t sampler = this->ISampler(static_cast<EGxTexFilter>(filter), flags.m_wrapU, flags.m_wrapV, flags.m_maxAnisotropy, compare);
        texture->stageWord = texture->slot | sampler << GXVK_STAGE_SAMPLER_SHIFT | (compare ? GXVK_STAGE_COMPARE : 0);
    }

    return texture->stageWord;
}

uint32_t CGxDeviceVulkan::ISampler(EGxTexFilter filter, bool wrapU, bool wrapV, uint32_t maxAnisotropy, bool compare) {
    const uint32_t anisotropy = filter == GxTex_Anisotropic ? std::clamp(maxAnisotropy, 1u, MAX_ANISOTROPY) : 1;
    const uint32_t key = filter | static_cast<uint32_t>(wrapU) << 3 | static_cast<uint32_t>(wrapV) << 4 | anisotropy << 5 | static_cast<uint32_t>(compare) << 10;
    uint16_t& sampler = this->m_textureState->samplers[key];

    if (sampler == SAMPLER_UNKNOWN) {
        // Only a texture of depth is compared, and Vulkan forbids a linear filter on a format without one.
        const FilterMode& mode = s_filterModes[compare && !this->m_vk.m_depthFiltered ? GxTex_Nearest : filter];
        GxVk::SamplerDesc desc;
        desc.mag = mode.linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        desc.min = desc.mag;
        desc.mip = mode.mipLinear ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
        desc.wrapU = wrapU ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        desc.wrapV = wrapV ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        desc.anisotropy = anisotropy;
        desc.mips = mode.mips;
        desc.compare = compare;
        sampler = static_cast<uint16_t>(this->m_bindless.Sampler(desc));
    }

    return sampler;
}

void CGxDeviceVulkan::ITexChanged(CGxTex* texId) {
    this->m_world->TextureChanged(texId);
}

void CGxDeviceVulkan::ITexRebind(CGxTex* texId) {
    // While a draw asks for its textures, the stage that asks gets the new word, and marking others now could lose them:
    // they keep the old texels until they are set again.
    if (!this->m_textureState || this->m_textureState->binding) {
        return;
    }

    for (uint32_t i = GxRs_Texture0; i <= GxRs_Texture15; i++) {
        if (this->m_hwRenderStates[i].m_data.p == texId) {
            this->IRsForceUpdate(static_cast<EGxRenderState>(i));
        }
    }
}

/**
 * Drops a texture's image: the submissions under way keep it until they have run.
 */
void CGxDeviceVulkan::ITexRelease(CGxTex* texId) {
    Texture* texture = static_cast<Texture*>(texId->m_apiSpecificData);

    if (!texture) {
        return;
    }

    this->ITargetForget(texId);
    this->m_bindless.RemoveImage(texture->slot);
    this->ITexTaken(*texture);
    this->m_frames.Retire(texture->image);
    delete texture;
    texId->m_apiSpecificData = nullptr;
}

void CGxDeviceVulkan::ITexReplaceImage(CGxTex* texId, const GxVk::Image& image) {
    Texture& texture = *static_cast<Texture*>(texId->m_apiSpecificData);
    this->m_bindless.RemoveImage(texture.slot);
    this->ITexTaken(texture);
    this->m_frames.Retire(texture.image);
    texture.image = image;
    this->ITexPlaced(texId);
    texture.slot = this->m_bindless.AddImage(image.view);
    texture.stageWord = 0;
    this->ITexRebind(texId);

    if (texId->m_number) {
        this->ITexChanged(texId);
    }
}

void CGxDeviceVulkan::ITexCopyInto(CGxTex* texId, GxVk::Image& target) {
    Texture& texture = *static_cast<Texture*>(texId->m_apiSpecificData);
    GxVk::Image& source = texture.image;
    const uint32_t first = source.mips - target.mips;
    std::vector<VkImageCopy> copies(target.mips);

    for (uint32_t level = 0; level < target.mips; level++) {
        copies[level].srcSubresource = { source.aspect, first + level, 0, source.layers };
        copies[level].dstSubresource = { target.aspect, level, 0, target.layers };
        copies[level].extent = { std::max(target.width >> level, 1u), std::max(target.height >> level, 1u), 1 };
    }

    if (this->m_inPass) {
        this->IPassEnd();
    }

    const VkCommandBuffer commands = this->m_frames.Commands();
    GxVk::Transition(commands, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    GxVk::Transition(commands, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdCopyImage(commands, source.handle, source.layout, target.handle, target.layout, target.mips, copies.data());

    GxVk::Transition(commands, target, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, SAMPLING_STAGES, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    this->ITexReplaceImage(texId, target);
    // New texels have to come after the copy.
    texture.lastUse = this->m_frames.Current();
}

bool CGxDeviceVulkan::ITexMove(CGxTex* texId) {
    Texture& texture = *static_cast<Texture*>(texId->m_apiSpecificData);
    GxVk::ImageDesc desc = Twin(texture.image);
    desc.inUsedBlock = true;
    GxVk::Image image = this->m_vk.CreateImage(desc);

    if (!image.handle) {
        return false;
    }

    VmaAllocationInfo before = {};
    VmaAllocationInfo after = {};
    vmaGetAllocationInfo(this->m_vk.m_allocator, texture.image.allocation, &before);
    vmaGetAllocationInfo(this->m_vk.m_allocator, image.allocation, &after);

    // The allocator looks in the fullest blocks first.
    if (after.deviceMemory == before.deviceMemory) {
        this->m_vk.DestroyImage(image);
        return false;
    }

    this->ITexCopyInto(texId, image);
    return true;
}

uint32_t CGxDeviceVulkan::TexIdleTime(const CGxTex* texId) {
    const uint32_t idle = CGxDevice::TexIdleTime(texId);
    return texId->m_number ? std::min(idle, this->m_videoMemory.clock - this->m_world->LastUse(texId->m_number)) : idle;
}

bool CGxDeviceVulkan::TexSetDroppedLevels(CGxTex* texId, uint32_t dropped) {
    Texture* texture = static_cast<Texture*>(texId->m_apiSpecificData);

    if (!texture || !this->m_context || texId->m_needsCreation || texId->m_needsUpdate || texture->image.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        return false;
    }

    const uint8_t before = texId->m_droppedLevels;
    texId->m_droppedLevels = static_cast<uint8_t>(dropped);
    uint32_t width;
    uint32_t height;
    uint32_t baseMip;
    uint32_t mipCount;
    this->ITexWHDStartEnd(texId, width, height, baseMip, mipCount);
    GxVk::ImageDesc desc = Twin(texture->image);
    desc.width = std::max(width, 1u);
    desc.height = std::max(height, 1u);
    desc.mips = mipCount - baseMip;

    if (desc.mips == texture->image.mips) {
        return true;
    }

    GxVk::Image image = this->m_vk.CreateImage(desc);

    if (image.handle && image.mips < texture->image.mips) {
        this->ITexCopyInto(texId, image);
        return true;
    }

    if (image.handle) {
        // Filled as a new one, while the old one waits.
        texId->m_needsUpdate = 1;
        std::swap(texture->image, image);
        texId->m_updateRect.minX = 0;
        texId->m_updateRect.minY = 0;
        texId->m_updateRect.maxX = static_cast<int32_t>(texId->m_width);
        texId->m_updateRect.maxY = static_cast<int32_t>(texId->m_height);
        this->ITexUpload(texId);
        CGxDevice::ITexMarkAsUpdated(texId);
        std::swap(texture->image, image);

        if (image.layout == VK_IMAGE_LAYOUT_UNDEFINED) {
            // It got no texels, for want of memory to bring them: nothing was recorded with it.
            this->m_vk.DestroyImage(image);
        }
    }

    if (!image.handle) {
        texId->m_droppedLevels = before;
        return false;
    }

    this->ITexReplaceImage(texId, image);
    return true;
}

void CGxDeviceVulkan::TexDestroy(CGxTex* texId) {
    if (texId->m_number) {
        this->m_world->TextureDestroyed(texId);
    }

    this->ITexRelease(texId);

    // Direct3D keeps a bound texture alive. Here every stage asks for its texture again at each submission, so a stage
    // must not hold a destroyed one; nor would it see a new texture made at the same address.
    for (uint32_t i = GxRs_Texture0; i <= GxRs_Texture15; i++) {
        void*& app = this->m_appRenderStates[i].mValue.m_data.p;
        bool bound = app == texId || this->m_hwRenderStates[i].m_data.p == texId;

        if (app == texId) {
            app = nullptr;
        }

        if (bound) {
            this->IRsForceUpdate(static_cast<EGxRenderState>(i));
        }
    }

    CGxDevice::TexDestroy(texId);
}

void CGxDeviceVulkan::ITexForceRecreation() {
    for (CGxTex* texId = this->m_textures.Head(); texId; texId = this->m_textures.Next(texId)) {
        if (!texId->m_apiSpecificData) {
            continue;
        }

        this->ITexRelease(texId);
        this->ITexRebind(texId);
        texId->m_needsCreation = 1;
        this->TexMarkForUpdate(texId, CiRect(), 0);

        if (texId->m_userFunc) {
            uint32_t texelStrideInBytes;
            const void* texels;
            texId->m_userFunc(GxTex_Recreate, texId->m_width, texId->m_height, 0, 0, texId->m_userArg, texelStrideInBytes, texels);
        }
    }
}

void CGxDeviceVulkan::IReleaseTextures() {
    this->ITexForceRecreation();
}

void CGxDeviceVulkan::DeviceSetBaseMipLevel(uint32_t baseMipLevel) {
    this->ITexForceRecreation();

    if (this->m_hwnd && this->m_vk.m_device) {
        this->NotifyOnTextureRecreation();
    }

    CGxDevice::DeviceSetBaseMipLevel(baseMipLevel);
}

void CGxDeviceVulkan::TexSetCacheSize(uint32_t size) {
    // The textures stay in video memory: there is no cache to size.
}
