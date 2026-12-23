#ifndef ENGINE_SOURCE_FRAME_CSIMPLEANIMGROUP_H
#define ENGINE_SOURCE_FRAME_CSIMPLEANIMGROUP_H

#include <cstddef>
#include <cstdint>
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/animations/CSimpleAnim.h"
#include "engine/math/C2Vector.h"
#include "engine/storm/stpl.h"

class CScriptRegion;
class CStatus;
class XMLNode;

struct SIMPLEANIMNODE : public TSLinkedNode<SIMPLEANIMNODE> {
    CSimpleAnim* m_anim;
};

class CSimpleAnimGroup : public CScriptObject {
    public:
    enum GROUP_FLAGS : int32_t {
        FLAG_NONE = 0,
        SIMPLEANIMGROUP_FLAG_IS_LOADING = 1,
        FLAG_FINISH_REQUESTED = 0x2,
        FLAG_PAUSED = 0x4,
        FLAG_LOOP_INVERSE_PENDING = 0x8,
        FLAG_FINISHED_CALLBACKS = 0x10,
        FLAG_STOPPING = 0x20,
        FLAG_PAUSE_TRANSITION_MASK = 0xC,
        FLAG_STOP_TRANSITION_MASK = 0x28,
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

    TSLink<CSimpleAnimGroup> m_regionLink;
    TSLink<CSimpleAnimGroup> m_playingLink;
    CScriptRegion* m_region;
    TSExplicitList<CSimpleAnim, offsetof(CSimpleAnim, m_link)> m_animations;
    TSGrowableArray<TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >*> m_animLists;
    FrameScript_Object::ScriptIx m_onLoad;
    FrameScript_Object::ScriptIx m_onPlay;
    FrameScript_Object::ScriptIx m_onPause;
    FrameScript_Object::ScriptIx m_onStop;
    FrameScript_Object::ScriptIx m_onFinished;
    FrameScript_Object::ScriptIx m_onUpdate;
    FrameScript_Object::ScriptIx m_onLoop;
    private:
    uint16_t m_flags;

    public:
    uint8_t unused_008A[2];
    int8_t m_loopType;
    int8_t m_loopState;
    uint8_t unused_008E[2];
    int32_t m_currentOrder;
    float m_elapsed;
    float m_duration;
    float m_progress;
    C2Vector m_initialOffset;

    virtual ~CSimpleAnimGroup();
    virtual int32_t GetScriptMetaTable();
    virtual FrameScript_Object::ScriptIx* GetScriptByName(const char* name, FrameScript_Object::ScriptData& data);
    virtual bool IsA(int32_t type);
    virtual CScriptObject* GetScriptObjectParent();
    virtual bool IsA(const char* typeName);
    virtual const char* GetObjectTypeName();

    bool IsPaused() const { // (inferred)
        return (this->m_flags & FLAG_PAUSED) != 0;
    }

    bool IsFinishRequested() const { // (inferred)
        return (this->m_flags & FLAG_FINISH_REQUESTED) != 0;
    }

    CSimpleAnimGroup(CScriptRegion* owner);
    bool AddAnimListNode(TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list, CSimpleAnim* anim);
    void AdvanceLoopState(float elapsedSec, float remaining);
    void ComputeDuration();
    void DoGroupUpdateWork(float elapsedSec);
    TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* FindAnimList(int32_t order);
    void Finish();
    int32_t GetMaxAnimOrder();
    bool HasAnimOfType(int32_t type);
    bool IsDone();
    void LoadXML(XMLNode* node, CStatus* status);
    void LoadXML_Anim(XMLNode* node, CStatus* status, CSimpleAnim* anim);
    void LoadXML_Scripts(XMLNode* node, CStatus* status);
    void NotifyAnimAdded(CSimpleAnim* anim);
    void NotifyAnimRemoved(CSimpleAnim* anim);
    bool NotifyAnimStopped(CSimpleAnim* anim);
    void NotifyOrderChanged(CSimpleAnim* anim, int32_t oldOrder);
    bool OnUpdate(float elapsedSec);
    void Pause();
    bool Play();
    void PostLoadXML(XMLNode* node, CStatus* status);
    void PreLoadXML(XMLNode* node, CStatus* status);
    TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* RegisterAnimList(int32_t order);
    bool RemoveAnimListNode(TSList<SIMPLEANIMNODE, TSGetLink<SIMPLEANIMNODE> >* list, CSimpleAnim* anim);
    void SetInitialOffset(const C2Vector& offset);
    void SortAnimations();
    void Stop(bool requested);

    private:
    void RunOnUpdateScript(float elapsedSec);
};

#endif
