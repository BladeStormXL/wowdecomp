#ifndef ENGINE_SOURCE_FRAME_CSIMPLESCROLLFRAME_H
#define ENGINE_SOURCE_FRAME_CSIMPLESCROLLFRAME_H

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/math/C2Vector.h"

class CRect;
class CRenderBatch;
class CStatus;
class XMLNode;
struct lua_State;

class CSimpleScrollFrame : public CSimpleFrame {
    public:
    static CDataAllocator s_simpleScrollHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_simpleScrollHeap.BytesPerData());
        return s_simpleScrollHeap.GetData(0, typeid(CSimpleScrollFrame).name(), SLOG_OBJECT);
    }
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static void operator delete(void* ptr);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);

    uint32_t m_scrollChildUpdate;
    CSimpleFrame* m_scrollChild;
    C2Vector m_scrollRange;
    C2Vector m_scrollOffset;
    FrameScript_Object::ScriptIx m_onHorizontalScroll;
    FrameScript_Object::ScriptIx m_onVerticalScroll;
    FrameScript_Object::ScriptIx m_onScrollRangeChanged;

    virtual ~CSimpleScrollFrame();
    virtual int32_t GetScriptMetaTable();
    virtual FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data);
    virtual bool IsA(int32_t type);
    virtual bool IsA(const char* typeName);
    virtual const char* GetObjectTypeName();
    virtual void GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse);
    virtual bool GetBoundsRect(CRect& rect);
    virtual void OnLayerUpdate(float elapsedSec);
    virtual void OnFrameRender(CRenderBatch* batch, uint32_t layer);
    virtual void OnFrameSizeChanged(float w, float h);
    virtual void UnparentFrame(CSimpleFrame* child);
    virtual void LoadXML(XMLNode* node, CStatus* status);

    CSimpleScrollFrame(CSimpleFrame* parent);
    void RunOnHorizontalScrollScript();
    void RunOnScrollRangeChangedScript();
    void RunOnVerticalScrollScript();
    void SetHorizontalScroll(float offset);
    void SetScrollChild(CSimpleFrame* child);
    void SetVerticalScroll(float offset);

    protected:
    static void RenderScrollChild(void* param);
    void UpdateScrollChild();
    void UpdateScrollChildRect(float w, float h);
};

#endif
