#ifndef WOW_SOURCE_OBJECT_OBJECTCLIENT_OBJECTEFFECT_H
#define WOW_SOURCE_OBJECT_OBJECTCLIENT_OBJECTEFFECT_H

#include <cstddef>
#include <cstdint>
#include "engine/base/BitArray.h"
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "game/sound/SoundInterface2.h"
#include "game/entities/units/Types.h"

class CGObject_C;
class CObjectEffectDef;
class CObjectEffectManager;
class CObjectEffectGroupDef;
class CObjectEffectPackageDef;
class ObjectEffectModifierRec;

class CObjectEffect : public TSLinkedNode<CObjectEffect> {
    public:
    SI2SoundHandle m_soundKitObject;
    CObjectEffectDef* m_def;
    CObjectEffectManager* m_pManager;
    int32_t m_nRefCount;
    int32_t m_nPlayingRefCount;

    CObjectEffect();
    ~CObjectEffect();
    C3Vector GetWorldPosition();
    void PlayOneShot();
    void TriggerLoopingEffect();
    void UpdateLoopingEffect(CObjectEffectManager* manager);
};

class CObjectEffectRef : public TSLinkedNode<CObjectEffectRef> {
    public:
    CObjectEffect* m_effect;

    CObjectEffectRef();
};

struct OBJ_EFFECT_REF_LOOKUP : public TSHashObject<OBJ_EFFECT_REF_LOOKUP, HASHKEY_NONE> {
    CObjectEffect* m_pObjectEffect;
};

struct OBJ_EFFECT_GROUP_LOOKUP : public TSHashObject<OBJ_EFFECT_GROUP_LOOKUP, HASHKEY_NONE> {
    TSHashTable<OBJ_EFFECT_REF_LOOKUP, HASHKEY_NONE> m_effects;

    ~OBJ_EFFECT_GROUP_LOOKUP();
};

struct OBJ_EFFECT_REF_LIST_LOOKUP : public TSHashObject<OBJ_EFFECT_REF_LIST_LOOKUP, HASHKEY_NONE> {
    TSList<CObjectEffectRef> m_refs;
};

class CObjectEffectManager {
    public:
    int32_t m_packageId;
    CBitArray m_states;
    CGObject_C* m_pOwningObject;
    CObjectEffectPackageDef* m_packageDef;
    TSHashTable<OBJ_EFFECT_GROUP_LOOKUP, HASHKEY_NONE> m_groups;
    TSHashTable<OBJ_EFFECT_REF_LIST_LOOKUP, HASHKEY_NONE> m_refLists;
    TSList<CObjectEffect> m_loopingEffects;
    TSList<CObjectEffect> m_oneShotEffects;

    CObjectEffectManager();
    ~CObjectEffectManager();
    void EnterState(OBJECT_EFFECT_STATE state, int32_t playEnterEffects, int32_t refresh);
    void ExitState(OBJECT_EFFECT_STATE state, int32_t playExitEffects);
    int32_t Init(int32_t packageId, CGObject_C* owner);
    void PlayLoopingEffect(CObjectEffectDef* def, int32_t groupId);
    void PlayOneShotEffect(CObjectEffectDef* def);
    void PropertyChanged(int32_t modifierId);
    void ShutDown();
    void UpdateAllPlayingEffects();
};

struct ObjectEffectAnimState {
    int32_t animID;
    OBJECT_EFFECT_STATE stateID;
    OBJECT_EFFECT_STATE altStateID;  // (inferred)
};

class CObjectEffectModifier {
    public:
    // Names from the s_inputFuncs/s_mapFuncs/s_outputFuncs entries.
    enum INPUT_TYPE : int32_t {
        INPUT_NONE = 0,
        INPUT_SPEED = 1,
        NUM_INPUT_TYPES,
    };

    enum MAP_TYPE : int32_t {
        MAP_NONE = 0,
        MAP_LINEAR = 1,
        NUM_MAP_TYPES,
    };

    enum OUTPUT_TYPE : int32_t {
        OUTPUT_NONE = 0,
        OUTPUT_PITCH = 1,
        NUM_OUTPUT_TYPES,
    };

    // MapLinear params: input min, input max, output min, output max.
    static const int32_t NUM_LINEAR_PARAMS = 4;

    static float (*s_inputFuncs[NUM_INPUT_TYPES])(CObjectEffectManager* manager);
    static float (*s_mapFuncs[NUM_MAP_TYPES])(float input, const float* params);
    static void (*s_outputFuncs[NUM_OUTPUT_TYPES])(CObjectEffect* effect, float value);

    static float InputNone(CObjectEffectManager* manager);
    static float InputSpeed(CObjectEffectManager* manager);
    static float MapLinear(float input, const float* params);
    static float MapNone(float input, const float* params);
    static void OutputNone(CObjectEffect* effect, float value);
    static void OutputPitch(CObjectEffect* effect, float value);

    INPUT_TYPE m_inputType;
    MAP_TYPE m_mapType;
    OUTPUT_TYPE m_outputType;
    float* m_params;
    int32_t m_nNumParams;
    int32_t m_id;

    CObjectEffectModifier();
    ~CObjectEffectModifier();
    void Apply(CObjectEffectManager* manager, CObjectEffect* effect);
    void Init(const ObjectEffectModifierRec* rec);
    void SetParam(int32_t index, float value);
};

class CObjectEffectDefRef : public TSLinkedNode<CObjectEffectDefRef> {
    public:
    CObjectEffectDef* m_effectDef;

    CObjectEffectDefRef();
};

class CObjectEffectGroupDefRef : public TSLinkedNode<CObjectEffectGroupDefRef> {
    public:
    CObjectEffectGroupDef* m_groupDef;

    CObjectEffectGroupDefRef();
};

class CObjectEffectDef : public TSLinkedNode<CObjectEffectDef> {
    public:
    int32_t m_id;
    int32_t m_effectRecType; // OBJECT_EFFECT_REC_TYPE
    int32_t m_effectRecID;
    int32_t m_attachment;
    C3Vector m_offset;
    CObjectEffectModifier* m_pModifier;

    ~CObjectEffectDef();
};

class CObjectEffectGroupDef : public TSLinkedNode<CObjectEffectGroupDef> {
    public:
    int32_t m_id;
    TSList<CObjectEffectDefRef> m_enterEffects;
    TSList<CObjectEffectDefRef> m_loopEffects;
    TSList<CObjectEffectDefRef> m_exitEffects;
    TSList<CObjectEffectDefRef> m_eventEffects;

    ~CObjectEffectGroupDef();
};

struct OBJ_EFFECT_GROUP_DEF_REF_LIST_LOOKUP : public TSHashObject<OBJ_EFFECT_GROUP_DEF_REF_LIST_LOOKUP, HASHKEY_NONE> {
    TSList<CObjectEffectGroupDefRef> m_groupDefRefs;
};

class CObjectEffectPackageDef : public TSLinkedNode<CObjectEffectPackageDef> {
    public:
    int32_t m_id;
    TSHashTable<OBJ_EFFECT_GROUP_DEF_REF_LIST_LOOKUP, HASHKEY_NONE> m_stateGroupRefs;
    TSHashTable<OBJ_EFFECT_GROUP_DEF_REF_LIST_LOOKUP, HASHKEY_NONE> m_eventGroupRefs;

    ~CObjectEffectPackageDef();
};

struct OBJ_EFFECT_DEF_LOOKUP : public TSHashObject<OBJ_EFFECT_DEF_LOOKUP, HASHKEY_NONE> {
    CObjectEffectDef m_objectEffectDef;
};

struct OBJ_EFFECT_GROUP_DEF_LOOKUP : public TSHashObject<OBJ_EFFECT_GROUP_DEF_LOOKUP, HASHKEY_NONE> {
    CObjectEffectGroupDef m_objectEffectGroupDef;
};

struct OBJ_EFFECT_PACKAGE_DEF_LOOKUP : public TSHashObject<OBJ_EFFECT_PACKAGE_DEF_LOOKUP, HASHKEY_NONE> {
    CObjectEffectPackageDef m_objectEffectPackageDef;
};

OBJECT_EFFECT_STATE FindObjectEffectStateFromAnimID(int32_t animId, int32_t alternate);
void InitObjectEffectStateMap();
void ObjectEffectSystem_ShutDown();
void ObjectEffectSystem_Initialize();

#endif
