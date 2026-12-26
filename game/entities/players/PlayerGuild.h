#pragma once

#include <cstdint>
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/network/Types.h"

class CDataStore;

void PlayerNameGuildCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
int32_t Packet_SMSG_GUILD_INVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GUILD_DECLINE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GUILD_INFO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GUILD_EVENT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GUILD_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_MSG_SAVE_GUILD_EMBLEM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_MSG_TABARDVENDOR_ACTIVATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** The guild of a player: joined and left, what happens in it, its emblem on the tabard. */
namespace Players {
    void TurnOffGuildTabardPurchase(Player player);
    void AcceptGuild();
    void DeclineGuild();
    void TurnOnGuildTabardPurchase(Player player);
    void SaveTabard(Player player, int32_t emblemStyle, int32_t emblemColor, int32_t borderStyle, int32_t borderColor, int32_t background, WOWGUID npc);
    bool CanSaveTabardNow();
    bool OnGuildChanged(Player player, int32_t guildIdChanged);
    const char* GetPlayerGuildNameText(Player player);
    bool LoadGuildTextures(Player player, int32_t displayId);
    void TabardDrawCallback(int32_t guildID, const WOWGUID& guid, void* param, bool success);
    extern uint8_t s_tabardSavePending;
}
