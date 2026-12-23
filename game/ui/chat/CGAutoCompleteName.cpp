#include "game/ui/chat/CGAutoCompleteName.h"
#include "engine/storm/storm.h"
#include <new>
#include <typeinfo>
#include "game/world/time/FrameTime.h"
#include "game/network/connection/RealmConnection.h"
#include "game/network/client-services/ClientServices.h"
#include "third-party/lua-5.1/src/lua.h"
#include "game/data/cache/DBCacheInstances.h"
#include <cstdint>
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"

TSList<AUTOCOMPLETE_NAMENODE, TSGetLink<AUTOCOMPLETE_NAMENODE>> CGAutoCompleteName::m_list;

bool CGAutoCompleteName::s_resortNamesOnRecency;

bool CGAutoCompleteName::s_whenEditingFromCenter;

bool CGAutoCompleteName::s_useContext;

static void SortNameNode(AUTOCOMPLETE_NAMENODE* node) {
    for (AUTOCOMPLETE_NAMENODE* current = CGAutoCompleteName::m_list.Head(); !CGAutoCompleteName::m_list.IsEnd(current); current = current->RawNext()) {
        if (CGAutoCompleteName::s_resortNamesOnRecency) {
            if (current->m_lastUsed > node->m_lastUsed) {
                continue;
            }

            if (current->m_lastUsed == node->m_lastUsed && SStrCmpUTF8I(current->m_name, node->m_name, STORM_MAX_STR) < 0) {
                continue;
            }
        } else if (SStrCmpUTF8I(current->m_name, node->m_name, STORM_MAX_STR) < 0) {
            continue;
        }

        if (current == node) {
            continue;
        }

        CGAutoCompleteName::m_list.LinkNode(node, TSLIST_LINK_BEFORE, current);
        return;
    }

    CGAutoCompleteName::m_list.LinkToTail(node);
}

int32_t CGAutoCompleteName::GetMatchingResults(lua_State* L, const char* text, uint32_t include, uint32_t exclude, int32_t numReturns, int32_t cursor, bool allowFullMatch) {
    int32_t count = 0;

    for (AUTOCOMPLETE_NAMENODE* node = CGAutoCompleteName::m_list.Head(); node; node = CGAutoCompleteName::m_list.Next(node)) {
        if (!CGAutoCompleteName::NodeMatchesParams(node, text, include, exclude, cursor, allowFullMatch)) {
            continue;
        }

        lua_pushstring(L, node->m_name);

        if (++count == numReturns) {
            break;
        }
    }

    return count;
}

int32_t CGAutoCompleteName::GetPresenceID(const char* name, uint32_t* presenceId) {
    for (AUTOCOMPLETE_NAMENODE* node = CGAutoCompleteName::m_list.Head(); node; node = CGAutoCompleteName::m_list.Next(node)) {
        if (node->m_presenceId && !SStrCmpUTF8I(name, node->m_name, STORM_MAX_STR)) {
            *presenceId = node->m_presenceId;
            return 1;
        }
    }

    return 0;
}

void CGAutoCompleteName::ResortAll() {
    for (AUTOCOMPLETE_NAMENODE* node = CGAutoCompleteName::m_list.Head(); !CGAutoCompleteName::m_list.IsEnd(node); ) {
        AUTOCOMPLETE_NAMENODE* next = node->RawNext();
        SortNameNode(node);
        node = next;
    }
}

int32_t CGAutoCompleteName::NodeMatchesParams(AUTOCOMPLETE_NAMENODE* node, const char* text, uint32_t include, uint32_t exclude, int32_t cursor, bool allowFullMatch) {
    if (CGAutoCompleteName::s_useContext && ((node->m_flags & exclude) || !(node->m_flags & include))) {
        return 0;
    }

    if (node->m_guid == ClientServices::GetCharacterInfo()->guid) {
        return 0;
    }

    if (!allowFullMatch) {
        int32_t result = SStrCmpUTF8I(text, node->m_name, STORM_MAX_STR);

        if (!result) {
            return result;
        }
    }

    if (!CGAutoCompleteName::s_whenEditingFromCenter) {
        return SStrCmpUTF8I(text, node->m_name, SStrLenUTF8(text)) ? 0 : 1;
    }

    if (SStrCmpUTF8I(text, node->m_name, cursor)) {
        return 0;
    }

    int32_t nameLength = SStrLenUTF8(node->m_name);
    int32_t textLength = SStrLenUTF8(text);
    int32_t tail = textLength - cursor;

    if (nameLength < textLength) {
        return 0;
    }

    if (textLength == cursor) {
        return 1;
    }

    const char* namePosition = SStrAdvanceCharsUTF8(node->m_name, cursor);
    int32_t remaining = nameLength - tail - cursor;
    const char* textPosition = SStrAdvanceCharsUTF8(text, cursor);

    if (!remaining) {
        return 0;
    }

    while (SStrCmpUTF8I(namePosition, textPosition, tail)) {
        if (!--remaining) {
            return 0;
        }

        namePosition = SStrAdvanceCharsUTF8(namePosition, 1);
    }

    return 1;
}

static AUTOCOMPLETE_NAMENODE* FindNodeByGuid(const WOWGUID& guid) {
    for (AUTOCOMPLETE_NAMENODE* node = CGAutoCompleteName::m_list.Head(); node; node = CGAutoCompleteName::m_list.Next(node)) {
        if (!node->m_presenceId && node->m_guid == guid) {
            return node;
        }
    }

    return nullptr;
}

static int32_t ApplyNodeFlags(AUTOCOMPLETE_NAMENODE* node, uint32_t flags, int32_t touch, const char* name) {
    if (!node) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    node->m_flags |= flags;

    if (touch) {
        node->m_lastUsed = FrameTime::s_curTimeMs;
    }

    if (name && !node->m_name[0]) {
        SStrCopy(node->m_name, name, 305);
    }

    SortNameNode(node);
    return 1;
}

static AUTOCOMPLETE_NAMENODE* AllocNameNode(const WOWGUID& guid, uint32_t flags, uint32_t lastUsed, const char* name) {
    AUTOCOMPLETE_NAMENODE* node = new (SMemAlloc(sizeof(AUTOCOMPLETE_NAMENODE), typeid(AUTOCOMPLETE_NAMENODE).name(), -2, 0x8)) AUTOCOMPLETE_NAMENODE;
    node->m_presenceId = 0;
    node->m_guid = guid;

    if (name) {
        SStrCopy(node->m_name, name, 305);
    } else {
        node->m_name[0] = '\0';
    }

    if (node->m_lastUsed != lastUsed) {
        node->m_lastUsed = lastUsed;
        SortNameNode(node);
    }

    node->m_flags = flags;
    SortNameNode(node);
    return node;
}

void CGAutoCompleteName::AddFlags(const WOWGUID& guid, uint32_t flags, int32_t add, const char* name) {
    if (guid == WOWGUID()) {
        return;
    }

    if (flags & AUTOCOMPLETE_FLAG_BNET) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    AUTOCOMPLETE_NAMENODE* node = FindNodeByGuid(guid);

    if (node) {
        ApplyNodeFlags(node, flags, add, name);
    } else {
        AllocNameNode(guid, flags, add ? FrameTime::s_curTimeMs : 0, name);
    }
}

int32_t CGAutoCompleteName::SetName(const WOWGUID& guid, const char* name, bool overwrite) {
    AUTOCOMPLETE_NAMENODE* node = FindNodeByGuid(guid);

    if (!node) {
        return 0;
    }

    if (node->m_name[0] && !overwrite) {
        return 0;
    }

    SStrCopy(node->m_name, name, 305);
    return 1;
}

int32_t CGAutoCompleteName::RemoveFlags(const WOWGUID& guid, uint32_t flags) {
    AUTOCOMPLETE_NAMENODE* node = FindNodeByGuid(guid);

    if (node) {
        node->m_flags &= ~flags;

        if (!(node->m_flags & ~AUTOCOMPLETE_FLAG_ONLINE)) {
            CGAutoCompleteName::m_list.DeleteNode(node);
        }
    }

    return 1;
}

int32_t CGAutoCompleteName::RemoveFlagsFromAllNodes(uint32_t flags) {
    for (AUTOCOMPLETE_NAMENODE* node = CGAutoCompleteName::m_list.Head(); !CGAutoCompleteName::m_list.IsEnd(node); ) {
        AUTOCOMPLETE_NAMENODE* next = node->RawNext();
        node->m_flags &= ~flags;

        if (!(node->m_flags & ~AUTOCOMPLETE_FLAG_ONLINE) && CGAutoCompleteName::s_useContext) {
            CGAutoCompleteName::m_list.DeleteNode(node);
        }

        node = next;
    }

    return 1;
}

static AUTOCOMPLETE_NAMENODE* FindNodeByPresenceId(const uint32_t& presenceId) {
    for (AUTOCOMPLETE_NAMENODE* node = CGAutoCompleteName::m_list.Head(); node; node = CGAutoCompleteName::m_list.Next(node)) {
        if (node->m_presenceId && presenceId == node->m_guid.GetLow()) {
            return node;
        }
    }

    return nullptr;
}

AUTOCOMPLETE_NAMENODE* CGAutoCompleteName::FindNodeByName(const char* name, bool characters, bool battlenet) {
    for (AUTOCOMPLETE_NAMENODE* node = CGAutoCompleteName::m_list.Head(); node; node = CGAutoCompleteName::m_list.Next(node)) {
        if (SStrCmpUTF8I(name, node->m_name, STORM_MAX_STR)) {
            continue;
        }

        if (node->m_presenceId) {
            if (battlenet) {
                return node;
            }
        } else if (characters) {
            return node;
        }
    }

    return nullptr;
}

int32_t CGAutoCompleteName::SetName(const uint32_t& presenceId, const char* name, bool overwrite) {
    AUTOCOMPLETE_NAMENODE* node = FindNodeByPresenceId(presenceId);

    if (!node) {
        return 0;
    }

    if (node->m_name[0] && !overwrite) {
        return 0;
    }

    SStrCopy(node->m_name, name, 305);
    return 1;
}

int32_t CGAutoCompleteName::RemoveFlags(const uint32_t& presenceId, uint32_t flags) {
    AUTOCOMPLETE_NAMENODE* node = FindNodeByPresenceId(presenceId);

    if (node) {
        node->m_flags &= ~flags;

        if (!(node->m_flags & ~AUTOCOMPLETE_FLAG_ONLINE)) {
            CGAutoCompleteName::m_list.DeleteNode(node);
        }
    }

    return 1;
}

int32_t CGAutoCompleteName::RemoveFlagsByName(const char* name, uint32_t flags, bool characters, bool battlenet) {
    AUTOCOMPLETE_NAMENODE* node = CGAutoCompleteName::FindNodeByName(name, characters, battlenet);

    if (node) {
        node->m_flags &= ~flags;

        if (!(node->m_flags & ~AUTOCOMPLETE_FLAG_ONLINE) && CGAutoCompleteName::s_useContext) {
            CGAutoCompleteName::m_list.DeleteNode(node);
        }
    }

    return 1;
}

static void AutoCompleteNameQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    WOWGUID none = WOWGUID();
    const char* name = reinterpret_cast<const char*>(g_nameDBCache.GetRecord(guid.m_guid, none, nullptr, nullptr, false));

    if (!name) {
        return;
    }

    AUTOCOMPLETE_NAMENODE* node = FindNodeByGuid(guid);

    if (node) {
        SStrCopy(node->m_name, name, 305);
    }
}

void CGAutoCompleteName::RefreshName(const WOWGUID& guid) {
    const char* name = reinterpret_cast<const char*>(g_nameDBCache.GetRecord(guid.m_guid, guid, AutoCompleteNameQueryCallback, nullptr, false));

    if (!name) {
        return;
    }

    AUTOCOMPLETE_NAMENODE* node = FindNodeByGuid(guid);

    if (node) {
        SStrCopy(node->m_name, name, 305);
    }
}

AUTOCOMPLETE_NAMENODE* CGAutoCompleteName::AddPlayerToList(const uint32_t& presenceId, uint32_t flags, uint32_t lastUsed, const char* name) {
    AUTOCOMPLETE_NAMENODE* node = new (SMemAlloc(sizeof(AUTOCOMPLETE_NAMENODE), typeid(AUTOCOMPLETE_NAMENODE).name(), -2, 0x8)) AUTOCOMPLETE_NAMENODE;
    node->m_presenceId = 1;
    *reinterpret_cast<uint32_t*>(&node->m_guid) = presenceId;

    if (name) {
        SStrCopy(node->m_name, name, 305);
    } else {
        node->m_name[0] = '\0';
    }

    if (node->m_lastUsed != lastUsed) {
        node->m_lastUsed = lastUsed;
        SortNameNode(node);
    }

    node->m_flags = flags | AUTOCOMPLETE_FLAG_BNET;
    SortNameNode(node);
    return node;
}

int32_t CGAutoCompleteName::AddFlags(const uint32_t& presenceId, uint32_t flags, int32_t add, const char* name) {
    if (!presenceId) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    AUTOCOMPLETE_NAMENODE* node = FindNodeByPresenceId(presenceId);

    if (node) {
        return ApplyNodeFlags(node, flags, add, name);
    }

    return CGAutoCompleteName::AddPlayerToList(presenceId, flags, add ? FrameTime::s_curTimeMs : 0, name) != nullptr;
}

static int32_t Script_GetAutoCompleteResults(lua_State* L) {
    if (!lua_isstring(L, 1) || !lua_isnumber(L, 2) || !lua_isnumber(L, 3) || !lua_isnumber(L, 4)) {
        luaL_error(L, "Usage: GetAutoCompleteResults(text, includeBitField, excludeBitField, numReturns[, cursorPosition[, allowFullMatch]])");
        return 0;
    }

    const char* text = lua_tolstring(L, 1, nullptr);
    uint32_t include = static_cast<uint32_t>(lua_tonumber(L, 2));
    uint32_t exclude = static_cast<uint32_t>(lua_tonumber(L, 3));
    int32_t numReturns = static_cast<int32_t>(lua_tonumber(L, 4));
    int32_t cursor;

    if (!lua_isnumber(L, 5) || (cursor = static_cast<int32_t>(lua_tonumber(L, 5))) < 0 || cursor > static_cast<int32_t>(SStrLenUTF8(text))) {
        cursor = SStrLenUTF8(text);
    }

    bool allowFullMatch = lua_toboolean(L, 6) != 0;
    return CGAutoCompleteName::GetMatchingResults(L, text, include, exclude, numReturns, cursor, allowFullMatch);
}

static int32_t Script_GetAutoCompletePresenceID(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: GetAutoCompletePresenceID(\"name\")");
        return 0;
    }

    uint32_t presenceId;

    if (!CGAutoCompleteName::GetPresenceID(lua_tolstring(L, 1, nullptr), &presenceId)) {
        return 0;
    }

    lua_pushnumber(L, presenceId);
    return 1;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "GetAutoCompleteResults", &Script_GetAutoCompleteResults },
    { "GetAutoCompletePresenceID", &Script_GetAutoCompletePresenceID },
};

void AutoCompleteRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void AutoCompleteUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
