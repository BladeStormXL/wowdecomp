#include <cstdint>
#include <vector>
#include "Engine/Source/Gx/CGxDeviceVulkan/CGxDeviceVulkan.h"

/// Parts of queries begun and not read yet, over all queries.
static constexpr uint32_t QUERY_SLOTS = 256;

/// What a CGxQuery has on the GPU (CGxQuery::m_apiSpecific).
struct OcclusionQuery {
    /// One slot of the pool for each stretch of rendering between the begin and the end.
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

    VkQueryPool pool = VK_NULL_HANDLE;
    /// A ring, the slot freed first at firstFree.
    FreeSlot free[QUERY_SLOTS];
    uint32_t firstFree = 0;
    uint32_t freeCount = 0;
    /// The query under way: Vulkan has one at a time.
    OcclusionQuery* open = nullptr;
    /// A slot of the query under way is counting.
    bool counting = false;

    void Free(uint32_t slot, uint64_t submission) {
        this->free[(this->firstFree + this->freeCount++) % QUERY_SLOTS] = { slot, submission };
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
    QueryState& state = *this->m_queryState;

    VkQueryPoolCreateInfo info = { VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
    info.queryType = VK_QUERY_TYPE_OCCLUSION;
    info.queryCount = QUERY_SLOTS;

    if (!GxVk::Check(vkCreateQueryPool(this->m_vk.m_device, &info, nullptr, &state.pool), "vkCreateQueryPool")) {
        delete this->m_queryState;
        this->m_queryState = nullptr;
        return false;
    }

    this->m_vk.Name(VK_OBJECT_TYPE_QUERY_POOL, reinterpret_cast<uint64_t>(state.pool), "Occlusion queries");

    for (uint32_t i = 0; i < QUERY_SLOTS; i++) {
        state.Free(i, 0);
    }

    return true;
}

void CGxDeviceVulkan::IDestroyQueryState() {
    vkDestroyQueryPool(this->m_vk.m_device, this->m_queryState->pool, nullptr);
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

    const QueryState::FreeSlot slot = state->free[state->firstFree];

    // Every slot is waiting for the GPU: this part of the query is not counted.
    if (!state->freeCount || !this->m_frames.Done(slot.submission)) {
        return;
    }

    state->firstFree = (state->firstFree + 1) % QUERY_SLOTS;
    state->freeCount--;
    state->open->slots.push_back(slot.slot);
    state->open->submission = this->m_frames.Current();
    state->counting = true;
    vkResetQueryPool(this->m_vk.m_device, state->pool, slot.slot, 1);
    vkCmdBeginQuery(this->m_frames.Commands(), state->pool, slot.slot, VK_QUERY_CONTROL_PRECISE_BIT);
}

void CGxDeviceVulkan::IQueryPassEnd() {
    QueryState* state = this->m_queryState;

    if (state && state->counting) {
        vkCmdEndQuery(this->m_frames.Commands(), state->pool, state->open->slots.back());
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

            if (vkGetQueryPoolResults(this->m_vk.m_device, this->m_queryState->pool, slot, 1, sizeof(count), &count, sizeof(count), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
                total += count;
            }
        }

        this->m_queryState->FreeSlots(*occlusion);
        occlusion->result = static_cast<uint32_t>(total);
    }

    data = occlusion->result;
    return true;
}
