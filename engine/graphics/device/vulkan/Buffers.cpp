#include <bit>
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/gpu-resources/CGxPool.h"
#include "engine/graphics/device/GxPerf.h"

// The game's pools are only sizes here. A static or dynamic buffer takes a range of a large block the first time it is
// locked, and another one when it is locked while the GPU may still read it: locking never waits. The buffers of a
// stream pool share one mapped buffer, replaced when it is full.
//
// A lock gives memory with undefined contents: everything the game does with a buffer that is not a stream is a whole
// rewrite of what its draws read.

/// Enough for vertices, indices, and shaders that fetch them by address.
static constexpr VkBufferUsageFlags GEOMETRY_USAGE = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;

static constexpr VkDeviceSize BLOCK_SIZE = 32 * 1024 * 1024;
static constexpr VkDeviceSize RANGE_ALIGNMENT = 16;

struct BufferBlock {
    GxVk::Buffer buffer;
    VmaVirtualBlock ranges = VK_NULL_HANDLE;
};

/// A stream pool's memory (CGxPool::m_apiSpecific).
struct StreamPool {
    struct Used {
        uint64_t submission;
        GxVk::Buffer buffer;
    };

    GxVk::Buffer current;
    /// The full ones, oldest first: taken again once the GPU is done with them.
    std::deque<Used> used;
};

struct CGxDeviceVulkan::BufferState {
    struct FreeRange {
        uint64_t submission;
        BufferBlock* block;
        VmaVirtualAllocation range;
    };

    std::vector<BufferBlock*> blocks;
    /// The block that gave the last range: the next one most likely fits there too.
    BufferBlock* last = nullptr;
    std::deque<FreeRange> freeRanges;
};

static BufferBlock* BlockCreate(GxVk::Context& context, VkDeviceSize size) {
    GxVk::BufferMemory memory = context.m_features.mappedVideoMemory ? GxVk::BufferMemory::Upload : GxVk::BufferMemory::Device;
    GxVk::Buffer buffer = context.CreateBuffer(size, GEOMETRY_USAGE, memory, "Geometry");

    if (!buffer.handle) {
        return nullptr;
    }

    VmaVirtualBlockCreateInfo info = {};
    info.size = size;

    BufferBlock* block = new BufferBlock;
    block->buffer = buffer;

    if (!GxVk::Check(vmaCreateVirtualBlock(&info, &block->ranges), "vmaCreateVirtualBlock")) {
        context.DestroyBuffer(block->buffer);
        delete block;
        return nullptr;
    }

    return block;
}

static void BlockDestroy(GxVk::Context& context, BufferBlock* block) {
    vmaClearVirtualBlock(block->ranges);
    vmaDestroyVirtualBlock(block->ranges);
    context.DestroyBuffer(block->buffer);
    delete block;
}

bool CGxDeviceVulkan::ICreateBufferState() {
    this->m_bufferState = new BufferState;
    return true;
}

void CGxDeviceVulkan::IDestroyBufferState() {
    if (!this->m_bufferState) {
        return;
    }

    this->IReleasePools();

    for (BufferBlock* block : this->m_bufferState->blocks) {
        BlockDestroy(this->m_vk, block);
    }

    delete this->m_bufferState;
    this->m_bufferState = nullptr;
}

/**
 * Gives ranges the GPU is done with back to their blocks, and an emptied block back to the system: one empty block is
 * kept, so that a buffer made and destroyed over and over does not create one each time.
 */
static void RangesCollect(GxVk::Context& context, GxVk::Frames& frames, CGxDeviceVulkan::BufferState& state) {
    while (!state.freeRanges.empty() && frames.Done(state.freeRanges.front().submission)) {
        BufferBlock* block = state.freeRanges.front().block;
        vmaVirtualFree(block->ranges, state.freeRanges.front().range);
        state.freeRanges.pop_front();

        if (!vmaIsVirtualBlockEmpty(block->ranges)) {
            continue;
        }

        bool otherEmpty = block->buffer.size > BLOCK_SIZE;

        for (BufferBlock* other : state.blocks) {
            otherEmpty |= other != block && vmaIsVirtualBlockEmpty(other->ranges);
        }

        if (otherEmpty) {
            if (state.last == block) {
                state.last = nullptr;
            }

            std::erase(state.blocks, block);
            BlockDestroy(context, block);
        }
    }
}

/**
 * Gives a buffer a new range of a block, its own data created when it has none.
 */
bool CGxDeviceVulkan::IBufAllocate(CGxBuf* buf) {
    BufferState& state = *this->m_bufferState;
    RangesCollect(this->m_vk, this->m_frames, state);

    // The range starts on a multiple of the item size, which no allocator aligns to: it takes one item more.
    uint32_t itemSize = buf->m_itemSize ? buf->m_itemSize : 1;
    uint32_t capacity = buf->m_size ? buf->m_size : itemSize;
    VmaVirtualAllocationCreateInfo info = {};
    info.size = static_cast<VkDeviceSize>(capacity) + itemSize;
    info.alignment = RANGE_ALIGNMENT;

    BufferBlock* block = state.last;
    VmaVirtualAllocation range = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;

    if (!block || vmaVirtualAllocate(block->ranges, &info, &range, &offset) != VK_SUCCESS) {
        block = nullptr;

        for (BufferBlock* other : state.blocks) {
            if (other != state.last && vmaVirtualAllocate(other->ranges, &info, &range, &offset) == VK_SUCCESS) {
                block = other;
                break;
            }
        }
    }

    if (!block) {
        block = BlockCreate(this->m_vk, info.size > BLOCK_SIZE ? info.size : BLOCK_SIZE);

        if (!block) {
            return false;
        }

        state.blocks.push_back(block);

        if (vmaVirtualAllocate(block->ranges, &info, &range, &offset) != VK_SUCCESS) {
            return false;
        }
    }

    state.last = block;
    offset = (offset + itemSize - 1) / itemSize * itemSize;

    BufferData* data = static_cast<BufferData*>(buf->m_apiSpecific);

    if (!data) {
        data = new BufferData;
        buf->m_apiSpecific = data;
    }

    data->place.buffer = block->buffer.handle;
    data->place.offset = offset;
    data->lastUse = 0;
    data->mapped = block->buffer.mapped ? block->buffer.mapped + offset : nullptr;
    data->block = block;
    data->range = range;
    data->capacity = capacity;
    data->itemSize = itemSize;
    return true;
}

/**
 * Gives the range of a buffer back once the GPU is done with it.
 */
void CGxDeviceVulkan::IBufFree(BufferData* data) {
    if (data->range) {
        this->m_bufferState->freeRanges.push_back({ data->lastUse, data->block, data->range });
        data->range = VK_NULL_HANDLE;
        data->block = nullptr;
    }
}

char* CGxDeviceVulkan::IBufLockStream(CGxBuf* buf) {
    CGxPool* pool = buf->m_pool;
    uint32_t poolSize = static_cast<uint32_t>(pool->m_size);

    if (buf->m_size > poolSize) {
        return nullptr;
    }

    StreamPool* stream = static_cast<StreamPool*>(pool->m_apiSpecific);

    if (!stream) {
        stream = new StreamPool;
        pool->m_apiSpecific = stream;
    }

    uint32_t itemSize = buf->m_itemSize ? buf->m_itemSize : 1;
    uint32_t index = (pool->m_offset + itemSize - 1) / itemSize * itemSize;

    if (index + buf->m_size > poolSize) {
        pool->Discard();
        index = 0;

        if (stream->current.handle) {
            // One submission more than the current one: pieces locked before the wrap are drawn later in the pass, and a query
            // read in between submits.
            stream->used.push_back({ this->m_frames.Current() + 1, stream->current });
            stream->current = {};
        }
    }

    if (!stream->current.handle) {
        if (!stream->used.empty() && this->m_frames.Done(stream->used.front().submission)) {
            stream->current = stream->used.front().buffer;
            stream->used.pop_front();
        } else {
            stream->current = this->m_vk.CreateBuffer(poolSize, GEOMETRY_USAGE, GxVk::BufferMemory::Upload, pool->m_name ? pool->m_name : "Stream");
        }

        if (!stream->current.mapped) {
            return nullptr;
        }
    }

    buf->m_index = index;
    pool->m_offset = index + buf->m_size;

    BufferData* data = static_cast<BufferData*>(buf->m_apiSpecific);

    if (!data) {
        data = new BufferData;
        buf->m_apiSpecific = data;
    }

    data->place.buffer = stream->current.handle;
    data->place.offset = index;
    data->mapped = stream->current.mapped + index;
    return reinterpret_cast<char*>(data->mapped);
}

char* CGxDeviceVulkan::IBufLock(CGxBuf* buf) {
    JOBS_ASSERT_SERIAL();

    CGxPool* pool = buf->m_pool;
    char* memory = nullptr;

    if (this->m_context && this->m_bufferState) {
#ifdef WOWDECOMP_DEBUG_FEATURES
        GxPerfAdd(pool->m_target == GxPoolTarget_Vertex ? GxPerf_VertexBytes : GxPerf_IndexBytes, buf->m_size);
#endif

        if (pool->m_usage == GxPoolUsage_Stream) {
            memory = this->IBufLockStream(buf);
        } else {
            BufferData* data = static_cast<BufferData*>(buf->m_apiSpecific);
            uint32_t itemSize = buf->m_itemSize ? buf->m_itemSize : 1;
            bool usable = data && data->range && data->capacity >= buf->m_size && data->itemSize == itemSize && this->m_frames.Done(data->lastUse);

            if (!usable) {
                if (data) {
                    this->IBufFree(data);
                }

                usable = this->IBufAllocate(buf);
                data = static_cast<BufferData*>(buf->m_apiSpecific);
            }

            if (usable && data->mapped) {
                memory = reinterpret_cast<char*>(data->mapped);
            } else if (usable) {
                data->staging = this->m_frames.Upload(data->capacity, RANGE_ALIGNMENT);
                memory = reinterpret_cast<char*>(data->staging.data);
            } else if (data) {
                // Its old range is gone: nothing may draw from it.
                data->place = {};
            }
        }
    }

    // Without a device or memory, the game still writes somewhere.
    return memory ? memory : static_cast<char*>(this->m_emergencyMem[pool->m_target].Lock(buf->m_size));
}

void CGxDeviceVulkan::IBufUnlock(CGxBuf* buf, uint32_t size) {
    EmergencyMem& emergencyMem = this->m_emergencyMem[buf->m_pool->m_target];

    if (emergencyMem.m_lock) {
        emergencyMem.Unlock();
        buf->m_valid = 0;
        this->m_intF5C = 1;
        return;
    }

    buf->m_valid = 1;
    BufferData* data = static_cast<BufferData*>(buf->m_apiSpecific);

    if (!data || !data->staging.data) {
        return;
    }

    if (!size || size > buf->m_size) {
        size = buf->m_size;
    }

    if (size) {
        VkCommandBuffer commands = this->m_frames.Uploads();
        VkBufferCopy copy = { data->staging.offset, data->place.offset, size };
        vkCmdCopyBuffer(commands, data->staging.buffer, data->place.buffer, 1, &copy);

        VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
        dependency.memoryBarrierCount = 1;
        dependency.pMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(commands, &dependency);

        // The copy writes the range: it is not free, nor writable again, before this submission has run.
        data->lastUse = this->m_frames.Current();
    }

    data->staging = {};
}

char* CGxDeviceVulkan::BufLock(CGxBuf* buf) {
    CGxDevice::BufLock(buf);
    return this->IBufLock(buf);
}

int32_t CGxDeviceVulkan::BufUnlock(CGxBuf* buf, uint32_t size) {
    CGxDevice::BufUnlock(buf, size);
    this->IBufUnlock(buf, size);
    return 1;
}

void CGxDeviceVulkan::BufData(CGxBuf* buf, const void* data, uint32_t size, uint32_t offset) {
    CGxDevice::BufData(buf, data, size, offset);

    char* memory = this->IBufLock(buf);
    memcpy(memory + offset, data, size);
    this->IBufUnlock(buf, offset + size);
}

void CGxDeviceVulkan::BufDestroy(CGxBuf*& buf) {
    if (buf && buf->m_apiSpecific) {
        BufferData* data = static_cast<BufferData*>(buf->m_apiSpecific);

        if (this->m_bufferState) {
            this->IBufFree(data);
        }

        delete data;
        buf->m_apiSpecific = nullptr;
    }

    CGxDevice::BufDestroy(buf);
}

/**
 * Drops the memory of a pool and of its buffers, which the game then fills again.
 */
void CGxDeviceVulkan::IPoolRelease(CGxPool* pool) {
    if (pool->m_usage == GxPoolUsage_Stream) {
        pool->m_offset = 0;
    }

    pool->Invalidate();

    for (CGxBuf* buf = pool->m_bufList.Head(); buf; buf = pool->m_bufList.Next(buf)) {
        BufferData* data = static_cast<BufferData*>(buf->m_apiSpecific);

        if (data) {
            if (this->m_bufferState) {
                this->IBufFree(data);
            }

            delete data;
            buf->m_apiSpecific = nullptr;
        }
    }

    StreamPool* stream = static_cast<StreamPool*>(pool->m_apiSpecific);

    if (stream) {
        if (this->m_bufferState) {
            if (stream->current.handle) {
                this->m_frames.Retire(stream->current);
            }

            for (StreamPool::Used& used : stream->used) {
                this->m_frames.Retire(used.buffer);
            }
        }

        delete stream;
        pool->m_apiSpecific = nullptr;
    }
}

void CGxDeviceVulkan::PoolSizeSet(CGxPool* pool, uint32_t size) {
    this->IPoolRelease(pool);
    // A stream that outgrew its pool grows by doubling: the next larger batch does not replace the memory again.
    pool->m_size = static_cast<int32_t>(pool->m_usage == GxPoolUsage_Stream ? std::bit_ceil(size) : size);
}

void CGxDeviceVulkan::PoolDestroy(CGxPool* pool) {
    if (pool) {
        this->IPoolRelease(pool);
        CGxDevice::PoolDestroy(pool);
    }
}

void CGxDeviceVulkan::IReleasePools() {
    for (CGxPool* pool = this->m_poolList.Head(); pool; pool = this->m_poolList.Next(pool)) {
        this->IPoolRelease(pool);
    }
}
