#pragma once

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/ui/script/Types.h"
#include "engine/platform/OsFile.h"
#include "engine/storm/stpl.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"

class CImVector;
struct MD5_CTX;
class CStatus;

struct EVENTLISTENERNODE : public TSLinkedNode<EVENTLISTENERNODE> {
    FrameScript_Object* object;
};

struct FrameScript_EventObject : public TSHashObject<FrameScript_EventObject, HASHKEY_CONSTSTRI> {
    public:
    TSList<EVENTLISTENERNODE> m_listeners;
    TSList<EVENTLISTENERNODE> m_unregisterListeners;
    TSList<EVENTLISTENERNODE> m_registerListeners;
    int64_t m_timeUsed;
    uint32_t m_signalCount;
    uint32_t m_pendingSignalCount;

    FrameScript_EventObject();
    ~FrameScript_EventObject();
};

extern TSHashTable<FrameScript_EventObject, HASHKEY_CONSTSTRI> s_scriptEventsHash;
extern double s_scriptTimeDivisor;
extern int32_t s_inErrorHandler;
extern int32_t s_errorHandlerRef;
extern int32_t s_errorHandlerFunc;
extern const luaL_Reg s_extraFuncs[];

int32_t FrameScript_CompileFunction(const char* name, const char* wrapper, const char* body, CStatus* status);
void FrameScript_CreateEvents(const char** names, uint32_t count);
void FrameScript_Destroy();
void FrameScript_Execute(const char* source, const char* filename, const char* taint);
void FrameScript_Execute(int32_t function, FrameScript_Object* object, int32_t argCount, const char* taint, FrameScript_EventObject* event);
int32_t FrameScript_ExecuteBuffer(const char* buffer, size_t bytes, const char* bufferName, CStatus* status, const char* wrapper);
int32_t FrameScript_ExecuteFile(const char* filename, const char* wrapper, MD5_CTX* md5, CStatus* status);
void FrameScript_Flush();
int32_t FrameScript_GetColor(lua_State* L, int32_t index, CImVector& color);
int32_t FrameScript_GetColorNoAlpha(lua_State* L, int32_t index, CImVector& color);
lua_State* FrameScript_GetContext();
const char* FrameScript_GetCurrentObject(lua_State* L, int32_t level);
char* FrameScript_GetCurrentFunction(lua_State* L, char* buffer, uint32_t bufferLen);
int32_t FrameScript_GetErrorHandlerReference();
void FrameScript_GetEventCPUUsage(const char* name, double* time, uint32_t* count);
TSList<EVENTLISTENERNODE>* FrameScript_GetEventListeners(const char* name);
uint32_t FrameScript_GetPluralIndex(int32_t count);
double FrameScript_GetScriptCPUUsage();
const char* FrameScript_GetText(const char* token, int32_t count, FRAMESCRIPT_GENDER gender);
// The same text for a caller that formats it: a text that a script replaced is given only if it takes the arguments
// of the text the game defined, else that one is given.
const char* FrameScript_GetFormat(const char* token, int32_t count, FRAMESCRIPT_GENDER gender);
/** Notes the texts the interface of the game just defined, before any addon runs: FrameScript_GetFormat then gives the
 *  present value of a text only while it takes the arguments the noted one takes. */
void FrameScript_CaptureStockTexts();
int32_t FrameScript_GetTotalMemoryUsed();
int32_t FrameScript_GetVariable(const char* name, const char*& value);
int32_t FrameScript_HookWrapper(lua_State* L);
int32_t FrameScript_Initialize(int32_t profile);
int32_t FrameScript_LoadVariables(const char* filename, CStatus* status);
void FrameScript_MemoryCleanup();
void FrameScript_PackVariable(lua_State* L, const char* name, int32_t depth, char* buffer, uint32_t bufferLen);
int32_t FrameScript_PrintVariable(HOSFILE file, const char* name);
void FrameScript_RegisterFunction(const char* name, lua_CFunction function);
void FrameScript_RegisterScriptEvent(FrameScript_Object* object, FrameScript_EventObject* event);
void FrameScript_ReleaseFunction(int32_t function);
void FrameScript_ResetCPUUsage();
void FrameScript_SetPluralRule(PLURAL_RULE rule);
void FrameScript_SignalEvent(uint32_t index, const char* format, ...);
void FrameScript_SignalEvent(uint32_t index, lua_State* L, int32_t argCount);
char* FrameScript_Sprintf(lua_State* L, int32_t index, char* buffer, uint32_t bufferLen);
void FrameScript_UnregisterFunction(const char* name);
void FrameScript_UnregisterScriptEvent(FrameScript_Object* object, FrameScript_EventObject* event);

/** Called at the end of FrameScript_Initialize with each new context, before anything of the interface runs. Null: none. */
void FrameScript_SetContextCallback(void (*callback)(lua_State* L));
/** Called at the end of FrameScript_Destroy, once the context is closed and none is in place. Null: none. */
void FrameScript_SetContextClosedCallback(void (*callback)());
/** How many indexes the event table in place has; 0 when there is none. */
uint32_t FrameScript_GetEventCount();
/** The index of an event of the table in place, by name without case, or -1. `hint` is looked at first; -1 for none. */
int32_t FrameScript_GetEventIndex(const char* name, int32_t hint);
void SetDecimalConversion(int32_t convert);
void vFrameScript_SignalEvent(uint32_t index, const char* format, va_list args);
