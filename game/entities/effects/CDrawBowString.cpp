#include "game/entities/effects/CDrawBowString.h"
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/gpu-resources/CGxVertexPC.h"
#include "engine/graphics/device/Gx.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2Model.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/GuildStats.h"
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitState.h"

void CDrawBowString::DrawBowString(CM2Model* model, const CM2Lighting* lighting, Unit unit) {
    if (unit && !unit->m_worldModel) {
        return;
    }

    CGxBuf* vertexBuf = g_theGxDevicePtr->BufStream(GxPoolTarget_Vertex, sizeof(CGxVertexPC), 3);
    CGxVertexPC* vertices = reinterpret_cast<CGxVertexPC*>(g_theGxDevicePtr->BufLock(vertexBuf));
    CGxBuf* indexBuf = g_theGxDevicePtr->BufStream(GxPoolTarget_Index, sizeof(uint16_t), 4);
    uint16_t* indices = reinterpret_cast<uint16_t*>(g_theGxDevicePtr->BufLock(indexBuf));

    const C3Vector& ambient = lighting->m_sunAmbient;

    CImVector color;
    color.a = 0xFF;
    color.b = static_cast<uint8_t>(static_cast<int32_t>(ambient.z > 0.0f ? (ambient.z < 1.0f ? ambient.z * 255.0f + 0.5f : 255.0f) : 0.0f));
    color.g = static_cast<uint8_t>(static_cast<int32_t>(ambient.y > 0.0f ? (ambient.y < 1.0f ? ambient.y * 255.0f + 0.5f : 255.0f) : 0.0f));
    color.r = static_cast<uint8_t>(static_cast<int32_t>(ambient.x > 0.0f ? (ambient.x < 1.0f ? ambient.x * 255.0f + 0.5f : 255.0f) : 0.0f));

    if (g_theGxDevicePtr->Caps().m_colorFormat == GxCF_rgba) {
        CImVector swapped;
        swapped.a = 0xFF;
        swapped.r = color.b;
        swapped.g = color.g;
        swapped.b = color.r;
        color = swapped;
    }

    C3Vector top = model->GetEventPosition(M2_EVENT_ID::WeaponTop_WTT);
    C3Vector bottom = model->GetEventPosition(M2_EVENT_ID::WeaponBottom_WTB);
    C3Vector hand(0.0f, 0.0f, 0.0f);

    if (unit && (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED)) {
        if (unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_HANDARROW)) {
            hand = unit->m_worldModel->GetAttachmentPosition(MODEL_ATTACHMENT_ID::ATTACH_HANDARROW);
        } else if (unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_HANDR)) {
            hand = unit->m_worldModel->GetAttachmentPosition(MODEL_ATTACHMENT_ID::ATTACH_HANDR);
        }
    } else {
        hand.x = (bottom.x + top.x) * 0.5f;
        hand.y = (bottom.y + top.y) * 0.5f;
        hand.z = (top.z + bottom.z) * 0.5f;
    }

    vertices[0].p = top;
    vertices[0].c = color;
    vertices[1].p = bottom;
    vertices[1].c = color;
    vertices[2].p = hand;
    vertices[2].c = color;

    indices[0] = 0;
    indices[1] = 2;
    indices[2] = 2;
    indices[3] = 1;

    GxBufUnlock(indexBuf, 0);
    g_theGxDevicePtr->PrimIndexPtr(indexBuf);
    GxBufUnlock(vertexBuf, 0);
    GxPrimVertexPtr(vertexBuf, GxVBF_PC);

    GxRsSet(GxRs_Lighting, 0);
    GxRsSet(GxRs_Texture0, 0);

    CGxBatch batch;
    batch.m_primType = GxPrim_Lines;
    batch.m_start = 0;
    batch.m_count = 4;
    batch.m_minIndex = 0;
    batch.m_maxIndex = 2;
    g_theGxDevicePtr->Draw(&batch, 1);
}

void CDrawBowString::GlueDrawBowStringCB(CM2Model* model, const CM2Lighting* lighting, void* arg) {
    CDrawBowString::DrawBowString(model, lighting, nullptr);
}

bool GuildGetGuildTabard(WOWGUID guid, int32_t guildID, void (*callback)(int32_t guildID, const WOWGUID& guid, void* param, bool success), void* param, int32_t& emblemStyle, int32_t& emblemColor, int32_t& borderStyle, int32_t& borderColor, int32_t& background) {
    GuildStats_C* stats = g_guildInfoCache.GetRecord(guildID, guid, callback, param, false);

    emblemStyle = -1;
    emblemColor = -1;
    borderStyle = -1;
    borderColor = -1;
    background = -1;

    if (!stats || stats->m_emblemStyle == -1 || stats->m_emblemColor == -1 || stats->m_borderStyle == -1 || stats->m_borderColor == -1 || stats->m_background == -1) {
        return false;
    }

    emblemStyle = stats->m_emblemStyle;
    emblemColor = stats->m_emblemColor;
    borderStyle = stats->m_borderStyle;
    borderColor = stats->m_borderColor;
    background = stats->m_background;

    return true;
}

void CDrawBowString::UnitDrawBowStringCB(CM2Model* model, const CM2Lighting* lighting, void* arg) {
    CDrawBowString::DrawBowString(model, lighting, Unit::From(static_cast<CGObject_C*>(arg)));
}
