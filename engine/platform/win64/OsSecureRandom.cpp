#include <cstdint>
#include <cstring>
#include <windows.h>
#include <wincrypt.h>
#include "engine/blizzard-core/util/SHA1.h"
#include "engine/platform/OsSecureRandom.h"
#include "engine/storm/storm.h"

struct OsSecureRandomEntropy {
    DWORD m_tickCount;
    LARGE_INTEGER m_performanceCount;
    FILETIME m_systemTime;
    MEMORYSTATUSEX m_memoryStatus;
    ULARGE_INTEGER m_freeBytesAvailable;
    ULARGE_INTEGER m_totalBytes;
    ULARGE_INTEGER m_totalFreeBytes;
    DWORD m_processId;
    DWORD m_threadId;
    LONG m_counter;
    void* m_heapPointer;
};

static volatile LONG s_counter;

void IOsSecureRandom(uint8_t* buffer, uint32_t size) {
    typedef BOOL (WINAPI* GlobalMemoryStatusExFunc)(MEMORYSTATUSEX* buffer);

    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");

    OsSecureRandomEntropy entropy;
    entropy.m_tickCount = GetTickCount();
    QueryPerformanceCounter(&entropy.m_performanceCount);
    GetSystemTimeAsFileTime(&entropy.m_systemTime);

    GlobalMemoryStatusExFunc globalMemoryStatusEx = reinterpret_cast<GlobalMemoryStatusExFunc>(GetProcAddress(kernel32, "GlobalMemoryStatusEx"));

    if (globalMemoryStatusEx) {
        entropy.m_memoryStatus.dwLength = sizeof(MEMORYSTATUSEX);
        globalMemoryStatusEx(&entropy.m_memoryStatus);
    } else {
        entropy.m_memoryStatus.dwLength = sizeof(MEMORYSTATUS);
        GlobalMemoryStatus(reinterpret_cast<MEMORYSTATUS*>(&entropy.m_memoryStatus));
    }

    GetDiskFreeSpaceExW(nullptr, &entropy.m_freeBytesAvailable, &entropy.m_totalBytes, &entropy.m_totalFreeBytes);

    entropy.m_processId = GetCurrentProcessId();
    entropy.m_threadId = GetCurrentThreadId();

    entropy.m_heapPointer = SMemAlloc(1, __FILE__, __LINE__, 0);

    if (entropy.m_heapPointer) {
        SMemFree(entropy.m_heapPointer, __FILE__, __LINE__, 0);
    }

    entropy.m_counter = InterlockedIncrement(&s_counter);

    SHA1_CONTEXT context;
    uint8_t digest[20];

    SHA1_Init(&context);
    SHA1_Update(&context, buffer, size);
    SHA1_Update(&context, reinterpret_cast<const uint8_t*>(&entropy), sizeof(entropy));
    SHA1_Final(digest, &context);

    while (true) {
        uint32_t count = size > 10 ? 10 : size;
        memcpy(buffer, digest, count);
        size -= count;
        buffer += count;

        if (!size) {
            break;
        }

        SHA1_Init(&context);
        SHA1_Update(&context, digest, sizeof(digest));
        SHA1_Final(digest, &context);
    }
}

void OsSecureRandom(uint8_t* buffer, uint32_t size) {
    HCRYPTPROV provider;

    if (CryptAcquireContextA(&provider, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT | CRYPT_SILENT)) {
        if (CryptGenRandom(provider, size, buffer)) {
            CryptReleaseContext(provider, 0);
            return;
        }

        CryptReleaseContext(provider, 0);
    }

    IOsSecureRandom(buffer, size);
}
