#ifndef ENGINE_SOURCE_FRAME_CSIMPLEMESSAGEFRAME_H
#define ENGINE_SOURCE_FRAME_CSIMPLEMESSAGEFRAME_H

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/base/RefCount.h"
#include "engine/ui/regions/CSimpleFontedFrame.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/frames/Types.h"
#include "engine/storm/stpl.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CRect.h"

class CSimpleFontString;
class CStatus;
class XMLNode;

struct MessageData {
    char* text;
    CImVector color;
};

class CSimpleMessageFrameLineNode : public TRefCnt {
    public:
    CImVector color;
    CSimpleFontString* string;
    float timeLeft;
    float fadeLeft;
    bool isVisible;

    virtual ~CSimpleMessageFrameLineNode();

    CSimpleMessageFrameLineNode();
};

class CSimpleMessageFrameLine {
    public:
    float offsetX;
    float offsetY;
    CSimpleMessageFrameLineNode* stringNode;

    CSimpleMessageFrameLine();
    CSimpleMessageFrameLine(const CSimpleMessageFrameLine& source);
    ~CSimpleMessageFrameLine();
};

class CSimpleMessageFrame : public CSimpleFrame, public CSimpleFontedFrame {
    public:
    static CDataAllocator s_simpleMessageHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_simpleMessageHeap.BytesPerData());
        return s_simpleMessageHeap.GetData(0, typeid(CSimpleMessageFrame).name(), SLOG_OBJECT);
    }
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static void operator delete(void* ptr);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);

    uint32_t m_rows;
    uint32_t m_numVisible;
    CRect m_messageFrameArea;
    CRect m_messageFrameInset;
    int32_t m_textMaxSize;
    CSimpleFontedFrameFont* m_font;
    int32_t m_fading;
    float m_timeVisible;
    float m_fadeDuration;
    SimpleMessageFrameInsertMode m_insertMode;
    TSGrowableArray<MessageData> m_pendingMessages;
    TSGrowableArray<CSimpleMessageFrameLine> m_lines;

    virtual ~CSimpleMessageFrame();
    virtual int32_t GetScriptMetaTable();
    virtual bool IsA(int32_t type);
    virtual bool IsA(const char* typeName);
    virtual const char* GetObjectTypeName();
    virtual void OnLayerUpdate(float elapsedSec);
    virtual void LoadXML(XMLNode* node, CStatus* status);
    virtual void OnFrameSizeChanged(const CRect& rect);
    virtual void AddMessage(const char* text, const CImVector& color);
    virtual void FontUpdated(CSimpleFontedFrameFont* font, int32_t flags);

    CSimpleMessageFrame(CSimpleFrame* parent);
    void Clear();
    void ClearPending();
    void SetFadeDuration(float duration);
    void SetInsertMode(SimpleMessageFrameInsertMode mode);
    void SetTimeVisible(float seconds);
    void UpdateRect();

    protected:
    void AddPendingMessage(const char* text, const CImVector& color);
    void HideLineNode(CSimpleMessageFrameLineNode* node);
    void ScrollMessages(uint32_t start);
    void ShowLineNode(CSimpleMessageFrameLineNode* node, float timeVisible, float fadeDuration);
};

#endif
