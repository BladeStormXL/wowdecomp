#include <cmath>
#include <cstddef>
#include <cstdint>
#include <new>
#include <typeinfo>
#include "engine/ui/widgets/CSimpleColorSelect.h"
#include "engine/base/Handle.h"
#include "engine/event/CMouseEvent.h"
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/regions/CSimpleTexture.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/Types.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2Vector.h"
#include "engine/math/geometry/CRect.h"
#include "engine/math/NTempest.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"
#include "game/ui/model-frames/TabardModelFrame.h"
#include "engine/math/cmath.h"

int32_t CSimpleColorSelect::s_metatable = LUA_NOREF;

int32_t CSimpleColorSelect::s_objectType;

const char* CSimpleColorSelect::s_objectTypeName = "ColorSelect";

CDataAllocator CSimpleColorSelect::s_simpleColorSelectHeap(sizeof(CSimpleColorSelect), 5);

static void ValueTextureUpdate(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
    static CImVector s_texels[64];

    switch (command) {
        case GxTex_Lock: {
            for (uint32_t i = 0; i < 64; i++) {
                s_texels[i] = *static_cast<CImVector*>(userArg);
            }

            break;
        }

        case GxTex_Latch: {
            texelStrideInBytes = 4 * width;
            texels = s_texels;
            break;
        }

        default:
            break;
    }
}

void CSimpleColorSelect::operator delete(void* ptr) {
    if (ptr) {
        CSimpleColorSelect::s_simpleColorSelectHeap.PutData(ptr, nullptr, 0);
    }
}

int32_t CSimpleColorSelect::GetObjectType() {
    if (!CSimpleColorSelect::s_objectType) {
        CSimpleColorSelect::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimpleColorSelect::s_objectType;
}

const char* CSimpleColorSelect::GetObjectTypeName() {
    return CSimpleColorSelect::s_objectTypeName;
}

int32_t CSimpleColorSelect::GetScriptMetaTable() {
    return CSimpleColorSelect::s_metatable;
}

FrameScript_Object::ScriptIx* CSimpleColorSelect::GetScriptByName(const char* name, FrameScript_Object::ScriptData& data) {
    FrameScript_Object::ScriptIx* script = CSimpleFrame::GetScriptByName(name, data);

    if (script) {
        return script;
    }

    if (!SStrCmpI(name, "OnColorSelect", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,r,g,b) %s end";
        return &this->m_onColorSelect;
    }

    return nullptr;
}

void CSimpleColorSelect::GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse) {
    FrameScript_Object::GetScriptTime(L, this->m_onColorSelect, time, count);
    CSimpleFrame::GetScriptTime(L, time, count, recurse);
}

void CSimpleColorSelect::UnregisterRegion(CSimpleRegion* region) {
    if (region == this->m_wheelTexture) {
        this->m_wheelTexture = nullptr;
    }

    if (region == this->m_wheelThumbTexture) {
        this->m_wheelThumbTexture = nullptr;
    }

    if (region == this->m_valueTexture) {
        this->m_valueTexture = nullptr;
    }

    if (region == this->m_valueThumbTexture) {
        this->m_valueThumbTexture = nullptr;
    }

    CSimpleFrame::UnregisterRegion(region);
}

void CSimpleColorSelect::OnLayerHide() {
    this->m_wheelTracking = false;
    this->m_valueTracking = false;
    CSimpleFrame::OnLayerHide();
}

int32_t CSimpleColorSelect::OnLayerMouseUp(const CMouseEvent& evt, const char* btn) {
    this->m_wheelTracking = false;
    this->m_valueTracking = false;
    return CSimpleFrame::OnLayerMouseUp(evt, btn);
}

CSimpleColorSelect::~CSimpleColorSelect() = default;

void CSimpleColorSelect::RunOnColorSelectScript() {
    if (!this->m_onColorSelect.m_luaRef) {
        return;
    }

    lua_State* L = FrameScript_GetContext();
    C3Vector rgb;
    CImVector color;
    HSVtoRGB(this->m_hsv, rgb);
    color = rgb;
    lua_pushnumber(L, color.r * (1.0 / 255.0));
    lua_pushnumber(L, color.g * (1.0 / 255.0));
    lua_pushnumber(L, color.b * (1.0 / 255.0));
    this->RunScript(this->m_onColorSelect, 3, nullptr);
}

bool CSimpleColorSelect::IsA(int32_t type) {
    return type == CSimpleColorSelect::s_objectType || type == CSimpleFrame::s_objectType || type == CScriptRegion::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimpleColorSelect::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimpleColorSelect::s_objectTypeName, STORM_MAX_STR) || CSimpleFrame::IsA(typeName);
}

CSimpleColorSelect::CSimpleColorSelect(CSimpleFrame* parent) : CSimpleFrame(parent) {
    this->m_wheelTracking = false;
    this->m_valueTracking = false;
    this->m_wheelTexture = nullptr;
    this->m_wheelThumbTexture = nullptr;
    this->m_valueTexture = nullptr;
    this->m_valueThumbTexture = nullptr;
    this->m_hsv = C3Vector(0.0f, 0.0f, 1.0f);
    this->EnableEvent(SIMPLE_EVENT_MOUSE, -1);
}

void CSimpleColorSelect::UpdateValueTexture() {
    if (!this->m_valueTexture) {
        return;
    }

    C3Vector rgb;
    C3Vector hsv(this->m_hsv.x, this->m_hsv.y, 1.0f);
    HSVtoRGB(hsv, rgb);
    this->m_valueColor = rgb;
    GxTexUpdate(this->m_valueTexture->GetGxTex(), 0, 0, 0, 0, 0);
}

void CSimpleColorSelect::RepositionWheelThumb() {
    if (!this->m_wheelTexture || !this->m_wheelThumbTexture) {
        return;
    }

    C2Vector offset;
    float angle = this->m_hsv.x * DEG_TO_RAD;
    offset.x = cos(angle);
    offset.y = sin(angle);

    float radius = this->m_wheelTexture->GetWidth() * 0.5f * this->m_hsv.y;
    offset.x *= radius;
    offset.y *= radius;

    this->m_wheelThumbTexture->SetPoint(FRAMEPOINT_CENTER, this->m_wheelTexture, FRAMEPOINT_CENTER, -offset.x, -offset.y, 1);
}

void CSimpleColorSelect::RepositionValueThumb() {
    if (!this->m_valueTexture || !this->m_valueThumbTexture) {
        return;
    }

    float offsetY = this->m_wheelTexture->GetHeight() * this->m_hsv.z;
    this->m_valueThumbTexture->SetPoint(FRAMEPOINT_CENTER, this->m_valueTexture, FRAMEPOINT_BOTTOM, 0.0f, offsetY, 1);
}

int32_t CSimpleColorSelect::OnLayerMouseDown(const CMouseEvent& evt, const char* btn) {
    C2Vector point(evt.x, evt.y);

    if (this->m_wheelTexture && this->m_wheelTexture->PtInFrameRect(point)) {
        this->m_wheelTracking = true;
    }

    if (this->m_valueTexture && this->m_valueTexture->PtInFrameRect(point)) {
        this->m_valueTracking = true;
    }

    this->OnLayerTrackUpdate(evt);
    return CSimpleFrame::OnLayerMouseDown(evt, btn);
}

void CSimpleColorSelect::SetColorWheelThumbTexture(CSimpleTexture* texture) {
    if (texture == this->m_wheelThumbTexture) {
        return;
    }

    if (this->m_wheelThumbTexture) {
        delete this->m_wheelThumbTexture;
    }

    if (texture) {
        texture->SetFrame(this, 3, 1);
        texture->MarkFramePointsUnused();
    }

    this->m_wheelThumbTexture = texture;
    this->RepositionWheelThumb();
}

void CSimpleColorSelect::SetColorValueTexture(CSimpleTexture* texture) {
    if (texture == this->m_valueTexture) {
        return;
    }

    if (this->m_valueTexture) {
        delete this->m_valueTexture;
    }

    if (texture) {
        HTEXTURE valueTexture = TextureCreate(8, 8, GxTex_Argb8888, GxTex_Argb8888, CGxTexFlags(GxTex_Linear, 0, 0, 0, 0, 0, 1), &this->m_valueColor, ValueTextureUpdate, "ValueTexture", 0);
        texture->SetTexture(valueTexture);

        CImVector minColor;
        minColor.b = 0;
        minColor.g = 0;
        minColor.r = 0;
        minColor.a = 0xFF;

        CImVector maxColor;
        maxColor.b = 0xFF;
        maxColor.g = 0xFF;
        maxColor.r = 0xFF;
        maxColor.a = 0xFF;

        texture->SetVertexGradient(ORIENTATION_VERTICAL, minColor, maxColor);
        texture->SetFrame(this, 2, 1);

        if (valueTexture) {
            HandleClose(reinterpret_cast<HOBJECT>(valueTexture));
        }
    }

    this->m_valueTexture = texture;
    this->UpdateValueTexture();
}

void CSimpleColorSelect::SetColorValueThumbTexture(CSimpleTexture* texture) {
    if (texture == this->m_valueThumbTexture) {
        return;
    }

    if (this->m_valueThumbTexture) {
        delete this->m_valueThumbTexture;
    }

    if (texture) {
        texture->SetFrame(this, 3, 1);
        texture->MarkFramePointsUnused();
    }

    this->m_valueThumbTexture = texture;
    this->RepositionValueThumb();
}

void CSimpleColorSelect::UpdateColor() {
    this->UpdateValueTexture();
    this->RepositionWheelThumb();
    this->RepositionValueThumb();
    this->RunOnColorSelectScript();
}

int32_t CSimpleColorSelect::OnLayerTrackUpdate(const CMouseEvent& evt) {
    if (this->m_wheelTracking || this->m_valueTracking) {
        if (this->m_wheelTracking) {
            C2Vector point(evt.x, evt.y);
            CRect rect = { 0.0f, 0.0f, 0.0f, 0.0f };
            this->m_wheelTexture->GetRect(&rect);

            float x = (point.x - (rect.maxX + rect.minX) * 0.5f) / ((rect.maxX - rect.minX) * 0.5f);
            float y = (point.y - (rect.maxY + rect.minY) * 0.5f) / ((rect.maxY - rect.minY) * 0.5f);
            float distance = CMath::sqrt_(y * y + x * x);

            this->m_hsv.x = (atan2(y, x) + PI) * RAD_TO_DEG;

            if (distance >= 1.0f) {
                distance = 1.0f;
            }

            this->m_hsv.y = distance;
        }

        if (this->m_valueTracking) {
            float y = evt.y;
            CRect rect = { 0.0f, 0.0f, 0.0f, 0.0f };
            this->m_valueTexture->GetRect(&rect);

            float value = (y - rect.minY) / (rect.maxY - rect.minY);

            if (value < 0.0f) {
                this->m_hsv.z = 0.0f;
            } else if (value >= 1.0f) {
                this->m_hsv.z = 1.0f;
            } else {
                this->m_hsv.z = value;
            }
        }

        this->UpdateColor();
    }

    return CSimpleFrame::OnLayerTrackUpdate(evt);
}

int32_t CSimpleColorSelect::SetColorWheelThumbTexture(const char* fileName) {
    if (this->m_wheelThumbTexture) {
        this->m_wheelThumbTexture->SetTexture(fileName, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
        return 1;
    }

    void* data = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    CSimpleTexture* texture = data ? new (data) CSimpleTexture(nullptr, 2, 1) : nullptr;

    if (!texture->SetTexture(fileName, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal)) {
        if (texture) {
            delete texture;
        }

        return 0;
    }

    this->SetColorWheelThumbTexture(texture);
    return 1;
}

int32_t CSimpleColorSelect::SetColorValueThumbTexture(const char* fileName) {
    if (this->m_valueThumbTexture) {
        this->m_valueThumbTexture->SetTexture(fileName, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
        return 1;
    }

    void* data = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    CSimpleTexture* texture = data ? new (data) CSimpleTexture(nullptr, 2, 1) : nullptr;

    if (!texture->SetTexture(fileName, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal)) {
        if (texture) {
            delete texture;
        }

        return 0;
    }

    this->SetColorValueThumbTexture(texture);
    return 1;
}

void CSimpleColorSelect::SetColorWheelTexture(CSimpleTexture* texture) {
    if (texture == this->m_wheelTexture) {
        return;
    }

    if (this->m_wheelTexture) {
        delete this->m_wheelTexture;
    }

    if (texture) {
        static TSGrowableArray<CImVector> s_wheelTexels;

        if (!s_wheelTexels.Count()) {
            s_wheelTexels.SetCount(128 * 128);

            uint32_t index = 0;

            for (int32_t y = 63; y > -65; y--) {
                for (int32_t x = -64; x < 64; x++) {
                    CImVector color;
                    int32_t distanceSq = y * y + x * x;

                    if (distanceSq <= 64 * 64) {
                        C3Vector rgb;
                        C3Vector hsv((atan2(static_cast<double>(y), static_cast<double>(x)) + PI) * RAD_TO_DEG, sqrt(static_cast<double>(distanceSq)) * 0.015625f, 1.0f);
                        HSVtoRGB(hsv, rgb);
                        color = rgb;
                    }

                    s_wheelTexels.m_data[index++] = color;
                }
            }
        }

        HTEXTURE wheelTexture = TextureCreate(128, 128, GxTex_Argb8888, GxTex_Argb8888, CGxTexFlags(GxTex_Linear, 0, 0, 0, 0, 0, 1), &s_wheelTexels, EmblemTextureUpdate, "WheelTexture", 0);
        texture->SetTexture(wheelTexture);
        texture->SetFrame(this, 2, 1);

        if (wheelTexture) {
            HandleClose(reinterpret_cast<HOBJECT>(wheelTexture));
        }
    }

    this->m_wheelTexture = texture;
}

void CSimpleColorSelect::LoadXML(XMLNode* node, CStatus* status) {
    CSimpleFrame::LoadXML(node, status);

    for (XMLNode* child = node->m_child; child; child = child->m_next) {
        if (!SStrCmpI(child->m_name.m_str, "ColorWheelTexture", STORM_MAX_STR)) {
            if (CSimpleTexture* texture = LoadXML_Texture(child, this, status)) {
                this->SetColorWheelTexture(texture);
            }
        } else if (!SStrCmpI(child->m_name.m_str, "ColorWheelThumbTexture", STORM_MAX_STR)) {
            if (CSimpleTexture* texture = LoadXML_Texture(child, this, status)) {
                this->SetColorWheelThumbTexture(texture);
            }
        } else if (!SStrCmpI(child->m_name.m_str, "ColorValueTexture", STORM_MAX_STR)) {
            if (CSimpleTexture* texture = LoadXML_Texture(child, this, status)) {
                this->SetColorValueTexture(texture);
            }
        } else if (!SStrCmpI(child->m_name.m_str, "ColorValueThumbTexture", STORM_MAX_STR)) {
            if (CSimpleTexture* texture = LoadXML_Texture(child, this, status)) {
                this->SetColorValueThumbTexture(texture);
            }
        }
    }
}
