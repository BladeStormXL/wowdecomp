#include "game/entities/players/PlayerGroup.h"
#include <cstdint>
#include <cstring>
#include <ctime>
#include <iterator>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/math/C3Vector.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/names/NameCache.h"
#include "game/data/records/FactionTemplateRec.h"
#include "game/data/records/VehicleRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/Spell_C.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/chat/CGAutoCompleteName.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/framework/Types.h"
#include "game/ui/group/LFGInfo.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/pvp/BattlefieldInfo.h"
#include "game/ui/social/FriendList.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/tooltips/Tooltip.h"

uint32_t Players::s_lastUpdatePVPSequence;

WOWGUID Players::s_lastUpdatePVPGroup;

uint32_t Players::s_lastUpdatePVPTime;

uint32_t Players::s_lastUpdateSequence;

WOWGUID Players::s_lastUpdateGroup;

uint32_t Players::s_lastUpdateTime;

void Players::GroupInvite(Player player, const char* name, uint32_t flags) {
    CGTutorial::FlagTutorial(TUTORIAL::TUTORIAL_GROUPING);

    if (!SStrCmpUTF8I(name, Units::GetUnitName(player, nullptr, 1), STORM_MAX_STR)) {
        CGGameUI::DisplayError(ERR_INVITE_SELF);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GROUP_INVITE));
    msg.PutString(name);
    msg.Put(flags);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::Uninvite(WOWGUID guid, const char* name) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GROUP_UNINVITE_GUID));
    msg.Put(guid.m_guid);
    msg.PutString(name);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::AcceptGroup(uint32_t roles) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GROUP_ACCEPT));
    msg.Put(roles);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::DeclineGroup() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GROUP_DECLINE));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::LeaveGroup() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GROUP_DISBAND));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::SilencePlayer(WOWGUID guid, bool silence) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PARTY_SILENCE));
    msg.Put(guid.m_guid);
    msg.Put(static_cast<uint8_t>(silence));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::UnSilencePlayer(WOWGUID guid, bool silence) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PARTY_UNSILENCE));
    msg.Put(guid.m_guid);
    msg.Put(static_cast<uint8_t>(silence));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::SetPartyAssignment(uint8_t assignment, WOWGUID guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_PARTY_ASSIGNMENT));
    msg.Put(assignment);
    msg.Put(static_cast<uint8_t>(1));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::ClearPartyAssignment(uint8_t assignment, WOWGUID guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_PARTY_ASSIGNMENT));
    msg.Put(assignment);
    msg.Put(static_cast<uint8_t>(0));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t Players::CanGrantLevel(Player player, WOWGUID guid) {
    if (!guid) {
        return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_NO_TARGET;
    }

    Player target = Player::Find(guid);

    if (!target) {
        return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_TOO_FAR;
    }

    if (!Players::IsRAFPlayer(guid)) {
        return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_NOT_REFERRED_BY;
    }

    FactionTemplateRec* faction = g_factionTemplateDB.GetRecord(player.Fields().unitFieldFactiontemplate);
    FactionTemplateRec* targetFaction = g_factionTemplateDB.GetRecord(target.Fields().unitFieldFactiontemplate);

    if (faction && targetFaction && faction->m_factionGroup != targetFaction->m_factionGroup) {
        return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_DIFFERENT_FACTION;
    }

    if (target.Fields().unitFieldLevel >= 60) {
        return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_GRANT_LEVEL_MAX;
    }

    if (player.Fields().unitFieldLevel <= target.Fields().unitFieldLevel) {
        return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_TARGET_TOO_HIGH;
    }

    if (!Units::CanAssist(player, target, false)) {
        return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_NOT_NOW;
    }

    return player.PlayerData().m_grantableLevels == 0 ? Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_INSUFFICIENT_GRANTABLE_LEVELS : Players::REFER_A_FRIEND_RESULT::RAF_RESULT_SUCCESS;
}

int32_t Packet_SMSG_GROUP_CANCEL(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char name[48];
    msg->GetString(name, sizeof(name));
    CGGameUI::CancelPartyInvite();
    return 1;
}

int32_t Packet_SMSG_GROUP_DECLINE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char name[48];
    msg->GetString(name, sizeof(name));
    CGGameUI::DisplayError(ERR_DECLINE_GROUP_S, name);
    return 1;
}

int32_t Packet_SMSG_GROUP_UNINVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGPartyInfo::RemoveAll(1);
    CGGameUI::DisplayError(ERR_UNINVITE_YOU);
    CGLookingForGroup::ClearPartyInfo();
    FrameScript_SignalEvent(SCRIPT_EVENT_CANCEL_SUMMON, nullptr);
    return 1;
}

int32_t Packet_SMSG_GROUP_DESTROYED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    if (CGPartyInfo::GetNumPartyMembers()) {
        CGGameUI::DisplayError(ERR_GROUP_DISBANDED);
    }

    CGPartyInfo::RemoveAll(1);
    CGLookingForGroup::ClearPartyInfo();
    FrameScript_SignalEvent(SCRIPT_EVENT_CANCEL_SUMMON, nullptr);
    return 1;
}

int32_t Packet_SMSG_GROUPACTION_THROTTLED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGGameUI::DisplayError(ERR_GROUP_ACTION_THROTTLED);
    return 1;
}

int32_t Packet_SMSG_GROUP_INVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t canAccept = 0;
    msg->Get(canAccept);
    char name[48];
    msg->GetString(name, sizeof(name));
    uint32_t dungeonType = 0;
    msg->Get(dungeonType);
    uint8_t count = 0;
    TSGrowableArray<uint32_t> dungeons;
    msg->Get(count);
    count = msg->clampCount(count, 1);
    dungeons.SetCount(count);

    for (uint32_t i = 0; i < count; i++) {
        msg->Get(dungeons[i]);
    }

    uint32_t unk = 0;
    msg->Get(unk);

    if (canAccept) {
        SignalEvent_EVENT_PARTY_INVITE_REQUEST(name);
        CGGameUI::DisplayError(ERR_INVITED_TO_GROUP_SS, name, name);
    } else {
        CGGameUI::DisplayError(ERR_INVITED_ALREADY_IN_GROUP_SS, name, name);
    }

    return 1;
}

int32_t Packet_SMSG_PARTY_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t operation;
    char name[48];
    uint32_t result;
    int32_t value;
    msg->Get(operation);
    msg->GetString(name, sizeof(name));
    msg->Get(result);
    msg->Get(reinterpret_cast<uint32_t&>(value));
    char duration[256];

    if (result == PARTY_COMMAND_RESULT::PARTY_RESULT_SUCCESS) {
        if (!operation) {
            if (name[0]) {
                CGGameUI::DisplayError(ERR_INVITE_PLAYER_S, name);
            }
        } else if (operation == 2) {
            CGPartyInfo::RemoveAll(1);
            CGGameUI::DisplayError(ERR_LEFT_GROUP_YOU);
            CGLookingForGroup::ClearPartyInfo();
            FrameScript_SignalEvent(SCRIPT_EVENT_CANCEL_SUMMON, nullptr);
        }

        return 1;
    }

    switch (result) {
        case PARTY_COMMAND_RESULT::PARTY_RESULT_BAD_PLAYER_NAME: {
            CGGameUI::DisplayError(ERR_BAD_PLAYER_NAME_S, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_TARGET_NOT_IN_GROUP: {
            CGGameUI::DisplayError(ERR_TARGET_NOT_IN_GROUP_S, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_TARGET_NOT_IN_INSTANCE: {
            CGGameUI::DisplayError(ERR_TARGET_NOT_IN_INSTANCE_S, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_GROUP_FULL: {
            CGGameUI::DisplayError(ERR_GROUP_FULL);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_ALREADY_IN_GROUP: {
            CGGameUI::DisplayError(ERR_ALREADY_IN_GROUP_S, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_NOT_IN_GROUP: {
            CGGameUI::DisplayError(ERR_NOT_IN_GROUP);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_NOT_LEADER: {
            CGGameUI::DisplayError(ERR_NOT_LEADER);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_PLAYER_WRONG_FACTION: {
            CGGameUI::DisplayError(ERR_PLAYER_WRONG_FACTION);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_IGNORING_YOU: {
            CGGameUI::DisplayError(ERR_IGNORING_YOU_S, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_PENDING: {
            CGGameUI::DisplayError(ERR_LFG_PENDING);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_INVITE_RESTRICTED: {
            CGGameUI::DisplayError(ERR_INVITE_RESTRICTED);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_SWAP_FAILED_OR_INVITE_IN_COMBAT: {
            if (operation == 4) {
                CGGameUI::DisplayError(ERR_GROUP_SWAP_FAILED);
                FrameScript_SignalEvent(SCRIPT_EVENT_RAID_ROSTER_UPDATE, nullptr);
            } else {
                CGGameUI::DisplayError(ERR_INVITE_IN_COMBAT);
            }

            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_INVITE_UNKNOWN_REALM: {
            CGGameUI::DisplayError(ERR_INVITE_UNKNOWN_REALM);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_INVITE_NO_PARTY_SERVER: {
            CGGameUI::DisplayError(ERR_INVITE_NO_PARTY_SERVER);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_INVITE_PARTY_BUSY: {
            CGGameUI::DisplayError(ERR_INVITE_PARTY_BUSY);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_TARGET_AMBIGUOUS: {
            CGGameUI::DisplayError(ERR_PARTY_TARGET_AMBIGUOUS);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_INVITE_RAID_LOCKED: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_INVITE_RAID_LOCKED, name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_LIMIT: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_LIMIT);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_COOLDOWN: {
            if (value < 0) {
                value = 1;
            }

            CGTooltip::GetDurationString(duration, sizeof(duration), 1000 * value, "INT_SPELL_DURATION", nullptr, 1, 0);
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_COOLDOWN_S, duration);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_IN_PROGRESS: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_IN_PROGRESS);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_TOO_FEW_PLAYERS: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_TOO_FEW_PLAYERS);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_NOT_ELIGIBLE: {
            if (value < 0) {
                value = 1;
            }

            CGTooltip::GetDurationString(duration, sizeof(duration), 1000 * value, "INT_SPELL_DURATION", nullptr, 1, 0);
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_NOT_ELIGIBLE_S, duration);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_RAID_DISALLOWED_BY_LEVEL: {
            CGGameUI::DisplayError(ERR_RAID_DISALLOWED_BY_LEVEL);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_IN_COMBAT: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_IN_COMBAT);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_VOTE_KICK_REASON_NEEDED: {
            FrameScript_SignalEvent(SCRIPT_EVENT_VOTE_KICK_REASON_NEEDED, "%s", name);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_DUNGEON_COMPLETE: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_DUNGEON_COMPLETE);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_BOOT_LOOT_ROLLS: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_BOOT_LOOT_ROLLS);
            break;
        }

        case PARTY_COMMAND_RESULT::PARTY_RESULT_LFG_TELEPORT_IN_COMBAT: {
            CGGameUI::DisplayError(ERR_PARTY_LFG_TELEPORT_IN_COMBAT);
            break;
        }
    }

    return 1;
}

int32_t Packet_SMSG_REAL_GROUP_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t flags;
    uint32_t count;
    WOWGUID leader;
    msg->Get(flags);
    msg->Get(count);
    msg->Get(leader.m_guid);

    if (flags & GROUP_TYPE_FLAG_RAID) {
        if (count) {
            CGRaidInfo::UpdateRealStats(count + 1, leader);
        } else {
            CGRaidInfo::UpdateRealStats(0, leader);
        }
    } else {
        if (CGRaidInfo::m_realNumMembers) {
            CGRaidInfo::UpdateRealStats(0, leader);
        }

        CGPartyInfo::UpdateRealStats(count, leader);
    }

    Script_SendUniqueSignal(SCRIPT_EVENT_PARTY_MEMBERS_CHANGED);
    return 1;
}

int32_t Packet_SMSG_GROUP_SET_LEADER(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char name[48];
    msg->GetString(name, sizeof(name));

    if (SStrCmpUTF8I(ClientServices::GetCharacterName(), name, STORM_MAX_STR)) {
        if (CGPartyInfo::m_lfgRestricted) {
            CGGameUI::DisplayError(ERR_NEW_GUIDE_S, name);
        } else {
            CGGameUI::DisplayError(ERR_NEW_LEADER_S, name);
        }
    } else {
        if (CGPartyInfo::m_lfgRestricted) {
            CGGameUI::DisplayError(ERR_NEW_GUIDE_YOU);
        } else {
            CGGameUI::DisplayError(ERR_NEW_LEADER_YOU);
        }
    }

    return 1;
}

bool Players::IsRAFPlayer(WOWGUID guid) {
    Player player = Player::Find(guid);

    if (player) {
        return (player.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_REFER_A_FRIEND) != 0;
    }

    CGPartyMemberState* stats = CGPartyInfo::GetRemoteStats(guid);

    if (!stats) {
        stats = CGRaidInfo::GetRemoteStats(guid);
    }

    if (stats && (stats->m_flags & CGPartyMemberState::MEMBER_FLAG_REFER_A_FRIEND)) {
        return true;
    }

    if (FriendList::s_friendList) {
        FriendInfo* info = FriendList::s_friendList->GetFriend(guid);

        if (info) {
            return (info->m_flags >> 3) & 1;
        }
    }

    return false;
}

int32_t Players::CanSummonFriend(WOWGUID guid) {
    if (!guid) {
        return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_NO_TARGET;
    }

    if (!Players::IsRAFPlayer(guid)) {
        return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_NOT_REFERRED_BY;
    }

    if (!CGPartyInfo::IsMember(guid) && !IsGuidInMyRaid(guid)) {
        return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_TARGET_NOT_IN_GROUP;
    }

    Player player = Player::Find(guid);

    if (player) {
        if (static_cast<int32_t>(player.Fields().unitFieldLevel) > 60) {
            return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_SUMMON_LEVEL_MAX;
        }
    } else {
        CGPartyMemberState* stats = CGPartyInfo::GetRemoteStats(guid);

        if (!stats) {
            stats = CGRaidInfo::GetRemoteStats(guid);

            if (!stats) {
                return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_TARGET_NOT_IN_GROUP;
            }
        }

        if (!(stats->m_flags & CGPartyMemberState::MEMBER_FLAG_CONNECTED)) {
            return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_SUMMON_OFFLINE;
        }

        if (stats->m_level > 60) {
            return Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_SUMMON_LEVEL_MAX;
        }
    }

    return Spell_C_GetSpellCooldown(CGSpellBook::m_summonFriendSpell, 0, nullptr, nullptr, nullptr) ? Players::REFER_A_FRIEND_RESULT::RAF_RESULT_UI_SUMMON_COOLDOWN : Players::REFER_A_FRIEND_RESULT::RAF_RESULT_SUCCESS;
}

int32_t Packet_SMSG_GROUP_LIST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t groupType;
    msg->Get(groupType);
    bool isRaid = (groupType & GROUP_TYPE_FLAG_RAID) != 0;
    uint8_t isBattleground = groupType & GROUP_TYPE_FLAG_BATTLEGROUND;
    uint8_t subgroup;
    msg->Get(subgroup);
    uint8_t assignments;
    msg->Get(assignments);
    uint8_t roles;
    msg->Get(roles);
    uint8_t lfgFlags = 0;
    uint32_t lfgSlot = 0;

    if (groupType & GROUP_TYPE_FLAG_LFG) {
        msg->Get(lfgFlags);
        msg->Get(lfgSlot);
    }

    WOWGUID group;
    msg->Get(group.m_guid);
    uint32_t sequence;
    msg->Get(sequence);

    if (group && sequence) {
        if (groupType & GROUP_TYPE_FLAG_BATTLEGROUND) {
            if (Players::s_lastUpdatePVPGroup == group && Players::s_lastUpdatePVPTime && Players::s_lastUpdatePVPSequence >= sequence && static_cast<int32_t>(static_cast<uint32_t>(::time(nullptr)) - Players::s_lastUpdatePVPTime - 60) < 0) {
                msg->m_read = msg->m_size;
                return 1;
            }

            Players::s_lastUpdatePVPGroup = group;
            Players::s_lastUpdatePVPSequence = sequence;
            Players::s_lastUpdatePVPTime = static_cast<uint32_t>(::time(nullptr));
        } else {
            if (Players::s_lastUpdateGroup == group && Players::s_lastUpdateTime && Players::s_lastUpdateSequence >= sequence && static_cast<int32_t>(static_cast<uint32_t>(::time(nullptr)) - Players::s_lastUpdateTime - 60) < 0) {
                msg->m_read = msg->m_size;
                return 1;
            }

            Players::s_lastUpdateGroup = group;
            Players::s_lastUpdateSequence = sequence;
            Players::s_lastUpdateTime = static_cast<uint32_t>(::time(nullptr));
        }
    }

    // A member takes at least 13 bytes of the packet.
    uint32_t memberCount = msg->clampCount(msg->read<uint32_t>(), 13);
    // The raid arrays keep one place for the player: members past them are read and left out of the raid.
    const uint32_t maxOthers = CGRaidInfo::MAX_RAID_MEMBERS - 1;
    WOWGUID oldMembers[CGPartyInfo::MAX_PARTY_MEMBERS] = {};
    WOWGUID partyGuids[CGPartyInfo::MAX_PARTY_MEMBERS] = {};
    BOOL wasInGroup = 0;
    WOWGUID raidGuids[CGRaidInfo::MAX_RAID_MEMBERS] = {};
    uint32_t dungeonDifficulty = CGGameUI::GetCurrentDungeonDifficulty();
    uint32_t raidDifficulty = CGGameUI::GetCurrentRaidDifficulty();
    uint8_t oldRoles = CGPartyInfo::m_playerRole;
    uint32_t oldCount = 0;
    WOWGUID oldLeader = CGPartyInfo::m_leader;
    CGPartyMemberState oldStates[CGPartyInfo::MAX_PARTY_MEMBERS];
    PartyReadyCheckInfo oldReadyChecks[CGPartyInfo::MAX_PARTY_MEMBERS];

    for (uint32_t i = 0; i < CGPartyInfo::MAX_PARTY_MEMBERS; i++) {
        oldMembers[i] = CGGameUI::GetPartyMember(i);

        if (!oldMembers[i]) {
            continue;
        }

        const CGPartyMemberState* state = CGPartyInfo::GetMemberState(i);
        memcpy(&oldStates[i], state, sizeof(CGPartyMemberState));
        CGPartyInfo::GetReadyCheckInfo(&oldReadyChecks[i], i);
        oldCount++;
        wasInGroup = 1;
    }

    CGPartyInfo::RemoveAll(0);

    if (CGRaidInfo::m_numMembers) {
        wasInGroup = 1;
    }

    uint32_t partyCount = 0;
    int32_t joined = 0;
    uint32_t subgroups[CGRaidInfo::MAX_RAID_MEMBERS] = {};
    uint8_t raidFlags[CGRaidInfo::MAX_RAID_MEMBERS] = {};
    uint32_t raidRoles[CGRaidInfo::MAX_RAID_MEMBERS] = {};
    uint8_t online[41] = {};
    char name[48];
    name[0] = '\0';

    for (uint32_t j = 0; j < memberCount; j++) {
        msg->GetString(name, sizeof(name));
        WOWGUID guid;
        msg->Get(guid.m_guid);
        uint8_t memberOnline;
        msg->Get(memberOnline);

        if (j < maxOthers) {
            online[j] = memberOnline;
        }

        uint8_t memberSubgroup;
        msg->Get(memberSubgroup);
        uint8_t memberFlags;
        msg->Get(memberFlags);
        uint8_t memberRoles;
        msg->Get(memberRoles);

        if (guid == ClntObjMgrGetActivePlayer()) {
            continue;
        }

        if (j < maxOthers) {
            subgroups[j] = memberSubgroup;
            raidGuids[j] = guid;
            raidFlags[j] = memberFlags;
            raidRoles[j] = memberRoles;
        }

        if (memberSubgroup != subgroup || partyCount >= CGPartyInfo::MAX_PARTY_MEMBERS) {
            continue;
        }

        partyGuids[partyCount] = guid;
        uint32_t i = CGPartyInfo::MAX_PARTY_MEMBERS;

        if (wasInGroup) {
            for (i = 0; i < CGPartyInfo::MAX_PARTY_MEMBERS; i++) {
                if (oldMembers[i] == guid) {
                    break;
                }
            }

            if (!isRaid && i == CGPartyInfo::MAX_PARTY_MEMBERS) {
                CGGameUI::DisplayError(ERR_JOINED_GROUP_S, name);
                joined = 1;
            }
        } else {
            joined = 1;
        }

        STORM_ASSERT_FATAL(guid != ClntObjMgrGetActivePlayer());

        const CGPartyMemberState* state = nullptr;
        const PartyReadyCheckInfo* readyCheck = nullptr;

        if (i < CGPartyInfo::MAX_PARTY_MEMBERS) {
            state = &oldStates[i];
            readyCheck = &oldReadyChecks[i];
        }

        CGPartyInfo::AddMember(guid, memberOnline != 0, state, memberFlags, memberRoles, readyCheck);
        partyCount++;
    }

    WOWGUID leader;
    msg->Get(leader.m_guid);

    if (!isBattleground) {
        if (isRaid) {
            bool converted = CGPartyInfo::m_realNumMembers && !CGRaidInfo::m_realNumMembers;
            CGRaidInfo::UpdateRealStats(memberCount ? memberCount + 1 : 0, leader);

            if (converted && CGRaidInfo::m_realNumMembers) {
                Script_SendUniqueSignal(SCRIPT_EVENT_PARTY_CONVERTED_TO_RAID);
            }
        } else {
            CGRaidInfo::UpdateRealStats(0, leader);
        }

        CGPartyInfo::UpdateRealStats(partyCount, leader);
    }

    CGPartyInfo::SetLeader(leader);
    CGPartyInfo::SetLfgSlot(lfgSlot);
    CGPartyInfo::SetLfgRestricted((groupType & GROUP_TYPE_FLAG_LFG_RESTRICTED) != 0);
    CGGameUI::UpdateThreatWarningFromCVar();
    Script_SendUniqueSignal(SCRIPT_EVENT_PARTY_MEMBERS_CHANGED);

    if (joined) {
        SI2::PlaySoundKit("igPlayerInviteAccept", nullptr, nullptr, nullptr);

        if (!wasInGroup && leader == ClntObjMgrGetActivePlayer() && name[0]) {
            CGGameUI::DisplayError(ERR_JOINED_GROUP_S, name);
        }
    }

    if (!isRaid) {
        for (uint32_t j = 0; j < CGPartyInfo::MAX_PARTY_MEMBERS; j++) {
            WOWGUID old = oldMembers[j];

            if (!old) {
                continue;
            }

            uint32_t k = 0;
            uint32_t searched = memberCount < std::size(partyGuids) ? memberCount : static_cast<uint32_t>(std::size(partyGuids));

            while (k < searched && partyGuids[k] != old) {
                k++;
            }

            if (k != searched) {
                continue;
            }

            WOWGUID none = WOWGUID();
            NameCache* oldName = g_nameDBCache.GetRecord(old.m_guid, none, nullptr, nullptr, false);

            if (oldName) {
                CGGameUI::DisplayError(ERR_LEFT_GROUP_S, oldName->m_name);
            }

            Unit unit = Unit::Find(old);

            if (unit) {
                const WOWGUID& petGuid = unit.Fields().unitFieldCharm.m_guid ? unit.Fields().unitFieldCharm : unit.Fields().unitFieldSummon;

                if (petGuid && !ClntObjMgrObjectPtr(petGuid, TYPE_UNIT, __FILE__, __LINE__)) {
                    CGGameUI::ClearTarget(petGuid, 1);
                }
            } else {
                CGGameUI::ClearTarget(old, 1);
            }
        }
    }

    if (memberCount) {
        uint8_t lootMethod;
        msg->Get(lootMethod);
        WOWGUID lootMaster;
        msg->Get(lootMaster.m_guid);
        uint8_t lootThreshold;
        msg->Get(lootThreshold);
        uint8_t partyDungeonDifficulty;
        msg->Get(partyDungeonDifficulty);
        uint8_t partyRaidDifficulty;
        msg->Get(partyRaidDifficulty);
        uint8_t dynamicDifficulty;
        msg->Get(dynamicDifficulty);
        CGPartyInfo::m_playerAssignments = assignments;
        CGPartyInfo::m_playerRole = roles;
        CGPartyInfo::m_playerLFGFlags = lfgFlags;
        CGPartyInfo::SetLootMethod(static_cast<LOOT_METHOD>(lootMethod), lootMaster, lootThreshold, wasInGroup == 0);
        CGPartyInfo::m_dungeonDifficulty = partyDungeonDifficulty;
        CGPartyInfo::m_raidDifficulty = partyRaidDifficulty;
        CGPartyInfo::m_dynamicDifficulty = dynamicDifficulty;
    } else {
        CGPartyInfo::ResetLootMethod();
    }

    bool wasRaid = CGRaidInfo::m_numMembers != 0;

    if (isRaid) {
        if (memberCount > maxOthers) {
            memberCount = maxOthers;
        }

        raidGuids[memberCount] = ClntObjMgrGetActivePlayer();
        subgroups[memberCount] = subgroup;
        raidFlags[memberCount] = assignments;
        raidRoles[memberCount] = roles;
        online[memberCount] = 1;
        memberCount++;
        CGRaidInfo::UpdateRoster(raidGuids, subgroups, raidFlags, raidRoles, online, memberCount, isBattleground);
    } else {
        if (CGRaidInfo::m_numMembers || !CGPartyInfo::GetNumPartyMembers()) {
            CGRaidInfo::ClearRoster();
        }

        if (!wasInGroup && memberCount) {
            CDataStore target;
            target.Put(static_cast<uint32_t>(MSG_RAID_TARGET_UPDATE));
            target.Put(static_cast<uint8_t>(255));
            target.Finalize();
            ClientServices::Send2(&target);
        }
    }

    if (wasRaid != (CGRaidInfo::m_numMembers != 0) && ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__)) {
        CDataStore query;
        query.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_STATUS_MULTIPLE_QUERY));
        query.Finalize();
        ClientServices::Send2(&query);
    }

    if ((!wasInGroup && joined) || (!wasRaid && isRaid)) {
        CGLookingForGroup::JoiningParty();
    }

    CGGameUI::CheckInstanceDifficultyMessages(dungeonDifficulty, raidDifficulty);

    if (oldRoles != CGPartyInfo::m_playerRole) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_ROLES_ASSIGNED, nullptr);
    }

    CGActionBar::UpdateUsable();
    int32_t lost = static_cast<int32_t>(oldCount - partyCount);
    CGRaidInfo::RosterUpdateRefreshReadyCheck(lost > 0 ? lost : 0, oldLeader);
    return 1;
}

uint32_t Players::BuildPartyMemberStatsChanges(const CGPartyMemberState* oldState, const CGPartyMemberState* newState) {
    uint32_t changes = newState->m_flags != oldState->m_flags ? CGPartyMemberState::GROUP_UPDATE_FLAG_STATUS : 0;

    if (newState->m_health != oldState->m_health) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_HP;
    }

    if (newState->m_maxHealth != oldState->m_maxHealth) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_HP;
    }

    if (newState->m_powerType != oldState->m_powerType) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_POWER_TYPE;
    }

    if (newState->m_power != oldState->m_power) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_POWER;
    }

    if (newState->m_maxPower != oldState->m_maxPower) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_POWER;
    }

    if (newState->m_level != oldState->m_level) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_LEVEL;
    }

    if (newState->m_zoneID != oldState->m_zoneID) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_ZONE;
    }

    if (newState->m_posX != oldState->m_posX || newState->m_posY != oldState->m_posY) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_POSITION;
    }

    for (uint32_t i = 0; i < MAX_PARTY_MEMBER_AURAS; i++) {
        if (newState->m_auras[i] != oldState->m_auras[i] || newState->m_auraFlags[i] != oldState->m_auraFlags[i]) {
            changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_AURAS;
            break;
        }
    }

    if (newState->m_pet.m_guid != oldState->m_pet.m_guid) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_GUID;
    }

    if (SStrCmp(newState->m_pet.m_name, oldState->m_pet.m_name, STORM_MAX_STR)) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_NAME;
    }

    if (newState->m_pet.m_displayId != oldState->m_pet.m_displayId) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MODEL_ID;
    }

    if (newState->m_pet.m_health != oldState->m_pet.m_health) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_HP;
    }

    if (newState->m_pet.m_maxHealth != oldState->m_pet.m_maxHealth) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_HP;
    }

    if (newState->m_pet.m_powerType != oldState->m_pet.m_powerType) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_POWER_TYPE;
    }

    if (newState->m_pet.m_power != oldState->m_pet.m_power) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_POWER;
    }

    if (newState->m_pet.m_maxPower != oldState->m_pet.m_maxPower) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_POWER;
    }

    for (uint32_t i = 0; i < MAX_PARTY_MEMBER_AURAS; i++) {
        if (newState->m_pet.m_auras[i] != oldState->m_pet.m_auras[i] || newState->m_pet.m_auraFlags[i] != oldState->m_pet.m_auraFlags[i]) {
            changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_PET_AURAS;
            break;
        }
    }

    if (newState->m_vehicleSeatId != oldState->m_vehicleSeatId) {
        changes |= CGPartyMemberState::GROUP_UPDATE_FLAG_VEHICLE_SEAT;
    }

    return changes;
}

void Players::DispatchPartyMemberStatsChanges(const WOWGUID& guid, uint32_t changes, const CGPartyMemberState* oldState, const CGPartyMemberState* newState) {
    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_STATUS) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_HEALTH);
        Script_SendUnitSignal(guid, newState->m_powerType + SCRIPT_EVENT_UNIT_MANA);
        changes &= ~(CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_HP | CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_POWER);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_LEVEL) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_LEVEL);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_HP) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_HEALTH);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_HP) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_MAXHEALTH);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_POWER_TYPE) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_DISPLAYPOWER);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_POWER) {
        Script_SendUnitSignal(guid, newState->m_powerType + SCRIPT_EVENT_UNIT_MANA);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_POWER) {
        Script_SendUnitSignal(guid, newState->m_powerType + SCRIPT_EVENT_UNIT_MAXMANA);
    }

    if ((newState->m_flags ^ oldState->m_flags) & CGPartyMemberState::MEMBER_FLAG_PVP_MASK) {
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_FACTION);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_AURAS) {
        Script_SendUniqueSignal(guid, SCRIPT_EVENT_UNIT_AURA);
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_GUID) {
        Unit oldPet = Unit::Find(oldState->m_pet.m_guid);

        if (oldPet) {
            Units::UpdateScriptRegistration(oldPet);
        }

        Unit newPet = Unit::Find(newState->m_pet.m_guid);

        if (newPet) {
            Units::UpdateScriptRegistration(newPet);
        }

        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_PET);
    }

    if (newState->m_pet.m_guid) {
        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_NAME) {
            CGGameUI::UnitNameUpdate(newState->m_pet.m_guid);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MODEL_ID) {
            CGGameUI::UnitModelUpdate(newState->m_pet.m_guid, UI_MODEL_UPDATE_ALL);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_HP) {
            Script_SendUnitSignal(newState->m_pet.m_guid, SCRIPT_EVENT_UNIT_HEALTH);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_HP) {
            Script_SendUnitSignal(newState->m_pet.m_guid, SCRIPT_EVENT_UNIT_MAXHEALTH);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_POWER_TYPE) {
            Script_SendUnitSignal(newState->m_pet.m_guid, SCRIPT_EVENT_UNIT_DISPLAYPOWER);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_POWER) {
            Script_SendUnitSignal(newState->m_pet.m_guid, newState->m_pet.m_powerType + SCRIPT_EVENT_UNIT_MANA);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_POWER) {
            Script_SendUnitSignal(newState->m_pet.m_guid, newState->m_pet.m_powerType + SCRIPT_EVENT_UNIT_MAXMANA);
        }

        if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_AURAS) {
            Script_SendUniqueSignal(newState->m_pet.m_guid, SCRIPT_EVENT_UNIT_AURA);
        }
    }

    if (changes & CGPartyMemberState::GROUP_UPDATE_FLAG_VEHICLE_SEAT) {
        VehicleSeatRec* seat = g_vehicleSeatDB.GetRecord(newState->m_vehicleSeatId);

        if (seat) {
            CVehiclePassenger_C::SendTransitionUIEvents(guid, nullptr, seat, 0, 3);
        } else {
            CVehiclePassenger_C::SendTransitionUIEvents(guid, nullptr, nullptr, 3, 0);
        }
    }
}

int32_t Packet_HandlePartyMemberStats(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t arena = 0;

    if (msgId == SMSG_PARTY_MEMBER_STATS_FULL) {
        msg->Get(arena);
    }

    SmartGUID guid;
    *msg >> guid;

    if (arena) {
        CGBattlefieldInfo::AddArenaOpponent(guid);
    }

    CGPartyMemberState* state = CGPartyMemberStateRepository::GetState(guid);
    CGPartyMemberState oldState;

    if (state) {
        memcpy(&oldState, state, sizeof(CGPartyMemberState));
    } else {
        memset(&oldState, 0, sizeof(CGPartyMemberState));
    }

    CGPartyMemberState newState;

    if (msgId == SMSG_PARTY_MEMBER_STATS_FULL) {
        memset(&newState, 0, sizeof(CGPartyMemberState));
    } else {
        memcpy(&newState, &oldState, sizeof(CGPartyMemberState));
    }

    uint32_t mask;
    msg->Get(mask);

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_STATUS) {
        msg->Get(newState.m_flags);
        WOWGUID member = guid;

        if (newState.m_flags & CGPartyMemberState::MEMBER_FLAG_CONNECTED) {
            CGAutoCompleteName::AddFlags(member, AUTOCOMPLETE_FLAG_ONLINE, 0, nullptr);
        } else {
            CGAutoCompleteName::RemoveFlags(member, AUTOCOMPLETE_FLAG_ONLINE);
        }
    }

    if (!(mask & CGPartyMemberState::GROUP_UPDATE_FLAG_UNKNOWN_31)) {
        newState.m_flags &= ~CGPartyMemberState::MEMBER_FLAG_UNKNOWN_5;
    } else {
        newState.m_flags |= CGPartyMemberState::MEMBER_FLAG_UNKNOWN_5;
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_HP) {
        msg->Get(newState.m_health);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_HP) {
        msg->Get(newState.m_maxHealth);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_POWER_TYPE) {
        msg->Get(newState.m_powerType);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_CUR_POWER) {
        msg->Get(newState.m_power);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_MAX_POWER) {
        msg->Get(newState.m_maxPower);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_LEVEL) {
        msg->Get(newState.m_level);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_ZONE) {
        msg->Get(newState.m_zoneID);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_POSITION) {
        msg->Get(reinterpret_cast<uint16_t&>(newState.m_posX));
        msg->Get(reinterpret_cast<uint16_t&>(newState.m_posY));
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_AURAS) {
        uint64_t auraMask;
        msg->Get(auraMask);

        for (uint32_t i = 0; i < MAX_PARTY_MEMBER_AURAS; i++) {
            if (auraMask & (static_cast<uint64_t>(1) << i)) {
                msg->Get(reinterpret_cast<uint32_t&>(newState.m_auras[i]));
                msg->Get(newState.m_auraFlags[i]);
            }
        }
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_GUID) {
        msg->Get(newState.m_pet.m_guid.m_guid);

        if (arena && newState.m_pet.m_guid) {
            WOWGUID owner = guid;
            CGBattlefieldInfo::AddArenaOpponentPet(newState.m_pet.m_guid, owner);
        }
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_NAME) {
        msg->GetString(newState.m_pet.m_name, sizeof(newState.m_pet.m_name));
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MODEL_ID) {
        msg->Get(newState.m_pet.m_displayId);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_HP) {
        msg->Get(newState.m_pet.m_health);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_HP) {
        msg->Get(newState.m_pet.m_maxHealth);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_POWER_TYPE) {
        msg->Get(newState.m_pet.m_powerType);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_CUR_POWER) {
        msg->Get(newState.m_pet.m_power);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_MAX_POWER) {
        msg->Get(newState.m_pet.m_maxPower);
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_PET_AURAS) {
        uint64_t auraMask;
        msg->Get(auraMask);

        for (uint32_t i = 0; i < MAX_PARTY_MEMBER_AURAS; i++) {
            if (auraMask & (static_cast<uint64_t>(1) << i)) {
                msg->Get(reinterpret_cast<uint32_t&>(newState.m_pet.m_auras[i]));
                msg->Get(newState.m_pet.m_auraFlags[i]);
            }
        }
    }

    if (mask & CGPartyMemberState::GROUP_UPDATE_FLAG_VEHICLE_SEAT) {
        msg->Get(newState.m_vehicleSeatId);
    }

    uint32_t changes = Players::BuildPartyMemberStatsChanges(&oldState, &newState);
    int32_t index;

    if (CGBattlefieldInfo::GetArenaOpponentIndex(guid, &index) && CGBattlefieldInfo::m_arenaOpponentSeen[index]) {
        changes = CGPartyMemberState::GROUP_UPDATE_FLAG_ALL;

        if (CGBattlefieldInfo::GetArenaOpponentIndex(guid, &index)) {
            CGBattlefieldInfo::m_arenaOpponentSeen[index] = 0;
        }
    }

    if (state) {
        if (state->m_flags & CGPartyMemberState::MEMBER_FLAG_REFER_A_FRIEND) {
            newState.m_flags |= CGPartyMemberState::MEMBER_FLAG_REFER_A_FRIEND;
        }

        memcpy(state, &newState, sizeof(CGPartyMemberState));

        CGPartyMemberState* remote = CGRaidInfo::GetRemoteStats(guid);

        if (remote) {
            memcpy(remote, &newState, sizeof(CGPartyMemberState));
        }
    }

    Players::DispatchPartyMemberStatsChanges(guid, changes, &oldState, &newState);
    return 1;
}

void Players::FillPartyMemberState(Player player, CGPartyMemberState* state) {
    state->m_flags = CGPartyMemberState::MEMBER_FLAG_CONNECTED;

    if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST) {
        state->m_flags = CGPartyMemberState::MEMBER_FLAG_CONNECTED_GHOST;
    }

    if (player.Fields().pvpFlags & UNIT_PVP_FLAG_PVP) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_PVP;
    }

    if (player.Fields().pvpFlags & UNIT_PVP_FLAG_FFA) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_PVP_FFA;
    }

    if (player.Fields().unitFieldHealth <= 0) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_DEAD;
    }

    if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_AFK) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_AFK;
    }

    if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DND) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_DND;
    }

    if (player.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_REFER_A_FRIEND) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_REFER_A_FRIEND;
    }

    if (Units::HasVehicleTransport(player)) {
        state->m_flags |= CGPartyMemberState::MEMBER_FLAG_IN_VEHICLE;
    }

    state->m_health = player.Fields().unitFieldHealth;
    state->m_maxHealth = player.Fields().unitFieldMaxhealth;
    uint8_t powerType = player.Fields().displayPower;
    state->m_powerType = powerType;
    state->m_power = player.Fields().unitFieldPower[powerType];
    state->m_maxPower = player.Fields().unitFieldMaxpower[powerType];
    state->m_level = player.Fields().unitFieldLevel;

    if (player->GetTransportGUID()) {
        state->m_zoneID = 0;
    } else {
        state->m_zoneID = CGGameUI::m_areaID;
        C3Vector position = player->GetPosition();
        state->m_posX = static_cast<int16_t>(position.x);
        state->m_posY = static_cast<int16_t>(position.y);
    }

    uint32_t count = 0;

    for (uint32_t i = 0; i < Units::GetAuraCount(player); i++) {
        AuraData* aura = Units::GetAura(player, i);

        if (!aura->m_spellId || !(aura->m_flags & AURA_FLAG_EFFECT_MASK)) {
            continue;
        }

        state->m_auras[count] = aura->m_spellId;
        state->m_auraFlags[count] = aura->m_flags;
        count++;

        if (count == MAX_PARTY_MEMBER_AURAS) {
            break;
        }
    }

    if (count < MAX_PARTY_MEMBER_AURAS) {
        memset(&state->m_auras[count], 0, sizeof(int32_t) * (MAX_PARTY_MEMBER_AURAS - count));
    }

    CGUnitData* unit = &player.Fields();
    state->m_pet.m_guid = unit->unitFieldCharm ? unit->unitFieldCharm : unit->unitFieldSummon;

    if (!(state->m_flags & CGPartyMemberState::MEMBER_FLAG_IN_VEHICLE)) {
        state->m_vehicleSeatId = 0;
        return;
    }

    Unit transport = Unit::Find(WOWGUID{ player->GetTransportGUID() });
    VehicleRec* vehicle = transport && transport.State().m_vehicle ? transport.State().m_vehicle->m_vehicleRec : nullptr;
    uint8_t seat = player.State().m_movement->m_transportSeat;

    if (vehicle && seat < MAX_VEHICLE_SEATS) {
        state->m_vehicleSeatId = vehicle->m_seatID[seat];
    } else {
        state->m_vehicleSeatId = 0;
    }
}

void Players::UpdatePartyMemberState(Player player) {
    CGPartyMemberState* remote = CGPartyInfo::GetRemoteStats(player->m_obj->m_guid);
    CGPartyMemberState* raid = CGRaidInfo::GetRemoteStats(player->m_obj->m_guid);

    if (!remote) {
        if (!raid) {
            return;
        }

        remote = raid;
    }

    CGPartyMemberState oldState = *remote;
    CGPartyMemberState newState = oldState;
    Players::FillPartyMemberState(player, &newState);
    uint32_t changes = Players::BuildPartyMemberStatsChanges(&oldState, &newState);
    Players::DispatchPartyMemberStatsChanges(player->m_obj->m_guid, changes, &oldState, &newState);
}
