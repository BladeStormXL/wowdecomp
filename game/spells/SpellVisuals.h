#ifndef WOW_SOURCE_MAGIC_MAGICCLIENT_SPELLVISUALS_H
#define WOW_SOURCE_MAGIC_MAGICCLIENT_SPELLVISUALS_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/CImVector.h"
#include "game/entities/objects/WGUID.h"
#include "engine/services/Types.h"

struct CVar;
class CEffect;
struct LightningObject;
class SpellChainEffectsRec;
class CGObject_C;
class SpellVisualKitModelAttachRec;
class CM2Model;
struct CMapEntity;
class SpellRec;
class CGUnit_C;

struct Shard : public TSLinkedNode<Shard> {
    public:
    C3Vector position;
    CM2Model* model;
    uint32_t startTime;
    uint8_t started;

    Shard();
    ~Shard();
};

struct BlizzardObject : public TSLinkedNode<BlizzardObject> {
    static int32_t WorldObjectRender(void* param, uint32_t flags, uint64_t param64, uintptr_t param32);

    char modelName[260];
    CMapEntity* entity;
    C3Vector position;
    float radius;
    float shardAccum;
    float shardRate;
    float unused_0128[4];
    TSList<Shard> shards;
    C44Matrix frame;
    BOOL hasFrame;

    BlizzardObject();
    ~BlizzardObject();
    C3Vector GetWorldPosition() const;
    void SetFrameOfReference(const C44Matrix* matrix);
    void Render(BOOL visible);
    void Init(const C3Vector* position, const char* modelName, float radius, float rate);
    bool Update();
};

class EclipseState {
    public:
    CImVector m_color;
    uint32_t m_start;
    uint32_t m_fadeInEnd;
    uint32_t m_holdEnd;
    uint32_t m_end;

    void Update(uint32_t time);
};

struct LightningObject : public TSLinkedNode<LightningObject> {
    // Reconstructed runtime masks; distinct from CLightning and DBC flag words.
    enum LIGHTNING_FLAGS : int32_t {
        FLAG_NONE = 0,
        FLAG_PERSISTENT = 0x1,
        FLAG_FIXED_DESTINATION = 0x2,
        FLAG_RAW_SOURCE_ATTACHMENT_IDS = 0x4,
    };

    struct Bolt {
        uint16_t source;
        uint16_t target;
        uint32_t startTime;
        uint32_t endTime;
        uint32_t lightning;
        int32_t attachment;
    };

    static void CreateFromSpell(CGObject_C* caster, CEffect* effect, uint32_t chainEffectsId, const WOWGUID* targets, uint32_t count, uint32_t spellId, bool persist, bool reverse, LightningObject** lightning, uint32_t maxLightning, const C3Vector* location, int32_t attachment);
    LightningObject();
    ~LightningObject();

    private:
    friend void SpellVisualClearLightning(LightningObject* object);
    friend void SpellVisualsTick();

    static C3Vector GetCasterPosition(CGUnit_C* unit, uint32_t attachment, const C3Vector& offset, int32_t raw);
    static C3Vector GetImpactPosition(CGUnit_C* unit, uint32_t spellId);

    TSGrowableArray<uint64_t> targets;
    TSGrowableArray<Bolt> bolts;
    uint32_t endTime;
    HTEXTURE texture;
    uint32_t spellID;
    uint32_t sourceAttachment;
    C3Vector sourceOffset;
    C3Vector targetOffset;
    uint32_t flags;
    CEffect* effect;
    SpellChainEffectsRec* chainEffects;
    int32_t refCount;

    void Release();
    void InitializeBolts(CGObject_C* caster, const WOWGUID* targets, uint32_t count, bool reverse, int32_t attachment);

    public:
    bool Tick(uint32_t currentTime);
};

void SpellVisualClearLightning(LightningObject* object);

struct MountTransitionObject : public TSLinkedNode<MountTransitionObject> {
    public:
    // Reconstructed lifecycle bits; the raw word retains unknown bits.
    enum TRANSITION_FLAGS : int32_t {
        TRANSITION_NONE = 0,
        TRANSITION_CHARACTER_DATA_READY = 0x1,
        TRANSITION_RISE_FINISHED = 0x2,
        TRANSITION_GROUND_HIT = 0x4,
    };

    WOWGUID m_unitGuid;
    float m_height;
    float m_riseRate;
    float m_riseStart;
    float m_riseEnd;
    C3Vector m_eventPivot;
    C3Vector m_jumpVector;
    float m_jumpStart;
    float m_jumpEnd;
    float m_jumpRate;
    float m_verticalSpeed;
    C3Vector m_position;
    C3Vector m_groundNormal;
    uint32_t m_startTime;
    float m_animRate;
    C3Vector m_attachPivot;
    float m_facing;
    uint32_t m_flags;
    float m_alpha;
    uint32_t m_lastTime;

    int32_t UpdateCharacterData();
    bool Tick();
};

extern CVar* s_spellEffectLevelVar;

void SpellVisualsBlizzardStop(BlizzardObject** object);
BlizzardObject* SpellVisualsBlizzardCreate(const C3Vector* position, float radius, int32_t spellId, int32_t density, float rate);
void SpellVisualsInitialize();
void SpellVisualsInitializeModelAttachLookup();
void SpellVisualsRender();
void SpellVisualsTick();
void SpellVisualsClear();
void SpellVisualsShutdown();
void SpellVisualsShutdownModelAttachLookup();
int32_t SpellVisualsIsMountTransitionFinished(const MountTransitionObject* transition);
float SpellVisualsGetMountTransitionHeight(const MountTransitionObject* transition);
void SpellVisualsGetMountTransitionPosAndNormal(const MountTransitionObject* mountTransObj, C3Vector* position, C3Vector* up, float* facing);
float SpellVisualsGetMountTransitionAlpha(const MountTransitionObject* transition);
void SpellVisualsFlagMountTransitionFinished(MountTransitionObject* mountTransObj);
void SpellVisualsPlayCameraShakeID(int32_t id, const C3Vector* position);
void SpellVisualsBlizzardSetFrameOfReference(BlizzardObject* blizard, const C44Matrix* matrix);
void SpellVisualsComputeMountTransitionJumpVec(const MountTransitionObject* mountTransObj, C3Vector* jump);
uint32_t SpellVisualsGetModelAttachRecCount(uint32_t spellVisualKitRecID);
const SpellVisualKitModelAttachRec* SpellVisualsGetModelAttachRec(uint32_t spellVisualKitRecID, uint32_t index);
MountTransitionObject* SpellVisualsStartMountTransition(CGUnit_C* unit);
void SpellVisualsCancelMountTransition(MountTransitionObject* transition);
void SpellVisualsCreateChainLightning(CGUnit_C* caster, CEffect* effect, uint32_t chainEffectsId, bool persist, bool reverse, uint32_t spellId, const WOWGUID* targets, uint32_t count, LightningObject** lightning, uint32_t maxLightning, const C3Vector* location, int32_t attachment);
void SpellVisualsHandleEclipse(const CImVector& color, float fadeRatio, const SpellRec* spell);

#endif
