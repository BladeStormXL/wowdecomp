#include <cstdint>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/graphics/device/GxPerf.h"

using namespace GxVk;

/**
 * Draws a batch.
 *
 * @param count  0 for a batch without indices: its vertices are the first m_count of the vertex buffer
 */
void CGxDeviceVulkan::Draw(CGxBatch* batch, int32_t count) {
    JOBS_ASSERT_SERIAL();

    if (!this->m_context || this->m_intF5C || !this->m_drawState) {
        return;
    }

    DrawState& state = *this->m_drawState;
    state.SetBones(false);

    if (!this->IStateSync(batch->m_primType, count != 0)) {
        return;
    }

    const VkCommandBuffer commands = this->m_frames.Commands();
    // An index buffer's own fan stays one: its indices are the GPU's.
    const bool fanList = batch->m_primType == GxPrim_TriangleFan && !count;

    if (count) {
        vkCmdDrawIndexed(commands, batch->m_count, 1, state.firstIndex + batch->m_start, state.vertexOffset, 0);
    } else if (!fanList) {
        vkCmdDraw(commands, batch->m_count, 1, static_cast<uint32_t>(state.vertexOffset), 0);
    } else if (batch->m_count >= 3) {
        const uint32_t indexCount = (batch->m_count - 2) * 3;
        const Slice slice = this->m_frames.Upload(indexCount * sizeof(uint16_t), 4);

        if (!slice.data) {
            return;
        }

        uint16_t* indices = reinterpret_cast<uint16_t*>(slice.data);

        for (uint32_t i = 1; i + 1 < batch->m_count; i++) {
            *indices++ = 0;
            *indices++ = static_cast<uint16_t>(i);
            *indices++ = static_cast<uint16_t>(i + 1);
        }

        state.BindIndexBuffer(commands, slice.buffer, 0);
        vkCmdDrawIndexed(commands, indexCount, 1, static_cast<uint32_t>(slice.offset >> 1), state.vertexOffset, 0);
    }

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, 1);
    GxPerfAdd(GxPerf_Primitives, this->PrimCalcCount(batch->m_primType, batch->m_count));
    GxPerfAdd(GxPerf_Vertices, count ? batch->m_maxIndex - batch->m_minIndex + 1 : batch->m_count);
#endif
}

bool CGxDeviceVulkan::PlaceBones(GxBonePlace& place, const C44Matrix* bones, uint32_t count) {
    JOBS_ASSERT_SERIAL();
    return this->m_context && this->m_world->Tables().PlaceBones(place, bones, count);
}

void CGxDeviceVulkan::PlaceBonesEarly(GxBonePlace& place, const C44Matrix* bones, uint32_t count) {
    if (this->m_context) {
        this->m_world->Tables().PlaceBonesEarly(place, bones, count);
    }
}

void CGxDeviceVulkan::DrawBones(CGxBatch* batch, const uint32_t* firstBones, uint32_t instances) {
    JOBS_ASSERT_SERIAL();

    if (!this->m_context || this->m_intF5C || !this->m_drawState) {
        return;
    }

    DrawState& state = *this->m_drawState;
    GxVk::WorldTables& tables = this->m_world->Tables();
    // First: the registers name the table, which may have been replaced.
    const uint32_t firstInstance = tables.Resolve(tables.AddBoneInstances({ firstBones, instances }));

    if (!firstInstance) {
        return;
    }

    state.SetBones(true);

    if (!this->IStateSync(batch->m_primType, true)) {
        return;
    }

    vkCmdDrawIndexed(this->m_frames.Commands(), batch->m_count, instances, state.firstIndex + batch->m_start, state.vertexOffset, firstInstance);

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, 1);
    GxPerfAdd(GxPerf_Primitives, instances * this->PrimCalcCount(batch->m_primType, batch->m_count));
    GxPerfAdd(GxPerf_Vertices, instances * (batch->m_maxIndex - batch->m_minIndex + 1));
#endif
}
