#ifndef WOW_SOURCE_UI_GUILDREGISTRAR_H
#define WOW_SOURCE_UI_GUILDREGISTRAR_H

#include <cstdint>
#include "game/entities/objects/WGUID.h"

struct lua_State;

void GuildRegistrarRegisterScriptFunctions();
void GuildRegistrarUnregisterScriptFunctions();

struct GuildPetitionInfo {
    uint32_t m_index;
    uint32_t m_itemID;
    uint32_t m_displayID;
    uint32_t m_cost;
    uint32_t m_charterType; // CGPetition::STATIC_TYPE
    uint32_t m_requiredSignatures;
};

class CGGuildRegistrar {
    public:
    static WOWGUID m_registrar;
    static void CloseRegistrar();
    static void EnterWorld();
    static GuildPetitionInfo m_petition;
    static void SetRegistrar(WOWGUID registrar, const GuildPetitionInfo* petition);
    static int32_t ValidateAndReportGuildName(const char* name);
    static void BuyGuildCharter(const char* name);
};

#endif
