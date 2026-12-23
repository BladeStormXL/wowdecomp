#ifndef WOW_COMMON_LIGHTNING_H
#define WOW_COMMON_LIGHTNING_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/particles/LightningCoordUpdateData.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/CImVector.h"
#include "game/data/records/SpellChainEffectsRec.h"
#include "engine/services/Types.h"


struct LightningJoint {
    C3Vector m_pos;
    C3Vector m_smoothPos;
    C3Vector m_velocity;
    float m_jumpTimer;
};

class CLightning {
    public:
    enum RUNTIME_FLAGS : int32_t {
        FLAG_NONE = 0,
        FLAG_JOINTS_INITIALIZED = 0x1,
        FLAG_VISIBLE = 0x2,
        FLAG_FLICKER_OFF = 0x4,
        FLAG_INITIAL_PULSE_WRAP = 0x8,
        FLAG_SOURCE_ENDPOINT = 0x10,
        FLAG_DESTINATION_ENDPOINT = 0x20,
        FLAG_RESET_MASK = 0x5,
        FLAG_ENDPOINT_MASK = 0x30,
    };

    static uint32_t DecodeChainEffectsID(uint32_t id);

    private:
    friend class CLightningManager; // (inferred)

    C3Vector mSrcPos;
    C3Vector mDstPos;
    CImVector mColor;
    const SpellChainEffectsRec* mRec;
    TSFixedArray<LightningJoint> mJoints;
    TSFixedArray<C3Vector> mPoints;
    TSFixedArray<C3Vector> mPositions;
    TSFixedArray<C2Vector> mTexCoords;
    TSFixedArray<CImVector> mColors;
    TSFixedArray<uint16_t> mIndices;
    CAaBox mBounds;
    float mTexOffset;
    HTEXTURE mTexture;
    LightningCoordUpdateData mCoordUpdateData;
    uint32_t mFlags;
    float mWaveAngle;
    float mWaveSpin;
    float mWavePhase;
    float mArcAngle;
    float mArcSpin;
    float mFlickerTimer;
    float mPulsePos;
    float mTexRandom;

    CLightning();
    ~CLightning();
    void ApplyPulsingToVertexData(int32_t& start, int32_t& count);
    void ApplyWaveToPosition(C3Vector& position, float t, float length);
    void BuildPoint(C3Vector& point, const C3Vector& base, float t, LightningJoint& joint, float scale);
    void BuildPoints();
    void BuildPointsUsingHierarchy();
    void Init(const SpellChainEffectsRec* chainEffects);
    void PrecomputeBeamValues();
    void RandomizeJoint(LightningJoint& joint, float radius);
    void Reset();
    void UpdateJointCount(float length, float radius);

    public:
    uint32_t GetFlags() const { return this->mFlags; } // (inferred)
    void SetDstPos(const C3Vector& pos);
    void SetSrcPos(const C3Vector& pos);
    void SetTexture(HTEXTURE texture);
    void Render(uint32_t boltId, const C3Vector& cameraPos);
    void Update(float elapsed);
};

class CLightningManager {
    public:
    enum : uint32_t {
        BADBOLT = 0xFFFFFFFF,
    };

    CLightningManager();
    ~CLightningManager();
    uint32_t Add(void (*coordUpdate)(void*, uint32_t, C3Vector*, C3Vector*), void* param, const SpellChainEffectsRec* chainEffects);
    CLightning* GetTempPtr(uint32_t index);
    void Move(uint32_t boltId, C3Vector* src, C3Vector* dst);
    void Remove(uint32_t boltId);
    void Render(const C3Vector& cameraPos);
    void SetBoltVisible(uint32_t index, bool visible);
    void Update(float elapsed);

    private:
    static constexpr uintptr_t NOTUSEDFLAG = 1;

    TSGrowableArray<CLightning*> mLiveBolts;
    TSGrowableArray<uint32_t> mFreeList;

    public:
    void SetCoordUpdate(uint32_t boltId, void (*coordUpdate)(void*, uint32_t, C3Vector*, C3Vector*), void* param); // (inferred)
};

#endif
