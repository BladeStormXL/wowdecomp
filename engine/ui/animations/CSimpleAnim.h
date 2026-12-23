#ifndef ENGINE_SOURCE_FRAME_CSIMPLEANIM_H
#define ENGINE_SOURCE_FRAME_CSIMPLEANIM_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/frames/Types.h"
#include "engine/storm/stpl.h"

class C2Vector;
class CScriptRegion;
class CSimpleAnimGroup;
class CStatus;
class XMLNode;

// 12213 RTTI: CSimpleAnimSCurveSmoother : CSimpleAnimSmoother, whose vtable has
// two pure slots that the S-curve smoother overrides.
class CSimpleAnimSmoother {
    public:
    virtual void SetWeights(float in, float out) = 0;
    virtual float GetSmoothProgress(float progress) = 0;
};

class CSimpleAnimSCurveSmoother : public CSimpleAnimSmoother {
    public:
    float m_in;
    float m_out;

    void SetWeights(float in, float out) override;
    float GetSmoothProgress(float progress) override;

    CSimpleAnimSCurveSmoother();
};

class CSimpleAnim : public CScriptObject {
    public:
    // Reconstructed play selector; storage remains the original raw byte.
    enum ANIM_PLAY_STATE : int32_t {
        STATE_STOPPED = 0,
        STATE_PLAYING = 1,
        STATE_PAUSED = 2,
    };

    private:
    static int32_t s_metatable;

    public:
    static int32_t s_objectType;
    static const char* const s_objectTypeName;

    static int32_t GetObjectType();
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static void RegisterScriptMethods(lua_State* L);

    // Same XML load marker bit as CSimpleAnimGroup: set by LoadXML, toggled off by PostLoadXML.
    enum ANIM_FLAGS : uint8_t {
        SIMPLEANIM_FLAG_IS_LOADING = 1,
    };

    TSLink<CSimpleAnim> m_link;
    CSimpleAnimGroup* m_group;
    uint8_t unused_002C;
    uint8_t unused_002D[3];
    int8_t m_order;
    protected:
    uint8_t m_flags; // ANIM_FLAGS

    public:
    uint8_t unused_0032[2];
    uint8_t m_playState;
    int8_t m_loopState;
    uint8_t unused_0036[2];
    uint32_t unused_0038;
    FrameScript_Object::ScriptIx m_onLoad;
    FrameScript_Object::ScriptIx m_onPlay;
    FrameScript_Object::ScriptIx m_onPause;
    FrameScript_Object::ScriptIx m_onStop;
    FrameScript_Object::ScriptIx m_onFinished;
    FrameScript_Object::ScriptIx m_onUpdate;
    float m_startDelay;
    float m_endDelay;
    float m_duration;
    float m_maxFramerate;
    float m_frameInterval;
    float m_frameElapsed;
    float m_elapsed;
    float m_progressWithDelay;
    float m_progress;
    float m_smoothProgress;
    CSimpleAnimSCurveSmoother* m_smoother;

    virtual ~CSimpleAnim();
    virtual int32_t GetScriptMetaTable();
    virtual FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data);
    virtual bool IsA(int32_t type);
    virtual CScriptObject* GetScriptObjectParent();
    virtual bool IsA(const char* typeName);
    virtual const char* GetObjectTypeName();
    virtual void LoadXML(XMLNode* node, CStatus* status);
    virtual void PostLoadXML(XMLNode* node, CStatus* status);
    virtual void GetScriptTime(lua_State* L, double* time, uint32_t* calls);
    virtual void Apply(float progress);
    virtual void ApplyInverse(float progress);

    void BeginLoad() { // (inferred)
        this->m_flags |= SIMPLEANIM_FLAG_IS_LOADING;
    }

    CSimpleAnim(CSimpleAnimGroup* group);
    bool ChangeParent(CSimpleAnimGroup* group);
    CScriptRegion* GetRegionParent();
    bool GetSmoothing(float& in, float& out);
    bool IsDelaying();
    void LoadXML_Scripts(XMLNode* node, CStatus* status);
    bool OnUpdate(float elapsedSec, float& consumed);
    void Pause();
    bool Play();
    void SetDuration(float duration, bool notify);
    void SetEndDelay(float delay, bool notify);
    void SetMaxFramerate(float framerate);
    void SetOrder(int32_t order, bool notify, bool wrap);
    void SetSmoothing(float in, float out);
    void SetSmoothProgress(float progress);
    void SetStartDelay(float delay, bool notify);
    void Stop(bool requested);
    float UpdateProgress(float elapsedSec);

    protected:
    void RunOnLoadScript() { // (inferred)
        STORM_ASSERT(!(m_flags & SIMPLEANIM_FLAG_IS_LOADING));
        if (this->m_onLoad.m_luaRef) {
            this->RunScript(this->m_onLoad, 0, nullptr);
        }
    }

    private:
    void RunOnUpdateScript(float elapsedSec);
};

void ReadOrigin(lua_State* L, int32_t index, FRAMEPOINT& point, C2Vector& offset);

#endif
