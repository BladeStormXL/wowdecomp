#include "game/entities/units/Combat.h"
#include "engine/storm/storm.h"
#include "game/entities/manager/CClientObjCreate.h"

void CCombat::SetAttacking(WOWGUID victim) {
    STORM_ASSERT(victim);

    this->m_attacking = victim;
}

void CCombatClient::SetAttackSent(WOWGUID guid) {
    this->m_attacking = guid;
    this->m_attackSent = 1;
}

void CCombat::SetClientInitData(const CClientObjCreate& init) {
    this->m_attacking = init.attackTarget;
}
