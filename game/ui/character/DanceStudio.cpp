#include "game/ui/character/DanceStudio.h"
#include "game/ui/framework/GameUI.h"
#include "game/network/client-services/ClientServices.h"
#include "engine/base/CDataStore.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerStance.h"
#include "game/entities/players/PlayerState.h"
#include "engine/console/IConsole.h"
#include "game/network/connection/WDataStore.h"
#include "engine/storm/storm.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/DanceMovesRec.h"
#include "game/data/cache/DanceCache.h"
#include "game/entities/units/Unit.h"
#include "engine/storm/stpl.h"
#include "game/network/Types.h"
#include <cstdint>
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

uint64_t CGDanceStudio::m_learnedDanceMoves;

static TSHashTable<KNOWNDANCES, HASHKEY_STR> s_knownDances;

// INLINED: drops every known dance entry with this ID.
static void RemoveKnownDance(uint32_t danceId) {
    KNOWNDANCES* dance = s_knownDances.m_fulllist.Head();

    while (dance) {
        KNOWNDANCES* next = s_knownDances.Next(dance);

        if (dance->danceID == danceId) {
            s_knownDances.Delete(dance);
        }

        dance = next;
    }
}

int32_t Packet_SMSG_NOTIFY_DANCE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t flags;
    msg->Get(flags);

    uint32_t error = 0;
    uint32_t DanceID = 0;
    uint32_t unk = 0;
    char name[128] = "";

    if (flags & DANCE_NOTIFY_ERROR) {
        msg->Get(error);
    } else {
        msg->Get(DanceID);
        msg->string(name);
        msg->Get(unk);
    }

    if (flags & DANCE_NOTIFY_ADD) {
        KNOWNDANCES* knownDance = s_knownDances.Ptr(name);

        if (knownDance) {
            STORM_ASSERT(knownDance->danceID == DanceID);
        } else {
            knownDance = s_knownDances.New(name, 0, 0);
        }

        knownDance->danceID = DanceID;
        knownDance->unk_001C = unk;
    }

    if (flags & DANCE_NOTIFY_REPLACE) {
        RemoveKnownDance(DanceID);

        KNOWNDANCES* dance = s_knownDances.New(name, 0, 0);
        dance->danceID = DanceID;
        dance->unk_001C = unk;
        g_danceCache.Invalidate(DanceID);
    }

    if (flags & DANCE_NOTIFY_DELETE) {
        RemoveKnownDance(DanceID);
        g_danceCache.Invalidate(DanceID);
    }

    if (flags & DANCE_NOTIFY_ERROR) {
        if (error == DANCE_ERROR_CREATE_DUPLICATE) {
            CGGameUI::DisplayError(ERR_DANCE_CREATE_DUPLICATE);
        } else if (error == DANCE_ERROR_SAVE_FAILED) {
            CGGameUI::DisplayError(ERR_DANCE_SAVE_FAILED);
        } else if (error == DANCE_ERROR_DELETE_FAILED) {
            CGGameUI::DisplayError(ERR_DANCE_DELETE_FAILED);
        }
    }

    return 1;
}

void CGDanceStudio::InitializeGame() {
    ClientServices::SetMessageHandler(SMSG_PLAY_DANCE, Packet_SMSG_PLAY_DANCE, nullptr);
    ClientServices::SetMessageHandler(SMSG_STOP_DANCE, Packet_SMSG_STOP_DANCE, nullptr);
    ClientServices::SetMessageHandler(SMSG_NOTIFY_DANCE, Packet_SMSG_NOTIFY_DANCE, nullptr);
    ClientServices::SetMessageHandler(SMSG_LEARNED_DANCE_MOVES, Packet_SMSG_LEARNED_DANCE_MOVES, nullptr);
}

int32_t Packet_SMSG_LEARNED_DANCE_MOVES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    msg->Get(CGDanceStudio::m_learnedDanceMoves);
    return 1;
}

void CGDanceStudio::ShutdownGame() {
    ClientServices::ClearMessageHandler(SMSG_PLAY_DANCE);
    ClientServices::ClearMessageHandler(SMSG_STOP_DANCE);
    ClientServices::ClearMessageHandler(SMSG_NOTIFY_DANCE);
    ClientServices::ClearMessageHandler(SMSG_LEARNED_DANCE_MOVES);
    s_knownDances.InternalClear(0);
}

static bool IsDanceMoveAvailable(const DanceMovesRec* move, uint8_t race) {
    if (!move) {
        return false;
    }

    if (move->m_racemask && !((1 << (race - 1)) & move->m_racemask)) {
        return false;
    }

    return !move->m_lockID || (CGDanceStudio::m_learnedDanceMoves & (1ull << (move->m_lockID - 1)));
}

int32_t Packet_SMSG_STOP_DANCE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);
    Player player = Player::Find(guid);

    if (player) {
        Players::StopDance(player);
    }

    return 1;
}

void CGDanceStudio::PlayDance(DanceCache* record, DANCE_REQUEST* request) {
    Player player = Player::Find(request->m_guid);

    if (!player) {
        return;
    }

    if (player.State().m_dancing.m_dance) {
        ConsoleWrite("WARNING! Cannot start a new dance while one is in progress", ERROR_COLOR);
        return;
    }

    PlayerDance* dance = new (SMemAlloc(sizeof(PlayerDance), __FILE__, __LINE__, 0)) PlayerDance;
    dance->m_count = record->m_dataCount;
    dance->m_moves = new (__FILE__, __LINE__) int16_t[dance->m_count];
    int32_t count = 0;

    for (uint32_t i = 0; i < static_cast<uint32_t>(dance->m_count); i++) {
        if (i < record->m_dataCount && record->m_data[i].m_chance && GetRandomValue(100, &request->m_seed) >= record->m_data[i].m_chance) {
            continue;
        }

        if (i < record->m_dataCount && record->m_data[i].m_type == DANCEMOVE_TYPE_FALLBACK) {
            DanceMovesRec* move = g_danceMovesDB.GetRecord(record->m_data[i].m_moveId);

            dance->m_moves[count] = move ? move->m_fallback : 0;
        } else {
            dance->m_moves[count] = i < record->m_dataCount ? record->m_data[i].m_moveId : 0;
        }

        count++;
    }

    dance->m_count = count;
    dance->m_start = request->m_start;
    Players::StartDance(player, dance);
}

static void DanceSequenceCallBack(int32_t id, const WOWGUID& guid, void* param, bool success) {
    DANCE_REQUEST* request = static_cast<DANCE_REQUEST*>(param);

    if (success) {
        WOWGUID none = WOWGUID();
        DanceCache* record = g_danceCache.GetRecord(id, none, nullptr, nullptr, false);

        if (ClntObjMgrObjectPtr(request->m_guid, TYPE_PLAYER, __FILE__, __LINE__)) {
            CGDanceStudio::PlayDance(record, request);
        }
    }

    delete request;
}

int32_t Packet_SMSG_PLAY_DANCE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    int32_t danceId;
    uint32_t start;
    uint32_t seed;
    uint32_t version;
    msg->Get(guid.m_guid);
    msg->Get(reinterpret_cast<uint32_t&>(danceId));
    msg->Get(start);
    msg->Get(seed);
    msg->Get(version);

    WOWGUID none = WOWGUID();
    DanceCache* record = g_danceCache.GetRecord(danceId, none, nullptr, nullptr, false);

    if (record && record->m_version == version) {
        DANCE_REQUEST request;
        request.m_danceId = danceId;
        InitializeRandomSeed(&request.m_seed, seed);
        request.m_start = start;
        request.m_guid = guid;
        CGDanceStudio::PlayDance(record, &request);
        return 1;
    }

    DANCE_REQUEST* request = new (SMemAlloc(sizeof(DANCE_REQUEST), __FILE__, __LINE__, 0)) DANCE_REQUEST;
    request->m_danceId = danceId;
    InitializeRandomSeed(&request->m_seed, seed);
    request->m_start = start;
    request->m_guid = guid;
    g_danceCache.GetRecord(danceId, none, DanceSequenceCallBack, request, false);
    return 1;
}

void CGDanceStudio::DisplayDance(DanceCache* record) {
    ConsoleWrite("Dance Loaded:", DEFAULT_COLOR);
    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return;
    }

    for (uint32_t i = 0; i < record->m_dataCount; i++) {
        int32_t id = *reinterpret_cast<const int32_t*>(&record->m_data[i]);
        DanceMovesRec* move = g_danceMovesDB.GetRecord(id);

        if (move) {
            char text[64];
            SStrPrintf(text, sizeof(text), "%d) Move: %s Chance: %d%%", i + 1, move->m_internalName, i < record->m_dataCount ? record->m_data[i].m_chance : 0);
            COLOR_T color = DEFAULT_COLOR;

            if (!IsDanceMoveAvailable(move, player.Fields().raceID)) {
                color = ERROR_COLOR;
            }

            ConsoleWrite(text, color);
        } else {
            char text[128];
            SStrPrintf(text, sizeof(text), "Unknown dance move (ID: %u)!", id);
            ConsoleWrite(text, DEFAULT_COLOR);
        }
    }
}

static void DanceSequenceLoadCallBack(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        ConsoleWrite("Dance no longer exists", ERROR_COLOR);
        return;
    }

    WOWGUID none = WOWGUID();
    DanceCache* record = g_danceCache.GetRecord(id, none, nullptr, nullptr, false);

    if (record) {
        CGDanceStudio::DisplayDance(record);
    }
}

void CGDanceStudio::LoadDance(int32_t danceId) {
    g_danceCache.Invalidate(danceId);
    WOWGUID none = WOWGUID();
    DanceCache* record = g_danceCache.GetRecord(danceId, none, DanceSequenceLoadCallBack, nullptr, false);

    if (record) {
        CGDanceStudio::DisplayDance(record);
    }
}

void PlayDance(const char* name) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    if (player.State().m_dancing.m_dance) {
        ConsoleWrite("WARNING! Cannot start a new dance while one is in progress", ERROR_COLOR);
        return;
    }

    WDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PLAY_DANCE));
    KNOWNDANCES* dance = s_knownDances.Ptr(name);

    if (dance) {
        msg.Put(dance->danceID);
        msg.Put(dance->unk_001C);
        msg.Finalize();
        ClientServices::SendPacket(&msg);
    } else {
        ConsoleWrite("You haven't created a dance with that name", DEFAULT_COLOR);
    }
}

bool CGDanceStudio::HasDance(const char* name) {
    return s_knownDances.Ptr(name) != nullptr;
}

void CGDanceStudio::LeaveWorld() {
}

static int32_t Script_PlayDance(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: PlayDance(\"dance name\")");
    }

    const char* name = lua_tolstring(L, 1, nullptr);

    if (name) {
        PlayDance(name);
    }

    return 0;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "PlayDance", &Script_PlayDance },
};

void CGDanceStudio::RegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void CGDanceStudio::UnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
