#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitCombatRound.h"
#include "game/entities/units/UnitCombat_C.h"
#include "game/entities/units/UnitState.h"
#include "game/network/Types.h"

class CDataStore;
class SpellRec;
class UnitBloodRec;
struct ATTACKROUNDINFO;

BOOL Packet_SMSG_PET_DISMISS_SOUND(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_AI_REACTION(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_PET_ACTION_SOUND(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
extern int32_t g_environmentalDamageVisualKits[ENVIRONMENTAL_DAMAGE_TYPE::NUM_ENVIRONMENTAL_DAMAGE_TYPES];

/** What a unit does in a fight: the rounds it gives and takes, what flies up over it. */
namespace Units {
    extern const ATTACKROUNDINFO s_noAttackRound;
    BOOL IsPlayingUnarmedAnim(Unit unit);
    float GetMeleeChanceToCrit(Unit unit);
    extern const uint32_t s_impactTypes[4];
    float GetMeleeRange(Unit unit, Unit target);

    inline void GetDefenseSkillRank(Unit unit, int32_t& rank, int32_t& bonus) {
        unit.Behaviour().m_getDefenseSkillRank(*unit, rank, bonus);
    }

    inline void GetAttackSkillRank(Unit unit, int32_t hand, int32_t& rank, int32_t& bonus) {
        unit.Behaviour().m_getAttackSkillRank(*unit, hand, rank, bonus);
    }

    inline const CGUnitVirtualItem* GetDefendingItem(Unit unit) {
        return unit.Behaviour().m_getDefendingItem(*unit);
    }

    inline uint32_t GetImpactType(Unit unit) {
        return unit.Behaviour().m_getImpactType(*unit);
    }
    void GetRangedAttackSkillRank(Unit unit, int32_t& rank, int32_t& bonus);
    BOOL IsInMelee(Unit unit);
    BOOL IsInCombat(Unit unit);
    BOOL IsInMeleeRange(Unit unit, Unit target);
    const CGUnitVirtualItem* GetParryingItem(Unit unit, bool offhand);
    int32_t GetUnitSize(Unit unit);
    const CGUnitVirtualItem* GetAttackingWeapon(Unit unit, COMBATHAND hand, bool requireLoadedModel);
    void StopAttack(Unit unit);
    bool DoNotPlayWoundAnim(Unit unit);
    void HandleBloodPool(Unit unit, uint32_t currentTime);
    void HandleEnvironmentDamage(Unit unit, ENVIRONMENTAL_DAMAGE_TYPE type, int32_t damage, int32_t absorbed, int32_t resisted);
    void SetAttacking(Unit unit, WOWGUID guid);
    void OnDeathAnimate(Unit unit);
    void ClearAttackRound(Unit unit);

    /** Its last round as an attacker; one that names nobody when none waits. */
    inline const ATTACKROUNDINFO& AttackRound(Unit unit) {
        return unit.State().m_attackRound ? unit.State().m_attackRound->m_round : s_noAttackRound;
    }
    ATTACKROUNDINFO& MakeAttackRound(Unit unit);
    void ReleaseAttackRoundIfOver(Unit unit);
    void PlayParryAnimation(Unit unit);
    void HandleCombatAnimEvent(Unit unit, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time);
    void PlayRangedItemPull(Unit unit);
    void ShakeCameraOnHit(Unit unit);
    void TriggerDamageFeedback(Unit unit);
    float GetSpellChanceToCrit(Unit unit);
    void PlayWoundAnimKit(Unit unit, int32_t crit);
    UnitBloodRec* GetBloodRecord(Unit unit);
    void AddWorldText(Unit unit, const WOWGUID& source, MISS_REASON reason, const SpellRec* spell, bool periodic);
    void AddWorldHealingText(Unit unit, const WOWGUID& source, int32_t amount, const SpellRec* spell, bool crit, int32_t unused6);
    void AddWorldHonorGainText(Unit unit, int32_t honor, int32_t pvpRank, const char* victimName);
    void PlayCombatSpellMissEffects(Unit unit, uint32_t reason, const WOWGUID& source);
    void OnAttackStop(Unit unit, uint64_t previousTarget, int32_t nowDead);
    void PlayAttackerRound(Unit unit, const ATTACKROUNDINFO& info);
    void PlayVictimRound(Unit unit, const ATTACKROUNDINFO& info);
    void PlayVictimWorldFeedback(Unit unit, const ATTACKROUNDINFO& info);
    void AddWorldDamageText(Unit unit, const WOWGUID& source, int32_t amount, const SpellRec* spell, bool crit, bool periodic, bool spellColor);
    void ShowBloodSpurt(Unit unit, const WOWGUID& attacker, int32_t large);
}
