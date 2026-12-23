#pragma once

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/widgets/CSimpleButton.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/graphics/util/Types.h"
#include "engine/storm/stpl.h"

class CSimpleFontString;
struct lua_State;

class CSimpleHyperlinkedFrame : public CSimpleFrame {
    public:
    uint8_t m_inHyperlinkScript;
    FrameScript_Object::ScriptIx m_onHyperlinkEnter;
    FrameScript_Object::ScriptIx m_onHyperlinkLeave;
    FrameScript_Object::ScriptIx m_onHyperlinkClick;

    ~CSimpleHyperlinkedFrame() override;
    FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data) override;
    void GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse) override;
    virtual void OnHyperlinkEnter(const char* link, const char* text);
    virtual void OnHyperlinkLeave(const char* link, const char* text);
    virtual void OnHyperlinkClick(const char* link, const char* text, const char* btn);

    CSimpleHyperlinkedFrame(CSimpleFrame* parent);
    void RunOnHyperlinkClickScript(const char* link, const char* text, const char* btn);
    void RunOnHyperlinkEnterScript(const char* link, const char* text);
    void RunOnHyperlinkLeaveScript(const char* link, const char* text);
};

class CSimpleHyperlinkButton : public CSimpleButton {
    public:
    static CDataAllocator s_simpleHyperlinkButtonHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_simpleHyperlinkButtonHeap.BytesPerData());
        return s_simpleHyperlinkButtonHeap.GetData(0, typeid(CSimpleHyperlinkButton).name(), SLOG_OBJECT);
    }

    static void operator delete(void* ptr);

    char* m_linkData;
    char* m_linkText;
    TSLink<CSimpleHyperlinkButton> m_hyperlinkLink;

    ~CSimpleHyperlinkButton() override;
    void OnLayerCursorEnter(int32_t motion) override;
    void OnLayerCursorExit(int32_t motion, BOOL releaseMouse) override;
    void OnClick(const char* btn, int32_t down) override;

    CSimpleHyperlinkButton(CSimpleHyperlinkedFrame* parent);
    void SetHyperlink(CSimpleFontString* string, const GXUFONTHYPERLINKINFO* hyperlink);
};
