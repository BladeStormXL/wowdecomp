#include "game/ui/pvp/CGWorldStateInfo.h"
#include "engine/base/CDataStore.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/platform/TimeManager.h"
#include "game/network/Types.h"
#include "game/ui/framework/Types.h"
#include "game/network/client-services/ClientServices.h"
#include <ctime>
#include "game/ui/map/MinimapFrame.h"
#include "game/data/dbc/DBClient.h"
#include "game/ui/framework/GameUI.h"
#include "engine/storm/storm.h"
#include "game/ui/description-text/QuestTextParser.h"
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lua.h"
#include "game/data/records/WorldStateUIRec.h"
#include "third-party/lua-5.1/src/lauxlib.h"

uint32_t CGWorldStateInfo::m_nextUITimeUpdate;

uint32_t CGWorldStateInfo::m_UITimeOffset;

uint32_t CGWorldStateInfo::m_nextUpdateTime;

int32_t CGWorldStateInfo::m_subAreaID;

int32_t CGWorldStateInfo::m_areaID;

int32_t CGWorldStateInfo::m_mapID;

TSHashTable<WORLDSTATE, HASHKEY_NONE> CGWorldStateInfo::m_worldStates;

TSGrowableArray<CGWorldStateInfo::WorldStateUIData> CGWorldStateInfo::m_worldStateUI;

void CGWorldStateInfo::InitializeGame() {
    CGWorldStateInfo::m_mapID = -1;
    CGWorldStateInfo::m_areaID = 0;
    CGWorldStateInfo::m_nextUpdateTime = OsGetAsyncTimeMs();
    CGWorldStateInfo::m_UITimeOffset = 0;
    CGWorldStateInfo::m_nextUITimeUpdate = 0;
}

int32_t CGWorldStateInfo::GetUITime() {
    return CGWorldStateInfo::m_UITimeOffset + static_cast<int32_t>(time(nullptr));
}

int32_t GetWorldState(int32_t id) {
    WORLDSTATE* state = CGWorldStateInfo::m_worldStates.Ptr(id, HASHKEY_NONE());

    if (state) {
        return state->m_value;
    }

    return 0;
}

static void SendWorldStateUITimerUpdate() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_UI_TIME_REQUEST));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CheckEventWorldStateUITimerUpdate() {
    uint32_t now = OsGetAsyncTimeMs();

    if (static_cast<int32_t>(now - CGWorldStateInfo::m_nextUITimeUpdate) >= 0) {
        CGWorldStateInfo::m_nextUITimeUpdate = now + 20000;
        SendWorldStateUITimerUpdate();
    }

    if (static_cast<int32_t>(now - CGWorldStateInfo::m_nextUpdateTime) < 0) {
        return;
    }

    CGWorldStateInfo::m_nextUpdateTime = now + 1000;

    for (uint32_t i = 0; i < CGWorldStateInfo::m_worldStateUI.m_count; i++) {
        if (CGWorldStateInfo::m_worldStateUI.m_data[i].m_state == WORLD_STATE_UI_TYPE_TIMER) {
            FrameScript_SignalEvent(SCRIPT_EVENT_WORLD_STATE_UI_TIMER_UPDATE, nullptr);
            return;
        }
    }
}

bool CGWorldStateInfo::InitWorldStates(uint32_t mapId, uint32_t zoneId, uint32_t areaId) {
    if (mapId == static_cast<uint32_t>(CGWorldStateInfo::m_mapID) && zoneId == static_cast<uint32_t>(CGWorldStateInfo::m_areaID) && areaId == static_cast<uint32_t>(CGWorldStateInfo::m_subAreaID)) {
        return false;
    }

    CGWorldStateInfo::m_mapID = mapId;
    CGWorldStateInfo::m_areaID = zoneId;
    CGWorldStateInfo::m_subAreaID = areaId;
    CGWorldStateInfo::ResetWorldStateUI();
    return true;
}

bool CGWorldStateInfo::SetWorldState(uint32_t state, uint32_t value) {
    WORLDSTATE* worldState = CGWorldStateInfo::m_worldStates.Ptr(state, HASHKEY_NONE());

    if (!worldState) {
        worldState = CGWorldStateInfo::m_worldStates.New(state, HASHKEY_NONE(), 0, 0);
    }

    if (worldState->m_value == static_cast<int32_t>(value)) {
        return false;
    }

    worldState->m_value = value;

    if (state == WORLD_STATE_ARENA_SEASON) {
        FrameScript_SignalEvent(SCRIPT_EVENT_ARENA_SEASON_WORLD_STATE, nullptr);
    }

    RefreshWorldStatePOIs(state);
    return true;
}

void CGWorldStateInfo::OnUITime(uint32_t time) {
    CGWorldStateInfo::m_UITimeOffset = time - static_cast<uint32_t>(::time(nullptr));
}

void CGWorldStateInfo::ResetWorldStateUI() {
    CGWorldStateInfo::m_worldStateUI.m_count = 0;

    for (int32_t i = 0; i < g_worldStateUIDB.GetNumRecords(); i++) {
        WorldStateUIRec* rec = g_worldStateUIDB.GetRecordByIndex(i);

        if (rec->m_mapID != -1 && rec->m_mapID != CGWorldStateInfo::m_mapID) {
            continue;
        }

        if (rec->m_areaID && rec->m_areaID != CGWorldStateInfo::m_areaID && rec->m_areaID != CGWorldStateInfo::m_subAreaID) {
            continue;
        }

        if (rec->m_phaseShift && !(rec->m_phaseShift & CGGameUI::m_phaseMask)) {
            continue;
        }

        if (rec->m_type != WORLD_STATE_UI_TYPE_DEFAULT && rec->m_type != WORLD_STATE_UI_TYPE_TIMER && rec->m_type != WORLD_STATE_UI_TYPE_UNKNOWN_1) {
            continue;
        }

        CGWorldStateInfo::WorldStateUIData* entry = CGWorldStateInfo::m_worldStateUI.New();
        entry->m_id = rec->m_id;
        entry->m_state = rec->m_type;
    }
}

void CGWorldStateInfo::ShutdownGame() {
    CGWorldStateInfo::m_worldStates.InternalClear(0);
    CGWorldStateInfo::m_worldStateUI.Clear();
}

bool WorldStateParseText(const char* text, char* buffer, uint32_t size) {
    if (!text) {
        return false;
    }

    int32_t error = 0;
    *buffer = '\0';
    const char* start = text;

    for (const char* percent = SStrChr(text, '%'); percent && *percent; percent = SStrChr(start, '%')) {
        uint32_t length = percent - start;

        if (length) {
            uint32_t used = SStrLen(buffer);
            SStrPack(buffer, start, size);

            if (used + length < size) {
                buffer[used + length] = '\0';
            }
        }

        const char* cursor = percent + 1;
        const char* number = cursor;

        while (*cursor >= '0' && *cursor <= '9') {
            cursor++;
        }

        switch (*cursor) {
            case 'K':
            case 'k':
                ParseCountDownTimerText(buffer, size, GetWorldState(SStrToInt(number)));
                cursor++;
                break;

            case 'W':
            case 'w': {
                char value[16];
                SStrPrintf(value, sizeof(value), "%d", GetWorldState(SStrToInt(number)));
                SStrPack(buffer, value, size);
                cursor++;
                break;
            }

            default:
                error = 1;
                SStrPack(buffer, "%", size);
                break;
        }

        start = cursor;
    }

    SStrPack(buffer, start, size);
    return error == 0;
}

static int32_t Script_GetNumWorldStateUI(lua_State* L) {
    lua_pushnumber(L, CGWorldStateInfo::m_worldStateUI.m_count);
    return 1;
}

int32_t Script_GetWorldStateUIInfo(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetWorldStateUIInfo(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1));
    int32_t id = index - 1 < CGWorldStateInfo::m_worldStateUI.m_count ? CGWorldStateInfo::m_worldStateUI.m_data[index - 1].m_id : 0;
    WorldStateUIRec* rec = g_worldStateUIDB.GetRecord(id);

    if (!rec) {
        lua_pushnumber(L, 0.0);
        return 1;
    }

    lua_pushnumber(L, rec->m_type);
    double state;

    if (rec->m_stateVariable) {
        WORLDSTATE* worldState = CGWorldStateInfo::m_worldStates.Ptr(rec->m_stateVariable, HASHKEY_NONE());
        state = worldState ? worldState->m_value : 0;
    } else {
        state = 1.0;
    }

    lua_pushnumber(L, state);
    char text[256];
    WorldStateParseText(rec->m_string, text, sizeof(text));
    lua_pushstring(L, text);
    lua_pushstring(L, rec->m_icon);
    lua_pushstring(L, rec->m_dynamicIcon);
    lua_pushstring(L, rec->m_tooltip);
    lua_pushstring(L, rec->m_dynamicTooltip);
    lua_pushstring(L, rec->m_extendedUi);

    for (uint32_t i = 0; i < NUM_WORLD_STATE_UI_EXTENDED_VARIABLES; i++) {
        WORLDSTATE* worldState = CGWorldStateInfo::m_worldStates.Ptr(rec->m_extendedUistateVariable[i], HASHKEY_NONE());
        lua_pushnumber(L, worldState ? worldState->m_value : 0);
    }

    return 11;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "GetNumWorldStateUI", &Script_GetNumWorldStateUI },
    { "GetWorldStateUIInfo", &Script_GetWorldStateUIInfo },
};

void WorldStateInfoRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void WorldStateInfoUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
