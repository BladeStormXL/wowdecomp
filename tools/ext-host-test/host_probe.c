/* A host that uses every function of the table, rightly and wrongly, and can refuse to start or fault on demand. */
#include "game/ecs/ext_host_api.h"
#include "tools/ext-host-test/host_probe.h"
#include <stdio.h>
#include <string.h>
#include <windows.h>

static host_probe_state* s_state;
static char s_mode[32];
static const ext_host_api* s_api;
static const ext_api* s_first;
static const ext_api* s_second;
static DWORD s_main;
static HANDLE s_entered;

#define CHECK(condition) do { \
        s_state->checks++; \
        if (!(condition)) { \
            if (!s_state->failures++) { \
                snprintf(s_state->first_failure, sizeof(s_state->first_failure), "line %d: %s", __LINE__, #condition); \
            } \
        } \
    } while (0)

static int Mode(const char* mode) {
    return !strcmp(s_mode, mode);
}

static void FaultIf(const char* mode) {
    if (Mode(mode)) {
        volatile int* volatile nowhere = NULL;
        *nowhere = 1;
    }
}

static int32_t OnCall(const ext_api* table, void (*thunk)(void* data), void* data) {
    (void)table;
    s_state->calls++;
    FaultIf("fault-call");
    thunk(data);
    return 1;
}

static void OnLog(const ext_api* table, const char* name, int32_t level, const char* text) {
    /* Still here when ext_host_stop has returned: the client must not take the code away under it. */
    if (!strcmp(text, "slow")) {
        SetEvent(s_entered);
        Sleep(Mode("stuck-log") ? 8000 : 400);
        s_state->thread_logs++;
        return;
    }

    /* A line of a thread of an extension comes on that thread. */
    if (!strcmp(text, "from a thread")) {
        if (GetCurrentThreadId() != s_main && table == s_first && !strcmp(name, "probe-first") && s_api->in_host_code() == 1) {
            s_state->thread_logs++;
        }

        return;
    }

    s_state->logs++;
    FaultIf("fault-log");
    CHECK(table == s_first && !strcmp(name, "probe-first") && level == EXT_LOG_WARNING && !strcmp(text, "a line"));
    /* The client is in its own code here. */
    CHECK(s_api->in_host_code() == 1);
}

static void OnFrame(void) {
    s_state->frames++;
    FaultIf("fault-frame");
    CHECK(s_api->in_host_code() == 0);
    s_first->log(s_first, EXT_LOG_WARNING, "a line");
}

static void OnStage(uint32_t stage) {
    if (s_state->stage_count < 8) {
        s_state->stages[s_state->stage_count] = stage;
    }

    s_state->stage_count++;
    FaultIf("fault-stage");
}

static void OnLife(const ext_life* life) {
    (void)life;
    s_state->lives++;
}

static void NoSystem(const ext_rows* rows) {
    (void)rows;
}

static DWORD WINAPI SlowThread(void* parameter) {
    (void)parameter;
    s_first->log(s_first, EXT_LOG_INFO, "slow");
    return 0;
}

/* From another thread every function refuses but the log of a table, and in_host_code answers for that thread. */
static DWORD WINAPI OtherThread(void* parameter) {
    (void)parameter;
    s_first->log(s_first, EXT_LOG_INFO, "from a thread");
    CHECK(s_state->thread_logs == 1);
    CHECK(s_api->open("probe-thread") == NULL);
    CHECK(s_api->is_running(s_first) == 0);
    CHECK(s_api->get(HOST_PROBE_SUBJECT, 2) == NULL);
    CHECK(s_api->in_host_code() == 0);
    s_api->close(s_second);
    s_api->set_call(NULL);
    s_api->set_log(NULL);
    s_api->set_frame(NULL);
    s_api->set_stage(NULL);
    return 0;
}

int32_t ext_host_start(const ext_host_api* api) {
    char value[96] = "";
    unsigned long long address = 0;
    ext_term term = { 0, EXT_READ, 0 };
    HANDLE thread;

    GetEnvironmentVariableA(HOST_PROBE_VARIABLE, value, sizeof(value));

    if (sscanf(value, "%31s %llx", s_mode, &address) != 2 || !address) {
        return 0;
    }

    s_state = (host_probe_state*)(uintptr_t)address;
    s_state->starts++;
    s_main = GetCurrentThreadId();
    s_api = api;
    FaultIf("fault-start");

    CHECK(api->abi == EXT_HOST_ABI && api->struct_size == sizeof(ext_host_api) && api->struct_size >= EXT_HOST_NEEDS(get));

    /* Tables. */
    CHECK(api->open(NULL) == NULL && api->open("") == NULL && api->open("Bad Name") == NULL);
    s_first = api->open("probe-first");
    s_second = api->open("probe-second");
    CHECK(s_first && s_second && s_first != s_second);
    CHECK(api->open("probe-first") == NULL);
    CHECK(api->is_running(s_first) == 1 && api->is_running(NULL) == 0);
    api->close(NULL);

    if (!s_first || !s_second) {
        return 0;
    }

    /* A closed table gives its name back at once. */
    api->close(s_second);
    CHECK(api->is_running(s_second) == 0);
    s_second = api->open("probe-second");
    CHECK(s_second != NULL);

    /* Tables by name: none but the one the test published, and only at its version. */
    CHECK(api->get(NULL, 1) == NULL && api->get("", 1) == NULL && api->get("client.Interface", 1) == NULL);
    CHECK(api->get(HOST_PROBE_SUBJECT, 1) == NULL);
    {
        const int* subject = (const int*)api->get(HOST_PROBE_SUBJECT, 2);
        CHECK(subject && *subject == 1234);
    }

    CHECK(api->in_host_code() == 0);
    api->set_call(OnCall);
    api->set_log(OnLog);
    api->set_frame(OnFrame);
    api->set_stage(OnStage);

    /* Something for the client to call and to remove. */
    term.component = s_first->component_find(s_first, "client.Guid.1");
    CHECK(s_first->on_life(s_first, EXT_KIND_UNIT, OnLife, NULL) == EXT_OK);
    CHECK(s_second->system_create(s_second, "nothing", s_second->phase(s_second, "Update"), &term, 1, NoSystem, NULL) == EXT_OK);
    CHECK(s_second->component_register(s_second, "probe-second.Data", 8, 8, EXT_KIND_UNIT) != 0);

    thread = CreateThread(NULL, 0, OtherThread, NULL, 0, NULL);
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    /* The other thread changed nothing. */
    CHECK(api->is_running(s_second) == 1);

    return Mode("refuse") ? 0 : 1;
}

void ext_host_stop(void) {
    s_state->stops++;
    FaultIf("fault-stop");
    /* The tables still answer; the second one is left open for the client to close. */
    CHECK(s_api->is_running(s_first) == 1 && s_api->is_running(s_second) == 1);
    CHECK(s_first->phase(s_first, "Update") != 0);

    /* Against the rule, a thread is left inside the log function. */
    if (Mode("slow-log") || Mode("stuck-log")) {
        s_entered = CreateEventA(NULL, TRUE, FALSE, NULL);
        CloseHandle(CreateThread(NULL, 0, SlowThread, NULL, 0, NULL));
        WaitForSingleObject(s_entered, INFINITE);
        CloseHandle(s_entered);
    }

    s_api->close(s_first);
}
