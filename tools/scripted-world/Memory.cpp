#include "tools/scripted-world/ScriptedWorld.h"

#include <atomic>
#include <cstdlib>
#include <windows.h>
#include <psapi.h>

// A fault of the client can ask for all the memory of the computer. The program gives itself a limit when it starts,
// whoever started it: -memory <GB>, 4 when nothing is said, never more than 8. The system refuses what goes past
// it, and the client stops on the refusal; the amount is looked at on each frame as well. Code that goes on after a
// refused request without a word is caught too: the system tells the job of each refusal, and a thread waits for it.

static const uint64_t GIGABYTE = 1024ull * 1024ull * 1024ull;
static const uint64_t MOST_GIGABYTES = 8;
static uint64_t s_limit;
static HANDLE s_port;
static std::atomic<bool> s_refused;
static std::atomic<bool> s_stopping;

static uint64_t Committed(bool peak) {
    PROCESS_MEMORY_COUNTERS counters = {};
    counters.cb = sizeof(counters);

    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) {
        return 0;
    }

    return peak ? counters.PeakPagefileUsage : counters.PagefileUsage;
}

bool MemoryRefused() {
    return s_refused;
}

// The system writes to the port of the job each time it refuses memory to the program.
static DWORD WINAPI WaitForRefusal(void*) {
    for (;;) {
        DWORD message = 0;
        ULONG_PTR key = 0;
        OVERLAPPED* detail = nullptr;

        if (!GetQueuedCompletionStatus(s_port, &message, &key, &detail, INFINITE)) {
            return 0;
        }

        if (message == JOB_OBJECT_MSG_PROCESS_MEMORY_LIMIT || message == JOB_OBJECT_MSG_JOB_MEMORY_LIMIT) {
            s_refused = true;
            MemoryStop();
        }
    }
}

uint32_t MemoryPeakMb() {
    return static_cast<uint32_t>(Committed(true) / (1024 * 1024));
}

bool MemoryLimit() {
    uint64_t gigabytes = strtoull(Option("memory", "4"), nullptr, 10);

    if (gigabytes < 1 || gigabytes > MOST_GIGABYTES) {
        Trace("argument not understood: -memory takes 1 to %u (GB)", static_cast<uint32_t>(MOST_GIGABYTES));
        return false;
    }

    s_limit = gigabytes * GIGABYTE;

    // A job of its own, inside the job of a launcher when there is one: the smaller limit is the one that counts.
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY;
    limits.ProcessMemoryLimit = static_cast<SIZE_T>(s_limit);
    HANDLE job = CreateJobObjectA(nullptr, nullptr);
    bool set = job && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));

    if (set) {
        JOBOBJECT_ASSOCIATE_COMPLETION_PORT port = {};
        s_port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1);
        port.CompletionKey = job;
        port.CompletionPort = s_port;
        HANDLE thread = nullptr;
        set = s_port && SetInformationJobObject(job, JobObjectAssociateCompletionPortInformation, &port, sizeof(port)) && (thread = CreateThread(nullptr, 0, WaitForRefusal, nullptr, 0, nullptr)) != nullptr;

        if (thread) {
            CloseHandle(thread);
        }
    }

    set = set && AssignProcessToJobObject(job, GetCurrentProcess());

    Log("memory: at most %u GB, %s", static_cast<uint32_t>(gigabytes), set ? "held by the system" : "the system did not take the limit, the run is refused");
    return set;
}

void MemoryFrame() {
    if (s_limit && Committed(false) + 64 * 1024 * 1024 > s_limit) {
        MemoryStop();
    }
}

void MemoryStop() {
    s_refused = true;

    // One verdict only, when the frame and the thread of the port see it together.
    if (s_stopping.exchange(true)) {
        Sleep(INFINITE);
    }

    Log("memory: the client holds %u MB, the limit is %u MB", static_cast<uint32_t>(Committed(false) / (1024 * 1024)), static_cast<uint32_t>(s_limit / (1024 * 1024)));
    DriverVerdict("FAIL (more memory than allowed)");
    TerminateProcess(GetCurrentProcess(), 123);
}
