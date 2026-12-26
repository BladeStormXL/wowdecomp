#ifndef EXT_TABLES_H
#define EXT_TABLES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The tables the client gives to its extension host DLL behind get(name, version) of ext_host_api.h: "lua",
 * "interface", "net", "files", "widgets", "objects", "xml", "progress", "shaders" and "looks", each with the version its
 * section names. This header stands alone.
 *
 * Every function of "lua", "interface", "net", "files", "widgets", "objects", "xml" and "looks" is called on the main
 * thread, the one that calls ext_host_start; from another thread it does nothing and answers 0, null or -1. The few
 * exceptions say so.
 * The functions of "progress" and "shaders" may be called from any thread.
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
#define EXT_WIDGETS_VERSION 1u
#define EXT_OBJECTS_VERSION 1u
#define EXT_XML_VERSION 1u
#define EXT_PROGRESS_VERSION 1u
#define EXT_SHADERS_VERSION 1u
#define EXT_LOOKS_VERSION 1u

/* ---- "lua", version 1: the Lua of the client as it is, and the things a DLL cannot do by itself. */

/*
 * A function the client calls from Lua. `state` is a frame of its own: the arguments are 1 to top. It answers how many
 * values, from the top, are its results; or -1 to raise the value on top as a script error.
 *
 * `state` is the state Lua called it on. Inside a coroutine that is the coroutine, not the context in place that
 * `state` of this table answers: values are read and pushed on the one, an event is signalled on the other.
 *
 * Which functions of this table may raise a script error, a jump that must only start under `protect`:
 *   never: state, top, set_top, type, to_boolean, to_number, raw_geti, push_nil, push_boolean, push_number, is_secure,
 *   keep_function, call_function, drop_function, is_function, forward_function, get_global. is_function runs nothing
 *   of Lua that allocates. The others stop the collector while they work, so that no finalizer of a script runs inside
 *   them, and put it back at the very threshold found; when the memory runs out they answer 0 (get_global: -1) or do
 *   nothing.
 *   call_function and forward_function keep it stopped while `push` runs and let it run, at the threshold found,
 *   from the call of the kept function to its return, as for any script. Lua looks at the collector once
 *   more as a call returns: a finalizer that raises in that span, the return included, is an error of the call,
 *   answered 0 through the error handler, though the function may have run to its end;
 *   when the memory runs out only: check_stack, which answers 0 for a stack it will not grow to; protect, for the
 *   stack it grows. The errors of `fn` are its answer, and so is what a finalizer raises when the collector is
 *   looked at as `fn` returns: -1, though `fn` returned. It is -1 too, and `fn` is not called, when there is no
 *   memory for what its first use in a context makes;
 *   as_own raises nothing of its own, and passes on what `fn` lets through, which the text below forbids;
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
 * The collector takes its turn when a script calls a registered function or the method of an object, before `fn` runs,
 * and in what the scripts do themselves. What the functions of the tables allocate waits for one of these: a host that
 * makes many things in one function of set_frame, or in one `as_own`, has them all in memory until then.
 *
 * next and raw_set want a table at `index`, raw_geti too: nothing checks it.
 *
 * Raise an error only on the state your function was given, or on the one `state` answers: the client follows an
 * error on these two and on no other, a coroutine kept from an earlier call included.
 *
 * to_lstring on a number turns it into a string in place, on the stack. The string keeps the taint the number carried,
 * inside `as_own` too.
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
     * more values, answers -1 with nothing pushed. `fn` gets the state given here. Nests.
     *
     * The taint: found with one on the code that runs, it is left as found. Found without, and `fn` ended with one, by
     * a result or by an error: the code is left with that one, as after the protected call of the scripts. So a host
     * that read something of an addon inside `protect` runs on as tainted, and so does the script that called it.
     * Where no taint can rise (`as_own`, a load notice, the functions of set_frame and set_receive) nothing changes.
     * An error that leaves an `as_own` inside `fn` first puts the taint back as that `as_own` found it. A finalizer
     * that runs inside `fn` leaves none; one that raises is an error of `fn`, whose value carries the taint it has.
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

    /* ---- From here on: struct_size of 216 and more. A client that says 176 does not have them. */

    /*
     * Keeps the value at `index` when it can be called: a function, or a table or a userdata whose metatable holds
     * a function under `__call`. The metatable is read raw, one hidden behind `__metatable` too, and no metamethod
     * runs. It is kept with the security it has at this moment: the taint of the code that runs just after the
     * value was copied or, when that is none, the one the value itself carries; so an addon's when the code or the
     * value is tainted, none otherwise. It is the same where the taint of the code is set aside: inside `as_own`, in
     * a load notice, in the functions of set_frame and set_receive. There the taint of a container is not seen: a
     * clean value reached through a table that an addon chose is kept clean. Keep such a value outside `as_own`,
     * where reading the table taints the code. Answers a number that stands for it, never the
     * same number twice, never 0; or 0 when the value at `index` is none of these, when `index` names no place of
     * the stack (pseudo-indexes are refused), when `state` is not of the context in place, or when the memory runs
     * out. `state` may be a coroutine. The taint of the code that runs is left as found. In what follows "the kept
     * function" is this value, whatever its kind.
     *
     * A table or a userdata whose `__call` is gone when it is called: an ordinary script error of that call.
     *
     * All that is kept is forgotten when the context closes, at each load of the interface, and when the DLL goes:
     * the numbers are then unknown for good.
     */
    uint64_t (*keep_function)(void* state, int index);

    /*
     * Calls a kept function on the context in place, whatever state the caller runs on. `push` is called once with
     * the context, inside the protected call: it pushes the arguments and answers how many they are, the top values;
     * null for no argument. The stack `push` is given holds one value, the kept function at index 1: it leaves that
     * one in place, pushes above it, and may read and write nothing else of the context. It raises an error only on
     * the state it is given, never on the one its caller was given, which may be a coroutine.
     *
     * Answers 1 when the function returned, and 0 in two ways. Nothing was called and no handler is told: `kept` is
     * unknown, dropped or of a context that is gone, or the stack has no room for the call before `push` is called.
     * Or the error went to the error handler of the interface, as an error of any script of a frame does: the
     * function raised; `push` raised or let an error through, answered -1 with the error value on top, or answered
     * more values than its stack holds; or the stack has no room left after what `push` pushed. The memory running
     * out is a 0 no handler is told of, whenever it happens. The results of the function are dropped. Nothing stays
     * on the stack.
     *
     * Security. A function kept with a taint runs with that taint, whatever the taint in place. A function kept
     * without one changes nothing: the taint in place at the call stays, so the function runs secure only when no
     * taint is in place, and a function of the client called by way of tainted code runs tainted. `push` runs with
     * the same taint, and what it pushes carries it. After the call the taint is what it was before, in every case,
     * inside `as_own` and `protect` too.
     *
     * No global is set for the call: no `this`, `event` or `arg1`. The function may drop itself, keep and drop
     * others, and call others, while it runs.
     */
    int (*call_function)(uint64_t kept, int (*push)(void* state, void* user), void* user);

    /* Forgets a kept function; one that runs goes on to its end. An unknown number does nothing. */
    void (*drop_function)(uint64_t kept);

    /*
     * 1 when the value at `index` of `state` is the very one `kept` keeps, by raw equality: the same function, the
     * same table, the same userdata. 0 for another value, a closure of the same code included, for an unknown or
     * dropped number, a state that is not of the context in place, an index that names no place of the stack.
     * `state` may be a coroutine. Raises nothing, runs no script, pushes nothing and leaves the taint as it was.
     */
    int (*is_function)(uint64_t kept, void* state, int index);

    /*
     * call_function, with the values of `from` from the index `first` to its top passed after those `push` pushed,
     * as they are: any type, nil too, the same tables and functions, each copy with the taint of its value. None
     * when `first` is past the top. `from` is the state of the registered function that runs, the context or a
     * coroutine of it, and `first` an index as that function sees them: the values are copied before the protected
     * call is entered. The copies taint neither each other nor the code that runs. A function of a script learns the
     * taint of a value when it reads it, as with any argument. A function of the client that reads its arguments
     * in place, as nearly all do, learns nothing: it runs with the taint the call began with, whatever they carry.
     *
     * `push` sees the very stack it sees under call_function: the kept function at index 1 and nothing else. The
     * forwarded values are not on it. It raises an error only on the state it is given, never on `from`.
     *
     * `from` is as found afterwards, its top, its values and their taint, also when the function raised. 0, nothing
     * called and no handler told, when `from` is null or not of the context in place, when `first` is below 1, and
     * when the stack of the context has no room for the values before `push` is called. When the room is missing
     * after what `push` pushed, the 0 goes through the error handler; the other answers are those of call_function.
     */
    int (*forward_function)(uint64_t kept, int (*push)(void* state, void* user), void* user, void* from, int first);

    /* ---- From here on: struct_size of 224 and more. */

    /*
     * Pushes the value of the global `name` of the context in place, read raw: no metamethod runs. Answers its Lua
     * type; for a global that is absent, nil is pushed and the answer is 0. `state` may be a coroutine; the globals
     * are those of the context, never the environment of a function. It needs one free slot on the stack, which you
     * ask for with check_stack.
     *
     * -1 with nothing pushed: `name` is null, the key cannot be made because the memory runs out, `state` is null or
     * not of the context in place. Raises nothing, and runs neither a script nor a finalizer.
     *
     * Security. The same as a script that reads the global: the value on the stack keeps the taint it carries, and
     * the code that runs takes that taint. Where the taint of the code is set aside (`as_own`, a load notice, the
     * functions of set_frame and set_receive) the code takes none, as for every read there: the value on the stack
     * still carries its own, but bytes taken from it with to_lstring and pushed again are clean. Read a global outside
     * `as_own` when its text goes back to a script.
     */
    int (*get_global)(void* state, const char* name);
} ext_lua_api;

/* ---- "interface", version 2: functions, events and loads. */

#define EXT_INTERFACE_GLUE 1u  /* login and character screens */
#define EXT_INTERFACE_GAME 2u  /* game interface, each reload included */
#define EXT_INTERFACE_ADDON 4u /* the files of one addon */

typedef struct ext_interface_api {
    uint32_t struct_size;
    uint32_t version;

    /*
     * Which functions of this table may raise a script error:
     *   never: set_event_names, event_index, set_load, execute, where an error of the script goes to the error
     *   handler of the interface, and register_function, which writes with the collector stopped, so that no
     *   finalizer of a script runs inside it, and answers 0 when the memory runs out;
     *   signal_event: when the memory runs out, and when a step of the collector falls due while the client
     *   prepares the call of a handler, outside any protected call, and runs the finalizer of a script that raises.
     *   Inside `as_own` of "lua" no finalizer runs. The errors of the handlers go to the error handler.
     */

    /*
     * A global function, written without taint into every new context when it is made, written again over the
     * functions of the client just before the first file of the glue and of the game interface, and at once into the
     * context in place. The name is copied. The client pushes a C function of its own that calls `fn`; when `fn`
     * answers -1, it raises the value on top as the script error. `fn` runs unprotected: call `protect` of "lua" first
     * thing in it. Again with the same name: replaces it, and a script that kept the old function gets a script error
     * when it calls it. Null: removes it, unless a script has put something else under the name; the function of the
     * client that had this name comes back at the next load only. 1, or 0: no name, nothing to remove, or something to
     * register for which the memory ran out, and then nothing changed. A removal does not fail: when the memory runs
     * out in it, what the scripts find under the name may stay, and raises a script error when it is called.
     *
     * "Table.Name", in a client that gives the table "objects": the entry `Name` of the global table `Table`. One dot,
     * with a text on each side; any other name with a dot answers 0. The table is made, without taint, when the global
     * is absent. A global that is not a table is left alone: the answer is 0 and nothing changed. Without a script
     * context the answer is 1, and a line goes to the log of the client if it turns out so when the entry is written.
     * Everything is read and written raw. A removal leaves the table, and leaves the entry too when a script has put
     * something else there.
     *
     * The two writings, when the context is made and before the first file of the glue or of the game interface, both
     * come before any file of the interface; nothing is written at the load of an addon.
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
     * No taint is in place during the call, also when the message is handled while a script runs: the client sets
     * the taint aside around it and puts it back after.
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

/* ---- "widgets", version 1: the frames, regions, fonts, animations and animation groups behind the script tables. */

/*
 * A widget is a number, never an address: one for an object as long as it lives, never given again to another
 * object, never 0. It is dead when the object is destroyed, when the context closes (each load of the interface)
 * and when the DLL goes. On a dead number, a number made up, or one of another kind, every function answers 0 or
 * null: a check tells them apart, not luck.
 *
 * Every function is called on the main thread. From another thread and after the closing stage each answers 0 or
 * null and does nothing.
 *
 * No function of this table ever raises a script error. from_script, alive, type, is_type, name, parent, shown,
 * visible, scale and alpha run nothing of Lua that allocates. push and rect stop the collector while they work, so
 * that no finalizer of a script runs inside them, put it back at the very threshold found, and answer 0 when the
 * memory runs out.
 *
 * What a function reads is what the script method of the same name answers at that moment; where the object has no
 * such method the answer is 0 or null.
 */
typedef struct ext_widgets_api {
    uint32_t struct_size;
    uint32_t version;

    /*
     * The frame, region (texture, font string, title region), font, animation, animation group or control point
     * behind the script table at `index`; 0 when there is none. The rule is the one of the methods for `self`: a table
     * that holds its object at the key 0, of one of these types. It raises nothing, runs no metamethod and leaves the
     * taint as found. `state` may be a coroutine; a null state, one that is not of the context in place, and an index
     * that names no place of the stack (pseudo-indexes are refused) answer 0.
     */
    uint64_t (*from_script)(void* state, int index);

    /*
     * Pushes the script table of the widget on `state`, which may be a coroutine: the very table the scripts hold.
     * 1, or 0 with nothing pushed: a dead widget, a state that is not of the context in place, a stack that cannot
     * grow. The value pushed carries the taint of the code that runs, as any value pushed.
     */
    int (*push)(void* state, uint64_t widget);

    /* 1 while the number stands for an object. */
    int (*alive)(uint64_t widget);

    /* What GetObjectType answers: "Frame", "Button", "Texture", "FontString", "Font", "AnimationGroup"... Valid for good. */
    const char* (*type)(uint64_t widget);

    /* What IsObjectType answers, the types it comes from included; the case is ignored. A null type: 0. */
    int (*is_type)(uint64_t widget, const char* type);

    /* What GetName answers, null for none. Valid until the object is renamed or dead: copy it to keep it. */
    const char* (*name)(uint64_t widget);

    /* What GetParent answers: the frame of a region, the group of an animation, the region of a group; 0 for none and for a font. */
    uint64_t (*parent)(uint64_t widget);

    /* IsShown and IsVisible, 1 or 0: frames, textures and font strings. 0 for the others. */
    int (*shown)(uint64_t widget);
    int (*visible)(uint64_t widget);

    /*
     * What GetRect answers, in the units of GetLeft: left, bottom, width, height. A null pointer is not written.
     * 1, or 0 with nothing written: not a region, or a region whose place is not known (no anchor).
     *
     * A layout that is pending is done first, as the methods do. It can run OnSizeChanged scripts, and so change or
     * destroy widgets, the asked one included: then 0. Look every number you hold up again after this call.
     * The taint is left as found. The collector is stopped while the layout runs, these scripts included: an error
     * of such a script goes to the error handler, and nothing is raised.
     */
    int (*rect)(uint64_t widget, float* left, float* bottom, float* width, float* height);

    /* What GetEffectiveScale answers: frames. 0 for the others. */
    float (*scale)(uint64_t widget);

    /* What GetAlpha answers: frames, textures, font strings and fonts. 0 for the others. */
    float (*alpha)(uint64_t widget);
} ext_widgets_api;

/* ---- "objects", version 1: values of yours that scripts hold, with methods in C. */

/* A method. `fn` is called as a registered function is, by object:Name(...): the object is at index 1. */
typedef struct ext_method {
    const char* name;
    ext_lua_fn fn;
    void* user;
} ext_method;

/*
 * An object is a number for you and a userdata for the scripts. It lives while you hold it or while a script holds it.
 * The number is never an address, never 0 and never given again; the count is the one of the widgets and of the kept
 * functions. From the moment the collector has picked the object it is over: alive, push, hold and from_script answer
 * 0, even before `ended` is called.
 *
 * For a script, type() of an object is "userdata" and getmetatable() answers false; no field of it can be written, and
 * its methods are functions of C. The metatable and the methods carry no taint, whoever used them first.
 *
 * No function of this table ever raises a script error or runs a script. from_script, alive, hold and release allocate
 * nothing in Lua. create and push may: they stop the collector while they work, so that no finalizer of a script runs
 * inside them, put it back at the very threshold found, and answer 0 when the memory runs out. The taint of the code
 * that runs is left as found by all of them.
 */
typedef struct ext_objects_api {
    uint32_t struct_size;
    uint32_t version;

    /*
     * A type of objects, with or without a script context. The name and the methods are copied, `methods` may be null
     * when `count` is 0. Answers its number, good until the DLL goes, through every load of the interface; or 0: an
     * empty name or one already used, a method without a name or a function, the same method twice. A method is no
     * metamethod, whatever its name.
     *
     * `ended`, which may be null, is called once for each object that is over. It can come long after the last hold and
     * the last script let go, when the collector gets there, and at the latest when the script context closes. It can
     * come from inside any call that allocates in Lua, `create` included: no function of any table may be called in it,
     * and it raises nothing. When the script context closes, at each load of the interface, it is called for every
     * object, held or not, before the next context is made. It is never called once the call of EXT_HOST_STAGE_CLOSING
     * has returned; a method called later raises the error of a function that was removed.
     */
    uint32_t (*add_type)(const char* name, const ext_method* methods, uint32_t count, void (*ended)(uint64_t object));

    /*
     * A new object, held once. 0: no such type, no script context, or the memory runs out. No block of the Lua of the
     * client is larger than 16 MB, which leaves room for 524288 objects at once.
     */
    uint64_t (*create)(uint32_t type);

    /*
     * The object at `index`, when it is one of this type: the value there is the very userdata made for its number. 0
     * for any other value, a type that is not its own, an object that is over, a state that is null or not of the
     * context in place, an index that names no place of the stack. `state` may be a coroutine. It does not hold the
     * object: hold it before you keep the number.
     */
    uint64_t (*from_script)(void* state, int index, uint32_t type);

    /*
     * Pushes the object on `state`, which may be a coroutine: the same value each time. 1, or 0 with nothing pushed:
     * an object that is over, a state that is not of the context in place, a stack that cannot grow. The value carries
     * the taint of the code that runs, as any value pushed.
     */
    int (*push)(void* state, uint64_t object);

    /* 1 while the number stands for an object. */
    int (*alive)(uint64_t object);

    /* Holds the object once more. 1 held, 0 the object is over. */
    int (*hold)(uint64_t object);

    /*
     * Takes one hold back, `create` counting for one. With the last, the object lives as long as a script holds it.
     * On an object that is not held, or that is over: nothing.
     */
    void (*release)(uint64_t object);
} ext_objects_api;

/* ---- "xml", version 1: the interface files while the client loads them. */

/*
 * What `set_element` tells. A level is one element loaded into the object: its own, or a template. The function given
 * to set_element must ignore a moment it does not know: a later client may tell more of them the same way, and
 * `moments` says which ones a client tells.
 */
#define EXT_XML_BEFORE 1u /* the level is about to be loaded */
#define EXT_XML_AFTER 2u  /* the level is loaded, what the class of the object reads of it included */
#define EXT_XML_WHOLE 3u  /* every level is loaded; the OnLoad of the object has not run */
#define EXT_XML_BASE 4u   /* between BEFORE and AFTER: what every region reads of the level is loaded, nothing else */

/* What `level_taint` answers for a level that has no taint. Never the number of a taint. */
#define EXT_XML_CLEAN 1u

/* An element of an interface file. */
typedef struct ext_xml_node ext_xml_node;

/*
 * The three functions given to this table run on the main thread as the code of the client, as inside `as_own` of
 * "lua": the taint of an addon is set aside, no finalizer runs unless a script they run asks for a collection, and all
 * is put back as found after the call. What they leave on the stack of the context is removed, and of a coroutine that
 * runs. They must return, with `protect` around whatever may raise. A script error that leaves one all the same, raised
 * on the context or on a coroutine that runs, stops there, with a line in the log of the client, and the load goes on.
 * Each may be replaced or removed at any time; a call that runs goes on to its end.
 *
 * No function of this table ever raises a script error, and only load_template allocates in Lua: the text there says
 * what it catches. The others touch neither Lua nor the taint, but for run_with, which sets the taint its
 * function runs with. The function given to set_done runs as the three above do.
 *
 * A node is good during the call that gave it and never after. Outside such a call every function that takes one
 * answers 0 or null. Names of elements and keys of attributes are compared without regard to case. Every text given
 * to the client is copied; a text it gives is good until the node changes, or to the end of the call.
 *
 * Not told and not covered: the text of SimpleHTML, key bindings, the files of Battle.net, control points, fonts, and
 * the lists of templates a script gives to CreateTexture, CreateFontString, CreateAnimationGroup and CreateAnimation,
 * which take one name.
 */
typedef struct ext_xml_api {
    uint32_t struct_size;
    uint32_t version;

    /*
     * `fn` gets each interface file that was read and parsed, before anything of it is loaded: the files of the tables
     * of contents, those they include and those of the addons. `file` is the name the client opened, `root` the
     * outermost element (Ui). This is the only call in which the tree may be changed, and only the tree of `root`.
     * What is added is loaded with the taint of the file, as the rest of it.
     */
    void (*set_parsed)(void (*fn)(const char* file, ext_xml_node* root));

    /*
     * `fn` is told of each frame, region (texture, font string, title region), animation group and animation made from
     * an element, or by a script from a template; a frame a script makes has an element in every case, made of the
     * arguments of CreateFrame. `widget` is its number in "widgets", `node` the element of the level, to be read only.
     *
     * The order, for an element that inherits a template: BEFORE of the element, BEFORE of the template, BASE of the
     * template, AFTER of the template, BASE of the element, AFTER of the element, WHOLE of the element. For an object a
     * script makes from a template with another function than CreateFrame, the level and the node are those of the
     * template. At WHOLE the frames inside a frame
     * and the animations of a group are whole themselves and their OnLoad has run. The node is null at WHOLE of an
     * animation inside a group. The layer a frame gives to a region, and the place a button, a slider or a status bar
     * gives to its textures, are set after the WHOLE of the region.
     *
     * BASE is told for each level of a frame, a texture, a font string and a title region, and never for an animation
     * group or an animation. The level has then given the object what every region reads, and no more: its size, its
     * anchors, its place under the key of parentKey in its parent, and its animation groups, each whole. Not read
     * yet: whether it is hidden, the strata, the layers, the frames, the Scripts and all else a frame reads, and what
     * the class of the object reads, such as the file of a texture or the text of a font string. The templates of the
     * level are loaded before, each with its own BEFORE, BASE and AFTER. BASE is told only by a client whose
     * `moments` says so.
     *
     * A hidden frame that is shown at its WHOLE gets its OnShow there, before its OnLoad, and once more after it.
     *
     * A script `fn` runs may destroy the object: the client looks its number up after the call, and leaves the rest of
     * the element out when it is dead. The function of a script that was making it then answers nil.
     */
    void (*set_element)(void (*fn)(uint32_t moment, uint64_t widget, const ext_xml_node* node));

    /*
     * `fn` gets each script file named by a table of contents, a Script or an Include element, once read and before it
     * is compiled: `text`, `size` bytes and no zero after them. Answer nonzero with another source in `other` and its
     * size in `other_size` to have that one run instead: it is copied as `fn` returns, and runs under the name and with
     * the taint of the file. The checksum of the interface stays the one of the file. 0, or a null `other`: the file
     * runs as it is. Never called for a file under the WTF folder, whichever way its name is written, nor for the
     * scripts written inside an interface file.
     */
    void (*set_source)(int (*fn)(const char* file, const char* text, size_t size, const char** other, size_t* other_size));

    /* The name of the element. */
    const char* (*name)(const ext_xml_node* node);

    /* The text in the element, its pieces put together; null for none. */
    const char* (*text)(const ext_xml_node* node);

    /* The value of an attribute; null when it is not there. */
    const char* (*attribute)(const ext_xml_node* node, const char* key);

    /* The attribute at `index`, from 0. 1, or 0 with nothing written past the last. A null pointer is not written. */
    int (*attribute_at)(const ext_xml_node* node, uint32_t index, const char** key, const char** value);

    /* The nodes around; null for none. A template has no parent and no next. */
    ext_xml_node* (*parent)(const ext_xml_node* node);
    ext_xml_node* (*first_child)(const ext_xml_node* node);
    ext_xml_node* (*next)(const ext_xml_node* node);

    /*
     * The changes: in the call of set_parsed that runs, the innermost one, on the nodes of its tree. For any other
     * node, one that was removed included, they answer 0 or null and change nothing.
     *
     * set_name: 0 for an empty name. set_text: null or empty takes the text away. set_attribute: replaces, or adds at
     * the end; a null value takes the attribute away, and 1 is the answer when there was none; 0 for an empty key.
     */
    int (*set_name)(ext_xml_node* node, const char* name);
    int (*set_text)(ext_xml_node* node, const char* text);
    int (*set_attribute)(ext_xml_node* node, const char* key, const char* value);

    /*
     * A place in the tree is a parent and its child `before`, null for the last place; a `before` that is not a child
     * of `parent` is refused. add: a new element. copy: a copy of the node and of all under it, which may go under the
     * node itself. move: 0 for the root and for a place under the node itself. remove: 0 for the root; the node and all
     * under it can be read to the end of the call and have no other use, its own parent and next are null.
     */
    ext_xml_node* (*add)(ext_xml_node* parent, ext_xml_node* before, const char* name);
    ext_xml_node* (*copy)(const ext_xml_node* node, ext_xml_node* parent, ext_xml_node* before);
    int (*move)(ext_xml_node* node, ext_xml_node* parent, ext_xml_node* before);
    int (*remove)(ext_xml_node* node);

    /*
     * Loads one more level into `widget`, a texture, a font string, an animation group or an animation: the template
     * `name`, one name. Only in the function of set_element, at BEFORE or AFTER of this very widget, not at BASE, and
     * not while the function runs for another one inside it. The level has its own BEFORE and AFTER: the function is entered again
     * before this one returns. As with `inherits`, what is loaded last wins: a level writes what it says, and a few
     * values it does not say (the offset of an animation group, what an animation changes) go back to their default.
     *
     * 1, or 0: another moment, a widget that is dead or of another kind, a template that is missing or that is being
     * loaded, itself or by way of another; or a script error stopped the load, told to the error handler of the
     * interface unless the memory ran out, and what was loaded until then stays. The templates it took are free after it.
     *
     * A template stays as it is while it is loaded, by this function or otherwise. When a file of the client defines in
     * that time one of the name of a template of an addon, the new one takes its place once the load of the old one is
     * over; it never takes the place of another one of the client, and one of an addon takes the place of none. A frame
     * reads its template twice, once for all but its child frames and once more for these: a definition that comes
     * during the first serves the second.
     *
     * Security. The level is loaded with the taint of the template when it has one, else with the one that was in place
     * where the client called the function of set_element, or with the one of the script that runs when that is
     * tainted. That the function itself runs as the code of the client changes nothing. The taint, the stack and the
     * threshold of the collector are as found after it. The collector is stopped while the level is loaded, the OnLoad
     * scripts of the animations of a region included: nothing is raised, and no finalizer runs unless a script of the
     * level asks for a collection, which starts the collector again for the rest of the level.
     */
    int (*load_template)(uint64_t widget, const char* name);

    /* ---- From here on: struct_size of 176 and more. A client that says 152 does not have them. */

    /*
     * A number that stands for the taint of the level the function of set_element is told of. Only in that function,
     * at BEFORE, BASE or AFTER of this very widget and not while the function runs for another one inside it.
     *
     * The taint of a level is the one of the template, when the level is a template that has one, a template an
     * addon defined, or an element written inside such a template, at any depth: the animations in a template of a
     * texture are of the addon of that template. Else it is the one that was in place where the client called the
     * function: the one of the file that is loaded, or of the script that makes the object when that script is
     * tainted. EXT_XML_CLEAN when there is none.
     *
     * The client changes what is in place for a frame only: while it loads a template into a frame, the taint in
     * place is the one of the template, none for a template of its own, whoever makes the frame, and what the client
     * writes for that level is clean. So a template of the client answers EXT_XML_CLEAN in a frame an addon makes,
     * in a file or by CreateFrame, as does an element inside that template; in a texture or another object an addon
     * makes it answers the taint of the addon.
     *
     * 0 for no answer: another moment, another widget, another function of this table or none, or no number is
     * left (sixteen million taints). One taint has one number, the same at each call. A number is good until the
     * client closes, across a reload of the interface too, and there is nothing to free. It is no address and tells
     * nothing of one; it is no number of "widgets" either.
     *
     * Raises nothing, runs no script, and touches neither Lua nor the taint.
     */
    uint64_t (*level_taint)(uint64_t widget);

    /*
     * Runs `fn(data)` once, before it returns, with the taint `taint` stands for, a number level_taint answered: what
     * `fn` pushes, writes and makes carries that taint, and a script it calls runs with it, as if the addon itself ran
     * there; a script run by `execute` of "interface" or inside `as_own` of "lua" does not, since these put the taint
     * aside. A tainted value `fn` reads puts its own taint in place for the rest of `fn`, as it does for the code of
     * the client that reads it: what is written from there on carries the taint of that value. With EXT_XML_CLEAN
     * the taint in place stays, and changes the same way: in the function of set_element that is none, inside
     * another `fn` of run_with it is the one of that `fn`. So run_with never takes a taint away.
     *
     * Only in the functions given to set_element, at any moment, and to set_done, and in what they
     * call. 1, or 0 with `fn` not called: a number level_taint never answered, a null `fn`, any other place.
     *
     * After `fn` the taint is the one found, and what `fn` left on the stack of the context, and of a coroutine that
     * runs, is removed. The collector stays as the function of set_element or set_done has it: no finalizer runs
     * unless a script `fn` runs asks for a collection.
     *
     * Raises nothing of its own and allocates nothing in Lua. `fn` must return, with `protect` around whatever may
     * raise. A script error that leaves `fn` all the same is one that leaves the function of set_element or set_done
     * it was called in: it stops there, with a line in the log of the client, the taint and the stacks are put back
     * as that function found them, and the load goes on.
     */
    int (*run_with)(uint64_t taint, void (*fn)(void* data), void* data);

    /*
     * `fn` is told once of the end of each outermost load: the load of an object that begins while no other runs.
     * Such a load is the one of a frame an interface file makes at its top, or of an object a script makes while no
     * load runs: a frame by CreateFrame, with a template or without one; a texture, a font string, an animation
     * group or an animation by the function that creates it, with a template. `widget` is the number of that object
     * in "widgets".
     *
     * `complete` is 1 when the object is whole and alive: every level of it and of all it holds is loaded, the
     * WHOLE of each was told and its OnLoad has run. For an object a script makes, `fn` is called before the function
     * of the script returns. An OnLoad that fails with a script error does not stop a load: the client tells its
     * error handler and goes on.
     *
     * `complete` is 0 when the object was destroyed during the load, or when a script error stopped the load: one
     * raised through the client itself where no script of the load catches it, as when the memory runs out or a
     * metamethod of the table of an object raises, and caught further out, by the script that was making the object
     * or by the client. `fn` is then called where the error is caught, before what catches it goes on, and maybe
     * with no memory left. `widget` is then only good to drop what waits for it: the object may be dead or half
     * made.
     *
     * An object made inside another load has no call of its own, the one of the outermost object stands for it:
     * an element inside the element, and what a script makes while the load runs, in an OnLoad or in the function of
     * set_element. When `fn` is called the load is over: what `fn` makes begins an outermost load, with its own call
     * before this one returns.
     *
     * No call: for an object a script makes without any level, such as CreateTexture without a template; for an
     * object that got no number; for a load that had begun when `fn` was given. An object made inside such a load
     * after `fn` was given counts as outermost.
     *
     * `fn` runs as the three functions at the head of this table do, and level_taint answers 0 in it.
     */
    void (*set_done)(void (*fn)(uint64_t widget, int complete));

    /* ---- From here on: struct_size of 184 and more. */

    /*
     * The moments this client tells the function of set_element: bit (1 << moment) for each, so 30 for BEFORE,
     * AFTER, WHOLE and BASE. A client whose struct_size ends before this member tells BEFORE, AFTER and WHOLE and no
     * other: read it as 14 there. It is the same from the start of the client to its end.
     */
    uint32_t moments;
} ext_xml_api;

/* ---- "progress", version 1: a window of the client that shows how far a job is. */

/*
 * Every function may be called from any thread, and two threads may be in them at once: `close` while an `update` runs is
 * safe. Not from DllMain: `open` and `close` wait for a thread that starts or ends, which Windows holds back until DllMain
 * returns. They work from ext_host_start on, before the game has a window or a graphics device and while it plays.
 *
 * The window lives and is drawn on a thread of its own: it needs no message of the thread that opened it, which may work
 * without a pause. Several may be open at once; each is placed a step beside the others.
 *
 * It is made of the standard controls of the system, 440 by 134 pixels inside its frame at 96 dots per inch, more on a
 * screen that is scaled: a message of four lines at most, the rest is cut, and under it a bar and a cancel button. Its
 * place: the upper left corner of the screen without the taskbar, of the screen the game is on once the game has a window.
 *
 * While the game has a window this one takes no focus, not even when it is clicked, and it stays above a game that fills
 * its screen.
 *
 * The player cancels, with EXT_PROGRESS_CANCEL, by the cancel button or the button of the title bar: the cancel button turns
 * grey, is_cancelled answers 1 from then on, and it is yours to stop the job. The window stays until `close`. Without the
 * flag the cancel button is grey from the start, and the player can only move or minimise the window.
 *
 * What is still open when the call of EXT_HOST_STAGE_CLOSING has returned is closed by the client, and so is what the DLL
 * leaves open when it is unloaded.
 */

/* A window. 0 is none. A number is never used again. */
typedef uint64_t ext_progress_handle;

/* Flags of a description. */
#define EXT_PROGRESS_CANCEL 1u   /* the player may cancel */
#define EXT_PROGRESS_NO_TOTAL 2u /* the bar never has a total, whatever the totals given: it fills over and over */

/*
 * What `open` shows. The texts are UTF-8, copied during the call, at most 8192 bytes of each. Each may be null: the title
 * and the label of the cancel button then get the default of the client, the message shows nothing.
 */
typedef struct ext_progress_desc {
    uint32_t struct_size; /* sizeof(ext_progress_desc) */
    uint32_t flags;       /* EXT_PROGRESS_* */
    const char* title;    /* of the window */
    const char* message;  /* above the bar; \n starts a new line */
    const char* cancel_label; /* & underlines the next letter, && is one & */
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
     * `current` steps of `total` are done; `total` 0: not known. `message` replaces the text, null leaves it as it is, ""
     * empties it. It waits for nothing: the window shows the last state given, thirty times a second. 1; 0 for a handle
     * that is not open.
     */
    int (*update)(ext_progress_handle handle, uint32_t current, uint32_t total, const char* message);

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
     * It works on the calling thread, a few milliseconds for a large program of the game: a whole file on the main thread
     * during the game is a pause that can be seen. `refused` may be null; it must not block, as `write` of "files".
     */
    int (*add)(const void* bytes, uint32_t size, ext_shaders_refused refused, void* user);

    /*
     * `add` for a .bls file by its name (Shaders\Pixel\ps_3_0\Name.bls), read as the client would: the resolver and the
     * provider of "files" are asked. From EXT_HOST_STAGE_ENGINE on for a file of the archives.
     */
    int (*add_file)(const char* name, ext_shaders_refused refused, void* user);
} ext_shaders_api;

/* ---- "looks", version 1: the choices that make the look of a character, for the newer player models. */

/*
 * A character is drawn from one choice (a row of ChrCustomizationChoice) for each option of its model (ChrModel). A
 * list gives choices to a subject: EXT_LOOK_CREATION, the character of the creation screen, or the GUID of a player,
 * wherever that player is drawn: selection screen, world, frames of the interface, and the corpse that player leaves.
 * A list is kept by subject, also when nobody of that subject is there: set before the character comes, it is the look
 * it comes with. An option the list does not name, or whose entry is left out, is decided by the five bytes of
 * appearance, then by the class, then by its first choice open to a new character. So without a list a character has
 * the look of its bytes.
 *
 * When a list changes on a character that is drawn, the old look stays until the new one is whole. The last list wins.
 * A list that names another model has the model made again, on every screen.
 *
 * A list lives until clear or until the DLL is unloaded: a change of race, sex or class on the creation screen, leaving
 * it, a logout and a reload of the interface keep it. After a change of race or sex its entries are
 * EXT_LOOK_OTHER_MODEL. As all that the client was given, the lists go when EXT_HOST_STAGE_CLOSING has returned.
 *
 * Where several characters of one subject are there (a unit of the world and its copies in frames of the interface),
 * state, list and shown speak of the character itself, never of a copy.
 *
 * With the setting hdPlayerModels at 0 a list is kept and answers its revision, `newer` is 0 and its fates are
 * EXT_LOOK_NOT_JUDGED; it is drawn when the setting comes back. The client reads the setting when it starts.
 *
 * Main thread only, from any screen. No function raises a script error, runs a script or touches the taint. The
 * function of set_shown runs as the code of the client, outside any script.
 */
#define EXT_LOOK_CREATION 0ull      /* the subject of the creation screen */
#define EXT_LOOK_CHOICES_MAX 64u    /* the longest list */

/* What becomes of an entry. Judged on the character of the subject. */
#define EXT_LOOK_KEPT 0u             /* drawn */
#define EXT_LOOK_UNKNOWN_CHOICE 1u   /* no such choice in the tables */
#define EXT_LOOK_OTHER_MODEL 2u      /* its option is one of another model: another race or sex */
#define EXT_LOOK_OPTION_MISMATCH 3u  /* it names another option than the one of its choice */
#define EXT_LOOK_DUPLICATE_OPTION 4u /* a later entry names the same option */
#define EXT_LOOK_NEEDS_CHOICE 5u     /* it needs another choice the look does not have */
#define EXT_LOOK_NOT_JUDGED 255u     /* no character of the subject with a newer model */

typedef struct ext_look_choice {
    uint32_t option; /* ChrCustomizationOption; 0: the one of the choice */
    uint32_t choice; /* ChrCustomizationChoice */
} ext_look_choice;

typedef struct ext_look_state {
    uint32_t revision;       /* of the last set or clear; 0: never set. One counter for all subjects, it only grows */
    uint32_t shown_revision; /* the one the character shows whole; revision when it is done. 0 with a 3.3.5 model */
    uint32_t drawn;          /* 1: a character of the subject is there; 0: none, and all but revision is 0 */
    uint32_t newer;          /* 1: it is drawn with a newer model; 0: with a 3.3.5 one, which a list does not change */
    uint32_t model;          /* ChrModel */
    uint32_t race, sex, class_id; /* on the creation screen, those chosen there now */
    uint32_t set_count;      /* entries of the list */
    uint32_t kept_count;     /* those that are EXT_LOOK_KEPT */
} ext_look_state;

typedef struct ext_looks_api {
    uint32_t struct_size;
    uint32_t version;

    /*
     * Sets the list of a subject in place of the one it had; copied. Of two entries for one option the later wins. A
     * count of 0 is clear. A list that leaves the same choice for every option as the one it has changes nothing, in
     * whatever order; `list` then answers the entries first given. Answers the revision; 0, and nothing is done, when
     * `choices` is null with a count, when the count is above EXT_LOOK_CHOICES_MAX, or when the data has no newer looks:
     * so it is before the client has read its tables, which it does after EXT_HOST_STAGE_ENGINE and before the first
     * load of the login screen (set_load of "interface").
     */
    uint32_t (*set)(uint64_t subject, const ext_look_choice* choices, uint32_t count);

    /* Forgets the list of a subject. Answers the revision; 0 when the subject never had a list. */
    uint32_t (*clear)(uint64_t subject);

    /* Fills `size` bytes of `out` at most. 1 for any subject; 0 when `out` is null. */
    int (*state)(uint64_t subject, ext_look_state* out, uint32_t size);

    /*
     * The list as it was set, and in `fates`, when not null, what becomes of each entry, judged now. Writes `capacity`
     * entries at most; answers the count of the list, so that a null `out` counts.
     */
    uint32_t (*list)(uint64_t subject, ext_look_choice* out, uint32_t* fates, uint32_t capacity);

    /*
     * The whole look of the character of the subject: one choice for each option of its model, in the order of the
     * options, whether it comes from the list, the bytes or a default. Same rule for `capacity` and the answer; 0
     * without a character drawn with a newer model. It is the look the list asks for now: the character shows it once
     * shown_revision is revision.
     */
    uint32_t (*shown)(uint64_t subject, ext_look_choice* out, uint32_t capacity);

    /*
     * Called when a character of `subject` shows a look whole for the first time, then each time the revision it shows
     * changes. Never from inside `set` or `clear`; they may be called from it, what they change is told later. One
     * function; null to remove it. An item put on is not told, nor the copies the frames of the interface make of a
     * character, nor a character drawn with a 3.3.5 model.
     */
    void (*set_shown)(void (*fn)(uint64_t subject, uint32_t revision));
} ext_looks_api;

/* ---- Sizes, x64. A packing option of your compiler that changes one of them stops the build here. */

#define EXT_TABLE_SIZE_IS(type, size) typedef char type##_size_is_##size[sizeof(type) == (size) ? 1 : -1]
#define EXT_TABLE_PLACE_IS(type, member, place) typedef char type##_##member##_is_at_##place[offsetof(type, member) == (place) ? 1 : -1]

EXT_TABLE_SIZE_IS(ext_lua_api, 224);
EXT_TABLE_SIZE_IS(ext_interface_api, 56);
EXT_TABLE_SIZE_IS(ext_net_api, 48);
EXT_TABLE_SIZE_IS(ext_files_api, 40);
EXT_TABLE_SIZE_IS(ext_widgets_api, 104);
EXT_TABLE_SIZE_IS(ext_method, 24);
EXT_TABLE_SIZE_IS(ext_objects_api, 64);
EXT_TABLE_SIZE_IS(ext_xml_api, 184);
EXT_TABLE_PLACE_IS(ext_xml_api, load_template, 144);
EXT_TABLE_PLACE_IS(ext_xml_api, level_taint, 152);
EXT_TABLE_PLACE_IS(ext_xml_api, run_with, 160);
EXT_TABLE_PLACE_IS(ext_xml_api, set_done, 168);
EXT_TABLE_PLACE_IS(ext_xml_api, moments, 176);
EXT_TABLE_SIZE_IS(ext_progress_desc, 40);
EXT_TABLE_SIZE_IS(ext_progress_api, 40);
EXT_TABLE_SIZE_IS(ext_shaders_info, 32);
EXT_TABLE_SIZE_IS(ext_shaders_api, 40);
EXT_TABLE_SIZE_IS(ext_look_choice, 8);
EXT_TABLE_SIZE_IS(ext_look_state, 40);
EXT_TABLE_PLACE_IS(ext_look_state, class_id, 28);
EXT_TABLE_SIZE_IS(ext_looks_api, 56);
EXT_TABLE_PLACE_IS(ext_looks_api, set_shown, 48);

/* The size of a table whose last used function is `member`: test it against struct_size. */
#define EXT_TABLE_NEEDS(type, member) ((uint32_t)(offsetof(type, member) + sizeof(((type*)0)->member)))

#ifdef __cplusplus
}
#endif

#endif
