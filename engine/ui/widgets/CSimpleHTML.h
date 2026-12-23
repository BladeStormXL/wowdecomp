#ifndef ENGINE_SOURCE_FRAME_CSIMPLEHTML_H
#define ENGINE_SOURCE_FRAME_CSIMPLEHTML_H

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/regions/CSimpleFontedFrame.h"
#include "engine/ui/widgets/CSimpleHyperlinkedFrame.h"
#include "engine/ui/frames/Types.h"
#include "engine/storm/stpl.h"

class CLayoutFrame;
class CRect;
class CSimpleRegion;
class CStatus;
class XMLNode;
struct lua_State;

struct CONTENTNODE : public TSLinkedNode<CONTENTNODE> {
    enum CONTENT_TYPE : int32_t {
        TEXT = 0,
        HYPERLINK_TEXT = 1,
        IMAGE = 2,
    };

    CONTENT_TYPE m_type;
    CSimpleRegion* m_region;
};

class CSimpleHTML : public CSimpleHyperlinkedFrame, public CSimpleFontedFrame {
    public:
    static CDataAllocator s_simpleHTMLHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_simpleHTMLHeap.BytesPerData());
        return s_simpleHTMLHeap.GetData(0, typeid(CSimpleHTML).name(), SLOG_OBJECT);
    }
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static void operator delete(void* ptr);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);

    TSList<CONTENTNODE, TSGetLink<CONTENTNODE> > m_content;
    CLayoutFrame* m_layoutAnchor;
    float m_layoutOffset;
    CSimpleFontedFrameFont* m_fonts[NUM_HTML_TEXT_TYPES];
    char* m_hyperlinkFormat;
    TSExplicitList<CSimpleHyperlinkButton, offsetof(CSimpleHyperlinkButton, m_hyperlinkLink)> m_hyperlinks;
    int32_t m_hyperlinksDirty;
    bool m_hyperlinksEnabled;

    virtual ~CSimpleHTML();
    virtual int32_t GetScriptMetaTable();
    virtual bool IsA(int32_t type);
    virtual bool IsA(const char* typeName);
    virtual const char* GetObjectTypeName();
    virtual void OnLayerUpdate(float elapsedSec);
    virtual void LoadXML(XMLNode* node, CStatus* status);
    virtual void OnFrameSizeChanged(const CRect& rect);
    virtual void FontUpdated(CSimpleFontedFrameFont* font, int32_t flags);

    CSimpleHTML(CSimpleFrame* parent);
    void RefreshHyperlinks();
    void SetHyperlinkFormat(const char* format);
    bool SetText(const char* text, CStatus* status);

    protected:
    void AddText(const char* text, HTML_TEXT_TYPE type, uint32_t justify);
    void ClearContent();
    void ParseBODY(XMLNode* node, CStatus* status);
    void ParseIMG(XMLNode* node, CStatus* status);
    void ParseP(XMLNode* node, HTML_TEXT_TYPE type, CStatus* status);
};

#endif
