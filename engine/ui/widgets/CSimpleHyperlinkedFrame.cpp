#include <cstddef>
#include <cstdint>
#include "engine/ui/widgets/CSimpleHyperlinkedFrame.h"
#include "engine/base/Coordinate.h"
#include "engine/ui/frames/CSimpleRender.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lua.h"

CDataAllocator CSimpleHyperlinkButton::s_simpleHyperlinkButtonHeap(sizeof(CSimpleHyperlinkButton), 10);

void CSimpleHyperlinkButton::operator delete(void* ptr) {
    if (ptr) {
        CSimpleHyperlinkButton::s_simpleHyperlinkButtonHeap.PutData(ptr, nullptr, 0);
    }
}

void CSimpleHyperlinkButton::OnLayerCursorEnter(int32_t motion) {
    static_cast<CSimpleHyperlinkedFrame*>(this->m_parent)->OnHyperlinkEnter(this->m_linkData, this->m_linkText);
}

void CSimpleHyperlinkButton::OnLayerCursorExit(int32_t motion, BOOL releaseMouse) {
    static_cast<CSimpleHyperlinkedFrame*>(this->m_parent)->OnHyperlinkLeave(this->m_linkData, this->m_linkText);
}

void CSimpleHyperlinkButton::OnClick(const char* btn, int32_t down) {
    static_cast<CSimpleHyperlinkedFrame*>(this->m_parent)->OnHyperlinkClick(this->m_linkData, this->m_linkText, btn);
}

void CSimpleHyperlinkButton::SetHyperlink(CSimpleFontString* string, const GXUFONTHYPERLINKINFO* hyperlink) {
    if (!string || !hyperlink) {
        this->Hide();
        return;
    }

    this->m_linkData = static_cast<char*>(SMemReAlloc(this->m_linkData, hyperlink->linkDataLength + 1, __FILE__, __LINE__, 0));
    SStrCopy(this->m_linkData, hyperlink->linkData, hyperlink->linkDataLength + 1);

    this->m_linkText = static_cast<char*>(SMemReAlloc(this->m_linkText, hyperlink->linkTextLength + 1, __FILE__, __LINE__, 0));
    SStrCopy(this->m_linkText, hyperlink->linkText, hyperlink->linkTextLength + 1);

    float bottom = 0.0f;
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    NDCToDDC(hyperlink->indentation, hyperlink->baseLineHeight, &left, &bottom);
    NDCToDDC(hyperlink->right, hyperlink->lineHeight, &right, &top);

    float x = 0.0f;
    FRAMEPOINT point = FRAMEPOINT_TOPLEFT;

    switch (string->m_styleFlags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_H_MASK) {
        case TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_LEFT:
            x = left;
            break;
        case TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_CENTER:
            point = FRAMEPOINT_TOP;
            x = left + (right - left) * 0.5f;
            break;
        case TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_RIGHT:
            point = FRAMEPOINT_TOPRIGHT;
            x = right;
            break;
    }

    this->MarkFramePointsUnused();

    float scale = 1.0f / this->m_layoutScale;
    this->SetPoint(point, string, point, x * scale, top * scale, 1);
    this->SetWidth((right - left) / this->m_layoutScale);
    this->SetHeight((top - bottom) / this->m_layoutScale);
    this->Show();
}

CSimpleHyperlinkButton::CSimpleHyperlinkButton(CSimpleHyperlinkedFrame* parent) : CSimpleButton(parent) {
    this->SetClickAction(0xFFFFFFFF80000000ULL);
    this->m_linkData = nullptr;
    this->m_linkText = nullptr;
}

CSimpleHyperlinkButton::~CSimpleHyperlinkButton() {
    if (this->m_linkData) {
        SMemFree(this->m_linkData, __FILE__, __LINE__, 0);
    }

    if (this->m_linkText) {
        SMemFree(this->m_linkText, __FILE__, __LINE__, 0);
    }
}

void CSimpleHyperlinkedFrame::RunOnHyperlinkEnterScript(const char* link, const char* text) {
    this->m_inHyperlinkScript = 1;

    if (this->m_onHyperlinkEnter.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushstring(L, link);
        lua_pushstring(L, text);
        this->RunScript(this->m_onHyperlinkEnter, 2, nullptr);
    }

    this->m_inHyperlinkScript = 0;
}

void CSimpleHyperlinkedFrame::RunOnHyperlinkLeaveScript(const char* link, const char* text) {
    this->m_inHyperlinkScript = 1;

    if (this->m_onHyperlinkLeave.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushstring(L, link);
        lua_pushstring(L, text);
        this->RunScript(this->m_onHyperlinkLeave, 2, nullptr);
    }

    this->m_inHyperlinkScript = 0;
}

void CSimpleHyperlinkedFrame::RunOnHyperlinkClickScript(const char* link, const char* text, const char* btn) {
    this->m_inHyperlinkScript = 1;

    if (this->m_onHyperlinkClick.m_luaRef) {
        lua_State* L = FrameScript_GetContext();
        lua_pushstring(L, link);
        lua_pushstring(L, text);
        lua_pushstring(L, btn);
        this->RunScript(this->m_onHyperlinkClick, 3, nullptr);
    }

    this->m_inHyperlinkScript = 0;
}

CSimpleHyperlinkedFrame::~CSimpleHyperlinkedFrame() = default;

FrameScript_Object::ScriptIx* CSimpleHyperlinkedFrame::GetScriptByName(const char* name, FrameScript_Object::ScriptData& data) {
    FrameScript_Object::ScriptIx* script = CSimpleFrame::GetScriptByName(name, data);

    if (script) {
        return script;
    }

    if (!SStrCmpI(name, "OnHyperlinkEnter", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,link,text) %s end";
        return &this->m_onHyperlinkEnter;
    }

    if (!SStrCmpI(name, "OnHyperlinkLeave", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,link,text) %s end";
        return &this->m_onHyperlinkLeave;
    }

    if (!SStrCmpI(name, "OnHyperlinkClick", STORM_MAX_STR)) {
        data.m_wrapper = "return function(self,link,text,button) %s end";
        return &this->m_onHyperlinkClick;
    }

    return nullptr;
}

void CSimpleHyperlinkedFrame::GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse) {
    FrameScript_Object::GetScriptTime(L, this->m_onHyperlinkEnter, time, count);
    FrameScript_Object::GetScriptTime(L, this->m_onHyperlinkLeave, time, count);
    FrameScript_Object::GetScriptTime(L, this->m_onHyperlinkClick, time, count);
    CSimpleFrame::GetScriptTime(L, time, count, recurse);
}

void CSimpleHyperlinkedFrame::OnHyperlinkEnter(const char* link, const char* text) {
    this->RunOnHyperlinkEnterScript(link, text);
}

void CSimpleHyperlinkedFrame::OnHyperlinkLeave(const char* link, const char* text) {
    this->RunOnHyperlinkLeaveScript(link, text);
}

void CSimpleHyperlinkedFrame::OnHyperlinkClick(const char* link, const char* text, const char* btn) {
    this->RunOnHyperlinkClickScript(link, text, btn);
}

CSimpleHyperlinkedFrame::CSimpleHyperlinkedFrame(CSimpleFrame* parent) : CSimpleFrame(parent) {
    this->m_inHyperlinkScript = 0;
}
