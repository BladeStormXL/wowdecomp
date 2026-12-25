#pragma once

#include "engine/storm/storm.h"
#include <typeinfo>
#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/animations/CSimpleAnim.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/models/M2Light.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/CImVector.h"
#include "engine/services/Types.h"

class CM2Lighting;
class CM2Model;
class CM2Scene;
class CRenderBatch;
class CStatus;
class XMLNode;

class CSimpleModel : public CSimpleFrame {
    public:
    enum : uint32_t {
        MODEL_FOGGED = 0x1,
    };

    static CDataAllocator s_simpleModelHeap;
    static void* Alloc(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_simpleModelHeap.BytesPerData());
        return s_simpleModelHeap.GetData(0, typeid(CSimpleModel).name(), SLOG_OBJECT);
    }
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static void operator delete(void* ptr);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static int32_t GetObjectType();
    static void LightingCallback(CM2Model* model, CM2Lighting* lighting, void* arg);
    static void ModelLoaded(CM2Model* model, void* arg);
    static void RegisterScriptMethods(lua_State* L);
    static void RenderModel(void* arg);
    static int32_t SetLightHelper(lua_State* L, int32_t index, CM2Light* light);

    CM2Scene* m_scene;
    CM2Model* m_model;
    HCAMERA m_camera;
    uint32_t m_pendingCameraIndex;
    uint32_t m_pendingCameraId;
    CM2Light m_light;
    C3Vector m_position;
    float m_facing;
    float m_modelScale;
    uint32_t m_flags;
    CImVector m_fogColor;
    float m_fogNear;
    float m_fogFar;
    CAaBox m_bounds;
    FrameScript_Object::ScriptIx m_onUpdateModel;
    FrameScript_Object::ScriptIx m_onAnimFinished;

    ~CSimpleModel() override;
    int32_t GetScriptMetaTable() override;
    FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data) override;
    bool IsA(int32_t type) override;
    bool IsA(const char* typeName) override;
    const char* GetObjectTypeName() override;
    void GetScriptTime(lua_State* L, double* time, uint32_t* count, int32_t recurse) override;
    void OnLayerUpdate(float elapsedSec) override;
    void OnFrameRender(CRenderBatch* batch, uint32_t layer) override;
    void UpdateAlpha() override;
    virtual void SetModel(const char* fileName);
    virtual void SetModel(CM2Model* model);
    virtual BOOL IsDrawable();
    virtual void SetGlow(float glow);
    virtual void UpdateModel();
    virtual void OnModelLoaded(CM2Model* model);
    /// Shows the model from one of the cameras of its file, in the order of the file.
    virtual void SetCameraByIndex(uint32_t index);
    void LoadXML(XMLNode* node, CStatus* status) override;
    float GetWidth() override;
    float GetHeight() override;

    CSimpleModel(CSimpleFrame* parent);
    int32_t AdvanceTime();
    CM2Scene* GetScene();
    void ReplaceTexture(uint32_t materialID, const char* textureName);
    void SetCamera(HCAMERA camera);
    void SetPosition(const C3Vector& position);
    void SetCameraByID(uint32_t id);
    void SetLight(const CM2Light& light);
    void SetSequence(uint32_t index);
    int32_t SetSequenceTime(uint32_t index, int32_t timeOffset);
};
