#include "game/entities/players/PlayerArenaTeams.h"
#include <cstdint>
#include "engine/base/CDataStore.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/entities/objects/WGUID.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/pvp/ArenaTeamInfo.h"

void Players::AcceptArenaTeam() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ARENA_TEAM_ACCEPT));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::DeclineArenaTeam() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ARENA_TEAM_DECLINE));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t Packet_SMSG_ARENA_TEAM_EVENT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    ARENA_TEAM_EVENT event = ARENA_TEAM_EVENT_UNKNOWN_0;
    msg->Get(reinterpret_cast<uint8_t&>(event));
    uint8_t count;
    msg->Get(count);
    // The texts the packet does not give are empty, and those past the third are read and dropped.
    char strings[3][256] = {};

    for (uint8_t i = 0; i < count; i++) {
        char extra[256];
        msg->GetString(i < 3 ? strings[i] : extra, sizeof(strings[0]));
    }

    UIErrors error;
    WOWGUID guid;

    switch (event) {
        case ARENA_TEAM_EVENT_JOINED: {
            if (SStrCmpUTF8I(ClientServices::GetCharacterName(), strings[0], STORM_MAX_STR)) {
                error = ERR_ARENA_TEAM_JOIN_SS;
            } else {
                error = ERR_ARENA_TEAM_YOU_JOIN_S;
                SStrCopy(strings[0], strings[1], sizeof(strings[0]));
                count = 1;
            }

            msg->Get(guid.m_guid);
            break;
        }

        case ARENA_TEAM_EVENT_LEFT: {
            error = ERR_ARENA_TEAM_LEAVE_SS;
            msg->Get(guid.m_guid);
            break;
        }

        case ARENA_TEAM_EVENT_REMOVED: {
            error = ERR_ARENA_TEAM_REMOVE_SSS;
            break;
        }

        case ARENA_TEAM_EVENT_LEADER_IS: {
            error = ERR_ARENA_TEAM_LEADER_IS_SS;
            break;
        }

        case ARENA_TEAM_EVENT_LEADER_CHANGED: {
            error = ERR_ARENA_TEAM_LEADER_CHANGED_SSS;
            break;
        }

        case ARENA_TEAM_EVENT_DISBANDED: {
            error = ERR_ARENA_TEAM_DISBANDED_S;
            break;
        }

        default: {
            error = ERR_GUILD_INTERNAL;
            break;
        }
    }

    // All three texts, whatever the count: the message of the event decides how many it prints.
    CGGameUI::DisplayError(error, strings[0], strings[1], strings[2]);

    for (uint32_t i = 0; i < 3; i++) {
        CGArenaTeamInfo::UpdateRoster(i, 1);
    }

    return 1;
}

int32_t Packet_SMSG_ARENA_TEAM_INVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char inviter[48];
    char team[96];
    msg->GetString(inviter, sizeof(inviter));
    msg->GetString(team, sizeof(team));
    FrameScript_SignalEvent(SCRIPT_EVENT_ARENA_TEAM_INVITE_REQUEST, "%s%s", inviter, team);
    CGGameUI::DisplayError(ERR_INVITED_TO_GUILD_SSS, inviter, inviter, team);
    return 1;
}

int32_t Packet_SMSG_ARENA_ERROR(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t error;
    msg->Get(error);

    if (error == 0) {
        uint8_t type;
        msg->Get(type);
        CGGameUI::DisplayError(ERR_ARENA_NO_TEAM_II, type, type);
    } else if (error == 1) {
        CGGameUI::DisplayError(ERR_ARENA_EXPIRED_CAIS);
    } else if (error == 2) {
        CGGameUI::DisplayError(ERR_LFG_CANT_USE_BATTLEGROUND);
    }

    return 1;
}

int32_t Packet_SMSG_ARENA_TEAM_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    ARENA_TEAM_COMMAND_TYPE command;
    char team[96];
    char player[48];
    ARENA_TEAM_COMMAND_RESULT error;
    msg->Get(reinterpret_cast<uint32_t&>(command));
    msg->GetString(team, sizeof(team));
    msg->GetString(player, sizeof(player));
    msg->Get(reinterpret_cast<uint32_t&>(error));

    if (error == ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_SUCCESS) {
        switch (command) {
            case ARENA_TEAM_COMMAND_CREATE: {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_CREATE_S, team);
                break;
            }

            case ARENA_TEAM_COMMAND_INVITE: {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_INVITE_SS, player, team);
                break;
            }

            case ARENA_TEAM_COMMAND_QUIT: {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_QUIT_S, team);
                break;
            }

            case ARENA_TEAM_COMMAND_FOUNDER: {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_FOUNDER_S, team);
                break;
            }
        }

        return 1;
    }

    switch (error) {
        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_INTERNAL: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_INTERNAL);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_ALREADY_IN_TEAM: {
            CGGameUI::DisplayError(ERR_ALREADY_IN_ARENA_TEAM);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_PLAYER_ALREADY_IN_TEAM: {
            CGGameUI::DisplayError(ERR_ALREADY_IN_ARENA_TEAM_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_ALREADY_INVITED: {
            CGGameUI::DisplayError(ERR_INVITED_TO_ARENA_TEAM);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_PLAYER_ALREADY_INVITED: {
            CGGameUI::DisplayError(ERR_ALREADY_INVITED_TO_ARENA_TEAM_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_NAME_INVALID: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_NAME_INVALID);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_NAME_EXISTS: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_NAME_EXISTS_S, team);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_LEADER_CANNOT_LEAVE_OR_NO_PERMISSION: {
            if (command == ARENA_TEAM_COMMAND_QUIT) {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_LEADER_LEAVE_S, team);
            } else {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_PERMISSIONS);
            }

            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_NOT_IN_TEAM: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_PLAYER_NOT_IN_TEAM);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_PLAYER_NOT_IN_TEAM: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_PLAYER_NOT_IN_TEAM_SS, player, team);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_PLAYER_NOT_FOUND: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_PLAYER_NOT_FOUND_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_NOT_ALLIED: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_NOT_ALLIED);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_IGNORING_YOU: {
            CGGameUI::DisplayError(ERR_IGNORING_YOU_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_TARGET_TOO_LOW: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_TARGET_TOO_LOW_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_TARGET_TOO_HIGH: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_TARGET_TOO_HIGH_S, player);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_TOO_MANY_MEMBERS: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_TOO_MANY_MEMBERS_S, team);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_TEAM_NOT_FOUND: {
            CGGameUI::DisplayError(ERR_ARENA_TEAM_NOT_FOUND);
            break;
        }

        case ARENA_TEAM_COMMAND_RESULT::ARENA_RESULT_TEAMS_LOCKED: {
            CGGameUI::DisplayError(ERR_ARENA_TEAMS_LOCKED);
            break;
        }
    }

    return 1;
}
