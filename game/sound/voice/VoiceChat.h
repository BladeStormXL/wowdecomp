#ifndef WOW_SOURCE_GAME_SOUND_VOICE_VOICECHAT_H
#define WOW_SOURCE_GAME_SOUND_VOICE_VOICECHAT_H

// The client has no voice chat. The interface and the servers still name it: its Lua functions and console variables
// answer as a client with voice turned off, and its server messages are read and dropped.

struct CVar;

namespace VoiceChat {

// Called once at start, after the console variables are loaded and the client services are up.
void Initialize();

// The message a client sends when it enters the world: the two settings, or two zeros when voice was never on in this
// run.
void SendSessionEnable();

void RegisterScriptFunctions();
void UnregisterScriptFunctions();
void RegisterMessageHandlers();
void ClearMessageHandlers();

bool EnableVoiceChatHandler(CVar* var, const char* oldValue, const char* value, void* arg);
bool EnableMicrophoneHandler(CVar* var, const char* oldValue, const char* value, void* arg);
bool SelfMuteHandler(CVar* var, const char* oldValue, const char* value, void* arg);
bool VoiceChatModeHandler(CVar* var, const char* oldValue, const char* value, void* arg);

} // namespace VoiceChat

#endif
