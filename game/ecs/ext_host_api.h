#ifndef EXT_HOST_API_H
#define EXT_HOST_API_H

#include "ext_api.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * For the one DLL the client loads by itself: WarcraftXL64.dll, in the folder of the executable. It is optional. It
 * gets this table once, in ext_host_start, and loads the extensions (ext_api.h) with it: where they are, their
 * manifests, their order and their settings are its own business.
 * The 64 of its name leaves WarcraftXL.dll to a 32-bit client that shares the folder.
 *
 * Every function of the table is called on the main thread, the one that calls ext_host_start; from another thread it
 * does nothing and answers null or 0. One exception: in_host_code answers for the thread that calls it. The `log` of
 * an extension table (ext_api.h) may be called from any thread too, so the function given to set_log runs on any thread.
 *
 * The client does not guard its calls into this DLL. A fault in ext_host_start, in ext_host_stop or in a function
 * given to set_call, set_log, set_frame or set_stage is not caught: it ends the client like a fault of its own.
 */

#define EXT_HOST_ABI 1u

/*
 * Stages of the life of the client, told once each and in this order. Others may be added: ignore those you do not know.
 *
 * EXT_HOST_STAGE_ARCHIVES: the archives are about to be opened, nothing can be read from them yet. By then the client
 * has read Config.wtf and the RunOnce files, settled the locale and opened Data\base.MPQ once: whoever wants to change
 * those acts in ext_host_start.
 * EXT_HOST_STAGE_ENGINE: the engine starts. Archives and settings are read, there is no graphics device yet.
 * EXT_HOST_STAGE_CLOSING: the client starts to close. The script system, the graphics device and the archives are
 * still there and go right after: what `get` returned works for the last time during this call. The world of the game
 * and the game interface are there only when the client closes from inside the world; after a normal exit of the game
 * the world was left before. So the state of the world is saved at
 * EXT_LIFE_WORLD_LEAVE or here, whichever comes first.
 * After it only the extension tables answer (open, close, is_running and the functions of ext_api.h), until
 * ext_host_stop has returned. When the client closes from inside the world, the LEAVE and WORLD_LEAVE of the tables
 * still open come after this stage: what `get` returned is dead in them.
 * A client that gives up during its start may never tell it.
 */
enum {
    EXT_HOST_STAGE_ARCHIVES = 1,
    EXT_HOST_STAGE_ENGINE = 2,
    EXT_HOST_STAGE_CLOSING = 3
};

/*
 * Every call into an extension goes through this function, one call for one batch: call thunk(data) and return 1, or
 * 0 when the extension faulted. A fault while in_host_code answers 1 is the client's: let it through.
 */
typedef int32_t (*ext_host_call_fn)(const ext_api* table, void (*thunk)(void* data), void* data);
/*
 * A line an extension logs. `name` is the one its table was opened with; `text` is one line; both are valid during the
 * call. It runs on the thread that called `log`, any thread, and two threads may be in it at once. A line of another
 * thread may still arrive just after close of its table has returned: `table` is then an address and nothing more.
 * In the same way another thread may still enter this function just after set_log has replaced it: keep it callable
 * until your threads are stopped.
 */
typedef void (*ext_host_log_fn)(const ext_api* table, const char* name, int32_t level, const char* text);
typedef void (*ext_host_frame_fn)(void);
typedef void (*ext_host_stage_fn)(uint32_t stage);

/* The table. It grows at its end only: struct_size says how far it goes. */
typedef struct ext_host_api {
    uint32_t struct_size;
    uint32_t abi; /* EXT_HOST_ABI */

    /* One table for an extension. `name`: [a-z0-9_-], 1 to 31 characters, not open yet; null otherwise. */
    const ext_api* (*open)(const char* name);
    /*
     * Removes all the table registered: at once outside a phase, at the next BeginFrame inside one. No callback of
     * the extension is made, before or after. The table must not be used after the call, with one allowance: its
     * memory and its address stay, used by no other table, until ext_host_stop has returned, so a `log` that a thread
     * of the extension still calls through it is dropped and nothing else.
     */
    void (*close)(const ext_api* table);
    /* 0 once a callback of the table faulted: it gets no more calls and is still to be closed. */
    int32_t (*is_running)(const ext_api* table);

    /* Null: the default, which just calls. */
    void (*set_call)(ext_host_call_fn call);
    /*
     * Where the `log` of the tables goes. Null: the default, the client's own Logs\Extensions.log. The lines of the
     * client itself, such as the one about a DLL that is not loaded, always go to that file and never to `log`.
     */
    void (*set_log)(ext_host_log_fn log);
    /*
     * Called once in every frame at BeginFrame, after the removals, in the world or not, login screen included.
     * Outside a phase: close there is immediate. Null: the default, none.
     *
     * No taint of a script is in place during the call: a frame starts outside every script, and where one starts
     * while a script runs the client sets the taint aside around the call and puts it back after.
     */
    void (*set_frame)(ext_host_frame_fn frame);
    /*
     * 1 while a function of an extension table, the table of entities of ext_api.h, runs for the calling thread. Any
     * thread. It covers the functions of that table only, not those of the other tables: this one, and the ones `get`
     * returns.
     */
    int32_t (*in_host_code)(void);
    /*
     * Called once for each stage that comes after this call; a stage already passed is not told again. Null: none.
     *
     * No taint of a script is in place during the call, for any stage: the first two are told before a script
     * context exists, and the closing one once the loop of the client has ended, outside every script.
     */
    void (*set_stage)(ext_host_stage_fn stage);

    /*
     * A table of the client by its name, one for each subject, each with its own version. Null when this client does
     * not have it or has another version. What is returned stays valid until the call of EXT_HOST_STAGE_CLOSING has
     * returned, and no longer than ext_host_stop when that stage is never told.
     */
    const void* (*get)(const char* name, uint32_t version);
} ext_host_api;

/* The size of a table whose last used function is `member`: test it against struct_size. */
#define EXT_HOST_NEEDS(member) ((uint32_t)(offsetof(ext_host_api, member) + sizeof(((ext_host_api*)0)->member)))

/* ---- Sizes, x64. A packing option of your compiler that changes one of them stops the build here. */

EXT_SIZE_IS(ext_host_api, 80);

/* ---- What the DLL exports. */

/*
 * Required. Called once, on the main thread, early in the start of the client: the world of entities exists, no archive
 * is open, there is no window. `api` stays valid until ext_host_stop has returned. Return 1 to stay.
 *
 * Test the table first: return 0 when `abi` is not EXT_HOST_ABI or when struct_size is smaller than what you use
 * (EXT_HOST_NEEDS). A larger struct_size is a newer client and is fine.
 *
 * Return 0 to leave, your own threads stopped: the client then puts set_call, set_log, set_frame and set_stage back to
 * their defaults, closes every table you left open and unloads the DLL. It does the same for a DLL without this export.
 * ext_host_stop is not called in either case.
 */
EXT_EXPORT int32_t ext_host_start(const ext_host_api* api);

/*
 * Optional. Called once when the client ends, on the main thread, before the world of entities is destroyed: the
 * tables still answer. Unload your extensions and stop your threads; the client then closes what is left open and
 * unloads the DLL. A client that ends on a fatal error does not call it.
 *
 * Once it has returned nothing of the client may be called, not even the `log` of a table, open or closed, from any
 * thread: every thread of yours and of your extensions is stopped by then. The same holds once ext_host_start has
 * returned 0. A DLL that has threads therefore exports ext_host_stop.
 */
EXT_EXPORT void ext_host_stop(void);

#ifdef __cplusplus
}
#endif

#endif
