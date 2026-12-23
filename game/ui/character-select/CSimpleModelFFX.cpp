#include "game/ui/character-select/CSimpleModelFFX.h"
#include <cstdint>
#include <new>
#include <typeinfo>
#include "engine/graphics/post-effects/FFX.h"
#include "engine/graphics/post-effects/EffectGlow.h"
#include "engine/ui/frames/CRenderBatch.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/graphics/device/Gx.h"
#include "engine/models/M2Model.h"
#include "engine/storm/storm.h"
#include "engine/math/CImVector.h"
#include "game/ui/login/CGlueMgr.h"
#include "game/sound/SoundInterface2.h"

CDataAllocator CSimpleModelFFX::s_simpleModelFFXHeap(sizeof(CSimpleModelFFX), 5);

static void AnimEventCallback(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param) {
    if (eventId == M2_EVENT_ID::PlayOneShotSoundKit_DSO) {
        SI2::PlaySoundKit(static_cast<int32_t>(data), nullptr, nullptr, nullptr, 0, nullptr, 1, 0);
    }
}

void CSimpleModelFFX::SetModel(CM2Model* model) {
    this->CSimpleModel::SetModel(model);
    this->m_model->SetEventCallback(AnimEventCallback, reinterpret_cast<uintptr_t>(this));
}

void CSimpleModelFFX::LoadXML(XMLNode* node, CStatus* status) {
    this->CSimpleModel::LoadXML(node, status);

    const char* glow = node->GetAttributeByName("glow");

    if (glow && *glow) {
        this->SetGlow(SStrToFloat(glow));
    }
}

void CSimpleModelFFX::OnLayerShow() {
    FFX::SetEffect(CGlueMgr::m_glowEffect);
    this->CSimpleFrame::OnLayerShow();
}

CM2LightArray::CM2LightArray() {
    this->m_lightCount = 0;
    this->m_hasCustomLight = 0;
    this->m_useFrameFog = 0;
    this->m_modelFrame = nullptr;
    this->m_ignoreGhostLighting = 0;
}

CSimpleModelFFX::CSimpleModelFFX(CSimpleFrame* parent) : CSimpleModel(parent) {
    this->m_glow = 0.3f;
    this->m_lightArray1[0].m_modelFrame = this;
    this->m_lightArray1[1].m_modelFrame = this;
    this->m_lightArray2[0].m_modelFrame = this;
    this->m_lightArray2[1].m_modelFrame = this;
    this->m_lightArray3[0].m_modelFrame = this;
    this->m_lightArray3[1].m_modelFrame = this;
}

void CSimpleModelFFX::SetGlow(float glow) {
    this->m_glow = glow;
}

int32_t CSimpleModelFFX::GetScriptMetaTable() {
    return CSimpleModelFFX::s_metatable;
}

void CSimpleModelFFX::Render(void* arg) {
    CSimpleModelFFX* model = static_cast<CSimpleModelFFX*>(arg);

    CImVector clearColor;
    clearColor.b = 0x00;
    clearColor.g = 0x00;
    clearColor.r = 0x00;
    clearColor.a = 0xFF;
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, clearColor);

    int32_t params[3];
    params[0] = EffectGlow::PASS_SEQUENCE::STANDARD_PASSES;
    params[1] = static_cast<uint8_t>(model->m_glow * 255.0f);
    params[2] = 0;
    CGlueMgr::m_glowEffect->SetParameters(3, params);

    FFX::Start();

    clearColor.b = 0x00;
    clearColor.g = 0x00;
    clearColor.r = 0x00;
    clearColor.a = 0xFF;
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, clearColor);

    if (model->m_model) {
        CSimpleModel::RenderModel(model);
    }

    FFX::Finish();
}

CSimpleModelFFX::~CSimpleModelFFX() = default;

void CSimpleModelFFX::operator delete(void* ptr) {
    if (ptr) {
        CSimpleModelFFX::s_simpleModelFFXHeap.PutData(ptr, nullptr, 0);
    }
}

CSimpleFrame* CSimpleModelFFX::Create(CSimpleFrame* parent) {
    void* data = CSimpleModelFFX::Alloc(sizeof(CSimpleModelFFX));
    return data ? new (data) CSimpleModelFFX(parent) : nullptr;
}

void CSimpleModelFFX::OnFrameRender(CRenderBatch* batch, uint32_t layer) {
    this->CSimpleFrame::OnFrameRender(batch, layer);

    if (layer == DRAWLAYER_ARTWORK) {
        batch->QueueCallback(CSimpleModelFFX::Render, this);
    }
}
