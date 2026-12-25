#include <cstddef>
#include <cstdint>
#include <new>
#include <typeinfo>
#include "engine/ui/widgets/CSimpleStatusBar.h"
#include "engine/base/Status.h"
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/regions/CSimpleTexture.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/storm/storm.h"
#include "engine/math/C2Vector.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CRect.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

int32_t CSimpleStatusBar::s_metatable = LUA_NOREF;

int32_t CSimpleStatusBar::s_objectType;

const char* CSimpleStatusBar::s_objectTypeName = "StatusBar";

CDataAllocator CSimpleStatusBar::s_simpleStatusBarHeap(sizeof(CSimpleStatusBar), 5);

void CSimpleStatusBar::operator delete(void* ptr) {
    if (ptr) {
        CSimpleStatusBar::s_simpleStatusBarHeap.PutData(ptr, nullptr, 0);
    }
}

int32_t CSimpleStatusBar::GetObjectType() {
    if (!CSimpleStatusBar::s_objectType) {
        CSimpleStatusBar::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimpleStatusBar::s_objectType;
}

void CSimpleStatusBar::RunOnMinMaxChangedScript() {
    if (this->m_onMinMaxChanged.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushnumber(L, this->m_minValue);
        lua_pushnumber(L, this->m_maxValue);
        this->RunScript(this->m_onMinMaxChanged, 2, nullptr);
    }
}

CSimpleStatusBar::~CSimpleStatusBar() = default;

void CSimpleStatusBar::SetStatusBarColor(const CImVector& color) {
    if (this->m_barTexture) {
        this->m_barTexture->SetVertexColor(color);
    }
}

const char* CSimpleStatusBar::GetObjectTypeName() {
    return CSimpleStatusBar::s_objectTypeName;
}

int32_t CSimpleStatusBar::GetScriptMetaTable() {
    return CSimpleStatusBar::s_metatable;
}

FrameScript_Object::ScriptIx* CSimpleStatusBar::GetScriptByName(const char* name, FrameScript_Object::ScriptData& data) {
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

void CSimpleStatusBar::GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse) {
    FrameScript_Object::GetScriptTime(L, this->m_onValueChanged, time, count);
    FrameScript_Object::GetScriptTime(L, this->m_onMinMaxChanged, time, count);
    CSimpleFrame::GetScriptTime(L, time, count, recurse);
}

void CSimpleStatusBar::UnregisterRegion(CSimpleRegion* region) {
    if (region == this->m_barTexture) {
        this->m_barTexture = nullptr;
    }

    CSimpleFrame::UnregisterRegion(region);
}

void CSimpleStatusBar::SetBarTexture(CSimpleTexture* texture, uint32_t layer) {
    if (texture == this->m_barTexture) {
        return;
    }

    if (this->m_barTexture) {
        delete this->m_barTexture;
    }

    if (texture) {
        texture->SetFrame(this, layer, 1);
        texture->SetPoint(FRAMEPOINT_BOTTOMLEFT, this, FRAMEPOINT_BOTTOMLEFT, 0.0f, 0.0f, 1);
        texture->SetPoint(FRAMEPOINT_BOTTOMRIGHT, this, FRAMEPOINT_BOTTOMRIGHT, 0.0f, 0.0f, 1);
        texture->SetPoint(FRAMEPOINT_TOPLEFT, this, FRAMEPOINT_TOPLEFT, 0.0f, 0.0f, 1);
        texture->SetPoint(FRAMEPOINT_TOPRIGHT, this, FRAMEPOINT_TOPRIGHT, 0.0f, 0.0f, 1);
    }

    this->m_changed = 1;
    this->m_barTexture = texture;
}

void CSimpleStatusBar::SetOrientation(ORIENTATION orientation) {
    this->m_changed = 1;
    this->m_orientation = orientation;
}

void CSimpleStatusBar::SetMinMaxValues(float min, float max) {
    if (min > max) {
        min = max;
    }

    STORM_ASSERT(min <= 1e12);
    STORM_ASSERT(min >= -1e12);
    STORM_ASSERT(max <= 1e12);
    STORM_ASSERT(max >= -1e12);

    if (this->m_rangeSet && this->m_minValue == min && this->m_maxValue == max) {
        return;
    }

    this->m_minValue = min;
    this->m_changed = 1;
    this->m_rangeSet = 1;
    this->m_maxValue = max;
    this->RunOnMinMaxChangedScript();

    if (this->m_valueSet) {
        this->SetValue(this->m_value);
    }
}

void CSimpleStatusBar::SetValue(float value) {
    if (!this->m_rangeSet) {
        return;
    }

    if (value > this->m_maxValue) {
        value = this->m_maxValue;
    } else if (value < this->m_minValue) {
        value = this->m_minValue;
    }

    if (this->m_valueSet && this->m_value == value) {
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

float CSimpleStatusBar::GetAnimValue() const {
    float range = this->m_maxValue - this->m_minValue;

    if (range > 0.0f) {
        STORM_ASSERT(m_minValue <= m_value);
        STORM_ASSERT(m_value <= m_maxValue);
        STORM_ASSERT((m_value - m_minValue) <= range);
        return (this->m_value - this->m_minValue) / range;
    }

    return 0.0f;
}

bool CSimpleStatusBar::IsA(int32_t type) {
    return type == CSimpleStatusBar::s_objectType || type == CSimpleFrame::s_objectType || type == CScriptRegion::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimpleStatusBar::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimpleStatusBar::s_objectTypeName, STORM_MAX_STR) || CSimpleFrame::IsA(typeName);
}

CSimpleStatusBar::CSimpleStatusBar(CSimpleFrame* parent) : CSimpleFrame(parent) {
    this->m_changed = 0;
    this->m_rangeSet = 0;
    this->m_valueSet = 0;
    this->m_rotatesTexture = 0;
    this->m_minValue = 0.0f;
    this->m_maxValue = 0.0f;
    this->m_barTexture = nullptr;
    this->m_value = 0.0f;
    this->m_orientation = ORIENTATION_HORIZONTAL;
}

int32_t CSimpleStatusBar::SetBarTexture(const char* texFile, uint32_t layer) {
    CSimpleTexture* texture = this->m_barTexture;

    if (texture) {
        texture->SetTexture(texFile, (texture->m_textureFlags & CSimpleTexture::TEXTURE_FLAGS::FLAG_HORIZ_TILE) != 0, (texture->m_textureFlags & CSimpleTexture::TEXTURE_FLAGS::FLAG_VERT_TILE) != 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
        this->SetBarTexture(texture, layer);
        return 1;
    }

    void* data = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    texture = data ? new (data) CSimpleTexture(nullptr, 2, 1) : nullptr;

    if (!texture->SetTexture(texFile, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal)) {
        if (texture) {
            delete texture;
        }

        return 0;
    }

    this->SetBarTexture(texture, layer);
    return 1;
}

void CSimpleStatusBar::OnLayerUpdate(float elapsedSec) {
    CSimpleFrame::OnLayerUpdate(elapsedSec);

    if (!this->m_changed || !this->m_barTexture || !this->m_rangeSet || !this->m_valueSet) {
        return;
    }

    float value = this->GetAnimValue();

    if (value > 0.0f) {
        float width;
        float height;
        this->GetSize(width, height, 0);

        this->m_barTexture->m_shown = 1;
        this->m_barTexture->ShowThis();

        if (this->m_orientation == ORIENTATION_VERTICAL) {
            this->m_barTexture->SetPoint(FRAMEPOINT_BOTTOMLEFT, this, FRAMEPOINT_BOTTOMLEFT, 0.0f, 0.0f, 1);
            this->m_barTexture->SetPoint(FRAMEPOINT_BOTTOMRIGHT, this, FRAMEPOINT_BOTTOMRIGHT, 0.0f, 0.0f, 1);
            value = 1.0f - value;
            this->m_barTexture->SetPoint(FRAMEPOINT_TOPLEFT, this, FRAMEPOINT_TOPLEFT, 0.0f, -(value * height), 1);
            this->m_barTexture->SetPoint(FRAMEPOINT_TOPRIGHT, this, FRAMEPOINT_TOPRIGHT, 0.0f, -(value * height), 1);
        } else {
            this->m_barTexture->SetPoint(FRAMEPOINT_TOPLEFT, this, FRAMEPOINT_TOPLEFT, 0.0f, 0.0f, 1);
            this->m_barTexture->SetPoint(FRAMEPOINT_BOTTOMLEFT, this, FRAMEPOINT_BOTTOMLEFT, 0.0f, 0.0f, 1);
            value = 1.0f - value;
            this->m_barTexture->SetPoint(FRAMEPOINT_TOPRIGHT, this, FRAMEPOINT_TOPRIGHT, -(value * width), 0.0f, 1);
            this->m_barTexture->SetPoint(FRAMEPOINT_BOTTOMRIGHT, this, FRAMEPOINT_BOTTOMRIGHT, -(value * width), 0.0f, 1);
        }

        this->m_changed = 0;
    } else {
        this->m_barTexture->m_shown = 0;
        this->m_barTexture->HideThis();
        this->m_changed = 0;
    }
}

void CSimpleStatusBar::SetRotatesTexture(int32_t rotates) {
    if (rotates) {
        C2Vector texCoords[4];
        texCoords[0].x = 0.0f;
        texCoords[0].y = 1.0f;
        texCoords[1].x = 1.0f;
        texCoords[1].y = 1.0f;
        texCoords[2].x = 0.0f;
        texCoords[2].y = 0.0f;
        texCoords[3].x = 1.0f;
        texCoords[3].y = 0.0f;
        this->m_barTexture->SetTexCoord(texCoords);
    } else {
        CRect texRect = { 0.0f, 0.0f, 1.0f, 1.0f };
        this->m_barTexture->SetTexCoord(texRect);
    }

    this->m_rotatesTexture = rotates;
    this->m_changed = 1;
}

void CSimpleStatusBar::LoadXML(XMLNode* node, CStatus* status) {
    CSimpleFrame::LoadXML(node, status);

    uint32_t drawLayer = 2;
    const char* drawLayerAttr = node->GetAttributeByName("drawLayer");

    if (drawLayerAttr && *drawLayerAttr) {
        StringToDrawLayer(drawLayerAttr, drawLayer);
    }

    for (XMLNode* child = node->m_child; child; child = child->m_next) {
        if (!SStrCmpI(child->m_name.m_str, "BarTexture", STORM_MAX_STR)) {
            if (CSimpleTexture* texture = LoadXML_Texture(child, this, status)) {
                this->SetBarTexture(texture, drawLayer);
            }
        } else if (!SStrCmpI(child->m_name.m_str, "BarColor", STORM_MAX_STR)) {
            CImVector color;

            if (LoadXML_Color(child, color, status)) {
                this->SetStatusBarColor(color);
            }
        }
    }

    const char* minValueAttr = node->GetAttributeByName("minValue");

    if (minValueAttr && *minValueAttr) {
        float minValue = SStrToFloat(minValueAttr);
        const char* maxValueAttr = node->GetAttributeByName("maxValue");

        if (maxValueAttr && *maxValueAttr) {
            float maxValue = SStrToFloat(maxValueAttr);

            if (minValue < -1.0e12 || minValue > 1.0e12 || maxValue < -1.0e12 || maxValue > 1.0e12) {
                const char* name = this->GetName();
                status->Add(STATUS_ERROR, "Frame %s: Min or Max out of range", name ? name : "<unnamed>");
            } else if (maxValue - minValue > 1.0e12) {
                status->Add(STATUS_ERROR, "Frame %s: Min and Max too far apart", this->GetDisplayName());
            } else {
                this->SetMinMaxValues(minValue, maxValue);
            }

            const char* defaultValueAttr = node->GetAttributeByName("defaultValue");

            if (defaultValueAttr && *defaultValueAttr) {
                this->SetValue(SStrToFloat(defaultValueAttr));
            }
        }
    }

    const char* orientationAttr = node->GetAttributeByName("orientation");

    if (orientationAttr && *orientationAttr) {
        ORIENTATION orientation;

        if (StringToOrientation(orientationAttr, orientation)) {
            this->m_changed = 1;
            this->m_orientation = orientation;
        } else {
            const char* nodeName = node->m_name.m_str;
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "Frame %s: Unknown orientation %s in element %s", name ? name : "<unnamed>", orientationAttr, nodeName);
        }
    }

    const char* rotatesTextureAttr = node->GetAttributeByName("rotatesTexture");

    if (rotatesTextureAttr && *rotatesTextureAttr) {
        this->SetRotatesTexture(StringToBOOL(rotatesTextureAttr));
    }
}
