#include "game/sound/voice/VoiceChat.h"
#include <cstdint>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "game/entities/objects/WGUID.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/ScriptEvents.h"
#include "third-party/lua-5.1/src/lua.h"

namespace {

// The saved settings call their handlers while the client starts, before it has a connection: nothing is sent then.
bool s_initialized;

// True once voice has been on in this run: from then on the two settings are sent to the server as they are, and before
// that as two zeros.
bool s_voiceWasOn;

int32_t CVarInt(const char* name) {
    const CVar* var = CVar::Lookup(name);
    return var ? var->m_intValue : 0;
}

void SendSettings(bool voice, bool microphone) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_VOICE_SESSION_ENABLE));
    msg.Put(static_cast<uint8_t>(voice));
    msg.Put(static_cast<uint8_t>(microphone));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t PushNil(lua_State* L) {
    lua_pushnil(L);
    return 1;
}

int32_t PushNothing(lua_State*) {
    return 0;
}

// No device is open.
int32_t PushNoDevice(lua_State* L) {
    lua_pushnumber(L, -1.0);
    return 1;
}

int32_t Script_VoiceEnumerateOutputDevices(lua_State* L) {
    return lua_isnumber(L, 1) ? PushNil(L) : 0;
}

int32_t Script_GetNumVoiceSessions(lua_State* L) {
    lua_pushnumber(L, 0.0);
    return 1;
}

// A unit that is a player answers nil: it is in no voice session.
int32_t Script_GetVoiceStatus(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        return 0;
    }

    WOWGUID guid = WOWGUID();
    CGChat::ChatTokenToGUID(lua_tolstring(L, 1, nullptr), guid);
    return guid ? PushNil(L) : 0;
}

int32_t Script_UnitIsTalking(lua_State* L) {
    return lua_isstring(L, 1) ? PushNil(L) : 0;
}

// 0 or less leaves the active channel, which always works; no other session exists.
int32_t Script_SetActiveVoiceChannelBySessionID(lua_State* L) {
    if (!lua_isnumber(L, 1) || static_cast<int32_t>(lua_tonumber(L, 1)) > 0) {
        return PushNil(L);
    }

    CGChat::ClearActiveVoiceChannel();
    lua_pushnumber(L, 1.0);
    return 1;
}

const FrameScript_Method s_scriptFunctions[] = {
    { "VoiceEnumerateOutputDevices", &Script_VoiceEnumerateOutputDevices },
    { "VoiceEnumerateCaptureDevices", &PushNothing },
    { "VoiceSelectOutputDevice", &PushNothing },
    { "VoiceSelectCaptureDevice", &PushNothing },
    { "VoiceGetCurrentOutputDevice", &PushNoDevice },
    { "VoiceGetCurrentCaptureDevice", &PushNoDevice },
    { "GetVoiceStatus", &Script_GetVoiceStatus },
    { "GetNumVoiceSessions", &Script_GetNumVoiceSessions },
    { "GetVoiceSessionInfo", &PushNil },
    { "GetVoiceCurrentSessionID", &PushNil },
    { "SetActiveVoiceChannelBySessionID", &Script_SetActiveVoiceChannelBySessionID },
    { "GetNumVoiceSessionMembersBySessionID", &PushNothing },
    { "GetVoiceSessionMemberInfoBySessionID", &PushNothing },
    { "VoiceIsDisabledByClient", &PushNil },
    { "UnitIsTalking", &Script_UnitIsTalking },
};

// Marks the whole message as read.
int32_t DropMessage(void*, NETMESSAGE, uint32_t, CDataStore* msg) {
    msg->m_read = msg->m_size;
    return 1;
}

const NETMESSAGE s_droppedMessages[] = {
    SMSG_VOICE_SESSION_ROSTER_UPDATE,
    SMSG_VOICE_SESSION_LEAVE,
    SMSG_VOICE_SET_TALKER_MUTED,
    SMSG_VOICE_PARENTAL_CONTROLS,
    SMSG_AVAILABLE_VOICE_CHANNEL,
    SMSG_COMSAT_RECONNECT_TRY,
    SMSG_COMSAT_DISCONNECT,
    SMSG_COMSAT_CONNECT_FAIL,
    SMSG_VOICESESSION_FULL,
    SMSG_VOICE_CHAT_STATUS,
};

} // namespace

void VoiceChat::Initialize() {
    s_voiceWasOn = CVarInt("EnableVoiceChat") != 0;
    s_initialized = true;
}

void VoiceChat::SendSessionEnable() {
    SendSettings(s_voiceWasOn && CVarInt("EnableVoiceChat"), s_voiceWasOn && CVarInt("EnableMicrophone"));
}

void VoiceChat::RegisterScriptFunctions() {
    for (const FrameScript_Method& function : s_scriptFunctions) {
        FrameScript_RegisterFunction(function.name, function.method);
    }
}

void VoiceChat::UnregisterScriptFunctions() {
    for (const FrameScript_Method& function : s_scriptFunctions) {
        FrameScript_UnregisterFunction(function.name);
    }
}

void VoiceChat::RegisterMessageHandlers() {
    for (NETMESSAGE message : s_droppedMessages) {
        ClientServices::SetMessageHandler(message, DropMessage, nullptr);
    }
}

void VoiceChat::ClearMessageHandlers() {
    for (NETMESSAGE message : s_droppedMessages) {
        ClientServices::ClearMessageHandler(message);
    }
}

bool VoiceChat::EnableVoiceChatHandler(CVar*, const char*, const char* value, void*) {
    const bool enabled = SStrToInt(value) != 0;
    s_voiceWasOn = s_voiceWasOn || enabled;

    if (s_initialized && s_voiceWasOn) {
        SendSettings(enabled, CVarInt("EnableMicrophone") != 0);
    }

    if (CGGameUI::m_initialized) {
        FrameScript_SignalEvent(SCRIPT_EVENT_VOICE_CHAT_ENABLED_UPDATE, nullptr);
    }

    return true;
}

bool VoiceChat::EnableMicrophoneHandler(CVar*, const char*, const char* value, void*) {
    if (s_initialized && s_voiceWasOn) {
        SendSettings(CVarInt("EnableVoiceChat") != 0, SStrToInt(value) != 0);
    }

    return true;
}

bool VoiceChat::SelfMuteHandler(CVar*, const char*, const char*, void*) {
    Script_SendUniqueSignal(SCRIPT_EVENT_VOICE_SELF_MUTE);
    return true;
}

bool VoiceChat::VoiceChatModeHandler(CVar*, const char*, const char* value, void*) {
    if (SStrToInt(value) == 1) {
        Script_SendUniqueSignal(SCRIPT_EVENT_VOICE_SELF_MUTE);
    }

    return true;
}
