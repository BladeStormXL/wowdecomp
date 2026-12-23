#ifndef ENGINE_SOURCE_FRAME_CSIMPLESLIDER_H
#define ENGINE_SOURCE_FRAME_CSIMPLESLIDER_H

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

    virtual ~CSimpleSlider();
    virtual int32_t GetScriptMetaTable();
    virtual FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data);
    virtual bool IsA(int32_t type);
    virtual bool IsA(const char* typeName);
    virtual const char* GetObjectTypeName();
    virtual void GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse);
    virtual void UnregisterRegion(CSimpleRegion* region);
    virtual void OnLayerHide();
    virtual void OnLayerUpdate(float elapsedSec);
    virtual int32_t OnLayerTrackUpdate(const CMouseEvent& evt);
    virtual int32_t OnLayerMouseDown(const CMouseEvent& evt, const char* btn);
    virtual int32_t OnLayerMouseUp(const CMouseEvent& evt, const char* btn);
    virtual void LoadXML(XMLNode* node, CStatus* status);
    virtual void OnFrameSizeChanged(const CRect& rect);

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

#endif
