#ifndef EXT_TABLES_H
#define EXT_TABLES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The tables the client gives to its extension host DLL behind get(name, version) of ext_host_api.h: "lua",
 * "interface", "net", "files", "progress" and "shaders", each with the version its section names. This header stands
 * alone.
 *
 * Every function is called on the main thread, the one that calls ext_host_start; from another thread it does nothing
 * and answers 0, null or -1. The few exceptions say so.
 *
 * Strings are the client's own bytes, zero-terminated unless a length is given. A function pointer given to the client
 * is null to remove it. When the DLL is unloaded the client forgets every function it was given: a script that still
 * holds one of its Lua functions gets a script error.
 *
 * The tables serve until the call of EXT_HOST_STAGE_CLOSING has returned. The client then forgets every function it
 * was given, and each function of a table does nothing and answers 0, null, -1 or EXT_FILE_NOT_FOUND.
 *
 * A table grows at its end only: struct_size says how far it goes.
 */

/* The version to ask `get` for, and the one each table carries. */
#define EXT_LUA_VERSION 1u
#define EXT_INTERFACE_VERSION 2u
#define EXT_NET_VERSION 1u
#define EXT_FILES_VERSION 2u
#define EXT_PROGRESS_VERSION 1u
#define EXT_SHADERS_VERSION 1u

/* ---- "lua", version 1: the Lua of the client as it is, and the things a DLL cannot do by itself. */

/*
 * A function the client calls from Lua. `state` is a frame of its own: the arguments are 1 to top. It answers how many
 * values, from the top, are its results; or -1 to raise the value on top as a script error.
 *
 * `state` is the state Lua called it on. Inside a coroutine that is the coroutine, not the context in place that
 * `state` of this table answers: values are read and pushed on the one, an event is signalled on the other.
 *
 * Which functions of this table may raise a script error, a jump that must only start under `protect`:
 *   never: state, top, set_top, type, to_boolean, to_number, raw_geti, push_nil, push_boolean, push_number, is_secure;
 *   when the memory runs out only: check_stack, which answers 0 for a stack it will not grow to;
 *   raw_set, when the key is nil or NaN, or when the memory runs out;
 *   `next`, when the key on top is not one of the table;
 *   push_lstring, create_table, and to_lstring on a number, which it turns into a string in place: each may run a
 *   step of the collector, and so the finalizer of a script, which may raise anything; push_lstring and
 *   create_table, and raw_set and set_field when they make a table grow, also raise for a size no block of the client
 *   can hold (16 MB of bytes, of slots of a table);
 *   set_field, when the value at `index` is not a table, when the memory runs out, and whatever the metatable of
 *   the table raises when it has one;
 *   error, always.
 * Inside `as_own` no finalizer runs: there the collector raises nothing, the other causes stay.
 *
 * next and raw_set want a table at `index`, raw_geti too: nothing checks it.
 *
 * Raise an error only on the state your function was given, or on the one `state` answers: the client follows an
 * error on these two and on no other, a coroutine kept from an earlier call included.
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
     * top) answers -1 with a message on top and calls nothing; a null state, or a stack that cannot grow by three
     * more values, answers -1 with nothing pushed. `fn` gets the state given here. Leaves the taint as it
     * found it, also when the error came out of an `as_own` inside `fn`. Nests.
     */
    int (*protect)(void* state, int args, ext_lua_fn fn, void* user);

    /* Nonzero when no taint of an addon is on the code that runs. */
    int (*is_secure)(void* state);

    /*
     * Runs fn(user) as the code of the client, for what it pushes and writes: the taint is set aside and cannot rise,
     * and no finalizer runs, since the collector is stopped until `fn` returns; then all is put back as found. What
     * `fn` pushes is clean. Nests, inside a load notice too.
     *
     * A script that `fn` runs keeps the usual rules: one run by `execute` or by an event is tainted by the functions
     * of an addon it calls, and the metatable of an addon that `set_field` runs is run with the taint of the addon.
     *
     * `fn` must return: no script error may leave it. Call `protect` inside it, around whatever may raise:
     *     as_own(Work, state);   and in Work:   if (protect(state, 0, Push, 0) < 0) { ... the error is on top ... }
     * From a frame or a notice nothing catches an error and it ends the client. When one does leave `fn`, raised on
     * the state of the function that called as_own or on the context, the taint and the collector are put back as
     * found before it goes on.
     */
    void (*as_own)(void (*fn)(void* user), void* user);
} ext_lua_api;

/* ---- "interface", version 2: functions, events and loads. */

#define EXT_INTERFACE_GLUE 1u  /* login and character screens */
#define EXT_INTERFACE_GAME 2u  /* game interface, each reload included */
#define EXT_INTERFACE_ADDON 4u /* the files of one addon */

typedef struct ext_interface_api {
    uint32_t struct_size;
    uint32_t version;

    /*
     * A global function, written without taint into every new context when it is made, written again over the
     * functions of the client just before the first file of the glue and of the game interface, and at once into the
     * context in place. The name is copied. The client pushes a C function of its own that calls `fn`; when `fn`
     * answers -1, it raises the value on top as the script error. `fn` runs unprotected: call `protect` of "lua" first
     * thing in it. Again with the same name: replaces it, and a script that kept the old function gets a script error
     * when it calls it. Null: removes it, unless a script has put something else under the name; the function of the
     * client that had this name comes back at the next load only. 1, or 0 (no name, or nothing to remove).
     */
    int (*register_function)(const char* name, ext_lua_fn fn, void* user);

    /*
     * `fn` is called each time the event table of the glue or of the game interface is about to be created, with the
     * names of the client; it may put another array and another count in place, longer, the names of the client first
     * and unmoved (the same pointers). The client copies the added names: the array and its names are yours and are
     * read during the call only. A null or empty added name makes an index without an event. An array that does not
     * follow this is refused whole, with a line in the log of the client.
     */
    void (*set_event_names)(void (*fn)(uint32_t where, const char* const** names, uint32_t* count));

    /*
     * The index of an event in the table in place, by name without case; -1 when it is not there. `hint`: the last
     * answer, looked at first; -1 for none. It changes between the glue and the game interface.
     */
    int32_t (*event_index)(const char* name, int32_t hint);

    /*
     * Signals an event to the frames that registered it. `state` is the context in place (`state` of "lua"); on its
     * stack the name of the event then its arguments, `count` counting both; they stay there. Nothing is done for
     * another state, an index out of the table or a count the stack does not hold. A function called on a coroutine
     * got another state: it pushes the event on `state()` of "lua".
     */
    void (*signal_event)(void* state, uint32_t index, int count);

    /*
     * Called before the first file of a load (`after` 0) and after the last one (1), registered functions in place,
     * as the code of the client, as inside `as_own` of "lua": the taint of an addon is set aside and no finalizer
     * runs during the call. What the call leaves on the stack of the context is removed. `addon` is null when `where`
     * is not EXT_INTERFACE_ADDON.
     */
    void (*set_load)(void (*fn)(uint32_t where, int after, const char* toc, const char* addon));

    /*
     * Runs a script without taint; `name` is its chunk name. An error goes where a script error of the interface
     * goes. Nothing is done without a context.
     */
    void (*execute)(const char* source, const char* name);
} ext_interface_api;

/* ---- "net", version 1: the messages the client does not know. */

/* The longest body `send` takes: with the four bytes of the opcode, what a size on two bytes can say. */
#define EXT_NET_SEND_MAX 0x7FFBu

typedef struct ext_net_api {
    uint32_t struct_size;
    uint32_t version;

    /* The first opcode the table of the client does not hold. */
    uint32_t (*first_opcode)(void);

    /*
     * `fn` gets every whole message (two bytes of opcode at least) from first_opcode() on: its body after the opcode,
     * already marked read, valid during the call. Nonzero: taken; 0: dropped as without you. `time` is the time of
     * reception of the client. It outlives a connection.
     *
     * Size: the client reads a message of up to 0x7FFFFF bytes, on a size of two bytes up to 0x7FFF and of three
     * above; the body comes whole whatever the receives it was cut into.
     *
     * Inside a message that packs several (SMSG_MULTIPLE_PACKETS) the inner ones carry no length: for an opcode from
     * first_opcode() on, the body is all that follows in the pack, and nothing after it is read as a message.
     */
    void (*set_receive)(int (*fn)(uint32_t opcode, uint32_t time, const uint8_t* body, uint32_t size));

    /* Nonzero while a connection to a world server exists and can carry a message. */
    int (*connected)(void);

    /*
     * Sends the four bytes of `opcode` then the body. 1, or 0 when not connected, when `body` is null with a size, or
     * when the body is longer than EXT_NET_SEND_MAX: the message then needs a size on three bytes, which a server is
     * not known to read from a client.
     */
    int (*send)(uint32_t opcode, const void* body, uint32_t size);

    /*
     * Called when the client is about to ask the server for a new character, first thing, before its own message is
     * built: a message sent from it goes first. Test `connected`: the client gives up after it when it is not.
     */
    void (*set_character_create)(void (*fn)(void));
} ext_net_api;

/* ---- "files", version 2: the files of the client, read as they are, and the names it asks for. */

#define EXT_FILE_OK 0
#define EXT_FILE_NOT_FOUND 1 /* no such file, or the archives are not open yet */
#define EXT_FILE_TOO_LARGE 2 /* larger than `max_size`; nothing written */
#define EXT_FILE_NOT_READ 3  /* size unknown, or not read whole; nothing written */

/*
 * EXT_FILE_NOT_READ is rare: when a file inside an archive cannot be read, a damaged archive for instance, the client
 * usually shows its own error and ends, for `read` as for its own reads.
 */

/* For `read` and `exists`: the file of this very name on the disk or in the archives; the resolver and the provider are not asked. */
#define EXT_FILE_RAW 1u

/* The size of `other` in a resolver of names, zero included. */
#define EXT_FILE_NAME_SIZE 260u

/*
 * A resolver of names: the client is about to look for `name`. Write another name into `other`, zero-terminated, and
 * answer nonzero for the client to look for that one instead; answer 0 to change nothing. It may be called from any
 * thread and by two at once. `read` and `exists` called from inside it do not ask it again.
 */
typedef int (*ext_file_resolver)(const char* name, char* other, uint32_t size);

/*
 * A provider of files that are in no archive and on no disk: the client is about to look for `name`. Answer nonzero
 * when the file is yours, after one call of `write` with all of its bytes, or without a call for an empty file; the
 * client copies them during the call. Answer 0 and the client goes on to the disk and the archives. A null `write`
 * only asks whether the file is there. It may be called from any thread and by two at once. What it asks of `read`
 * and `exists` comes back neither to it nor to the resolver. Names come as the client writes them, here and in a
 * resolver: compare without regard to case, and take / for \.
 */
typedef int (*ext_file_provider)(const char* name, void (*write)(void* user, const void* bytes, uint32_t size), void* user);

typedef struct ext_files_api {
    uint32_t struct_size;
    uint32_t version;

    /*
     * The whole file, its bytes as they are stored, in one call of `write` (none for an empty file). Without
     * EXT_FILE_RAW it is the copy the client itself would open, the resolver and the provider asked. Any thread.
     *
     * `write` must not block: when the client closes it waits for a `read` still running on another thread before
     * its archives close, five seconds at most, and again when the host stops. A read that lasts longer uses archives that
     * are closed, which may crash; a DLL still inside one at the stop is left loaded.
     */
    int (*read)(const char* name, uint32_t flags, uint32_t max_size, void (*write)(void* user, const void* bytes, uint32_t size), void* user);

    /* Nonzero when the client would find the file; `flags` as for `read`. Any thread. */
    int (*exists)(const char* name, uint32_t flags);

    /*
     * One resolver for every name the client opens or looks for without naming an archive. A name of the code of the
     * interface (Interface\FrameXML, Interface\GlueXML) is only ever changed into another such name, and so never
     * into a loose file. Main thread; it returns once no thread is inside the old resolver. Never from a resolver.
     * The resolver must not block: every file the client opens waits for it, and so does this function.
     */
    void (*set_resolver)(ext_file_resolver fn);

    /*
     * One provider, asked after the resolver and with the name it gave, whenever the client opens a file or looks for
     * one without naming an archive. Never asked for the code of the interface (Interface\FrameXML, Interface\GlueXML),
     * by the name the client asks for or by the one the resolver gave. Main thread, never from a resolver or a
     * provider; it returns once no thread is inside the old provider. The provider must not block, as a resolver.
     */
    void (*set_provider)(ext_file_provider fn);
} ext_files_api;

/* ---- "progress", version 1: a window of the client that shows how far a job is. */

/*
 * Every function may be called from any thread, and two threads may be in them at once: `close` while an `update` runs is
 * safe. Not from DllMain: `open` and `close` wait for a thread that starts or ends, which Windows holds back until DllMain
 * returns. They work from ext_host_start on, before the game has a window or a graphics device and while it plays.
 *
 * The window lives and is drawn on a thread of its own: it needs no message of the thread that opened it, which may work
 * without a pause. Several may be open at once; each is placed a step beside the others.
 *
 * Its size: the client area, the part inside the frame, is 460 pixels wide at 96 dots per inch, more on a screen that is
 * scaled. It is 140 high with a heading, a message of one line and a line or a cancel button under the bar, 110 with a
 * message of one line and a line or a button, 90 with that message alone. A message of several lines makes the window
 * higher, up to half the screen; the rest of the text is cut. It never gets smaller. Its place: the middle of the screen
 * without the taskbar, of the screen the game is on once the game has a window.
 *
 * While the game has a window this one takes no focus, not even when it is clicked, and it stays above a game that fills
 * its screen.
 *
 * Closed by the player: the window goes, at once and for good. With EXT_PROGRESS_CANCEL, by its cancel button, the button
 * of its title bar or Escape: is_cancelled answers 1 from then on, and it is yours to stop the job. Without it, by the
 * button of its title bar only: the player no longer wants to see the window, is_cancelled still answers 0 and the job
 * goes on. The handle stays open in both cases, until `close`.
 *
 * What is still open when the call of EXT_HOST_STAGE_CLOSING has returned is closed by the client, and so is what the DLL
 * leaves open when it is unloaded.
 */

/* A window. 0 is none. A number is never used again. */
typedef uint64_t ext_progress_handle;

/* Flags of a description. */
#define EXT_PROGRESS_CANCEL 1u   /* a cancel button */
#define EXT_PROGRESS_NO_TOTAL 2u /* the bar never has a total, whatever the totals given: a part of it moves to and fro */

/*
 * What `open` shows. The texts are UTF-8, copied during the call, at most 8192 bytes of each. Each may be null: the title
 * and the label of the cancel button then get the default of the client, the others show nothing. A caller that has one
 * text gives it as `message`.
 */
typedef struct ext_progress_desc {
    uint32_t struct_size; /* sizeof(ext_progress_desc) */
    uint32_t flags;       /* EXT_PROGRESS_* */
    const char* title;    /* of the window */
    const char* heading;  /* larger, above the message */
    const char* message;  /* above the bar; \n starts a new line */
    const char* line;     /* one line under the bar, such as "12 of 40 files" */
    const char* cancel_label;
    uint32_t total; /* the steps of the job; 0: not known, as with EXT_PROGRESS_NO_TOTAL until an update gives a total */
} ext_progress_desc;

typedef struct ext_progress_api {
    uint32_t struct_size;
    uint32_t version;

    /*
     * Opens a window and returns once it exists. 0 when it cannot be made, or for a description that is null, smaller
     * than the one of this version, or with a flag that is not one of those above.
     */
    ext_progress_handle (*open)(const ext_progress_desc* desc);

    /*
     * `current` steps of `total` are done; `total` 0: not known. `message` and `line` replace the texts, null leaves each
     * as it is, "" empties it. It waits for nothing: the window shows the last state given, thirty times a second. 1; 0
     * for a handle that is not open.
     */
    int (*update)(ext_progress_handle handle, uint32_t current, uint32_t total, const char* message, const char* line);

    /* 1 once the player has cancelled, else 0; 0 for a handle that is not open. */
    int (*is_cancelled)(ext_progress_handle handle);

    /* Closes the window and returns once it is gone. 1; 0 for a handle that is not open. */
    int (*close)(ext_progress_handle handle);
} ext_progress_api;

/* ---- "shaders", version 1: the translated Direct3D 9 programs of the client. */

/*
 * The client draws with Vulkan. The Direct3D 9 programs of the game (.bls files) are translated once and kept in a pack,
 * Cache\Vulkan\Shaders.pack: the first start makes it from the .bls files of the open archives, behind a window, between
 * EXT_HOST_STAGE_ENGINE and the graphics device. A program the pack does not hold is translated by its first draw, which
 * waits for it. That is the case of the programs of a patch added after the pack was made, and of a file whose name is in
 * no "(listfile)" of the archives: one in a patch folder without that file, or one that only a provider of "files" knows.
 *
 * Every function may be called from any thread, from ext_host_start on.
 */

/* The most bytes of code of one program, and of a whole .bls file. */
#define EXT_SHADERS_CODE_MAX 0x10000u
#define EXT_SHADERS_FILE_MAX 0x1000000u

/* What `add` and `add_file` answer. */
#define EXT_SHADERS_NOTHING 0      /* null or empty arguments, no memory, or the client closes: some may be added */
#define EXT_SHADERS_ADDED 1        /* the pack holds them all, translated now or before */
#define EXT_SHADERS_REFUSED 2      /* the pack holds all but those `refused` was called for */
#define EXT_SHADERS_NOT_SHADERS 3  /* neither a program nor a whole .bls file; nothing added */
#define EXT_SHADERS_NOT_FOUND 4    /* no such file, or the archives are not open yet */
#define EXT_SHADERS_TOO_LARGE 5    /* more than EXT_SHADERS_FILE_MAX bytes; nothing added */
#define EXT_SHADERS_NOT_READ 6     /* the file cannot be read whole */

/* What `rebuild` answers; 0 when nothing is asked. */
#define EXT_SHADERS_THIS_START 1
#define EXT_SHADERS_NEXT_START 2

/* Flags of ext_shaders_info. */
#define EXT_SHADERS_READY 1u /* the pack was found or made; without it, it is still to be made at this start */
#define EXT_SHADERS_MADE 2u  /* it was made at this start */
#define EXT_SHADERS_AGAIN 4u /* `rebuild` was called for it and has not taken place */

typedef struct ext_shaders_info {
    uint32_t struct_size; /* sizeof(ext_shaders_info), set by you before the call */
    uint32_t flags;       /* EXT_SHADERS_READY and the others */
    uint32_t programs;    /* the distinct programs */
    uint32_t modules;     /* their translations: a program has one for each way it is drawn */
    uint32_t refused;     /* those of the modules that stand for a program that cannot be translated */
    uint32_t added;       /* those of the modules that are not in the file yet: the end of the client writes them */
    uint64_t bytes;       /* the size of the file */
} ext_shaders_info;

/*
 * Called for each program that cannot be translated, during `add` or `add_file` and on their thread. `permutation` is its
 * number in the .bls file, 0 for a program alone; `why` is a line in English, valid during the call.
 */
typedef void (*ext_shaders_refused)(void* user, uint32_t permutation, const char* why);

typedef struct ext_shaders_api {
    uint32_t struct_size;
    uint32_t version;

    /*
     * What the pack holds. 1, or 0 for a null structure or a size smaller than this one. It waits while the pack is
     * written, a few tenths of a second.
     */
    int (*info)(ext_shaders_info* info);

    /*
     * Asks for the pack to be made again from the archives. Until the call of EXT_HOST_STAGE_ENGINE has returned it is
     * made at this start: EXT_SHADERS_THIS_START, and what was added at this start stays. Later it is made at the next
     * start: EXT_SHADERS_NEXT_START; the pack in use does not change. 0 when the demand cannot be written in the Cache
     * folder.
     */
    int (*rebuild)(void);

    /*
     * Has the pack hold programs: the bytecode of one (vs_1_1 to vs_3_0, ps_1_1 to ps_3_0), or a whole .bls file. Each
     * is translated in the ways the client draws it, a pixel program with and without the alpha test, a vertex program
     * with the bones of a model in registers and in a buffer when it can draw one: no draw waits for it later. One way is
     * left to the first draw, a vertex program with clip planes.
     *
     * It only fills the pack. The program is drawn when the client loads the same bytes as a .bls file, from an archive
     * or from the provider of "files". The pack is lost with a new version of the client or a `rebuild`: call it at each
     * start, for a program that is there it costs a few microseconds.
     *
     * It works on the calling thread, a few milliseconds for a large program of the game: on the main thread during the game a
     * whole file is a pause that can be seen. `refused` may be null; it must not block, as `write` of "files".
     */
    int (*add)(const void* bytes, uint32_t size, ext_shaders_refused refused, void* user);

    /*
     * `add` for a .bls file by its name (Shaders\Pixel\ps_3_0\Name.bls), read as the client would: the resolver and the
     * provider of "files" are asked. From EXT_HOST_STAGE_ENGINE on for a file of the archives.
     */
    int (*add_file)(const char* name, ext_shaders_refused refused, void* user);
} ext_shaders_api;

/* ---- Sizes, x64. A packing option of your compiler that changes one of them stops the build here. */

#define EXT_TABLE_SIZE_IS(type, size) typedef char type##_size_is_##size[sizeof(type) == (size) ? 1 : -1]

EXT_TABLE_SIZE_IS(ext_lua_api, 176);
EXT_TABLE_SIZE_IS(ext_interface_api, 56);
EXT_TABLE_SIZE_IS(ext_net_api, 48);
EXT_TABLE_SIZE_IS(ext_files_api, 40);
EXT_TABLE_SIZE_IS(ext_progress_desc, 56);
EXT_TABLE_SIZE_IS(ext_progress_api, 40);
EXT_TABLE_SIZE_IS(ext_shaders_info, 32);
EXT_TABLE_SIZE_IS(ext_shaders_api, 40);

/* The size of a table whose last used function is `member`: test it against struct_size. */
#define EXT_TABLE_NEEDS(type, member) ((uint32_t)(offsetof(type, member) + sizeof(((type*)0)->member)))

#ifdef __cplusplus
}
#endif

#endif
