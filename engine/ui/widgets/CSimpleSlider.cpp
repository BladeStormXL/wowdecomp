#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <new>
#include <typeinfo>
#include "engine/ui/widgets/CSimpleSlider.h"
#include "engine/base/Status.h"
#include "engine/event/CMouseEvent.h"
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/regions/CSimpleTexture.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/storm/storm.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/CRect.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

int32_t CSimpleSlider::s_metatable = LUA_NOREF;

int32_t CSimpleSlider::s_objectType;

const char* CSimpleSlider::s_objectTypeName = "Slider";

CDataAllocator CSimpleSlider::s_simpleSliderHeap(sizeof(CSimpleSlider), 5);

void CSimpleSlider::operator delete(void* ptr) {
    if (ptr) {
        CSimpleSlider::s_simpleSliderHeap.PutData(ptr, nullptr, 0);
    }
}

int32_t CSimpleSlider::GetObjectType() {
    if (!CSimpleSlider::s_objectType) {
        CSimpleSlider::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimpleSlider::s_objectType;
}

void CSimpleSlider::RunOnMinMaxChangedScript() {
    if (this->m_onMinMaxChanged.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushnumber(L, this->m_baseValue);
        lua_pushnumber(L, this->m_range + this->m_baseValue);
        this->RunScript(this->m_onMinMaxChanged, 2, nullptr);
    }
}

float CSimpleSlider::SnapValueToStep(float value) {
    if (0.0f == this->m_valueStep) {
        return value;
    }

    float offset = value - this->m_baseValue;
    float half = this->m_valueStep * 0.5f;

    if (offset > 0.0f) {
        return static_cast<float>(static_cast<int32_t>((offset + half) / this->m_valueStep)) * this->m_valueStep + this->m_baseValue;
    }

    return static_cast<float>(static_cast<int32_t>((offset - half) / this->m_valueStep)) * this->m_valueStep + this->m_baseValue;
}

FrameScript_Object::ScriptIx* CSimpleSlider::GetScriptByName(const char* name, FrameScript_Object::ScriptData& data) {
    FrameScript_Object::ScriptIx* script = CSimpleFrame::GetScriptByName(name, data);

    if (script) {
        return script;
    }

    if (!SStrCmpI(name, "OnValueChanged", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,value) %s end";
        return &this->m_onValueChanged;
    }

    if (!SStrCmpI(name, "OnMinMaxChanged", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,min,max) %s end";
        return &this->m_onMinMaxChanged;
    }

    return nullptr;
}

void CSimpleSlider::GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse) {
    FrameScript_Object::GetScriptTime(L, this->m_onValueChanged, time, count);
    FrameScript_Object::GetScriptTime(L, this->m_onMinMaxChanged, time, count);
    CSimpleFrame::GetScriptTime(L, time, count, recurse);
}

void CSimpleSlider::UnregisterRegion(CSimpleRegion* region) {
    if (region == this->m_thumbTexture) {
        this->m_thumbTexture = nullptr;
    }

    CSimpleFrame::UnregisterRegion(region);
}

void CSimpleSlider::SetThumbTexture(CSimpleTexture* texture, uint32_t layer) {
    if (texture == this->m_thumbTexture) {
        return;
    }

    if (this->m_thumbTexture) {
        delete this->m_thumbTexture;
    }

    if (texture) {
        texture->SetFrame(this, layer, 1);
        texture->MarkFramePointsUnused();
    }

    this->m_changed = 1;
    this->m_thumbTexture = texture;
}

void CSimpleSlider::SetOrientation(ORIENTATION orientation) {
    this->m_orientation = orientation;

    if (this->m_thumbTexture) {
        this->m_thumbTexture->MarkFramePointsUnused();
    }

    this->m_changed = 1;
}

void CSimpleSlider::OnFrameSizeChanged(const CRect& rect) {
    CSimpleFrame::OnFrameSizeChanged(rect);
    this->m_changed = 1;
}

void CSimpleSlider::OnLayerHide() {
    this->m_buttonDown = 0;
    CSimpleFrame::OnLayerHide();
}

int32_t CSimpleSlider::OnLayerMouseUp(const CMouseEvent& evt, const char* btn) {
    this->m_buttonDown = 0;
    return CSimpleFrame::OnLayerMouseUp(evt, btn);
}

CSimpleSlider::CSimpleSlider(CSimpleFrame* parent) : CSimpleFrame(parent) {
    this->m_changed = 0;
    this->m_rangeSet = 0;
    this->m_valueSet = 0;
    this->m_buttonDown = 0;
    this->m_baseValue = 0.0f;
    this->m_range = 0.0f;
    this->m_value = 0.0f;
    this->m_valueStep = 0.0f;
    this->m_thumbTexture = nullptr;
    this->m_orientation = ORIENTATION_VERTICAL;
    this->EnableEvent(SIMPLE_EVENT_MOUSE, -1);
}

const char* CSimpleSlider::GetObjectTypeName() {
    return CSimpleSlider::s_objectTypeName;
}

int32_t CSimpleSlider::GetScriptMetaTable() {
    return CSimpleSlider::s_metatable;
}

bool CSimpleSlider::IsA(int32_t type) {
    return type == CSimpleSlider::s_objectType || type == CSimpleFrame::s_objectType || type == CScriptRegion::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimpleSlider::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimpleSlider::s_objectTypeName, STORM_MAX_STR) || CSimpleFrame::IsA(typeName);
}

CSimpleSlider::~CSimpleSlider() {
    if (this->m_thumbTexture) {
        delete this->m_thumbTexture;
        this->m_changed = 1;
        this->m_thumbTexture = nullptr;
    }
}

int32_t CSimpleSlider::SetThumbTexture(const char* fileName) {
    if (this->m_thumbTexture) {
        this->m_thumbTexture->SetTexture(fileName, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
        return 1;
    }

    void* data = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    CSimpleTexture* texture = data ? new (data) CSimpleTexture(nullptr, 2, 1) : nullptr;

    if (texture->SetTexture(fileName, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal)) {
        this->SetThumbTexture(texture, 3);
        return 1;
    }

    if (texture) {
        delete texture;
    }

    return 0;
}

void CSimpleSlider::SetValue(float value) {
    if (!this->m_rangeSet) {
        return;
    }

    float maxValue = this->m_range + this->m_baseValue;
    value = std::min(std::max(value, this->m_baseValue), maxValue);
    value = this->SnapValueToStep(value);
    value = maxValue < value + this->m_valueStep ? maxValue : value;
    value = value - this->m_valueStep < this->m_baseValue ? this->m_baseValue : value;

    if (this->m_valueSet && fabsf(value - this->m_value) < 0.00000023841858f) {
        return;
    }

    this->m_value = value;
    this->m_changed = 1;
    this->m_valueSet = 1;

    if (this->m_onValueChanged.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushnumber(L, this->m_value);
        this->RunScript(this->m_onValueChanged, 1, nullptr);
    }
}

void CSimpleSlider::SetValueStep(float step) {
    STORM_ASSERT(step >= 0.0f);

    step = std::max(step, FLT_EPSILON);

    if (fabsf(step - this->m_valueStep) < 0.00000023841858f) {
        return;
    }

    this->m_valueStep = step;

    if (this->m_valueSet) {
        this->SetValue(this->m_value);
    }
}

void CSimpleSlider::OnLayerUpdate(float elapsedSec) {
    CSimpleFrame::OnLayerUpdate(elapsedSec);

    if (!this->m_changed) {
        return;
    }

    CSimpleTexture* thumb = this->m_thumbTexture;

    if (!thumb || !this->m_rangeSet || !this->m_valueSet) {
        return;
    }

    float range = this->m_range + this->m_baseValue - this->m_baseValue;
    float position = fequal(range, 0.0f) ? 0.0f : (this->m_value - this->m_baseValue) / range;

    STORM_ASSERT(CMath::fnotequal_(this->GetLayoutScale(), 0.0f));

    if (this->m_orientation != ORIENTATION_HORIZONTAL) {
        float height = (this->m_rect.maxY - this->m_rect.minY) / this->m_layoutScale;
        thumb->SetPoint(FRAMEPOINT_TOP, this, FRAMEPOINT_TOP, 0.0f, -((height - thumb->GetHeight()) * position), 1);
    } else {
        float width = (this->m_rect.maxX - this->m_rect.minX) / this->m_layoutScale;
        thumb->SetPoint(FRAMEPOINT_LEFT, this, FRAMEPOINT_LEFT, (width - thumb->GetWidth()) * position, 0.0f, 1);
    }

    this->m_changed = 0;
}

int32_t CSimpleSlider::OnLayerTrackUpdate(const CMouseEvent& evt) {
    if (this->m_buttonDown && this->m_thumbTexture) {
        float length;
        float offset;

        if (this->m_orientation != ORIENTATION_HORIZONTAL) {
            length = this->m_rect.maxY - this->m_rect.minY - this->m_thumbTexture->GetHeight();
            offset = this->m_rect.maxY - this->m_thumbTexture->GetHeight() * 0.5f - evt.y;
        } else {
            length = this->m_rect.maxX - this->m_rect.minX - this->m_thumbTexture->GetWidth();
            offset = evt.x - (this->m_thumbTexture->GetWidth() * 0.5f + this->m_rect.minX);
        }

        this->SetValue((this->m_range + this->m_baseValue - this->m_baseValue) * (offset / length) + this->m_baseValue);
    }

    return CSimpleFrame::OnLayerTrackUpdate(evt);
}

int32_t CSimpleSlider::OnLayerMouseDown(const CMouseEvent& evt, const char* btn) {
    if (!(this->m_frameFlags & CSimpleFrame::FrameFlags::FRAME_DISABLED)) {
        this->m_buttonDown = 1;
        this->OnLayerTrackUpdate(evt);
    }

    return CSimpleFrame::OnLayerMouseDown(evt, btn);
}

void CSimpleSlider::SetMinMaxValues(float min, float max) {
    STORM_ASSERT(min <= max);

    float range = max - min;

    if (this->m_rangeSet && fabsf(range - this->m_range) < 0.00000023841858f && fabsf(this->m_baseValue - min) < 0.00000023841858f) {
        return;
    }

    this->m_baseValue = min;
    this->m_changed = 1;
    this->m_rangeSet = 1;
    this->m_range = range;
    this->RunOnMinMaxChangedScript();

    if (this->m_valueSet) {
        this->SetValue(this->m_value);
    }
}

void CSimpleSlider::LoadXML(XMLNode* node, CStatus* status) {
    CSimpleFrame::LoadXML(node, status);

    uint32_t drawLayer = 3;
    const char* drawLayerAttr = node->GetAttributeByName("drawLayer");

    if (drawLayerAttr && *drawLayerAttr) {
        StringToDrawLayer(drawLayerAttr, drawLayer);
    }

    for (XMLNode* child = node->m_child; child; child = child->m_next) {
        if (!SStrCmpI(child->m_name.m_str, "ThumbTexture", STORM_MAX_STR)) {
            if (CSimpleTexture* texture = LoadXML_Texture(child, this, status)) {
                this->SetThumbTexture(texture, drawLayer);
            }
        }
    }

    const char* valueStep = node->GetAttributeByName("valueStep");
    this->SetValueStep(valueStep && *valueStep ? SStrToFloat(valueStep) : 0.001f);

    const char* minValue = node->GetAttributeByName("minValue");

    if (minValue && *minValue) {
        float min = SStrToFloat(minValue);
        const char* maxValue = node->GetAttributeByName("maxValue");

        if (maxValue && *maxValue) {
            this->SetMinMaxValues(min, SStrToFloat(maxValue));

            const char* defaultValue = node->GetAttributeByName("defaultValue");

            if (defaultValue && *defaultValue) {
                this->SetValue(SStrToFloat(defaultValue));
            }
        }
    }

    const char* orientationAttr = node->GetAttributeByName("orientation");

    if (orientationAttr && *orientationAttr) {
        ORIENTATION orientation;

        if (StringToOrientation(orientationAttr, orientation)) {
            this->SetOrientation(orientation);
        } else {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "Frame %s: Unknown orientation %s in element %s", name ? name : "<unnamed>", orientationAttr, node->m_name.m_str);
        }
    }
}
