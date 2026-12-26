#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/entities/units/Unit.h"

class CM2Model;
class M2BoneSequenceInfo;

struct AnimSlot {
    uint32_t m_animId;
    uint32_t m_variation;
    uint32_t m_time;
    float m_speed;
    uint32_t unknown_0010;
    uint32_t unknown_0014;
    uint32_t unknown_0018;
    uint32_t unknown_001C;
};

/** The animations of the key bones of a unit: what starts on them, what ends, what they tell on their way. */
namespace Units {
    void AnimEndCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);
    void AnimEventCallback(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param);
    void SetAnimEventPosition(Unit unit, const C3Vector* position);
    uint32_t GetCurrentTorsoAnimId(Unit unit);
    uint32_t GetCurrentBaseAnimId(Unit unit);
    void GetCurrentAnimationInfo(Unit unit, M2BoneSequenceInfo* mount, M2BoneSequenceInfo* base, M2BoneSequenceInfo* torso, BOOL keepFinished);
    float GetTorsoAnimProgress(Unit unit);
    void SetKeyBoneSequenceSpeed(Unit unit, CM2Model* model, uint32_t boneId, float speed, BOOL force);
    void SetKeyBoneSequence(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId, uint32_t variation, uint32_t time, float speed, int32_t blend, int32_t primary, BOOL force);
    BOOL UnsetKeyBoneSequence(Unit unit, CM2Model* model, uint32_t boneId, BOOL blend, BOOL primary, BOOL force);
    void SetBoneSequenceTimeRecursive(Unit unit, CM2Model* model, uint32_t boneId, uint32_t time, BOOL force);
    void UpdateBoneSequenceFlags(Unit unit, CM2Model* model, BOOL freeze, BOOL force);
    void ResetKeyBoneSequences(Unit unit);
    int32_t ApplyAttachmentAnimOverride(Unit unit, const M2BoneSequenceInfo* mount, const M2BoneSequenceInfo* base, const M2BoneSequenceInfo* torso, BOOL hasTorso, M2BoneSequenceInfo* mountOut, M2BoneSequenceInfo* baseOut, M2BoneSequenceInfo* torsoOut, int32_t* keepBase, int32_t* keepTorso);
    void ProcessAnimationEvent(Unit unit, M2BoneSequenceInfo* slot, uint32_t currentAnim, int32_t torso, uint32_t previousAnim, int32_t blend, BOOL keepVariation);
    BOOL ShouldSplitTorsoAnimation(Unit unit, uint32_t animId, uint32_t currentAnim);
    void OnKeyBoneAnimEnd(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId);
    void HandleAnimEvent(Unit unit, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time);
    void AnimEndHandler(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time);
    void OnBaseAnimEnd(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId);
}
