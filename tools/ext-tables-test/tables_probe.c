/*
 * The extension host DLL of the tests of ext_tables.h. It uses every function of the tables, wrong uses
 * included, and says what it saw through the log of a table of its own, one line each: "ok ...", "FAIL ..." or a
 * fact the test program reads. Valid in C99 and in C++.
 *
 * Script functions it registers: ProbeAdd, ProbeFail, ProbeEcho, ProbeTable, ProbeSecure, ProbeSignal, ProbeNested,
 * ProbeBad, ProbeLog, ProbeOwn and ProbeDo(what), which runs one of the cases below; for the kept functions ProbeKeep,
 * ProbeCall, ProbeDrop, ProbeIs, ProbeForward; for the widgets ProbeWidget, ProbeRead, ProbePush, ProbeIsType,
 * ProbeFloat; for the objects ProbeObject, ProbeObjectDo and the methods of what ProbeObject gives; ProbeGlobal reads a
 * global, and ProbeLib.Add is an entry of a table. points-probe.lua drives these in the real client.
 *
 * Environment variables: EXT_TABLES_PROBE "refuse" makes ext_host_start set everything and return 0;
 * EXT_TABLES_PROBE_DUMP names a file of the client whose bytes are written to probe-dump.bin once the archives are
 * read; EXT_TABLES_PROBE_QUIT is the frame at which the probe asks the login screen to quit; EXT_TABLES_PROBE_XML gives
 * the table "xml" functions that only listen, and counts what they are told.
 */
#include "ext_host_api.h"
#include "ext_tables.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static const ext_host_api* s_api;
static const ext_api* s_table;
static const ext_lua_api* s_lua;
static const ext_interface_api* s_interface;
static const ext_net_api* s_net;
static const ext_files_api* s_files;
static const ext_widgets_api* s_widgets;
static const ext_objects_api* s_objects;
static const ext_xml_api* s_xml;
static const ext_progress_api* s_progress;
static const ext_shaders_api* s_shaders;
static const ext_looks_api* s_looks;
static unsigned s_frames;
static unsigned s_creates;
static int s_closing;
static unsigned s_quit;
static int s_badNames; /* how the next answer about event names is wrong: 1 shorter, 2 moved, 3 null */
static const char** s_names;
static volatile LONG s_resolves;
static int s_frameSay;
static int s_reloaded;

#define LOOKS_SUBJECT 0x700000001ull

static void RunNothing(void* data) {
    (void)data;
}

static void Say(const char* text) {
    s_table->log(s_table, EXT_LOG_INFO, text);
}

static void Check(int ok, const char* what) {
    char line[200];
    snprintf(line, sizeof(line), "%s %s", ok ? "ok" : "FAIL", what);
    Say(line);
}

/* ---- Script functions. Each real one runs under `protect`, as a host must do. */

static int AddBody(void* state, void* user) {
    double a = s_lua->to_number(state, 1);
    double b = s_lua->to_number(state, 2);
    s_lua->push_number(state, user ? a * b : a + b);
    return 1;
}

static int Add(void* state, void* user) {
    return s_lua->protect(state, s_lua->top(state), AddBody, user);
}

static int FailBody(void* state, void* user) {
    (void)user;
    s_lua->error(state, s_lua->to_lstring(state, 1, NULL));
    return 0;
}

static int Fail(void* state, void* user) {
    return s_lua->protect(state, s_lua->top(state), FailBody, user);
}

/* Unprotected and harmless: it gives its arguments back. */
static int Echo(void* state, void* user) {
    (void)user;
    return s_lua->top(state);
}

/* Reads a table argument whole, then answers a table made here. */
static int TableBody(void* state, void* user) {
    double sum = 0;
    size_t bytes = 0;
    int pairs = 0;
    (void)user;

    s_lua->push_nil(state);

    while (s_lua->next(state, 1)) {
        size_t length = 0;

        if (s_lua->type(state, -1) == 3) {
            sum += s_lua->to_number(state, -1);
        } else if (s_lua->type(state, -1) == 4 && s_lua->to_lstring(state, -1, &length)) {
            bytes += length;
        } else if (s_lua->type(state, -1) == 1 && s_lua->to_boolean(state, -1)) {
            sum += 1000;
        }

        pairs++;
        s_lua->set_top(state, -2);
    }

    s_lua->raw_geti(state, 1, 1);
    sum += s_lua->to_number(state, -1) * 100;
    s_lua->set_top(state, -2);

    if (!s_lua->check_stack(state, 8)) {
        return -1;
    }

    s_lua->create_table(state, 0, 4);
    s_lua->push_number(state, sum);
    s_lua->set_field(state, -2, "sum");
    s_lua->push_number(state, (double)bytes);
    s_lua->set_field(state, -2, "bytes");
    s_lua->push_number(state, pairs);
    s_lua->set_field(state, -2, "pairs");
    s_lua->push_lstring(state, "a\0b", 3);
    s_lua->set_field(state, -2, "zero");
    s_lua->push_number(state, 7);
    s_lua->push_boolean(state, 1);
    s_lua->raw_set(state, -3);
    s_lua->create_table(state, 1, 0);
    s_lua->set_field(state, -2, "inner");
    return 1;
}

static int Table(void* state, void* user) {
    return s_lua->protect(state, s_lua->top(state), TableBody, user);
}

static int Secure(void* state, void* user) {
    (void)user;
    s_lua->push_boolean(state, s_lua->is_secure(state));
    return 1;
}

/* ProbeSignal(name, ...): signals the event of that name with the arguments; answers its index. */
static int Signal(void* state, void* user) {
    int32_t index = s_interface->event_index(s_lua->to_lstring(state, 1, NULL), -1);
    (void)user;

    if (index >= 0) {
        s_interface->signal_event(state, (uint32_t)index, s_lua->top(state));
    }

    s_lua->push_number(state, index);
    return 1;
}

static int NestedInner(void* state, void* user) {
    (void)user;
    s_lua->error(state, "inner");
    return 0;
}

/* A protected call inside a protected call: the inner error is caught here and answered as a string. */
static int NestedBody(void* state, void* user) {
    int results = s_lua->protect(state, 0, NestedInner, user);
    return results == -1 ? 1 : -1;
}

static int Nested(void* state, void* user) {
    return s_lua->protect(state, 0, NestedBody, user);
}

/* ProbeBad(1): more results than the stack holds. ProbeBad(2): -1 on an empty stack. 3 and 4: the same under protect. */
static int BadBody(void* state, void* user) {
    s_lua->set_top(state, 0);
    return user ? 99 : -1;
}

static int Bad(void* state, void* user) {
    int mode = (int)s_lua->to_number(state, 1);
    (void)user;
    s_lua->set_top(state, 0);

    switch (mode) {
    case 1:
        return 99;
    case 2:
        return -1;
    case 3:
        return s_lua->protect(state, 0, BadBody, (void*)&s_frames);
    default:
        return s_lua->protect(state, 0, BadBody, NULL);
    }
}

static int Log(void* state, void* user) {
    const char* text = s_lua->to_lstring(state, 1, NULL);
    (void)user;
    Say(text ? text : "(nil)");
    return 0;
}

/* True while PushWork pushes: a finalizer asks, to know whether it runs in the middle of them. */
static int s_inside;

static int Inside(void* state, void* user) {
    (void)user;
    s_lua->push_boolean(state, s_inside);
    return 1;
}

/* Many pushes, so that the collector would have work to do in the middle of them. */
static void PushWork(void* user) {
    static unsigned s_filler;
    void* state = s_lua->state();
    char text[40];
    int i;
    (void)user;

    s_inside = 1;

    for (i = 0; i < 200; i++) {
        snprintf(text, sizeof(text), "probe filler %u", s_filler++);
        s_lua->push_lstring(state, text, strlen(text));
        s_lua->set_top(state, -2);
    }

    s_inside = 0;
}

/* What as_own forbids: a script error that leaves it. `user` is the state to raise it on. */
static void RaiseWork(void* user) {
    s_lua->error(user, "raised inside as_own");
}

static int s_loadPush;

/* A key that is nil: raw_set raises. `user` is the state. */
static void RawSetWork(void* user) {
    s_lua->create_table(user, 0, 0);
    s_lua->push_nil(user);
    s_lua->push_nil(user);
    s_lua->raw_set(user, -3);
}

static void NestedRaise(void* user) {
    s_lua->as_own(RaiseWork, user);
}

/* A `write` that does what the header forbids: it blocks, on a thread of its own, while the host is stopped. */
static void BlockWrite(void* user, const void* bytes, uint32_t size) {
    (void)user;
    (void)bytes;
    (void)size;
    Sleep(6500);
}

static DWORD WINAPI BlockThread(void* user) {
    (void)user;
    s_files->read("Interface\\GlueXML\\GlueXML.toc", 0, 1u << 20, BlockWrite, NULL);
    return 0;
}

/* The same for a refused program, for a shorter time. */
static void BlockRefused(void* user, uint32_t permutation, const char* why) {
    (void)user;
    (void)permutation;
    (void)why;
    Sleep(1000);
}

static const uint32_t s_pixelProgram[5] = { 0xFFFF0200u, 0x02000001u, 0x800F0800u, 0xA0E40000u, 0x0000FFFFu };

static DWORD WINAPI ShaderBlockThread(void* user) {
    (void)user;
    /* Without its end. */
    s_shaders->add(s_pixelProgram, 16, BlockRefused, NULL);
    return 0;
}

/* A window from its opening to its end, and one that is left open: the client closes it. */
static void Progress(const char* when) {
    ext_progress_desc desc;
    ext_progress_handle handle, left;
    char line[80];
    int ok;

    memset(&desc, 0, sizeof(desc));
    desc.struct_size = sizeof(desc);
    desc.flags = EXT_PROGRESS_CANCEL;
    desc.message = "A job of the probe";
    desc.total = 3;
    handle = s_progress->open(&desc);
    ok = handle != 0;
    ok &= s_progress->update(handle, 1, 3, "1 of 3") == 1;
    ok &= s_progress->is_cancelled(handle) == 0;
    ok &= s_progress->close(handle) == 1 && s_progress->close(handle) == 0;
    desc.flags = EXT_PROGRESS_NO_TOTAL;
    left = s_progress->open(&desc);
    ok &= left != 0 && left != handle;
    snprintf(line, sizeof(line), "%s progress %s", ok ? "ok" : "FAIL", when);
    Say(line);
}

static void Shaders(const char* when) {
    ext_shaders_info info;
    char line[80];
    int ok;

    memset(&info, 0, sizeof(info));
    info.struct_size = sizeof(info);
    ok = s_shaders->info(&info) == 1;
    ok &= s_shaders->add(s_pixelProgram, sizeof(s_pixelProgram), NULL, NULL) == EXT_SHADERS_ADDED;
    ok &= s_shaders->add(s_pixelProgram, 16, NULL, NULL) == EXT_SHADERS_REFUSED;
    ok &= s_shaders->add_file("Probe\\NoSuchFile.bls", NULL, NULL) == EXT_SHADERS_NOT_FOUND;
    snprintf(line, sizeof(line), "%s shaders %s", ok ? "ok" : "FAIL", when);
    Say(line);
}

static void OnShown(uint64_t subject, uint32_t revision) {
    (void)subject;
    (void)revision;
}

/*
 * A list of two choices given and read back. It stays: the client forgets it. Before the client has read its tables
 * nothing is kept.
 */
static void Looks(const char* when) {
    static const ext_look_choice choices[2] = { { 10, 100 }, { 0, 110 } };
    ext_look_choice list[EXT_LOOK_CHOICES_MAX];
    uint32_t fates[EXT_LOOK_CHOICES_MAX];
    ext_look_state state;
    uint32_t revision = s_looks->set(LOOKS_SUBJECT, choices, 2);
    uint32_t count = s_looks->list(LOOKS_SUBJECT, list, fates, EXT_LOOK_CHOICES_MAX);
    char line[100];
    int ok = s_looks->state(LOOKS_SUBJECT, &state, sizeof(state)) == 1 && state.revision == revision && state.drawn == 0;

    if (revision) {
        ok &= count == 2 && !memcmp(list, choices, sizeof(choices)) && fates[0] == EXT_LOOK_NOT_JUDGED && fates[1] == EXT_LOOK_NOT_JUDGED;
    } else {
        ok &= count == 0;
    }

    ok &= s_looks->shown(LOOKS_SUBJECT, list, EXT_LOOK_CHOICES_MAX) == 0;
    s_looks->set_shown(OnShown);
    snprintf(line, sizeof(line), "%s looks %s, %s", ok ? "ok" : "FAIL", when, revision ? "kept" : "no tables");
    Say(line);
}

static int SameState(void* state, void* user) {
    if (state != user) {
        s_lua->push_lstring(state, "another state", 13);
        return -1;
    }

    return 0;
}

static int OwnRaise(void* state, void* user) {
    (void)user;
    s_lua->as_own(RaiseWork, state);
    return 0;
}

/* as_own inside as_own: the outer one is still in force when the inner one is left. */
static void NestedOwn(void* user) {
    s_lua->as_own(PushWork, user);
    PushWork(user);
}

static void OwnWork(void* user) {
    (void)user;
    s_interface->execute("PROBE_OWN = (PROBE_OWN or 0) + 1", "probe-own");
}

static int Own(void* state, void* user) {
    (void)state;
    (void)user;
    s_lua->as_own(OwnWork, NULL);
    return 0;
}

/* ---- Kept functions. A number of 64 bits travels as a script number: exact under 2^53, where the tests stay. */

static uint64_t s_anyKept;   /* one left kept, for the cases where nothing must answer */
static uint64_t s_anyWidget; /* one that was alive */
static double s_callArgs[4];
static int s_callCount;
static int s_callMode;
static uint64_t s_callSelf;

static int Keep(void* state, void* user) {
    (void)user;
    s_lua->push_number(state, (double)s_lua->keep_function(state, 1));
    return 1;
}

/* What ProbeCall asked for: 1 raises, 2 answers -1 with a value, 3 answers more than it pushed, 4 pushes more than it
   says, 6 drops the function about to run, 7 answers -1 with nothing. Else the numbers of the call. */
static int CallPush(void* state, void* user) {
    int mode = s_callMode;
    int count = s_callCount;
    double args[4];
    int i;
    (void)user;

    memcpy(args, s_callArgs, sizeof(args));

    switch (mode) {
    case 1:
        s_lua->error(state, "push raised");
        return 0;
    case 2:
        s_lua->push_lstring(state, "push answered -1", 16);
        return -1;
    case 3:
        return 9;
    case 4:
        s_lua->push_number(state, 101);
        s_lua->push_number(state, 102);
        s_lua->push_number(state, 103);
        return 1;
    case 6:
        s_lua->drop_function(s_callSelf);
        break;
    case 7:
        return -1;
    default:
        break;
    }

    for (i = 0; i < count; i++) {
        s_lua->push_number(state, args[i]);
    }

    return count;
}

/* ProbeCall(kept, mode, numbers...): mode 5 gives no `push`. Answers what call_function answered. */
static int Call(void* state, void* user) {
    uint64_t kept = (uint64_t)s_lua->to_number(state, 1);
    int top = s_lua->top(state);
    int result;
    int i;
    (void)user;

    s_callMode = (int)s_lua->to_number(state, 2);
    s_callSelf = kept;
    s_callCount = top > 2 ? top - 2 : 0;

    if (s_callCount > 4) {
        s_callCount = 4;
    }

    for (i = 0; i < s_callCount; i++) {
        s_callArgs[i] = s_lua->to_number(state, 3 + i);
    }

    result = s_lua->call_function(kept, s_callMode == 5 ? NULL : CallPush, NULL);
    s_lua->push_number(state, result);
    return 1;
}

static int Drop(void* state, void* user) {
    (void)user;
    s_lua->drop_function((uint64_t)s_lua->to_number(state, 1));
    return 0;
}

/* ProbeIs(kept, value): whether the value is the very one kept. */
static int Is(void* state, void* user) {
    (void)user;
    s_lua->push_boolean(state, s_lua->is_function((uint64_t)s_lua->to_number(state, 1), state, 2));
    return 1;
}

/* ProbeForward(kept, with push, values...): calls the kept function with 7 and 12 when asked, then with the values
   as they are. Answers what forward_function answered. */
static int Forward(void* state, void* user) {
    uint64_t kept = (uint64_t)s_lua->to_number(state, 1);
    int with = s_lua->to_boolean(state, 2);
    (void)user;

    s_callMode = 0;
    s_callSelf = kept;
    s_callCount = 2;
    s_callArgs[0] = 7;
    s_callArgs[1] = 12;
    s_lua->push_number(state, s_lua->forward_function(kept, with ? CallPush : NULL, NULL, state, 3));
    return 1;
}

/* ---- Widgets */

static int Widget(void* state, void* user) {
    (void)user;
    s_lua->push_number(state, (double)s_widgets->from_script(state, 1));
    return 1;
}

static void PushText(void* state, const char* text) {
    if (text) {
        s_lua->push_lstring(state, text, strlen(text));
    } else {
        s_lua->push_nil(state);
    }
}

/* ProbeRead(widget): alive, type, name, parent, shown, visible, rect, left, bottom, width, height, scale, alpha. */
static int ReadBody(void* state, void* user) {
    uint64_t widget = (uint64_t)s_lua->to_number(state, 1);
    float rect[4] = { -1, -1, -1, -1 };
    int has;
    (void)user;

    if (!s_lua->check_stack(state, 14)) {
        return -1;
    }

    s_lua->push_boolean(state, s_widgets->alive(widget));
    PushText(state, s_widgets->type(widget));
    PushText(state, s_widgets->name(widget));
    s_lua->push_number(state, (double)s_widgets->parent(widget));
    s_lua->push_boolean(state, s_widgets->shown(widget));
    s_lua->push_boolean(state, s_widgets->visible(widget));
    has = s_widgets->rect(widget, &rect[0], &rect[1], &rect[2], &rect[3]);
    s_lua->push_boolean(state, has);
    s_lua->push_number(state, rect[0]);
    s_lua->push_number(state, rect[1]);
    s_lua->push_number(state, rect[2]);
    s_lua->push_number(state, rect[3]);
    s_lua->push_number(state, s_widgets->scale(widget));
    s_lua->push_number(state, s_widgets->alpha(widget));
    return 13;
}

static int ReadWidget(void* state, void* user) {
    return s_lua->protect(state, s_lua->top(state), ReadBody, user);
}

/* ProbePush(widget): its script table, or nothing. */
static int PushWidget(void* state, void* user) {
    (void)user;
    return s_widgets->push(state, (uint64_t)s_lua->to_number(state, 1));
}

static int IsType(void* state, void* user) {
    (void)user;
    s_lua->push_boolean(state, s_widgets->is_type((uint64_t)s_lua->to_number(state, 1), s_lua->to_lstring(state, 2, NULL)));
    return 1;
}

/* The number a float holds: what a script method answered, to set against a float of the table. */
static int Float(void* state, void* user) {
    (void)user;
    s_lua->push_number(state, (double)(float)s_lua->to_number(state, 1));
    return 1;
}

/* Every read of a number that stands for nothing. */
static int Dead(uint64_t widget) {
    float rect[4] = { 7, 7, 7, 7 };
    int failures = 0;

    failures += s_widgets->alive(widget) != 0;
    failures += s_widgets->type(widget) != NULL;
    failures += s_widgets->is_type(widget, "Frame") != 0;
    failures += s_widgets->name(widget) != NULL;
    failures += s_widgets->parent(widget) != 0;
    failures += s_widgets->shown(widget) != 0;
    failures += s_widgets->visible(widget) != 0;
    failures += s_widgets->rect(widget, &rect[0], &rect[1], &rect[2], &rect[3]) != 0;
    failures += rect[0] != 7 || rect[1] != 7 || rect[2] != 7 || rect[3] != 7;
    failures += s_widgets->scale(widget) != 0;
    failures += s_widgets->alpha(widget) != 0;
    return failures;
}

/* ---- A global, read raw. */

/* ProbeGlobal(name): the type get_global answers, the value, and whether the code is secure after it. */
static int GlobalBody(void* state, void* user) {
    int type;
    (void)user;

    if (!s_lua->check_stack(state, 4)) {
        return -1;
    }

    type = s_lua->get_global(state, s_lua->to_lstring(state, 1, NULL));

    if (type < 0) {
        return 0;
    }

    s_lua->push_number(state, type);
    s_lua->push_boolean(state, s_lua->is_secure(state));
    return 3;
}

static int Global(void* state, void* user) {
    return s_lua->protect(state, s_lua->top(state), GlobalBody, user);
}

/* A global of an addon read under protect where the client sets the taint aside: the code stays as it was. */
static int s_protectWork;

static int ReadAddonGlobal(void* state, void* user) {
    if (s_lua->check_stack(state, 1)) {
        s_lua->get_global(state, "PROBE_OF_ADDON");
    }

    if (user) {
        s_lua->error(state, "read, then raised");
    }

    return 0;
}

static void ProtectReads(void* user) {
    void* state = s_lua->state();
    int top;
    char line[100];

    if (!s_protectWork || !state) {
        return;
    }

    top = s_lua->top(state);
    snprintf(line, sizeof(line), "protect leaves no taint in %s", (const char*)user);
    Check(s_lua->protect(state, 0, ReadAddonGlobal, NULL) == 0 && s_lua->is_secure(state) && s_lua->protect(state, 0, ReadAddonGlobal, user) == -1 && s_lua->is_secure(state), line);
    s_lua->set_top(state, top);
}

/* ---- Objects */

#define ENDED_MAX 4096

static uint32_t s_probeType;
static uint32_t s_otherType;
static uint64_t s_anyObject; /* one that is held */
static uint64_t s_ended[ENDED_MAX]; /* the last ones told over */
static unsigned s_endedCount;
static unsigned s_endedTwice;
static unsigned s_endedLate;

/* It calls nothing of the tables: only what is counted here. */
static void OnEnded(uint64_t object) {
    unsigned i;

    for (i = 0; i < s_endedCount && i < ENDED_MAX; i++) {
        s_endedTwice += s_ended[i] == object;
    }

    s_ended[s_endedCount++ % ENDED_MAX] = object;
    s_endedLate += s_closing != 0;
}

/* object:Number(): its number, 0 when it is over. */
static int ObjectNumber(void* state, void* user) {
    (void)user;
    s_lua->push_number(state, (double)s_objects->from_script(state, 1, s_probeType));
    return 1;
}

/* object:Add(a): under protect, what a and the data of the method make. */
static int ObjectAddBody(void* state, void* user) {
    if (!s_objects->from_script(state, 1, s_probeType)) {
        s_lua->error(state, "not an object of the probe");
    }

    s_lua->push_number(state, s_lua->to_number(state, 2) + *(const int*)user);
    return 1;
}

static int ObjectAdd(void* state, void* user) {
    return s_lua->protect(state, s_lua->top(state), ObjectAddBody, user);
}

/* ProbeObject(held): a new object, held by the DLL only when asked. */
static int NewObject(void* state, void* user) {
    int held = s_lua->to_boolean(state, 1);
    uint64_t object = s_objects->create(s_probeType);
    int pushed = s_objects->push(state, object);
    (void)user;

    if (!held) {
        s_objects->release(object);
    }

    return pushed;
}

/* ProbeObjectDo(what, number). */
static int ObjectDo(void* state, void* user) {
    const char* what = s_lua->to_lstring(state, 1, NULL);
    uint64_t object = (uint64_t)s_lua->to_number(state, 2);
    (void)user;

    if (!what) {
        return 0;
    }

    if (!strcmp(what, "push")) {
        return s_objects->push(state, object);
    }

    if (!strcmp(what, "release")) {
        s_objects->release(object);
        return 0;
    }

    if (!strcmp(what, "ended")) {
        s_lua->push_number(state, s_endedCount);
        return 1;
    }

    s_lua->push_number(state, !strcmp(what, "hold") ? s_objects->hold(object) : s_objects->alive(object));
    return 1;
}

static int DeadObject(void* state, uint64_t object) {
    int failures = 0;
    failures += s_objects->alive(object) != 0;
    failures += s_objects->push(state, object) != 0;
    failures += s_objects->hold(object) != 0;
    s_objects->release(object);
    return failures;
}

static void Types(void) {
    static const int s_ten = 10;
    ext_method methods[3];
    ext_method wrong[2];
    char name[16];

    /* The names are copied: these are written over after the call. */
    snprintf(name, sizeof(name), "%s", "Number");
    methods[0].name = name;
    methods[0].fn = ObjectNumber;
    methods[0].user = NULL;
    methods[1].name = "Add";
    methods[1].fn = ObjectAdd;
    methods[1].user = (void*)&s_ten;
    methods[2].name = "__gc";
    methods[2].fn = ObjectNumber;
    methods[2].user = NULL;
    s_probeType = s_objects->add_type("Probe", methods, 3, OnEnded);
    memset(name, 'x', sizeof(name) - 1);
    memset(methods, 0, sizeof(methods));
    s_otherType = s_objects->add_type("ProbeOther", NULL, 0, NULL);
    Check(s_probeType != 0 && s_otherType != 0 && s_probeType != s_otherType, "objects: two types");

    memset(wrong, 0, sizeof(wrong));
    wrong[0].name = "Same";
    wrong[0].fn = ObjectNumber;
    wrong[1] = wrong[0];
    Check(s_objects->add_type(NULL, NULL, 0, NULL) == 0 && s_objects->add_type("", NULL, 0, NULL) == 0 && s_objects->add_type("Probe", NULL, 0, NULL) == 0, "objects: a type without a name, a name used already");
    Check(s_objects->add_type("Wrong", wrong, 2, NULL) == 0 && s_objects->add_type("Wrong", NULL, 1, NULL) == 0, "objects: the same method twice, no methods");
    wrong[1].name = "";
    Check(s_objects->add_type("Wrong", wrong, 2, NULL) == 0, "objects: a method with an empty name");
    wrong[1].name = NULL;
    Check(s_objects->add_type("Wrong", wrong, 2, NULL) == 0, "objects: a method without a name");
    wrong[1].name = "Other";
    wrong[1].fn = NULL;
    Check(s_objects->add_type("Wrong", wrong, 2, NULL) == 0, "objects: a method without a function");

    if (!s_lua->state()) {
        Check(s_objects->create(s_probeType) == 0, "objects: none without a script context");
    }
}

/* ProbeDo('points', function, script table or nil): the wrong uses of the kept functions and of the widgets. */
static void Points(void* state) {
    int top = s_lua->top(state);
    int secure = s_lua->is_secure(state);
    uint64_t kept = s_lua->keep_function(state, 2);
    uint64_t again = s_lua->keep_function(state, 2);
    uint64_t widget = s_lua->type(state, 3) == 5 ? s_widgets->from_script(state, 3) : 0;
    uint64_t later;
    uint64_t one = 1;
    char line[160];

    Check(kept != 0 && again != 0 && kept != again, "a function kept twice has two numbers");
    Check(s_lua->keep_function(NULL, 2) == 0 && s_lua->keep_function(state, 0) == 0 && s_lua->keep_function(state, top + 1) == 0 && s_lua->keep_function(state, -top - 1) == 0, "keep_function: no state, no such index");
    Check(s_lua->keep_function(state, -10000) == 0 && s_lua->keep_function(state, -10002) == 0 && s_lua->keep_function(state, -10003) == 0, "keep_function: pseudo-indexes");
    Check(s_lua->keep_function(state, 1) == 0, "keep_function: not a function");
    Check(s_lua->call_function(0, NULL, NULL) == 0 && s_lua->call_function(kept ^ (one << 24), NULL, NULL) == 0 && s_lua->call_function(kept + 1000, NULL, NULL) == 0 && s_lua->call_function(kept | (one << 63), NULL, NULL) == 0 && s_lua->call_function(0x0123456789ABCDEF, NULL, NULL) == 0, "call_function: numbers made up");
    s_lua->drop_function(0);
    s_lua->drop_function(kept ^ (one << 24));
    s_lua->drop_function(0x0123456789ABCDEF);
    Check(s_lua->call_function(kept, NULL, NULL) == 1 && s_lua->call_function(again, NULL, NULL) == 1, "dropping a number made up drops nothing");
    s_lua->drop_function(kept);
    Check(s_lua->call_function(kept, NULL, NULL) == 0 && s_lua->call_function(again, NULL, NULL) == 1, "a dropped function is not called, the other is");
    s_lua->drop_function(kept);
    later = s_lua->keep_function(state, 2);
    Check(later != 0 && later != kept && later != again && s_lua->call_function(kept, NULL, NULL) == 0 && s_lua->call_function(later, NULL, NULL) == 1, "a slot used again has another number");
    s_lua->drop_function(again);
    snprintf(line, sizeof(line), "points kept slots %u %u %u", (unsigned)(kept & 0xFFFFFF), (unsigned)(again & 0xFFFFFF), (unsigned)(later & 0xFFFFFF));
    Say(line);
    s_anyKept = later;

    Check(s_widgets->from_script(NULL, 3) == 0 && s_widgets->from_script(state, 0) == 0 && s_widgets->from_script(state, top + 1) == 0 && s_widgets->from_script(state, -top - 1) == 0, "from_script: no state, no such index");
    Check(s_widgets->from_script(state, -10000) == 0 && s_widgets->from_script(state, -10002) == 0 && s_widgets->from_script(state, -10003) == 0, "from_script: pseudo-indexes");
    Check(s_widgets->from_script(state, 1) == 0 && s_widgets->from_script(state, 2) == 0, "from_script: not a script table");
    Check(Dead(0) == 0 && Dead(0x0123456789ABCDEF) == 0 && Dead(later) == 0 && Dead(kept) == 0, "widgets: numbers made up, and the number of a kept function");
    Check(s_widgets->push(state, 0) == 0 && s_widgets->push(state, later) == 0 && s_widgets->push(NULL, widget) == 0 && s_lua->top(state) == top, "push: nothing pushed for nothing");

    if (widget) {
        Check(s_widgets->from_script(state, 3) == widget, "a widget has one number");
        Check(s_widgets->alive(widget) == 1 && s_widgets->type(widget) != NULL && s_widgets->is_type(widget, NULL) == 0 && s_widgets->is_type(widget, "no such type") == 0, "a live widget");
        Check(Dead(widget ^ (one << 24)) == 0 && Dead(widget + 1000) == 0 && Dead(widget | (one << 63)) == 0, "widgets: the numbers next to a live one");
        Check(s_lua->call_function(widget, NULL, NULL) == 0, "call_function: the number of a widget");
        s_lua->drop_function(widget);
        Check(s_widgets->alive(widget) == 1, "drop_function: the number of a widget");
        s_widgets->rect(widget, NULL, NULL, NULL, NULL);
        Check(s_widgets->push(state, widget) == 1 && s_lua->top(state) == top + 1 && s_widgets->from_script(state, -1) == widget, "push gives the script table");
        s_lua->set_top(state, top);
        s_anyWidget = widget;
    }

    Check(s_lua->top(state) == top && s_lua->is_secure(state) == secure, "points: stack and taint as found");
}

/* ---- Functions kept before the first file of an interface */

/* With TABLES_PROBE_KEEP set (game-check.sh). None in the first two, then more each time: they reach the numbers
   the templates of the interface before had. */
enum { EARLY_STEP = 1000, EARLY_MOST = 8 * EARLY_STEP };
static uint64_t s_early[EARLY_MOST];
static int s_earlyCount;
static int s_interfaces;

static int EarlyKept(void* state) {
    int top = s_lua->top(state);
    int kept = 0;
    int i;

    s_lua->get_global(state, "CreateFrame");

    for (i = 0; i < s_earlyCount; i++) {
        kept += s_lua->is_function(s_early[i], state, -1) == 1;
    }

    s_lua->set_top(state, top);
    return kept;
}

static void KeepEarly(void) {
    void* state = s_lua->state();
    int top = s_lua->top(state);
    int i;

    s_interfaces++;
    s_earlyCount = s_interfaces > 2 ? (s_interfaces - 2) * EARLY_STEP : 0;
    s_earlyCount = s_earlyCount < EARLY_MOST ? s_earlyCount : EARLY_MOST;
    s_lua->get_global(state, "CreateFrame");

    for (i = 0; i < s_earlyCount; i++) {
        s_early[i] = s_lua->keep_function(state, -1);
    }

    s_lua->set_top(state, top);

    if (s_earlyCount) {
        Check(EarlyKept(state) == s_earlyCount, "early: functions kept with the event names");
    }
}

static void CheckEarly(uint32_t where, int after) {
    char text[160];
    int kept;

    if (!s_earlyCount) {
        return;
    }

    kept = EarlyKept(s_lua->state());
    snprintf(text, sizeof(text), "early: interface %d, where=%u after=%d: %d of %d kept functions are the ones kept", s_interfaces, (unsigned)where, after, kept, s_earlyCount);
    Check(kept == s_earlyCount, text);
}

/* ---- The other tables */

static void OnEventNames(uint32_t where, const char* const** names, uint32_t* count) {
    uint32_t have = *count;
    char line[120];

    if (getenv("TABLES_PROBE_KEEP")) {
        KeepEarly();
    }

    free((void*)s_names);
    s_names = (const char**)malloc((have + 3) * sizeof(*s_names));
    memcpy((void*)s_names, *names, have * sizeof(*s_names));
    s_names[have] = "PROBE_EVENT";
    s_names[have + 1] = "";
    s_names[have + 2] = "PROBE_SECOND";

    snprintf(line, sizeof(line), "names where=%u count=%u bad=%d", (unsigned)where, (unsigned)have, s_badNames);
    Say(line);

    switch (s_badNames) {
    case 1:
        *count = have - 1;
        break;
    case 2:
        s_names[0] = "MOVED";
        *names = s_names;
        *count = have + 3;
        break;
    case 3:
        *names = NULL;
        *count = have + 3;
        break;
    default:
        *names = s_names;
        *count = have + 3;
        break;
    }

    s_badNames = 0;
}

/* The globals 1 and 2, kept from the calls the client makes with the taint set aside, called later from a frame. */
enum { IN_OWN, IN_FRAME, IN_LOAD, IN_MESSAGE, PLACES };
enum { GLOBALS_OFF, GLOBALS_KEEP, GLOBALS_CALL };
static const char* const s_placeNames[PLACES] = { "globals kept in as_own", "globals kept in a frame", "globals kept in a load notice", "globals kept in a message" };
static uint64_t s_globals[PLACES][2];
static int s_globalsWork;

static void KeepGlobals(void* user) {
    int place = *(const int*)user;
    void* state = s_lua->state();
    int top;
    int i;

    if (s_globalsWork != GLOBALS_KEEP) {
        return;
    }

    top = s_lua->top(state);

    for (i = 0; i < 2; i++) {
        s_lua->raw_geti(state, -10002, i + 1); /* the table of the globals */
        s_globals[place][i] = s_lua->keep_function(state, -1);
        s_lua->set_top(state, top);
    }

    Check(s_globals[place][0] != 0 && s_globals[place][1] != 0 && s_lua->is_secure(state), s_placeNames[place]);
}

static void KeepGlobalsIn(int place) {
    KeepGlobals(&place);
}

static void CallGlobals(void) {
    int called = 0;
    int place;
    int i;

    for (place = 0; place < PLACES; place++) {
        for (i = 0; i < 2; i++) {
            called += s_lua->call_function(s_globals[place][i], NULL, NULL);
            s_lua->drop_function(s_globals[place][i]);
        }
    }

    Check(called == PLACES * 2, "globals called from a frame");
    s_globalsWork = GLOBALS_OFF;
}

static void OnLoad(uint32_t where, int after, const char* toc, const char* addon) {
    char line[400];
    void* state = s_lua->state();

    if (where != EXT_INTERFACE_ADDON) {
        CheckEarly(where, after);
    }

    /* A new interface, the first of the game or a reload: what was kept in the one before is unknown in it. */
    if (!after && where != EXT_INTERFACE_ADDON && (s_anyKept || s_anyWidget)) {
        Check(s_lua->call_function(s_anyKept, NULL, NULL) == 0 && Dead(s_anyWidget) == 0 && s_widgets->push(state, s_anyWidget) == 0, "a new interface: the numbers of the one before are dead");
        s_anyKept = 0;
        s_anyWidget = 0;
    }

    if (!after && where != EXT_INTERFACE_ADDON && s_anyObject) {
        char counts[120];
        Check(DeadObject(state, s_anyObject) == 0 && s_endedTwice == 0, "a new interface: the objects of the one before are over");
        snprintf(counts, sizeof(counts), "objects ended %u, twice %u", s_endedCount, s_endedTwice);
        Say(counts);
        s_anyObject = 0;
    }

    if (s_loadPush == 2) {
        s_lua->error(state, "raised inside a load notice");
    }

    /* A notice that pushes much and leaves values behind: the client must not hand them to the files. */
    if (s_loadPush) {
        s_lua->as_own(PushWork, NULL);
        PushWork(NULL);
        s_lua->push_number(state, 1);
        s_lua->push_number(state, 2);
        s_lua->push_number(state, 3);
        return;
    }

    snprintf(line, sizeof(line), "load where=%u after=%d toc=%s addon=%s secure=%d", (unsigned)where, after, toc ? toc : "(null)", addon ? addon : "(null)", s_lua->is_secure(state));
    Say(line);

    KeepGlobalsIn(IN_LOAD);
    ProtectReads((void*)"a load notice");

    if (!after) {
        s_interface->execute("PROBE_LOADS = (PROBE_LOADS or 0) + 1", "probe-load");
    }
}

static int OnReceive(uint32_t opcode, uint32_t time, const uint8_t* body, uint32_t size) {
    char line[160];
    void* state = s_lua->state();
    snprintf(line, sizeof(line), "recv opcode=%u time=%u size=%u first=%d last=%d secure=%d", (unsigned)opcode, (unsigned)time, (unsigned)size, size ? body[0] : -1, size ? body[size - 1] : -1, state ? s_lua->is_secure(state) : -1);
    Say(line);

    KeepGlobalsIn(IN_MESSAGE);
    ProtectReads((void*)"a message");

    /* A long body is summed, to see that every byte came. */
    if (size > 1000) {
        uint32_t sum = 0;
        uint32_t i;

        for (i = 0; i < size; i++) {
            sum = sum * 31 + body[i];
        }

        snprintf(line, sizeof(line), "recv-big opcode=%u size=%u sum=%08x", (unsigned)opcode, (unsigned)size, (unsigned)sum);
        Say(line);
    }

    /* One opcode is left to the client, to see it dropped as without a handler. */
    return opcode != s_net->first_opcode() + 1;
}

static void OnCharacterCreate(void) {
    char line[80];
    s_creates++;
    snprintf(line, sizeof(line), "create %u sent=%d", s_creates, s_net->send(s_net->first_opcode() + 14, "x", 1));
    Say(line);
}

static void OnBytes(void* user, const void* bytes, uint32_t size) {
    const uint8_t* at = (const uint8_t*)bytes;
    uint32_t sum = 0;
    uint32_t i;
    char line[120];

    for (i = 0; i < size; i++) {
        sum = sum * 31 + at[i];
    }

    snprintf(line, sizeof(line), "bytes %s size=%u sum=%08x", (const char*)user, (unsigned)size, (unsigned)sum);
    Say(line);
}

static void Read(const char* tag, const char* name, uint32_t flags, uint32_t max) {
    char line[400];
    int status = s_files->read(name, flags, max, OnBytes, (void*)tag);
    snprintf(line, sizeof(line), "read %s status=%d exists=%d name=%s", tag, status, s_files->exists(name, flags), name);
    Say(line);
}

/*
 * Probe\Alias.txt is another name for the table of contents of the glue. Wrong answers the client must refuse: a file
 * of the interface code sent to a loose file, and an answer without a name.
 */
static int OnResolve(const char* name, char* other, uint32_t size) {
    InterlockedIncrement(&s_resolves);

    if (!_stricmp(name, "Probe\\Alias.txt")) {
        snprintf(other, size, "%s", "Interface\\GlueXML\\GlueXML.toc");
        return 1;
    }

    if (!_stricmp(name, "Interface\\GlueXML\\ProbeCode.lua")) {
        snprintf(other, size, "%s", "Probe\\Loose.lua");
        return 1;
    }

    if (!_stricmp(name, "Probe\\Empty.txt")) {
        return 1;
    }

    if (!_stricmp(name, "Probe\\Renamed.txt")) {
        snprintf(other, size, "%s", "Probe\\Given.txt");
        return 1;
    }

    if (!_stricmp(name, "Probe\\Again.txt")) {
        /* Asked from inside the resolver: not resolved again, so the alias is not found. */
        snprintf(other, size, "%s", s_files->exists("Probe\\Alias.txt", 0) ? "Probe\\Wrong.txt" : "Interface\\GlueXML\\GlueXML.toc");
        return 1;
    }

    return 0;
}

/*
 * Probe\Given.txt is ten bytes of ours and Probe\Hollow.txt is empty. It would also give the code of the interface, the file
 * Probe\Alias.txt stands for, and Probe\Refused.txt with bytes and the answer 0: the client must take none of these.
 */
static volatile LONG s_provides;
static volatile LONG s_otherProvides;

/* Another provider: Probe\Given.txt has other bytes, and it has a file that is on the disk too. */
static int OnProvideOther(const char* name, void (*write)(void* user, const void* bytes, uint32_t size), void* user) {
    InterlockedIncrement(&s_otherProvides);

    if (_stricmp(name, "Probe\\Given.txt") && _stricmp(name, "Probe\\Loose.lua")) {
        return 0;
    }

    if (write) {
        write(user, "other", 5);
    }

    return 1;
}

static int OnProvide(const char* name, void (*write)(void* user, const void* bytes, uint32_t size), void* user) {
    InterlockedIncrement(&s_provides);

    if (!_strnicmp(name, "Interface\\GlueXML\\", 18)) {
        Say("FAIL the provider was asked for the code of the interface");
        return 1;
    }

    if (!_stricmp(name, "Probe\\Given.txt")) {
        if (write) {
            write(user, "0123456789", 10);
            write(user, "again", 5);
        }

        return 1;
    }

    if (!_stricmp(name, "Probe\\Hollow.txt")) {
        return 1;
    }

    if (!_stricmp(name, "Probe\\Refused.txt")) {
        if (write) {
            write(user, "refused", 7);
        }

        return 0;
    }

    if (!_stricmp(name, "Probe\\Within.txt")) {
        /* Asked from inside the provider: it is not asked again, nor is the resolver. */
        return s_files->exists("Probe\\Given.txt", 0) || s_files->exists("Probe\\Alias.txt", 0);
    }

    return 0;
}

static void Provided(void) {
    char line[120];
    s_provides = 0;
    Read("given", "Probe\\Given.txt", 0, 1u << 20);
    Read("given-raw", "Probe\\Given.txt", EXT_FILE_RAW, 1u << 20);
    Read("given-small", "Probe\\Given.txt", 0, 9);
    Read("renamed", "Probe\\Renamed.txt", 0, 1u << 20);
    Read("hollow", "Probe\\Hollow.txt", 0, 1u << 20);
    Read("refused", "Probe\\Refused.txt", 0, 1u << 20);
    Read("within", "Probe\\Within.txt", 0, 1u << 20);
    Read("toc-kept", "Interface\\GlueXML\\GlueXML.toc", 0, 1u << 20);
    Read("alias-kept", "Probe\\Alias.txt", 0, 1u << 20);
    snprintf(line, sizeof(line), "provides %ld", (long)s_provides);
    Say(line);
}

static void Files(const char* when) {
    char line[120];
    snprintf(line, sizeof(line), "files %s", when);
    Say(line);
    Read("toc", "Interface\\GlueXML\\GlueXML.toc", 0, 1u << 20);
    Read("toc-raw", "Interface\\GlueXML\\GlueXML.toc", EXT_FILE_RAW, 1u << 20);
    Read("small", "Interface\\GlueXML\\GlueXML.toc", 0, 4);
    Read("none", "Probe\\NoSuchFile.txt", 0, 1u << 20);
    Read("alias", "Probe\\Alias.txt", 0, 1u << 20);
    Read("alias-raw", "Probe\\Alias.txt", EXT_FILE_RAW, 1u << 20);
    Read("code", "Interface\\GlueXML\\ProbeCode.lua", 0, 1u << 20);
    Read("empty", "Probe\\Empty.txt", 0, 1u << 20);
    Read("again", "Probe\\Again.txt", 0, 1u << 20);
    Read("loose", "Probe\\Loose.lua", 0, 1u << 20);
    Check(s_files->read(NULL, 0, 1, OnBytes, NULL) == EXT_FILE_NOT_FOUND && s_files->read("x", 0, 1, NULL, NULL) == EXT_FILE_NOT_FOUND && !s_files->exists(NULL, 0), "files null arguments");
    snprintf(line, sizeof(line), "resolves %ld", (long)s_resolves);
    Say(line);
}

/* ---- Every function where it must do nothing: from a thread that is not the main one, or once the client closes. */

static int Never(void* state, void* user) {
    (void)state;
    (void)user;
    return 0;
}

static void NeverOwn(void* user) {
    *(int*)user = 1;
}

/* `state`: two numbers, the failures counted and whether the functions of "files" still serve. */
static DWORD WINAPI Nothing(void* state) {
    int* failures = (int*)state;
    int serving = failures[1];
    void* context = state; /* any address: it must not be used */
    size_t length = 5;
    int ran = 0;

    *failures = 0;
    *failures += s_lua->state() != NULL;
    *failures += s_lua->top(context) != 0;
    s_lua->set_top(context, 0);
    *failures += s_lua->check_stack(context, 1) != 0;
    *failures += s_lua->type(context, 1) != -1;
    *failures += s_lua->to_boolean(context, 1) != 0;
    *failures += s_lua->to_number(context, 1) != 0;
    *failures += s_lua->to_lstring(context, 1, &length) != NULL || length != 0;
    *failures += s_lua->next(context, 1) != 0;
    s_lua->raw_geti(context, 1, 1);
    s_lua->raw_set(context, 1);
    s_lua->set_field(context, 1, "x");
    s_lua->push_nil(context);
    s_lua->push_boolean(context, 1);
    s_lua->push_number(context, 1);
    s_lua->push_lstring(context, "x", 1);
    s_lua->create_table(context, 0, 0);
    s_lua->error(context, "never");
    *failures += s_lua->protect(context, 0, Never, NULL) != -1;
    *failures += s_lua->is_secure(context) != 0;
    s_lua->as_own(NeverOwn, &ran);
    *failures += ran;
    *failures += s_interface->register_function("ProbeNothing", Never, NULL) != 0;
    s_interface->set_event_names(NULL);
    *failures += s_interface->event_index("PROBE_EVENT", -1) != -1;
    s_interface->signal_event(context, 0, 1);
    s_interface->set_load(NULL);
    s_interface->execute("PROBE_NOTHING = 1", "probe-nothing");
    s_net->set_receive(NULL);
    *failures += s_net->connected() != 0;
    *failures += s_net->send(s_net->first_opcode(), "x", 1) != 0;
    s_net->set_character_create(NULL);
    s_files->set_resolver(NULL);
    s_files->set_provider(NULL);
    *failures += s_lua->keep_function(context, 1) != 0;
    *failures += s_lua->call_function(s_anyKept, NULL, NULL) != 0;
    *failures += s_lua->is_function(s_anyKept, context, 1) != 0;
    *failures += s_lua->forward_function(s_anyKept, NULL, NULL, context, 1) != 0;
    s_lua->drop_function(s_anyKept);
    *failures += s_widgets->from_script(context, 1) != 0;
    *failures += s_widgets->push(context, s_anyWidget) != 0;
    *failures += Dead(s_anyWidget);
    *failures += s_lua->get_global(context, "ProbeAdd") != -1;
    *failures += s_objects->add_type("Nothing", NULL, 0, NULL) != 0;
    *failures += s_objects->create(s_probeType) != 0;
    *failures += s_objects->from_script(context, 1, s_probeType) != 0;
    *failures += DeadObject(context, s_anyObject);
    s_xml->set_parsed(NULL);
    s_xml->set_element(NULL);
    s_xml->set_source(NULL);
    *failures += s_xml->name((const ext_xml_node*)context) != NULL || s_xml->text((const ext_xml_node*)context) != NULL || s_xml->attribute((const ext_xml_node*)context, "x") != NULL || s_xml->attribute_at((const ext_xml_node*)context, 0, NULL, NULL) != 0;
    *failures += s_xml->parent((const ext_xml_node*)context) != NULL || s_xml->first_child((const ext_xml_node*)context) != NULL || s_xml->next((const ext_xml_node*)context) != NULL;
    *failures += s_xml->set_name((ext_xml_node*)context, "x") != 0 || s_xml->set_text((ext_xml_node*)context, "x") != 0 || s_xml->set_attribute((ext_xml_node*)context, "x", "x") != 0 || s_xml->remove((ext_xml_node*)context) != 0;
    *failures += s_xml->add((ext_xml_node*)context, NULL, "x") != NULL || s_xml->copy((const ext_xml_node*)context, (ext_xml_node*)context, NULL) != NULL || s_xml->move((ext_xml_node*)context, (ext_xml_node*)context, NULL) != 0;
    *failures += s_xml->load_template(s_anyWidget, "x") != 0;
    s_xml->set_done(NULL);
    *failures += s_xml->level_taint(s_anyWidget) != 0 || s_xml->run_with(EXT_XML_CLEAN, RunNothing, NULL) != 0;
    {
        ext_look_choice choice = { 0, 100 };
        ext_look_state look;
        uint32_t fate = 7;
        look.revision = 7;
        *failures += s_looks->set(LOOKS_SUBJECT, &choice, 1) != 0 || s_looks->clear(LOOKS_SUBJECT) != 0;
        *failures += s_looks->state(LOOKS_SUBJECT, &look, sizeof(look)) != 0 || look.revision != 7;
        *failures += s_looks->list(LOOKS_SUBJECT, &choice, &fate, 1) != 0 || s_looks->shown(LOOKS_SUBJECT, &choice, 1) != 0 || fate != 7 || choice.choice != 100;
        s_looks->set_shown(NULL);
    }
    /* These two belong to any thread: they still answer, the file is not there. Closed, they answer the same. */
    *failures += s_files->exists("Probe\\NoSuchFile.txt", 0) != 0;
    *failures += s_files->read("Probe\\NoSuchFile.txt", 0, 16, OnBytes, (void*)"nothing") != EXT_FILE_NOT_FOUND;

    if (!serving) {
        *failures += s_files->exists("Interface\\GlueXML\\GlueXML.toc", 0) != 0;
        *failures += s_files->read("Interface\\GlueXML\\GlueXML.toc", 0, 1u << 20, OnBytes, (void*)"nothing") != EXT_FILE_NOT_FOUND;
    }

    /* Those of "progress" and "shaders" too: only once the client closes do they answer nothing. */
    if (!serving) {
        ext_progress_desc desc;
        ext_shaders_info info;
        memset(&desc, 0, sizeof(desc));
        desc.struct_size = sizeof(desc);
        info.struct_size = sizeof(info);
        *failures += s_progress->open(&desc) != 0;
        *failures += s_progress->update(1, 1, 1, "x") != 0 || s_progress->is_cancelled(1) != 0 || s_progress->close(1) != 0;
        *failures += s_shaders->info(&info) != 0 || s_shaders->rebuild() != 0;
        *failures += s_shaders->add(s_pixelProgram, sizeof(s_pixelProgram), NULL, NULL) != EXT_SHADERS_NOTHING;
        *failures += s_shaders->add_file("Extension\\Own.bls", NULL, NULL) != EXT_SHADERS_NOTHING;
    }

    return 0;
}

static int FromAnotherThread(void) {
    int failures[2] = { -1, 1 };
    HANDLE thread = CreateThread(NULL, 0, Nothing, failures, 0, NULL);

    if (!thread) {
        return -1;
    }

    WaitForSingleObject(thread, 10000);
    CloseHandle(thread);
    return failures[0];
}

static void AfterClosing(const char* when) {
    int failures[2] = { -1, 0 };
    char line[80];
    Nothing(failures);
    snprintf(line, sizeof(line), "%s after-closing %s failures=%d", failures[0] ? "FAIL" : "ok", when, failures[0]);
    Say(line);
}

/*
 * The world of the game ends. Before the closing stage the tables serve as ever; after it, when the client closes from
 * inside the world, they answer nothing.
 */
static void OnLife(const ext_life* life) {
    char line[120];

    if (life->event != EXT_LIFE_WORLD_LEAVE) {
        return;
    }

    if (s_closing) {
        AfterClosing("world-leave");
        return;
    }

    snprintf(line, sizeof(line), "world-leave serving state=%d toc=%d", s_lua->state() != NULL, s_files->exists("Interface\\GlueXML\\GlueXML.toc", 0));
    Say(line);
}

/* ---- ProbeDo(what) */

static int Do(void* state, void* user) {
    const char* what = s_lua->to_lstring(state, 1, NULL);
    char line[200];
    (void)user;

    if (!what) {
        return 0;
    }

    if (!strcmp(what, "points")) {
        Points(state);
    } else if (!strcmp(what, "points-alive")) {
        /* What another thread could not take away. */
        Check(s_lua->call_function(s_anyKept, NULL, NULL) == 1, "the kept function is still called");
        Check(s_anyWidget == 0 || s_widgets->alive(s_anyWidget) == 1, "the widget is still alive");
        Check(s_anyObject == 0 || s_objects->alive(s_anyObject) == 1, "the object is still alive");
    } else if (!strcmp(what, "object")) {
        /* Another object of the DLL, held until the context closes. */
        uint64_t object = s_objects->create(s_probeType);
        int top = s_lua->top(state);
        Check(object != 0 && s_objects->alive(object) == 1 && s_objects->push(state, object) == 1 && s_lua->type(state, -1) == 7, "an object made, held and pushed");
        Check(s_objects->from_script(state, -1, s_probeType) == object && s_objects->from_script(state, -1, s_otherType) == 0 && s_objects->from_script(state, -1, 0) == 0 && s_objects->from_script(state, 1, s_probeType) == 0, "an object known by its type");
        Check(s_objects->from_script(state, 0, s_probeType) == 0 && s_objects->from_script(state, top + 2, s_probeType) == 0 && s_objects->from_script(state, -10000, s_probeType) == 0 && s_objects->from_script(state, -10002, s_probeType) == 0 && s_objects->from_script(state, -10003, s_probeType) == 0 && s_objects->from_script(NULL, 1, s_probeType) == 0, "from_script of objects: no such index, no state");
        s_lua->set_top(state, top);
        Check(DeadObject(state, 0) == 0 && DeadObject(state, object ^ ((uint64_t)1 << 24)) == 0 && DeadObject(state, object + 1000) == 0 && DeadObject(state, object | ((uint64_t)1 << 63)) == 0 && DeadObject(state, s_anyWidget) == 0 && DeadObject(state, s_anyKept) == 0 && s_objects->push(NULL, object) == 0, "objects: numbers made up, and those of a widget and of a function");
        Check(Dead(object) == 0 && s_lua->call_function(object, NULL, NULL) == 0, "the number of an object is no widget and no function");
        Check(s_objects->create(0) == 0 && s_objects->create(9999) == 0, "objects: no such type");
        Check(s_lua->top(state) == top, "objects leave the stack");
        s_anyObject = object;
    } else if (!strcmp(what, "protect-reads")) {
        s_protectWork = 1;
        s_lua->as_own(ProtectReads, (void*)"as_own");
    } else if (!strcmp(what, "protect-quiet")) {
        s_protectWork = 0;
    } else if (!strcmp(what, "frame-say")) {
        s_frameSay = 1;
    } else if (!strcmp(what, "globals-keep")) {
        int place = IN_OWN;
        s_globalsWork = GLOBALS_KEEP;
        s_lua->as_own(KeepGlobals, &place);
    } else if (!strcmp(what, "globals-call")) {
        s_globalsWork = GLOBALS_CALL;
    } else if (!strcmp(what, "reload")) {
        /* Once: the game interface is loaded again, as the code of the client asks for it. */
        if (!s_reloaded) {
            s_reloaded = 1;
            Say("asks for the interface again");
            s_interface->execute("ReloadUI()", "probe-reload");
        }
    } else if (!strcmp(what, "replace")) {
        Check(s_interface->register_function("ProbeAdd", Add, (void*)&s_frames) == 1, "replace ProbeAdd");
    } else if (!strcmp(what, "remove")) {
        Check(s_interface->register_function("ProbeAdd", NULL, NULL) == 1, "remove ProbeAdd");
        Check(s_interface->register_function("ProbeAdd", NULL, NULL) == 0, "remove ProbeAdd twice answers 0");
        Check(s_interface->register_function("ProbeNever", NULL, NULL) == 0, "remove an unknown name answers 0");
        Check(s_interface->register_function(NULL, Add, NULL) == 0 && s_interface->register_function("", Add, NULL) == 0, "no name answers 0");
    } else if (!strcmp(what, "remove-echo")) {
        Check(s_interface->register_function("ProbeEcho", NULL, NULL) == 1, "remove ProbeEcho");
    } else if (!strcmp(what, "push")) {
        s_lua->as_own(PushWork, NULL);
    } else if (!strcmp(what, "rewrite")) {
        int i;

        for (i = 0; i < 200; i++) {
            s_interface->register_function("ProbeAdd", Add, NULL);
        }
    } else if (!strcmp(what, "own-raise")) {
        s_lua->as_own(RaiseWork, state);
    } else if (!strcmp(what, "own-raise-context")) {
        s_lua->as_own(RaiseWork, s_lua->state());
    } else if (!strcmp(what, "own-nested")) {
        s_lua->as_own(NestedOwn, NULL);
    } else if (!strcmp(what, "protect-own-raise")) {
        int before = s_lua->is_secure(state);
        int top = s_lua->top(state);
        Check(s_lua->protect(state, 0, OwnRaise, NULL) == -1 && s_lua->is_secure(state) == before, "protect puts the taint back after an error out of as_own");
        s_lua->set_top(state, top);
    } else if (!strcmp(what, "co-state")) {
        void* context = s_lua->state();
        int top = s_lua->top(context);
        int32_t index = s_interface->event_index("PROBE_EVENT", -1);
        Check(state != context, "a coroutine has its own state");
        Check(s_lua->protect(state, 0, SameState, state) == 0, "protect hands over the state it was given");
        /* An event takes the context: with the state of the coroutine it reaches no frame. */
        s_lua->push_lstring(state, "PROBE_EVENT", 11);
        s_lua->push_number(state, 76);
        s_interface->signal_event(state, (uint32_t)index, 2);
        s_lua->set_top(state, -3);
        s_lua->push_lstring(context, "PROBE_EVENT", 11);
        s_lua->push_number(context, 77);
        s_interface->signal_event(context, (uint32_t)index, 2);
        s_lua->set_top(context, top);
    } else if (!strcmp(what, "send-long")) {
        static char body[EXT_NET_SEND_MAX + 1];
        Check(s_net->connected() == 1 && s_net->send(s_net->first_opcode(), body, sizeof(body)) == 0, "a body above EXT_NET_SEND_MAX is not sent");
    } else if (!strcmp(what, "own-rawset")) {
        s_lua->as_own(RawSetWork, state);
    } else if (!strcmp(what, "own-nested-raise")) {
        s_lua->as_own(NestedRaise, state);
    } else if (!strcmp(what, "load-raise")) {
        s_loadPush = 2;
    } else if (!strcmp(what, "read-block")) {
        CloseHandle(CreateThread(NULL, 0, BlockThread, NULL, 0, NULL));
    } else if (!strcmp(what, "load-push")) {
        s_loadPush = 1;
    } else if (!strcmp(what, "load-quiet")) {
        s_loadPush = 0;
        s_inside = 0;
    } else if (!strcmp(what, "late")) {
        Check(s_interface->register_function("ProbeLate", Secure, NULL) == 1, "register ProbeLate");
    } else if (!strcmp(what, "threads")) {
        int failures = FromAnotherThread();
        snprintf(line, sizeof(line), "%s threads failures=%d", failures ? "FAIL" : "ok", failures);
        Say(line);
    } else if (!strcmp(what, "wrong")) {
        int top = s_lua->top(state);
        int32_t index = s_interface->event_index("PROBE_EVENT", -1);

        Check(s_lua->protect(state, 0, NULL, NULL) == -1 && s_lua->top(state) == top + 1 && s_lua->type(state, -1) == 4, "protect without a function");
        s_lua->set_top(state, top);
        Check(s_lua->protect(state, top + 5, Never, NULL) == -1 && s_lua->top(state) == top + 1, "protect with too many arguments");
        s_lua->set_top(state, top);
        Check(s_lua->protect(state, -1, Never, NULL) == -1, "protect with a negative count");
        s_lua->set_top(state, top);
        Check(s_lua->protect(NULL, 0, Never, NULL) == -1, "protect without a state");
        s_lua->as_own(NULL, NULL);
        Check(s_lua->is_secure(NULL) == 0 && s_lua->top(NULL) == 0, "null state");
        s_interface->signal_event(state, 0x7FFFFFFF, 1);
        s_interface->signal_event(state, index < 0 ? 0 : (uint32_t)index, 0);
        s_interface->signal_event(state, index < 0 ? 0 : (uint32_t)index, top + 50);
        s_interface->signal_event(NULL, 0, 1);
        s_interface->execute(NULL, "probe");
        Check(s_interface->event_index(NULL, -1) == -1 && s_interface->event_index("NO_SUCH_EVENT", 5) == -1 && s_interface->event_index("PROBE_EVENT", 0x7FFFFFFF) == index, "event_index wrong arguments");
        Check(s_net->send(s_net->first_opcode(), NULL, 4) == 0, "send without a body");
        Check(s_lua->top(state) == top, "wrong uses leave the stack");
    } else if (!strcmp(what, "execute")) {
        s_interface->execute("PROBE_EXECUTED = (PROBE_EXECUTED or 0) + 1", "probe-execute");
        s_interface->execute("error('probe execute error')", "probe-execute-error");
        s_interface->execute("this is not lua", "probe-execute-syntax");
    } else if (!strcmp(what, "names-short")) {
        s_badNames = 1;
    } else if (!strcmp(what, "names-moved")) {
        s_badNames = 2;
    } else if (!strcmp(what, "names-null")) {
        s_badNames = 3;
    } else if (!strcmp(what, "shader-block")) {
        CloseHandle(CreateThread(NULL, 0, ShaderBlockThread, NULL, 0, NULL));
    } else if (!strcmp(what, "net")) {
        snprintf(line, sizeof(line), "net first=%u connected=%d send=%d", (unsigned)s_net->first_opcode(), s_net->connected(), s_net->send(s_net->first_opcode(), "abc", 3));
        Say(line);
    } else if (!strcmp(what, "net-off")) {
        s_net->set_receive(NULL);
        s_net->set_character_create(NULL);
    } else if (!strcmp(what, "net-on")) {
        s_net->set_receive(OnReceive);
        s_net->set_character_create(OnCharacterCreate);
    } else if (!strcmp(what, "files")) {
        Files("asked");
    } else if (!strcmp(what, "resolver-off")) {
        s_files->set_resolver(NULL);
    } else if (!strcmp(what, "resolver-on")) {
        s_files->set_resolver(OnResolve);
    } else if (!strcmp(what, "provider-off")) {
        s_files->set_provider(NULL);
    } else if (!strcmp(what, "provider-on")) {
        s_files->set_provider(OnProvide);
    } else if (!strcmp(what, "provider-other")) {
        s_files->set_provider(OnProvideOther);
    } else if (!strcmp(what, "provider-counts")) {
        char counts[80];
        snprintf(counts, sizeof(counts), "provider counts %ld %ld", (long)s_provides, (long)s_otherProvides);
        Say(counts);
        s_provides = 0;
        s_otherProvides = 0;
    } else if (!strcmp(what, "provided")) {
        Provided();
    } else if (!strcmp(what, "index")) {
        int32_t first = s_interface->event_index("probe_event", -1);
        snprintf(line, sizeof(line), "index probe_event=%d hinted=%d second=%d", (int)first, (int)s_interface->event_index("PROBE_EVENT", first), (int)s_interface->event_index("PROBE_SECOND", first));
        Say(line);
    }

    return 0;
}

static void RegisterAll(void) {
    int ok = 1;
    ok &= s_interface->register_function("ProbeAdd", Add, NULL);
    ok &= s_interface->register_function("ProbeFail", Fail, NULL);
    ok &= s_interface->register_function("ProbeEcho", Echo, NULL);
    ok &= s_interface->register_function("ProbeTable", Table, NULL);
    ok &= s_interface->register_function("ProbeSecure", Secure, NULL);
    ok &= s_interface->register_function("ProbeSignal", Signal, NULL);
    ok &= s_interface->register_function("ProbeNested", Nested, NULL);
    ok &= s_interface->register_function("ProbeBad", Bad, NULL);
    ok &= s_interface->register_function("ProbeLog", Log, NULL);
    ok &= s_interface->register_function("ProbeOwn", Own, NULL);
    ok &= s_interface->register_function("ProbeInside", Inside, NULL);
    ok &= s_interface->register_function("ProbeKeep", Keep, NULL);
    ok &= s_interface->register_function("ProbeCall", Call, NULL);
    ok &= s_interface->register_function("ProbeDrop", Drop, NULL);
    ok &= s_interface->register_function("ProbeIs", Is, NULL);
    ok &= s_interface->register_function("ProbeForward", Forward, NULL);
    ok &= s_interface->register_function("ProbeWidget", Widget, NULL);
    ok &= s_interface->register_function("ProbeRead", ReadWidget, NULL);
    ok &= s_interface->register_function("ProbePush", PushWidget, NULL);
    ok &= s_interface->register_function("ProbeIsType", IsType, NULL);
    ok &= s_interface->register_function("ProbeFloat", Float, NULL);
    ok &= s_interface->register_function("ProbeDo", Do, NULL);
    ok &= s_interface->register_function("ProbeGlobal", Global, NULL);
    ok &= s_interface->register_function("ProbeObject", NewObject, NULL);
    ok &= s_interface->register_function("ProbeObjectDo", ObjectDo, NULL);
    ok &= s_interface->register_function("ProbeLib.Add", Add, NULL);
    ok &= s_interface->register_function("ProbeLib.Secure", Secure, NULL);
    Check(ok, "register the functions");
    Check(s_interface->register_function(".Add", Add, NULL) == 0 && s_interface->register_function("ProbeLib.", Add, NULL) == 0 && s_interface->register_function(".", Add, NULL) == 0 && s_interface->register_function("ProbeLib..Add", Add, NULL) == 0 && s_interface->register_function("ProbeLib.Add.More", Add, NULL) == 0, "names with a dot out of place answer 0");

    /* `type` is a function of the script system: without a context nobody can tell, and the log says it later. */
    if (!s_lua->state()) {
        Check(s_interface->register_function("type.Never", Add, NULL) == 1, "an entry of a global that will be no table");
    }
}

/* ---- "xml": functions that listen */

static unsigned s_parsedCount;
static unsigned s_sourceCount;
static unsigned s_moments[5];
static unsigned s_ends[2];

static void OnParsed(const char* file, ext_xml_node* root) {
    s_parsedCount += file && s_xml->name(root);
}

static void OnElement(uint32_t moment, uint64_t widget, const ext_xml_node* node) {
    (void)node;
    s_moments[widget && moment <= 4 ? moment : 0]++;
}

static int OnSource(const char* file, const char* text, size_t size, const char** other, size_t* other_size) {
    (void)other;
    (void)other_size;
    s_sourceCount += file && (text || !size);
    return 0;
}

static void OnDone(uint64_t widget, int complete) {
    s_ends[widget && complete == 1]++;
}

static void Xml(void) {
    Check(s_xml->version == EXT_XML_VERSION && s_xml->struct_size == 184 && sizeof(ext_xml_api) == 184 && s_xml->struct_size >= EXT_TABLE_NEEDS(ext_xml_api, moments) && !s_api->get("xml", 2), "xml size and version");
    Check(offsetof(ext_xml_api, moments) == 176 && EXT_TABLE_NEEDS(ext_xml_api, moments) == 180 && s_xml->moments == (1u << EXT_XML_BEFORE | 1u << EXT_XML_AFTER | 1u << EXT_XML_WHOLE | 1u << EXT_XML_BASE), "xml: the moments this client tells");
    Check(offsetof(ext_xml_api, level_taint) == 152 && offsetof(ext_xml_api, run_with) == 160 && offsetof(ext_xml_api, set_done) == 168, "xml: the taint of a level and the end of a load");
    Check(!s_xml->level_taint(1) && !s_xml->run_with(EXT_XML_CLEAN, RunNothing, NULL) && !s_xml->run_with(0, RunNothing, NULL), "xml: no taint and no run outside the functions");
    Check(offsetof(ext_xml_api, set_parsed) == 8 && offsetof(ext_xml_api, set_element) == 16 && offsetof(ext_xml_api, set_source) == 24 && offsetof(ext_xml_api, name) == 32 && offsetof(ext_xml_api, text) == 40 && offsetof(ext_xml_api, attribute) == 48 && offsetof(ext_xml_api, attribute_at) == 56 && offsetof(ext_xml_api, parent) == 64 && offsetof(ext_xml_api, first_child) == 72 && offsetof(ext_xml_api, next) == 80, "xml: the functions given and the reads");
    Check(offsetof(ext_xml_api, set_name) == 88 && offsetof(ext_xml_api, set_text) == 96 && offsetof(ext_xml_api, set_attribute) == 104 && offsetof(ext_xml_api, add) == 112 && offsetof(ext_xml_api, copy) == 120 && offsetof(ext_xml_api, move) == 128 && offsetof(ext_xml_api, remove) == 136 && offsetof(ext_xml_api, load_template) == 144, "xml: the changes and the template");

    if (GetEnvironmentVariableA("EXT_TABLES_PROBE_XML", NULL, 0)) {
        s_xml->set_parsed(OnParsed);
        s_xml->set_element(OnElement);
        s_xml->set_source(OnSource);
        s_xml->set_done(OnDone);
        Say("xml listens");
    }
}

static void XmlCounts(void) {
    char line[200];
    snprintf(line, sizeof(line), "%s xml told: files %u, scripts %u, before %u, base %u, after %u, whole %u, ends %u, not complete %u", s_moments[0] || s_moments[1] != s_moments[2] || s_moments[4] > s_moments[2] || s_ends[0] ? "FAIL" : "ok", s_parsedCount, s_sourceCount, s_moments[1], s_moments[4], s_moments[2], s_moments[3], s_ends[1], s_ends[0]);
    Say(line);
}

/* ---- The host */

static void OnDump(void* user, const void* bytes, uint32_t size) {
    FILE* file = fopen("probe-dump.bin", "wb");
    (void)user;

    if (file) {
        fwrite(bytes, 1, size, file);
        fclose(file);
    }
}

static void OnStage(uint32_t stage) {
    char line[80];
    void* state = s_lua->state();
    snprintf(line, sizeof(line), "stage %u secure=%d", (unsigned)stage, state ? s_lua->is_secure(state) : -1);
    Say(line);

    if (stage == EXT_HOST_STAGE_ENGINE) {
        char name[260] = "";

        if (GetEnvironmentVariableA("EXT_TABLES_PROBE_DUMP", name, sizeof(name))) {
            Check(s_files->read(name, 0, 1u << 20, OnDump, NULL) == EXT_FILE_OK, "dump");
        }

        Files("engine");
    }

    if (stage == EXT_HOST_STAGE_CLOSING) {
        /* The tables serve for the last time. */
        Files("closing");
        Progress("closing");
        Shaders("closing");
        Looks("closing");
        XmlCounts();
        s_closing = 1;
    }
}

/* In the real client: once the login screen runs, one event of ours with two arguments, signalled as the client would. */
static void SignalWork(void* user) {
    void* state = s_lua->state();
    int32_t index = s_interface->event_index("PROBE_EVENT", -1);
    char line[120];
    (void)user;

    snprintf(line, sizeof(line), "frame %u state=%d index=%d", s_frames, state != NULL, (int)index);
    Say(line);

    if (state && index >= 0) {
        int top = s_lua->top(state);
        s_lua->push_lstring(state, "PROBE_EVENT", 11);
        s_lua->push_number(state, 42);
        s_lua->push_lstring(state, "from the frame", 14);
        s_interface->signal_event(state, (uint32_t)index, 3);
        s_lua->set_top(state, top);
    }
}

static void OnFrame(void) {
    s_frames++;

    if (s_frameSay || s_frames == 100) {
        char line[80];
        void* state = s_lua->state();
        snprintf(line, sizeof(line), "frame secure=%d", state ? s_lua->is_secure(state) : -1);
        Say(line);
        s_frameSay = 0;
    }

    if (s_globalsWork == GLOBALS_CALL) {
        CallGlobals();
    }

    KeepGlobalsIn(IN_FRAME);
    ProtectReads((void*)"a frame");

    if (s_closing == 1) {
        s_closing = 2;
        AfterClosing("frame");
    } else if (s_frames == 120 || s_frames == 240) {
        s_lua->as_own(SignalWork, NULL);
    }

    if (s_quit && s_frames == s_quit) {
        s_interface->execute("QuitGame()", "probe-quit");
    }
}

int32_t ext_host_start(const ext_host_api* api) {
    char mode[32] = "";
    char line[160];

    if (api->abi != EXT_HOST_ABI || api->struct_size < EXT_HOST_NEEDS(get)) {
        return 0;
    }

    s_table = api->open("tables-probe");

    if (!s_table) {
        return 0;
    }

    s_api = api;
    s_frames = 0;
    s_creates = 0;
    s_closing = 0;
    s_resolves = 0;
    GetEnvironmentVariableA("EXT_TABLES_PROBE", mode, sizeof(mode));
    s_quit = GetEnvironmentVariableA("EXT_TABLES_PROBE_QUIT", line, sizeof(line)) ? (unsigned)atoi(line) : 0;

    s_lua = (const ext_lua_api*)api->get("lua", EXT_LUA_VERSION);
    s_interface = (const ext_interface_api*)api->get("interface", EXT_INTERFACE_VERSION);
    s_net = (const ext_net_api*)api->get("net", EXT_NET_VERSION);
    s_files = (const ext_files_api*)api->get("files", EXT_FILES_VERSION);
    s_widgets = (const ext_widgets_api*)api->get("widgets", EXT_WIDGETS_VERSION);
    s_anyKept = 0;
    s_objects = (const ext_objects_api*)api->get("objects", EXT_OBJECTS_VERSION);
    s_xml = (const ext_xml_api*)api->get("xml", EXT_XML_VERSION);
    s_anyWidget = 0;
    s_anyObject = 0;
    s_endedCount = 0;
    s_endedTwice = 0;
    s_endedLate = 0;
    s_protectWork = 0;
    s_globalsWork = GLOBALS_OFF;
    s_frameSay = 0;

    s_progress = (const ext_progress_api*)api->get("progress", EXT_PROGRESS_VERSION);
    s_shaders = (const ext_shaders_api*)api->get("shaders", EXT_SHADERS_VERSION);
    s_looks = (const ext_looks_api*)api->get("looks", EXT_LOOKS_VERSION);

    if (!s_lua || !s_interface || !s_net || !s_files || !s_widgets || !s_objects || !s_xml || !s_progress || !s_shaders || !s_looks) {
        Say("FAIL a table is missing");
        api->close(s_table);
        return 0;
    }

    Check(!api->get("lua", 2) && !api->get("interface", 1) && !api->get("files", 1) && !api->get("packets", 1), "unknown names and versions answer null");
    Check(s_lua->version == EXT_LUA_VERSION && s_lua->struct_size >= EXT_TABLE_NEEDS(ext_lua_api, get_global), "lua size and version");
    /* A host built before the kept functions tests 176 bytes and finds every member where it was. */
    Check(EXT_TABLE_NEEDS(ext_lua_api, as_own) == 176 && offsetof(ext_lua_api, keep_function) == 176 && EXT_TABLE_NEEDS(ext_lua_api, drop_function) == 200 && EXT_TABLE_NEEDS(ext_lua_api, forward_function) == 216, "lua: the first 176 bytes are the table of before");
    Check(offsetof(ext_lua_api, get_global) == 216 && EXT_TABLE_NEEDS(ext_lua_api, get_global) == 224, "lua: the first 216 bytes too");
    Check(s_objects->version == EXT_OBJECTS_VERSION && s_objects->struct_size == 64 && offsetof(ext_objects_api, add_type) == 8 && EXT_TABLE_NEEDS(ext_objects_api, release) == 64 && !api->get("objects", 2), "objects size and version");
    Check(s_widgets->version == EXT_WIDGETS_VERSION && s_widgets->struct_size >= EXT_TABLE_NEEDS(ext_widgets_api, alpha) && !api->get("widgets", 2), "widgets size and version");
    Check(s_interface->version == EXT_INTERFACE_VERSION && s_interface->struct_size >= EXT_TABLE_NEEDS(ext_interface_api, execute), "interface size and version");
    Check(s_net->version == EXT_NET_VERSION && s_net->struct_size >= EXT_TABLE_NEEDS(ext_net_api, set_character_create), "net size and version");
    Check(s_files->version == EXT_FILES_VERSION && s_files->struct_size >= EXT_TABLE_NEEDS(ext_files_api, set_provider), "files size and version");
    Check(s_progress->version == EXT_PROGRESS_VERSION && s_progress->struct_size >= EXT_TABLE_NEEDS(ext_progress_api, close), "progress size and version");
    Check(s_shaders->version == EXT_SHADERS_VERSION && s_shaders->struct_size >= EXT_TABLE_NEEDS(ext_shaders_api, add_file), "shaders size and version");
    Check(s_looks->version == EXT_LOOKS_VERSION && s_looks->struct_size == 56 && EXT_TABLE_NEEDS(ext_looks_api, set_shown) == 56 && !api->get("looks", 2), "looks size and version");

    snprintf(line, sizeof(line), "start state=%d connected=%d first=%u", s_lua->state() != NULL, s_net->connected(), (unsigned)s_net->first_opcode());
    Say(line);

    Types();
    Xml();
    RegisterAll();
    s_interface->set_event_names(OnEventNames);
    s_interface->set_load(OnLoad);
    s_net->set_receive(OnReceive);
    s_net->set_character_create(OnCharacterCreate);
    s_files->set_resolver(OnResolve);
    Files("start");
    Progress("start");
    Shaders("start");
    Looks("start");
    api->set_stage(OnStage);
    api->set_frame(OnFrame);
    Check(s_table->on_life(s_table, EXT_KIND_UNIT, OnLife, NULL) == EXT_OK, "on_life");

    if (!strcmp(mode, "refuse")) {
        s_files->set_provider(OnProvide);
        Say("refusing to start");
        api->close(s_table);
        return 0;
    }

    return 1;
}

void ext_host_stop(void) {
    char line[100];

    if (s_closing) {
        AfterClosing("stop");
    }

    snprintf(line, sizeof(line), "%s objects: %u ended, twice %u, after the closing stage %u", s_endedTwice || s_endedLate ? "FAIL" : "ok", s_endedCount, s_endedTwice, s_endedLate);
    Say(line);
    Say("stopped");
    s_api->close(s_table);
    free((void*)s_names);
    s_names = NULL;
}
