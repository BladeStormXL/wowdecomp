#ifndef WOW_SOURCE_OBJECT_COMBAT_H
#define WOW_SOURCE_OBJECT_COMBAT_H

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/WGUID.h"

struct CClientObjCreate;

#pragma pack(push, 4)
class CCombat {
    public:
    WOWGUID m_attacking;

    void SetAttacking(WOWGUID guid);
    void SetClientInitData(const CClientObjCreate& init);
};

class CCombatClient : public CCombat {
    public:
    uint32_t m_attackSent;

    void SetAttackSent(WOWGUID guid);
};
#pragma pack(pop)

#endif
