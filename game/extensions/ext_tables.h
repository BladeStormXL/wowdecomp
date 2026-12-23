#ifndef EXT_TABLES_H
#define EXT_TABLES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The tables the client gives to its extension host DLL behind get(name, version) of ext_host_api.h. The first is
 * "lua", with the version its section names. This header stands alone.
 *
 * Every function is called on the main thread, the one that calls ext_host_start; from another thread it does nothing
 * and answers 0, null or -1. The few exceptions say so.
 *
 * Strings are the client's own bytes, zero-terminated unless a length is given. A function pointer given to the client
 * is null to remove it. When the DLL is unloaded the client forgets every function it was given: a script that still
 * holds one of its Lua functions gets a script error.
 *
 * The tables serve until the call of EXT_HOST_STAGE_CLOSING has returned. The client then forgets every function it
 * was given, and each function of a table does nothing and answers 0, null or -1.
 *
 * A table grows at its end only: struct_size says how far it goes.
 */

/* The version to ask `get` for, and the one each table carries. */
#define EXT_LUA_VERSION 1u

/* ---- "lua", version 1: the Lua of the client as it is, and the things a DLL cannot do by itself. */

/*
 * A function the client calls from Lua. `state` is a frame of its own: the arguments are 1 to top. It answers how many
 * values, from the top, are its results; or -1 to raise the value on top as a script error.
 */
typedef int (*ext_lua_fn)(void* state, void* user);

typedef struct ext_lua_api {
    uint32_t struct_size;
    uint32_t version;

    /* The script context in place, null when there is none. It changes at each load of the interface. */
    void* (*state)(void);

    /* lua.h, same meaning, same indexes. Those that push, set or convert may raise a script error: see `protect`. */
    int (*top)(void* state);
    void (*set_top)(void* state, int index);
    int (*check_stack)(void* state, int extra);
    int (*type)(void* state, int index);
    int (*to_boolean)(void* state, int index);
    double (*to_number)(void* state, int index);
    const char* (*to_lstring)(void* state, int index, size_t* length);
    int (*next)(void* state, int index);
    void (*raw_geti)(void* state, int index, int n);
    void (*raw_set)(void* state, int index);
    void (*set_field)(void* state, int index, const char* key);
    void (*push_nil)(void* state);
    void (*push_boolean)(void* state, int value);
    void (*push_number)(void* state, double value);
    void (*push_lstring)(void* state, const char* bytes, size_t length);
    void (*create_table)(void* state, int array, int records);

    /*
     * Raises a script error; does not return. The message gets the "file:line:" of the nearest script on the call
     * stack, the one that called the registered function. Only from inside `protect`: the jump goes to it over the
     * frames of your function, without running the destructors of their C++ objects.
     */
    void (*error)(void* state, const char* message);

    /*
     * Calls fn(state, user) under lua_pcall, through a C function of the client. The top `args` values are its
     * arguments and are removed. Answers the number of results, now on top; or -1 with the error value on top, also
     * when `fn` answers -1 or more results than its stack holds. A wrong use (no function, `args` below 0 or above the
     * top) answers -1 with a message on top and calls nothing. Leaves the taint as it found it. Nests.
     */
    int (*protect)(void* state, int args, ext_lua_fn fn, void* user);

    /* Nonzero when no taint of an addon is on the code that runs. */
    int (*is_secure)(void* state);

    /*
     * Runs fn(user) as the code of the client: the taint is set aside and cannot rise while it runs, a finalizer that
     * runs during a push included, then it is put back as found. `fn` must return: no script error may leave it.
     */
    void (*as_own)(void (*fn)(void* user), void* user);
} ext_lua_api;

/* ---- Sizes, x64. A packing option of your compiler that changes one of them stops the build here. */

#define EXT_TABLE_SIZE_IS(type, size) typedef char type##_size_is_##size[sizeof(type) == (size) ? 1 : -1]

EXT_TABLE_SIZE_IS(ext_lua_api, 176);

/* The size of a table whose last used function is `member`: test it against struct_size. */
#define EXT_TABLE_NEEDS(type, member) ((uint32_t)(offsetof(type, member) + sizeof(((type*)0)->member)))

#ifdef __cplusplus
}
#endif

#endif
