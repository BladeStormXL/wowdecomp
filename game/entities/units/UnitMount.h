#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitState.h"
#include "game/network/Types.h"

class CDataStore;
class CEffect;
class CM2Model;
class CreatureSoundDataRec;
struct MountTransitionObject;

/**
 * What a unit keeps of its mount. A unit has no such box on foot: it has one while the server gives it a mount display,
 * while the model of a mount is still there, while a mount appears under it by the visual of a spell, and while an aura
 * gives it another way to sit.
 */
struct UnitMount {
    CM2Model* m_model = nullptr; // the unit holds one reference; its own model hangs on it
    int32_t m_displayId = 0;
    const MountTransitionObject* m_transitionObject = nullptr; // the mount that appears, while it does
    uint32_t m_transitionSpellId = 0;                          // the spell whose cast ends that
    int32_t m_footprintTextureId = 0;
    float m_footprintLength = 0.0f;
    float m_footprintWidth = 0.0f;
    int32_t m_animBehaviorId = ANIM_MOUNT; // how the rider sits

    bool OnFoot() const {
        return !this->m_model && !this->m_displayId && !this->m_transitionObject && !this->m_transitionSpellId && this->m_animBehaviorId == ANIM_MOUNT;
    }
};

BOOL Packet_SMSG_MOUNTSPECIAL_ANIM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_DISMOUNT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** What a unit rides: the model of the mount, getting on it, what it plays, getting off. */
namespace Units {
    // What is read of the mount of a unit that has none.
    extern const UnitMount s_noMount;
    extern int32_t s_dismountSoundKitId;
    void MountAnimEndCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);
    BOOL IsMounted(Unit unit);
    void RemoveMountModel(Unit unit);
    void StartMountTransition(Unit unit, const MountTransitionObject* transition, CEffect* effect);
    void StopMountTransition(Unit unit);
    bool MountedCombatAllowed(Unit unit);
    uint32_t GetCurrentMountAnimId(Unit unit);
    void Dismount(Unit unit);
    bool CanCurrentFormMount(Unit unit);

    /** What the unit keeps of its mount; that of a unit on foot while it has none. Not to be kept across a call that may put it on foot. */
    inline const UnitMount& Mount(Unit unit) {
        return unit.State().m_mount ? *unit.State().m_mount : s_noMount;
    }
    UnitMount& MakeMount(Unit unit);
    void ReleaseMountIfOnFoot(Unit unit);
    void SetMountDisplayId(Unit unit, int32_t displayId);
    void SetMountAnimBehaviorId(Unit unit, int32_t animId);
    void SetMountTransitionSpellId(Unit unit, uint32_t spellId);
    void CancelShapeshiftForMount(Unit unit);
    bool CanAutoDismount(Unit unit);
    void CreateUnitMount(Unit unit, BOOL force, int32_t updateCollisionBox);
    void CompleteMountTransition(Unit unit);
    void MountTransitionSetCharacterTransform(Unit unit, float elapsed);
    void UpdateMountTransitionModel(Unit unit);
    void OnMountDisplayChanged(Unit unit, int32_t displayId);
    void DestroyUnitMount(Unit unit, int32_t doNotUpdateAnim);
    void SetMountModel(Unit unit, CM2Model* model);
    void MountAnimEndHandler(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time);
    const CreatureSoundDataRec* GetMountSoundDataRec(Unit unit);
}
