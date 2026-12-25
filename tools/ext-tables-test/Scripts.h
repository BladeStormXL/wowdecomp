#pragma once

#include <functional>
#include <string>
#include "game/extensions/Common.h"

// What the cases share: scripts of the context in place, the log of the client, and what a call of the tables must leave
// as it found it.

/// Runs a script, as the code of the client or with the taint of an addon.
void Run(const char* source, const char* taint = nullptr);
void Run(const std::string& source, const char* taint = nullptr);
/// A global: -12345 when it is no number, and for a string the name of its type.
double Number(const char* name);
std::string String(const char* name);

/// How many lines of the log hold `text`.
int Logged(const char* text);
void PrintLog(const char* text);
void ClearLog();

void WriteFile(const std::string& path, const char* text);

bool SameTaint(const ExtensionTables::Taint& a, const ExtensionTables::Taint& b);

/// The function of a global, kept by the code of the client.
uint64_t KeepGlobal(const char* name);
/// The number of the widget a global holds.
uint64_t WidgetOfGlobal(const char* name);
/// The name of the taint of the code that runs, or "none".
int ClientTaint(lua_State* L);

/// Calls `call` with a finalizer of an addon due at the next allocation: nothing is raised, no finalizer runs inside,
/// the frames, the stack, the taint and the threshold of the collector are as found, and the finalizer runs later, once.
/// The finalizer calls GcCount, which ClientGcCount is registered as.
void Armed(const char* name, const char* finalizer, const std::function<void()>& call);
int ClientGcCount(lua_State* L);

/// The Lua of the context without memory: every block that would grow is refused, until it is put back.
void MemoryOut();
void MemoryBack();
