#include <bit>
#include <cstdint>
#include <vector>
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"

/// The slots of a pool: parts of queries begun and not read yet, over all queries. More of them take another pool.
static constexpr uint32_t POOL_SLOTS = 256;

/// What a CGxQuery has on the GPU (CGxQuery::m_apiSpecific).
struct OcclusionQuery {
    /// One slot for each stretch of rendering between the begin and the end.
    std::vector<uint32_t> slots;
    /// The last submission one of them was recorded in.
    uint64_t submission = 0;
    uint32_t result = 0;
    /// False between a begin and its end. A query that was never begun has a result, 0, as on Direct3D.
    bool ended = true;
};

struct CGxDeviceVulkan::QueryState {
    struct FreeSlot {
        uint32_t slot = 0;
        /// The last submission that wrote it: it is reset and used again once this one has run.
        uint64_t submission = 0;
    };

    /// The slots of the first pool come first: slot n is in pool n / POOL_SLOTS.
    std::vector<VkQueryPool> pools;
    /// A ring with a place for every slot, the one freed first at firstFree.
    std::vector<FreeSlot> free;
    uint32_t firstFree = 0;
    uint32_t freeCount = 0;
    /// The query under way: Vulkan has one at a time.
    OcclusionQuery* open = nullptr;
    /// A slot of the query under way is counting.
    bool counting = false;
    /// The GPU gave no pool the last time: it is not asked again for each part of a query.
    bool full = false;

    void Free(uint32_t slot, uint64_t submission) {
        this->free[(this->firstFree + this->freeCount++) % this->free.size()] = { slot, submission };
    }

    /**
     * Adds a pool. Its slots are used before those that wait for the GPU.
     */
    bool Grow(const GxVk::Context& context) {
        VkQueryPoolCreateInfo info = { VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
        info.queryType = VK_QUERY_TYPE_OCCLUSION;
        info.queryCount = POOL_SLOTS;
        VkQueryPool pool = VK_NULL_HANDLE;

        if (!GxVk::Check(vkCreateQueryPool(context.m_device, &info, nullptr, &pool), "vkCreateQueryPool")) {
            this->full = true;
            return false;
        }

        context.Name(VK_OBJECT_TYPE_QUERY_POOL, std::bit_cast<uint64_t>(pool), "Occlusion queries");
        const uint32_t first = static_cast<uint32_t>(this->pools.size()) * POOL_SLOTS;
        this->pools.push_back(pool);
        std::vector<FreeSlot> grown(this->pools.size() * POOL_SLOTS);

        for (uint32_t i = 0; i < POOL_SLOTS; i++) {
            grown[i].slot = first + i;
        }

        for (uint32_t i = 0; i < this->freeCount; i++) {
            grown[POOL_SLOTS + i] = this->free[(this->firstFree + i) % this->free.size()];
        }

        this->free.swap(grown);
        this->firstFree = 0;
        this->freeCount += POOL_SLOTS;
        return true;
    }

    void FreeSlots(OcclusionQuery& query) {
        for (uint32_t slot : query.slots) {
            this->Free(slot, query.submission);
        }

        query.slots.clear();
    }
};

bool CGxDeviceVulkan::ICreateQueryState() {
    this->m_queryState = new QueryState();

    if (!this->m_queryState->Grow(this->m_vk)) {
        delete this->m_queryState;
        this->m_queryState = nullptr;
        return false;
    }

    return true;
}

void CGxDeviceVulkan::IDestroyQueryState() {
    for (VkQueryPool pool : this->m_queryState->pools) {
        vkDestroyQueryPool(this->m_vk.m_device, pool, nullptr);
    }

    delete this->m_queryState;
    this->m_queryState = nullptr;
}

void CGxDeviceVulkan::IReleaseQueries() {
    this->IQueryPassEnd();
    this->m_queryState->open = nullptr;

    for (CGxQuery* query = this->m_queryList.Head(); query; query = this->m_queryList.Next(query)) {
        OcclusionQuery* occlusion = static_cast<OcclusionQuery*>(query->m_apiSpecific);

        if (occlusion) {
            this->m_queryState->FreeSlots(*occlusion);
            delete occlusion;
            query->m_apiSpecific = nullptr;
        }
    }
}

void CGxDeviceVulkan::QueryCreate(CGxQuery*& query, EGxQueryType type) {
    CGxDevice::QueryCreate(query, type);
    query->m_apiSpecific = new OcclusionQuery();
}

void CGxDeviceVulkan::QueryDestroy(CGxQuery*& query) {
    OcclusionQuery* occlusion = static_cast<OcclusionQuery*>(query->m_apiSpecific);

    if (occlusion) {
        if (this->m_queryState->open == occlusion) {
            this->IQueryPassEnd();
            this->m_queryState->open = nullptr;
        }

        this->m_queryState->FreeSlots(*occlusion);
        delete occlusion;
        query->m_apiSpecific = nullptr;
    }

    CGxDevice::QueryDestroy(query);
}

bool CGxDeviceVulkan::QueryBegin(CGxQuery* query) {
    if (!this->m_context || this->m_queryState->open) {
        return false;
    }

    if (!query->m_apiSpecific) {
        query->m_apiSpecific = new OcclusionQuery();
    }

    // The result of the last time is lost when it was not read.
    OcclusionQuery& occlusion = *static_cast<OcclusionQuery*>(query->m_apiSpecific);
    this->m_queryState->FreeSlots(occlusion);
    occlusion.result = 0;
    occlusion.ended = false;
    this->m_queryState->open = &occlusion;

    if (this->m_inPass) {
        this->IQueryPassBegin();
    }

    return true;
}

bool CGxDeviceVulkan::QueryEnd(CGxQuery* query) {
    OcclusionQuery* occlusion = static_cast<OcclusionQuery*>(query->m_apiSpecific);

    if (!this->m_context || !occlusion || this->m_queryState->open != occlusion) {
        return false;
    }

    this->IQueryPassEnd();
    occlusion->ended = true;
    this->m_queryState->open = nullptr;

    return true;
}

void CGxDeviceVulkan::IQueryPassBegin() {
    QueryState* state = this->m_queryState;

    if (!state || !state->open || state->counting) {
        return;
    }

    // Every slot is waiting for the GPU, or for the game to read it. A part of a query that is not counted would be taken for
    // something hidden, and its flare would go out for a moment.
    if (!state->freeCount || !this->m_frames.Done(state->free[state->firstFree].submission)) {
        if (state->pools.size() == 1 && !state->full) {
            CGxDevice::Log("Vulkan: more than %u occlusion queries under way, their pool grows", POOL_SLOTS);
        }

        if (state->full || !state->Grow(this->m_vk)) {
            return;
        }
    }

    const QueryState::FreeSlot slot = state->free[state->firstFree];
    state->firstFree = (state->firstFree + 1) % static_cast<uint32_t>(state->free.size());
    state->freeCount--;
    state->open->slots.push_back(slot.slot);
    state->open->submission = this->m_frames.Current();
    state->counting = true;
    const VkQueryPool pool = state->pools[slot.slot / POOL_SLOTS];
    vkResetQueryPool(this->m_vk.m_device, pool, slot.slot % POOL_SLOTS, 1);
    vkCmdBeginQuery(this->m_frames.Commands(), pool, slot.slot % POOL_SLOTS, VK_QUERY_CONTROL_PRECISE_BIT);
}

void CGxDeviceVulkan::IQueryPassEnd() {
    QueryState* state = this->m_queryState;

    if (state && state->counting) {
        const uint32_t slot = state->open->slots.back();
        vkCmdEndQuery(this->m_frames.Commands(), state->pools[slot / POOL_SLOTS], slot % POOL_SLOTS);
        state->counting = false;
    }
}

bool CGxDeviceVulkan::QueryGetParam(CGxQuery* query, EGxQueryParam param, uint32_t& data) {
    if (!this->m_context || !query->m_apiSpecific) {
        // The game starts a query again only once it is over: one that went with a lost device is, without a result.
        data = param == GxQueryParam_ResultAvailable;
        return false;
    }

    const OcclusionQuery& occlusion = *static_cast<OcclusionQuery*>(query->m_apiSpecific);

    switch (param) {
        case GxQueryParam_DataSize:
            data = sizeof(uint32_t);
            return true;

        case GxQueryParam_ResultAvailable:
            // The answer is in data: the Direct3D device returns false here too.
            data = occlusion.ended && (occlusion.slots.empty() || this->m_frames.Done(occlusion.submission));
            return false;

        default:
            return false;
    }
}

bool CGxDeviceVulkan::QueryGetData(CGxQuery* query, uint32_t& data) {
    OcclusionQuery* occlusion = static_cast<OcclusionQuery*>(query->m_apiSpecific);

    if (!this->m_context || !occlusion || !occlusion->ended) {
        return false;
    }

    if (!occlusion->slots.empty()) {
        if (!this->m_frames.Done(occlusion->submission)) {
            // Not submitted yet: rendering has to be closed before it can be.
            if (occlusion->submission == this->m_frames.Current()) {
                this->IPassEnd();
                this->m_frames.Submit();
            }

            this->m_frames.Wait(occlusion->submission);
        }

        uint64_t total = 0;

        for (uint32_t slot : occlusion->slots) {
            uint64_t count = 0;

            if (vkGetQueryPoolResults(this->m_vk.m_device, this->m_queryState->pools[slot / POOL_SLOTS], slot % POOL_SLOTS, 1, sizeof(count), &count, sizeof(count), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
                total += count;
            }
        }

        this->m_queryState->FreeSlots(*occlusion);
        occlusion->result = static_cast<uint32_t>(total);
    }

    data = occlusion->result;
    return true;
}
