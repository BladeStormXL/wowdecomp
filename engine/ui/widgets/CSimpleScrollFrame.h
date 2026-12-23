#pragma once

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

    ~CSimpleScrollFrame() override;
    int32_t GetScriptMetaTable() override;
    FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data) override;
    bool IsA(int32_t type) override;
    bool IsA(const char* typeName) override;
    const char* GetObjectTypeName() override;
    void GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse) override;
    bool GetBoundsRect(CRect& rect) override;
    void OnLayerUpdate(float elapsedSec) override;
    void OnFrameRender(CRenderBatch* batch, uint32_t layer) override;
    void OnFrameSizeChanged(float w, float h) override;
    void UnparentFrame(CSimpleFrame* child) override;
    void LoadXML(XMLNode* node, CStatus* status) override;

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
