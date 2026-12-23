#pragma once

#include <cstddef>
#include <cstdint>
#include "game/entities/objects/Object_C.h"

struct lua_State;

class CGBankInfo {
    public:
    static void SetBanker(const WOWGUID& banker);
    static void EnterWorld();
    static void LeaveWorld();
    static WOWGUID m_banker;
};

void BankRegisterScriptFunctions();
void BankUnregisterScriptFunctions();
