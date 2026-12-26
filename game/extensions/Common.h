#pragma once

// Inner header of the tables.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>
#include "game/extensions/Tables.h"
#include "third-party/lua-5.1/src/lua.h"

class FrameScript_Object;
struct lua_TValue;

namespace ExtensionTables {
    // True on the main thread while the tables serve: every function of a table that belongs to the main thread tests
    // it first, and does nothing once the client closes.
    bool OnMainThread();
    // True while the tables serve, for the functions any thread may call.
    bool Serving();
    // The client closes, or the DLL goes: the tables answer nothing from here on.
    void StopServing();

    // The calls that are running, on any thread, of a function that reads the archives or calls the DLL: the client waits
    // for them before it closes its archives and the DLL goes.
    class RunningCalls {
        public:
        struct Scope {
            RunningCalls& m_calls;

            explicit Scope(RunningCalls& calls) : m_calls(calls) {
                calls.m_running.fetch_add(1);
            }

            Scope(const Scope&) = delete;
            Scope& operator=(const Scope&) = delete;

            ~Scope() {
                this->m_calls.m_running.fetch_sub(1);
            }
        };

        // Waits for those counted before the tables stopped, five seconds at most, as for the log function; one that
        // comes later finds the tables stopped. False when one is still running.
        bool End() {
            auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(5);

            while (this->m_running.load() > 0) {
                if (std::chrono::steady_clock::now() > limit) {
                    return false;
                }

                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }

            return true;
        }

        private:
        std::atomic<int> m_running;
    };

    // Reads a file of the client whole, as it is stored. Answers EXT_FILE_OK or why not.
    int ReadClientFile(const char* name, uint32_t maxSize, std::vector<uint8_t>& bytes);

    // The taint of the code that runs, as the three globals of the Lua of the client hold it.
    struct Taint {
        const char* tainted;
        int expected;
        int closure;
    };

    inline Taint TaintNow() {
        return { lua_tainted, lua_taintexpected, lua_taintedclosure };
    }

    inline void TaintSet(const Taint& taint) {
        lua_tainted = taint.tainted;
        lua_taintexpected = taint.expected;
        lua_taintedclosure = taint.closure;
    }

    // No taint, and none can rise, since a value read or a closure entered only taints while a native scope is counted.
    // Alone it is for a call into the client that handles the taint itself; anything that pushes uses Aside.
    inline Taint TaintSetAside() {
        Taint found = TaintNow();
        TaintSet({ nullptr, 0, 0 });
        return found;
    }

    // The call of a function of "xml" that runs, the innermost one; null when none does. It is put back with the taint,
    // so that no script error leaves one that is over.
    struct XmlCall;
    extern XmlCall* g_xmlCall;

    // The code of the client, for pushes and writes: the taint is set aside and, in the same time, no finalizer runs,
    // since the collector is stopped. What is pushed is clean, and no script of an addon runs without its taint.
    // Uses nest. `L` is the script context, or null when there is none.
    struct Aside {
        Taint taint;
        uintptr_t threshold;
        lua_State* L;
        int depth;
        XmlCall* xmlCall;
    };

    Aside AsideBegin(lua_State* L);
    void AsideEnd(const Aside& aside);
    // True while a taint is set aside.
    bool AsideActive();
    // After a call that may have run a script, which may have started the collector again: stops it again while a
    // taint is set aside.
    void AsideKeep();
    // Runs fn(user) between AsideBegin and AsideEnd. A script error that crosses it is caught, all is put back as
    // found, and the error goes on its way.
    void RunAside(void (*fn)(void* user), void* user);
    // Runs fn(user) with the script errors raised on any state that runs, the context or a coroutine, caught here: false
    // when one was, with its text, and every state as found. Inside RunAside.
    bool CatchEverywhere(void (*fn)(void* user), void* user, std::string& text);
    // Calls a function of the DLL for Lua, on the state Lua gave. On a coroutine a script error that crosses the call
    // is caught, all is put back as found at the call, and the error goes on its way.
    int CallHost(lua_State* L, ext_lua_fn fn, void* user);

    // A function of the DLL a script can hold. It is never freed and never moves: the Lua closures hold its address. A
    // closure also holds the generation it was made for, so that the one of a function since removed or replaced calls
    // nothing.
    struct HostFunction {
        std::string name;
        ext_lua_fn fn = nullptr;
        void* user = nullptr;
        uint64_t generation = 0;
    };

    // Pushes the closure of the client that calls it. Two free slots of the stack; raises when the memory runs out.
    void PushHostFunction(lua_State* L, const HostFunction& function);

    // Raises `message` as a script error with the position of the nearest script on the call stack. Does not return.
    int RaiseAtScript(lua_State* L, const char* message);

    // `state` when it is the script context in place or one of its coroutines, on the main thread; null otherwise.
    lua_State* OfContext(void* state);
    // True when `index` names a place of the stack of `L`: no pseudo-index, nothing above the top.
    bool StackIndex(lua_State* L, int index);
    // The value at such an index, in place.
    const lua_TValue* StackValue(lua_State* L, int index);
    // Runs fn(L, user) with the collector stopped, so that no finalizer of a script runs in it, and with a script
    // error raised on `L` caught: false when one was, the stack and the taint then as found. The collector is put
    // back at the very threshold found.
    bool Guarded(lua_State* L, void (*fn)(lua_State* L, void* user), void* user);

    // A number that stands for something of the client in the hands of the DLL: a slot in its low bits and, above,
    // a count that never comes back, shared by every kind of number. Never 0; 0 when the slot is out of range.
    const uint32_t NUMBER_SLOT_BITS = 24;
    uint64_t NewNumber(size_t slot);

    inline uint32_t NumberSlot(uint64_t number) {
        return static_cast<uint32_t>(number & ((1u << NUMBER_SLOT_BITS) - 1));
    }

    extern const ext_lua_api g_lua;
    extern const ext_interface_api g_interface;
    extern const ext_net_api g_net;
    extern const ext_files_api g_files;
    extern const ext_widgets_api g_widgets;
    // The number of the table "widgets" for an object, a new one the first time; 0 for null and when none is left.
    uint64_t WidgetNumber(FrameScript_Object* object);
    // The object of such a number; null once it is destroyed.
    FrameScript_Object* WidgetObject(uint64_t number);

    extern const ext_objects_api g_objects;
    extern const ext_xml_api g_xml;
    extern const ext_progress_api g_progress;
    extern const ext_shaders_api g_shaders;
    extern const ext_looks_api g_looks;

    // What each table drops when the DLL goes.
    void InterfacePublish();
    void InterfaceForget();
    void NetForget();
    void FilesForget();
    void WidgetsPublish();
    void WidgetsForget();
    void ObjectsForget();
    void XmlPublish();
    void XmlForget();

    // The script context has closed: what was kept of it, functions, widgets and objects, is forgotten.
    void KeptContextClosed();
    void WidgetsContextClosed();
    void ObjectsContextClosed();
    void XmlContextClosed();
    void ProgressForget();
    void ShadersForget();
    void LooksForget();
}
