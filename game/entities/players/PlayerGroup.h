#pragma once

#include <cstdint>
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/network/Types.h"

class CDataStore;
class CGPartyMemberState;

int32_t Packet_SMSG_GROUP_INVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_CANCEL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_DECLINE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_UNINVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_SET_LEADER(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_DESTROYED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_PARTY_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUP_LIST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_REAL_GROUP_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_HandlePartyMemberStats(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_GROUPACTION_THROTTLED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** The group of the own character: who is in it, how each one fares, who may be called or helped. */
namespace Players {
    extern WOWGUID s_lastUpdateGroup;
    extern WOWGUID s_lastUpdatePVPGroup;
    extern uint32_t s_lastUpdatePVPSequence;
    extern uint32_t s_lastUpdatePVPTime;
    extern uint32_t s_lastUpdateSequence;
    extern uint32_t s_lastUpdateTime;
    void AcceptGroup(uint32_t roles);
    void ClearPartyAssignment(uint8_t assignment, WOWGUID guid);
    void DeclineGroup();
    void LeaveGroup();

    // SMSG_RAID_GROUP_ONLY displays a reason only when its boot time is zero.
    enum RAID_GROUP_ONLY_REASON : int32_t {
        RG_REASON_UI_LOW_LEVEL = 1,
        RG_REASON_UI_RAID_GROUP_ONLY = 2,
        RG_REASON_UI_GROUP_FULL = 3,
        RG_REASON_UI_REQUIREMENTS_UNMATCH = 4,
    };

    bool IsRAFPlayer(WOWGUID guid);

    // What came of helping a referred friend, named after what the client shows.
    enum REFER_A_FRIEND_RESULT : int32_t {
        RAF_RESULT_SUCCESS = 0,
        RAF_RESULT_UI_NOT_REFERRED_BY = 1,
        RAF_RESULT_UI_TARGET_TOO_HIGH = 2,
        RAF_RESULT_UI_INSUFFICIENT_GRANTABLE_LEVELS = 3,
        RAF_RESULT_UI_TOO_FAR = 4,
        RAF_RESULT_UI_DIFFERENT_FACTION = 5,
        RAF_RESULT_UI_NOT_NOW = 6,
        RAF_RESULT_UI_GRANT_LEVEL_MAX = 7,
        RAF_RESULT_UI_NO_TARGET = 8,
        RAF_RESULT_UI_TARGET_NOT_IN_GROUP = 9,
        RAF_RESULT_UI_SUMMON_LEVEL_MAX = 10,
        RAF_RESULT_UI_SUMMON_COOLDOWN = 11,
        RAF_RESULT_UI_INSUFFICIENT_EXPANSION_LEVEL = 12,
        RAF_RESULT_UI_SUMMON_OFFLINE = 13,
    };

    int32_t CanSummonFriend(WOWGUID guid);
    int32_t CanGrantLevel(Player player, WOWGUID guid);
    void SetPartyAssignment(uint8_t assignment, WOWGUID guid);
    void SilencePlayer(WOWGUID guid, bool silence);
    void Uninvite(WOWGUID guid, const char* name);
    void UnSilencePlayer(WOWGUID guid, bool silence);
    void GroupInvite(Player player, const char* name, uint32_t flags);
    void FillPartyMemberState(Player player, CGPartyMemberState* state);
    uint32_t BuildPartyMemberStatsChanges(const CGPartyMemberState* oldState, const CGPartyMemberState* newState);
    void DispatchPartyMemberStatsChanges(const WOWGUID& guid, uint32_t changes, const CGPartyMemberState* oldState, const CGPartyMemberState* newState);
    void UpdatePartyMemberState(Player player);
}
