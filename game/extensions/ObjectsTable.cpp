#include "game/extensions/Common.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ecs/Ecs.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lgc.h"
#include "third-party/lua-5.1/src/lobject.h"
#include "third-party/lua-5.1/src/lstate.h"
#include "third-party/lua-5.1/src/ltable.h"
#include <cstring>
#include <memory>
#include <string>
#include <vector>

// The table "objects": values of the DLL that scripts hold, with methods in C.
//
// An object is a userdata that holds its number and nothing else a script or the DLL could use. Two tables of the
// registry go with the list of the objects, by slot: `live` finds the userdata of a number and is weak, so that the
// collector takes an object away from it in the very step that picks it, with its entry; the next object of the slot
// makes the entry again. `held` keeps those the DLL holds and has an entry for each slot, false when nothing is held
// there: holding and releasing an object allocate nothing. The slots are used again, so the tables are as large as the
// most objects there were at once.

namespace ExtensionTables {
    // What a userdata takes. The collector works by the bytes allocated, and each finalizer costs it more than its
    // bytes say: with the eight bytes of the number alone it falls behind a script that makes objects in a loop.
    constexpr size_t OBJECT_BYTES = 64;

    struct Type {
        std::string name;
        std::vector<HostFunction*> methods;
        std::vector<std::string> methodNames;
        void (*ended)(uint64_t object);
        int meta; // the metatable, in the registry of the context in place; LUA_NOREF until the first object
    };

    struct Object {
        uint64_t number; // 0: the slot is free
        uint64_t holds;
        uint32_t type;
    };

    static std::vector<Type> s_types;
    // Never freed and never moved: the closures of the methods hold their addresses.
    static std::vector<std::unique_ptr<HostFunction>> s_methods;
    static std::vector<Object> s_objects;
    static std::vector<uint32_t> s_objectsFree;
    static size_t s_sweepAt;
    static int s_live = LUA_NOREF;
    static int s_held = LUA_NOREF;

    static Table* Registered(lua_State* L, int ref) {
        return hvalue(luaH_getnum(hvalue(registry(L)), ref));
    }

    // The entry of a slot. In `held` it is there from the first object of the slot on; in `live` it is nil, to be read
    // only, once the collector has taken the object.
    static TValue* Entry(lua_State* L, int ref, uint32_t slot) {
        return const_cast<TValue*>(luaH_getnum(Registered(L, ref), static_cast<int>(slot) + 1));
    }

    // The userdata of a slot in use; null once the collector has picked it. A context that closes picks them all
    // without a look at the weak tables: the mark on the userdata itself tells.
    static const TValue* LiveValue(uint32_t slot) {
        const TValue* value = Entry(FrameScript_GetContext(), s_live, slot);
        return ttisuserdata(value) && !testbit(uvalue(value)->marked, FINALIZEDBIT) ? value : nullptr;
    }

    static Object* Find(uint64_t number) {
        if (!number || !OnMainThread() || !FrameScript_GetContext()) {
            return nullptr;
        }

        uint32_t slot = NumberSlot(number);
        return slot < s_objects.size() && s_objects[slot].number == number && LiveValue(slot) ? &s_objects[slot] : nullptr;
    }

    // The object is over: its number stands for nothing before the DLL is told.
    static void End(uint32_t slot) {
        uint64_t number = s_objects[slot].number;
        void (*ended)(uint64_t object) = s_types[s_objects[slot].type - 1].ended;
        s_objects[slot].number = 0;
        s_objectsFree.push_back(slot);

        if (ended && Serving()) {
            ended(number);
        }
    }

    // The finalizer of every object, a function of the client no script can reach.
    static int ObjectOver(lua_State* L) {
        uint64_t number = 0;

        if (lua_type(L, 1) == LUA_TUSERDATA && lua_objlen(L, 1) == OBJECT_BYTES) {
            memcpy(&number, lua_touserdata(L, 1), sizeof(number));
        }

        uint32_t slot = NumberSlot(number);

        if (number && slot < s_objects.size() && s_objects[slot].number == number) {
            End(slot);
        }

        return 0;
    }

    // Ends the objects the collector has picked and not finalized. Most would be told a moment later; one whose
    // finalizer could not be called, for want of stack in the script it interrupted, would never be.
    static void Sweep() {
        size_t count = s_objects.size();

        for (uint32_t slot = 0; slot < count; slot++) {
            if (s_objects[slot].number && !LiveValue(slot)) {
                End(slot);
            }
        }

        size_t used = s_objects.size() - s_objectsFree.size();
        s_sweepAt = used < 512 ? 1024 : used * 2;
    }

    // ---- The table

    static uint32_t ApiAddType(const char* name, const ext_method* methods, uint32_t count, void (*ended)(uint64_t object)) {
        if (!OnMainThread() || !name || !*name || (count && !methods)) {
            return 0;
        }

        for (const Type& type : s_types) {
            if (type.name == name) {
                return 0;
            }
        }

        for (uint32_t i = 0; i < count; i++) {
            if (!methods[i].name || !*methods[i].name || !methods[i].fn) {
                return 0;
            }

            for (uint32_t j = 0; j < i; j++) {
                if (!strcmp(methods[i].name, methods[j].name)) {
                    return 0;
                }
            }
        }

        Type type = { name, {}, {}, ended, LUA_NOREF };

        for (uint32_t i = 0; i < count; i++) {
            auto method = std::make_unique<HostFunction>();
            method->name = type.name + "." + methods[i].name;
            method->fn = methods[i].fn;
            method->user = methods[i].user;
            type.methods.push_back(method.get());
            type.methodNames.push_back(methods[i].name);
            s_methods.push_back(std::move(method));
        }

        s_types.push_back(std::move(type));
        return static_cast<uint32_t>(s_types.size());
    }

    // The methods stand in a table of their own: whatever the name of one, it is no metamethod.
    static void MakeMetatable(lua_State* L, Type& type) {
        lua_createtable(L, 0, 3);
        lua_pushstring(L, "__index");
        lua_createtable(L, 0, static_cast<int>(type.methods.size()));

        for (size_t i = 0; i < type.methods.size(); i++) {
            lua_pushstring(L, type.methodNames[i].c_str());
            PushHostFunction(L, *type.methods[i]);
            lua_rawset(L, -3);
        }

        lua_rawset(L, -3);
        lua_pushstring(L, "__gc");
        lua_pushcclosure(L, ObjectOver, 0);
        lua_rawset(L, -3);
        lua_pushstring(L, "__metatable");
        lua_pushboolean(L, 0);
        lua_rawset(L, -3);
        type.meta = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    static void MakeTables(lua_State* L) {
        if (s_live == LUA_NOREF) {
            lua_createtable(L, 0, 0);
            lua_createtable(L, 0, 1);
            lua_pushstring(L, "__mode");
            lua_pushstring(L, "v");
            lua_rawset(L, -3);
            lua_setmetatable(L, -2);
            s_live = luaL_ref(L, LUA_REGISTRYINDEX);
        }

        if (s_held == LUA_NOREF) {
            lua_createtable(L, 0, 0);
            s_held = luaL_ref(L, LUA_REGISTRYINDEX);
        }
    }

    struct Create {
        Type* type;
        uint64_t number;
        bool done;
    };

    static void CreateBody(lua_State* L, void* user) {
        Create* create = static_cast<Create*>(user);
        int place = static_cast<int>(NumberSlot(create->number)) + 1;

        if (!lua_checkstack(L, 8)) {
            return;
        }

        MakeTables(L);

        if (create->type->meta == LUA_NOREF) {
            MakeMetatable(L, *create->type);
        }

        lua_rawgeti(L, LUA_REGISTRYINDEX, s_live);
        lua_rawgeti(L, LUA_REGISTRYINDEX, s_held);

        // All that may run out of memory comes first, the metatable and its finalizer after: an object that was not
        // made whole is garbage as any other.
        for (int table = -2; table < 0; table++) {
            lua_pushboolean(L, 0);
            lua_rawseti(L, table - 1, place);
        }

        void* bytes = lua_newuserdata(L, OBJECT_BYTES);
        memset(bytes, 0, OBJECT_BYTES);
        memcpy(bytes, &create->number, sizeof(create->number));

        lua_rawgeti(L, LUA_REGISTRYINDEX, create->type->meta);
        lua_setmetatable(L, -2);
        lua_pushvalue(L, -1);
        lua_rawseti(L, -4, place);
        lua_rawseti(L, -2, place);
        create->done = true;
    }

    static uint64_t ApiCreate(uint32_t type) {
        lua_State* L = OnMainThread() ? FrameScript_GetContext() : nullptr;

        if (!L || !type || type > s_types.size()) {
            return 0;
        }

        if (s_objectsFree.empty() && s_objects.size() >= s_sweepAt) {
            Sweep();
        }

        size_t slot = s_objectsFree.empty() ? s_objects.size() : s_objectsFree.back();
        Create create = { &s_types[type - 1], NewNumber(slot), false };

        if (!create.number) {
            return 0;
        }

        // Made as the code of the client, whoever asks: the metatable and the methods serve every script after.
        Taint found = TaintSetAside();
        int top = lua_gettop(L);
        bool made = Guarded(L, CreateBody, &create) && create.done;
        lua_settop(L, top);
        TaintSet(found);

        if (!made) {
            return 0;
        }

        Object object = { create.number, 1, type };

        if (slot == s_objects.size()) {
            s_objects.push_back(object);
        } else {
            s_objectsFree.pop_back();
            s_objects[slot] = object;
        }

        return create.number;
    }

    static uint64_t ApiFromScript(void* state, int index, uint32_t type) {
        lua_State* L = OfContext(state);

        if (!L || !StackIndex(L, index)) {
            return 0;
        }

        // Read in place: nothing is pushed, so no taint moves and no metamethod has a say.
        const TValue* value = StackValue(L, index);

        if (!ttisuserdata(value) || uvalue(value)->len != OBJECT_BYTES) {
            return 0;
        }

        uint64_t number = 0;
        memcpy(&number, rawuvalue(value) + 1, sizeof(number));
        const Object* object = Find(number);
        return object && object->type == type && luaO_rawequalObj(LiveValue(NumberSlot(number)), value) ? number : 0;
    }

    static void RoomBody(lua_State* L, void* user) {
        *static_cast<bool*>(user) = lua_checkstack(L, 1) != 0;
    }

    static int ApiPush(void* state, uint64_t object) {
        lua_State* L = OfContext(state);
        bool room = false;

        if (!L || !Find(object) || !Guarded(L, RoomBody, &room) || !room) {
            return 0;
        }

        setobj2s(L, L->top, LiveValue(NumberSlot(object)));
        L->top++;
        return 1;
    }

    static int ApiAlive(uint64_t object) {
        return Find(object) != nullptr;
    }

    static int ApiHold(uint64_t object) {
        Object* found = Find(object);

        if (!found) {
            return 0;
        }

        if (found->holds++ == 0) {
            lua_State* L = FrameScript_GetContext();
            uint32_t slot = NumberSlot(object);
            TValue* held = Entry(L, s_held, slot);
            *held = *LiveValue(slot);
            luaC_barriert(L, Registered(L, s_held), held);
        }

        return 1;
    }

    static void ApiRelease(uint64_t object) {
        Object* found = Find(object);

        if (!found || !found->holds) {
            return;
        }

        if (--found->holds == 0) {
            TValue* held = Entry(FrameScript_GetContext(), s_held, NumberSlot(object));
            held->value.b = 0;
            held->tt = LUA_TBOOLEAN;
            held->taint = nullptr;
        }
    }

    // ---- The end of a context, and of the DLL

    static void ForgetTables() {
        s_live = LUA_NOREF;
        s_held = LUA_NOREF;

        for (Type& type : s_types) {
            type.meta = LUA_NOREF;
        }
    }

    static void ForgetObjects() {
        s_objects.clear();
        s_objectsFree.clear();
        s_sweepAt = 0;
    }

    // The finalizers have run while the context closed. What is left had none: an object made by a finalizer of a
    // script in that very close, or one whose finalizer could not be called.
    void ObjectsContextClosed() {
        ForgetTables();

        for (uint32_t slot = 0; slot < s_objects.size(); slot++) {
            if (s_objects[slot].number) {
                End(slot);
            }
        }

        ForgetObjects();
    }

    static void UnrefAllBody(lua_State* L, void*) {
        if (!lua_checkstack(L, 2)) {
            return;
        }

        luaL_unref(L, LUA_REGISTRYINDEX, s_live);
        luaL_unref(L, LUA_REGISTRYINDEX, s_held);

        for (const Type& type : s_types) {
            luaL_unref(L, LUA_REGISTRYINDEX, type.meta);
        }
    }

    // The DLL goes: a script that still holds an object finds methods that raise, and nobody is told of its end.
    void ObjectsForget() {
        StopServing();

        for (const auto& method : s_methods) {
            method->fn = nullptr;
            method->user = nullptr;
            method->generation++;
        }

        if (lua_State* L = FrameScript_GetContext()) {
            int top = lua_gettop(L);
            Guarded(L, UnrefAllBody, nullptr);
            lua_settop(L, top);
        }

        ForgetTables();
        ForgetObjects();
        s_types.clear();
    }

    const ext_objects_api g_objects = {
        sizeof(ext_objects_api),
        EXT_OBJECTS_VERSION,
        ApiAddType,
        ApiCreate,
        ApiFromScript,
        ApiPush,
        ApiAlive,
        ApiHold,
        ApiRelease,
    };
}
