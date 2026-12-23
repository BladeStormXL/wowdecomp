#ifndef WOW_SOURCE_GLUE_CSIMPLEMODELFFX_H
#define WOW_SOURCE_GLUE_CSIMPLEMODELFFX_H

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/widgets/CSimpleModel.h"
#include "engine/models/M2Light.h"

class CM2Model;
class CRenderBatch;
class CSimpleModelFFX;
class CStatus;
class XMLNode;

class CM2LightArray {
    public:
    uint32_t m_lightCount;
    CM2Light m_lights [4];
    uint8_t m_hasCustomLight;
    uint8_t m_useFrameFog; // GenericLightingCallback applies the model frame fog (name inferred)
    uint8_t unused_01B6;
    uint8_t unused_01B7;
    CSimpleModelFFX* m_modelFrame;
    uint8_t m_ignoreGhostLighting; // GenericLightingCallback skips the ghost light (name inferred)
    uint8_t unused_01BD;
    uint8_t unused_01BE;
    uint8_t unused_01BF;

    CM2LightArray();
};

class CSimpleModelFFX : public CSimpleModel {
    public:
    CM2LightArray m_lightArray1 [2];
    CM2LightArray m_lightArray2 [2];
    CM2LightArray m_lightArray3 [2];
    float m_glow;

    static CDataAllocator s_simpleModelFFXHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_simpleModelFFXHeap.BytesPerData());
        return s_simpleModelFFXHeap.GetData(0, typeid(CSimpleModelFFX).name(), SLOG_OBJECT);
    }
    static int32_t s_metatable;

    static void operator delete(void* ptr);
    static CSimpleFrame* Create(CSimpleFrame* parent);
    static void CreateScriptMetaTable();
    static void RegisterScriptMethods(lua_State* L);
    static void Render(void* arg);

    using CSimpleModel::SetModel;

    virtual ~CSimpleModelFFX();
    virtual int32_t GetScriptMetaTable();
    virtual void OnLayerShow();
    virtual void OnFrameRender(CRenderBatch* batch, uint32_t layer);
    virtual void SetModel(CM2Model* model);
    virtual void SetGlow(float glow);
    virtual void LoadXML(XMLNode* node, CStatus* status);

    CSimpleModelFFX(CSimpleFrame* parent);
};

#endif
