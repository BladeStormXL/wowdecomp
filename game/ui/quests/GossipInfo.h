#ifndef WOW_SOURCE_UI_GOSSIPINFO_H
#define WOW_SOURCE_UI_GOSSIPINFO_H

#include <cstdint>
#include "game/network/Types.h"
#include "game/entities/objects/WGUID.h"

struct lua_State;

struct GossipOption {
    char* m_text;
    char* m_boxText;
    int32_t m_index;
    uint8_t m_coded;
    uint32_t m_boxMoney;
    int32_t m_type;
};

struct GossipQuestInfo {
    uint32_t m_questID;
    int32_t m_level;
    uint32_t m_flags;
    uint32_t m_repeatable;
    uint32_t m_icon; // QUEST_LIST_TYPE
    char m_title[512];
};

// Gossip option and quest slots (FrameXML NUMGOSSIPBUTTONS).
static const uint32_t NUMGOSSIPBUTTONS = 32;

class CGGossipInfo {
    public:
    static int32_t GetNumAvailableQuests();
    static GossipQuestInfo* GetAvailableQuest(int32_t index);
    static int32_t GetNumActiveQuests();
    static GossipQuestInfo* GetActiveQuest(int32_t index);
    static void SelectGossipOption(int32_t index, const char* code, int32_t confirmed);
    static void SelectGossipAvailableQuest(int32_t index);
    static void SelectGossipActiveQuest(int32_t index);
    static GossipQuestInfo m_gossipQuests[NUMGOSSIPBUTTONS];
    static int32_t s_textPending;
    static void ClearOptions();
    static void SetGossipText(int32_t textId);
    static uint32_t s_gossipID;
    static void SetGossip(const WOWGUID& guid);
    static GossipOption s_options[NUMGOSSIPBUTTONS];
    static char s_gossipText[2048];
    static void InitializeGame();
    static void ShutdownGame();
    static void LeaveWorld();
    static WOWGUID s_gossip;
    static uint32_t s_gossipOptionsCount;
};

void GossipInfoRegisterScriptFunctions();
void GossipInfoUnregisterScriptFunctions();

class CDataStore;

int32_t Packet_SMSG_GOSSIP_MESSAGE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GOSSIP_COMPLETE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GOSSIP_POI(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

#endif
