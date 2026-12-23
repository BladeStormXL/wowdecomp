#include <cstdint>
#include "Engine/Source/Base/Jobs.h"
#include "Engine/Source/Gx/CGxDeviceVulkan/DrawState.h"
#include "Engine/Source/Gx/GxPerf.h"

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

    if (!this->IStateSync(batch->m_primType, count != 0)) {
        return;
    }

    DrawState& state = *this->m_drawState;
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
