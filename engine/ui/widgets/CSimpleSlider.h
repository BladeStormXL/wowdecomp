#pragma once

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/frames/Types.h"
#include "engine/ui/script/FrameScript_Object.h"

class CMouseEvent;
class CRect;
class CSimpleRegion;
class CSimpleTexture;
class CStatus;
class XMLNode;
struct lua_State;

class CSimpleSlider : public CSimpleFrame {
    public:
    static CDataAllocator s_simpleSliderHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_simpleSliderHeap.BytesPerData());
        return s_simpleSliderHeap.GetData(0, typeid(CSimpleSlider).name(), SLOG_OBJECT);
    }
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static void operator delete(void* ptr);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);

    uint32_t m_changed : 1;
    uint32_t m_rangeSet : 1;
    uint32_t m_valueSet : 1;
    uint32_t m_buttonDown : 1;
    float m_baseValue;
    float m_range;
    float m_value;
    float m_valueStep;
    CSimpleTexture* m_thumbTexture;
    ORIENTATION m_orientation;
    FrameScript_Object::ScriptIx m_onValueChanged;
    FrameScript_Object::ScriptIx m_onMinMaxChanged;

    ~CSimpleSlider() override;
    int32_t GetScriptMetaTable() override;
    FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data) override;
    bool IsA(int32_t type) override;
    bool IsA(const char* typeName) override;
    const char* GetObjectTypeName() override;
    void GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse) override;
    void UnregisterRegion(CSimpleRegion* region) override;
    void OnLayerHide() override;
    void OnLayerUpdate(float elapsedSec) override;
    int32_t OnLayerTrackUpdate(const CMouseEvent& evt) override;
    int32_t OnLayerMouseDown(const CMouseEvent& evt, const char* btn) override;
    int32_t OnLayerMouseUp(const CMouseEvent& evt, const char* btn) override;
    void LoadXML(XMLNode* node, CStatus* status) override;
    void OnFrameSizeChanged(const CRect& rect) override;

    CSimpleSlider(CSimpleFrame* parent);
    void RunOnMinMaxChangedScript();
    void SetMinMaxValues(float min, float max);
    void SetOrientation(ORIENTATION orientation);
    int32_t SetThumbTexture(const char* fileName);
    void SetThumbTexture(CSimpleTexture* texture, uint32_t layer);
    void SetValue(float value);
    void SetValueStep(float step);
    float SnapValueToStep(float value);
};
