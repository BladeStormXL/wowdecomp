#ifndef ENGINE_SOURCE_FRAME_CSIMPLEMESSAGESCROLLFRAME_H
#define ENGINE_SOURCE_FRAME_CSIMPLEMESSAGESCROLLFRAME_H

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/memory/CDataAllocator.h"
#include "engine/base/RefCount.h"
#include "engine/ui/regions/CSimpleFontedFrame.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/widgets/CSimpleHyperlinkedFrame.h"
#include "engine/ui/frames/CSimpleRender.h"
#include "engine/ui/frames/Types.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/storm/stpl.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CRect.h"

class CStatus;
class XMLNode;
struct lua_State;

class CSimpleFontStringRecord : public CSimpleFontString, public TRefCnt {
    public:
    static void operator delete(void* ptr);

    virtual ~CSimpleFontStringRecord();

    CSimpleFontStringRecord(CSimpleFrame* frame, uint32_t drawLayer, bool show);
};

class CSimpleMessageScrollFrameLine {
    public:
    char* string;
    CImVector color;
    BOOL isVisible;
    float timeLeft;
    float fadeLeft;
    int32_t typeID;
    int32_t accessID;
    int32_t extraData;

    CSimpleMessageScrollFrameLine();
    ~CSimpleMessageScrollFrameLine();
};

class CSimpleMessageScrollFrameDisplayNode : public TRefCnt {
    public:
    CSimpleFontStringRecord* string;
    CSimpleMessageScrollFrameLine* line;

    virtual ~CSimpleMessageScrollFrameDisplayNode();

    CSimpleMessageScrollFrameDisplayNode();
    CSimpleMessageScrollFrameDisplayNode(const CSimpleMessageScrollFrameDisplayNode& source);
};

class CSimpleMessageScrollFrame : public CSimpleHyperlinkedFrame, public CSimpleFontedFrame {
    public:
    static CDataAllocator s_simpleMessageScrollHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_simpleMessageScrollHeap.BytesPerData());
        return s_simpleMessageScrollHeap.GetData(0, typeid(CSimpleMessageScrollFrame).name(), SLOG_OBJECT);
    }
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static void operator delete(void* ptr);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);

    int32_t m_numMessages;
    int32_t m_maxMessages;
    int32_t m_currentLine;
    int32_t m_currentScroll;
    int32_t m_numDisplayed;
    int32_t m_atTop;
    int32_t m_atBottom;
    int32_t m_textMaxSize;
    CSimpleFontedFrameFont* m_font;
    int32_t m_fading;
    float m_timeVisible;
    float m_fadeDuration;
    CRect m_messageFrameArea;
    CRect m_messageFrameInset;
    TSGrowableArray<CSimpleMessageScrollFrameLine> m_lines;
    TSGrowableArray<CSimpleMessageScrollFrameDisplayNode> m_displayNodes;
    TSExplicitList<CSimpleHyperlinkButton, offsetof(CSimpleHyperlinkButton, m_hyperlinkLink)> m_hyperlinks;
    int32_t m_hyperlinksDirty;
    FrameScript_Object::ScriptIx m_onMessageScrollChanged;
    SimpleMessageFrameInsertMode m_insertMode;
    bool m_hyperlinksEnabled;

    virtual ~CSimpleMessageScrollFrame();
    virtual int32_t GetScriptMetaTable();
    virtual FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data);
    virtual bool IsA(int32_t type);
    virtual bool IsA(const char* typeName);
    virtual const char* GetObjectTypeName();
    virtual void GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse);
    virtual void OnLayerShow();
    virtual void OnLayerUpdate(float elapsedSec);
    virtual void OnScreenSizeChanged();
    virtual void LoadXML(XMLNode* node, CStatus* status);
    virtual void OnFrameSizeChanged(const CRect& rect);
    virtual void FontUpdated(CSimpleFontedFrameFont* font, int32_t flags);

    CSimpleMessageScrollFrame(CSimpleFrame* parent, int32_t maxLines);
    void AddMessage(const char* text, const CImVector& color, int32_t typeID, int32_t addToTop, int32_t accessID, int32_t extraData);
    void Clear();
    int32_t GetCurrentScroll();
    CSimpleMessageScrollFrameLine* GetMessageInfoByAccessID(uint32_t index, int32_t accessID);
    int32_t GetNumMessages(int32_t accessID);
    void PageDown();
    void PageUp();
    void RefreshHyperlinks();
    void RemoveLinesByAccessID(int32_t accessID);
    int32_t ScrollDown();
    void ScrollToBottom();
    void ScrollToTop();
    int32_t ScrollUp();
    void SetFadeDuration(float duration);
    void SetInsertMode(SimpleMessageFrameInsertMode mode);
    void SetMaxLines(int32_t maxLines);
    void SetScrollOffset(int32_t offset);
    void SetTimeVisible(float seconds);
    void UpdateColorByID(int32_t typeID, const CImVector& color);
    void UpdateRect();

    protected:
    void RefreshMessages();
    void ScrollMessages(int32_t scroll);
    void UpdateNode(CSimpleMessageScrollFrameDisplayNode* node, CSimpleMessageScrollFrameLine* line, int32_t resetTimers);
};

#endif
