#if defined(WOWDECOMP_ARCH_64)

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <windows.h>
#include <shellapi.h>
#include "engine/base/Processor.h"
#include "engine/platform/OsFile.h"
#include "engine/platform/Processor.h"
#include "engine/platform/System.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"

// STATIC: 0x00B1D2AC
static int32_t s_sleepInBackground = 1;

// STATIC: 0x00B1D2B0
static const char* s_osTypeNames[] = { "Unknown", "Win95", "Win95OSR2", "Win98", "Win98SE", "WinME", "WinNT4", "Win2000", "WinXP", "Win2003", "Win9X_Other", "WinNT_Other", "MacOS9", "MacOSX", "Linux", "WinVista" };

// STATIC: 0x00A4C220
static const uint8_t s_hexDigitValues[128] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 0, 0, 0, 0, 0,
    0, 10, 11, 12, 13, 14, 15, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 10, 11, 12, 13, 14, 15, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

// STATIC: 0x00D415B8
static uintptr_t s_textStart;

// STATIC: 0x00D415BC
static uintptr_t s_textEnd;

// STATIC: 0x00D415C0
static int32_t s_cpuLogEnabled;

// STATIC: 0x00D415C4
static uint32_t s_backgroundSleepMs;

// STATIC: 0x00D415C8
static uint64_t s_MaxCpuSpeed;

// OFFSET: 0x0086B0C0
void OsSystemEnableCpuLog() {
    s_cpuLogEnabled = 1;
}

/** Writes what is known of the processor to Logs\cpu.log, when the client asked for that log. */
static void WriteCpuLog(int32_t vendor, uint32_t features) {
    if (!s_cpuLogEnabled) {
        return;
    }

    OsCreateDirectory("Logs", 0);

    HSLOG log;
    SLogCreate("Logs\\cpu.log", 0, &log);

    const Processor::Layout& layout = Processor::GetLayout();

    SLogWrite(log, "vendor: %d", vendor);
    SLogWrite(log, "features: %08X", features & ~OS_PROCESSOR_FEATURE_VALID);
    SLogWrite(log, "cores: %d", static_cast<int32_t>(layout.cores.size()));
    SLogWrite(log, "processors: %d", static_cast<int32_t>(layout.processors));
    SLogWrite(log, "vendor id string= %s", Processor::GetVendor().c_str());
    SLogWrite(log, "processor brand string= %s", Processor::GetBrand().c_str());
    SLogWrite(log, "%s", Processor::Describe().c_str());
    SLogClose(log);
}

/** The logical processors this process may use, which can be fewer than the computer has. */
uint32_t OsGetNumberOfProcessors() {
    return Processor::GetProcessorCount();
}

// OFFSET: 0x0086B290
int32_t OsSleepInBackground() {
    return s_sleepInBackground;
}

// OFFSET: 0x0086B2A0
void OsSetSleepInBackground(int32_t sleep) {
    s_sleepInBackground = sleep;
}

// OFFSET: 0x0086B2B0
uint32_t OsGetBackgroundSleepMs() {
    return s_backgroundSleepMs;
}

// OFFSET: 0x0086B2C0
void OsSetBackgroundSleepMs(uint32_t milliseconds) {
    s_backgroundSleepMs = milliseconds;
}

// OFFSET: 0x0086B2D0
OsType OsGetVersion() {
    OsType retVal = OsType_Unknown;

    OSVERSIONINFOEXA info;
    memset(&info, 0, sizeof(info));
    info.dwOSVersionInfoSize = sizeof(OSVERSIONINFOEXA);

    if (!GetVersionExA(reinterpret_cast<OSVERSIONINFOA*>(&info))) {
        info.dwOSVersionInfoSize = sizeof(OSVERSIONINFOA);

        if (!GetVersionExA(reinterpret_cast<OSVERSIONINFOA*>(&info))) {
            STORM_ASSERT(retVal != OsType_Unknown); // 3.0: "retVal != OsType_Unknown"
            return retVal;
        }
    }

    switch (info.dwPlatformId) {
        case VER_PLATFORM_WIN32_WINDOWS:
            if (info.dwMajorVersion != 4) {
                retVal = OsType_Win9X_Other;
            } else if (info.dwMinorVersion == 0) {
                retVal = OsType_Win95;

                if (info.szCSDVersion[1] == 'C' || info.szCSDVersion[1] == 'B') {
                    retVal = OsType_Win95OSR2;
                }
            } else if (info.dwMinorVersion == 10) {
                retVal = OsType_Win98;

                if (info.szCSDVersion[1] == 'A') {
                    retVal = OsType_Win98SE;
                }
            } else if (info.dwMinorVersion == 90) {
                retVal = OsType_WinME;
            } else {
                retVal = OsType_Win9X_Other;
            }

            break;

        case VER_PLATFORM_WIN32_NT:
            if (info.dwMajorVersion == 4) {
                retVal = OsType_WinNT4;
            } else if (info.dwMajorVersion == 5) {
                if (info.dwMinorVersion == 0) {
                    retVal = OsType_Win2000;
                } else if (info.dwMinorVersion == 1) {
                    retVal = OsType_WinXP;
                } else if (info.dwMinorVersion == 2) {
                    retVal = OsType_Win2003;
                } else {
                    retVal = OsType_WinNT_Other;
                }
            } else if (info.dwMajorVersion == 6 && info.dwMinorVersion == 0) {
                retVal = OsType_WinVista;
            } else {
                retVal = OsType_WinNT_Other;
            }

            break;
    }

    STORM_ASSERT(retVal != OsType_Unknown); // 3.0: "retVal != OsType_Unknown"

    return retVal;
}

// OFFSET: 0x0086B430
void OsGetVersionString(char* buffer, int32_t size) {
    const char* name = s_osTypeNames[OsGetVersion()];

    if (!name) {
        name = s_osTypeNames[0];
    }

    SStrCopy(buffer, name, size);
}

// OFFSET: 0x0086B460
uint32_t OsGetProcessorId() {
    return 0x783836;
}

// OFFSET: 0x0086B470
uint32_t OsGetOsId() {
    return 0x57696E;
}

// OFFSET: 0x0086B480
int32_t OsGetComputerName(char* buffer, uint32_t* size) {
    return GetComputerNameA(buffer, reinterpret_cast<DWORD*>(size));
}

// OFFSET: 0x0086B4A0
int32_t OsGetUserName(char* buffer, uint32_t* size) {
    return GetUserNameA(buffer, reinterpret_cast<DWORD*>(size));
}

// OFFSET: 0x0086B4C0
uint64_t OsGetPhysicalMemory() {
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    GlobalMemoryStatusEx(&status);

    return status.ullTotalPhys;
}

// OFFSET: 0x0086B4F0
void* CreateNamedEventA(const char* name, int32_t manualReset) {
    return CreateEventA(nullptr, manualReset, FALSE, name);
}

// OFFSET: 0x0086B510
void OsFindTextSectionBounds() {
    uint8_t* image = reinterpret_cast<uint8_t*>(StormGetInstance());
    IMAGE_NT_HEADERS* header = reinterpret_cast<IMAGE_NT_HEADERS*>(image + reinterpret_cast<IMAGE_DOS_HEADER*>(image)->e_lfanew);
    IMAGE_SECTION_HEADER* sections = IMAGE_FIRST_SECTION(header);
    uint16_t i;

    for (i = 0; i < header->FileHeader.NumberOfSections; i++) {
        if (!strncmp(reinterpret_cast<const char*>(sections[i].Name), ".text", 8)) {
            break;
        }
    }

    if (i >= header->FileHeader.NumberOfSections) {
        SErrDisplayAppFatal("Unable to find .text section");
    }

    s_textStart = header->OptionalHeader.ImageBase + sections[i].VirtualAddress;
    s_textEnd = header->OptionalHeader.ImageBase + sections[i].VirtualAddress + sections[i].Misc.VirtualSize;
}

// OFFSET: 0x0086B5A0
void OsValidateFunctionPointer(const void* ptr) {
    if (!s_textStart || !s_textEnd) {
        OsFindTextSectionBounds();
    }

    if (reinterpret_cast<uintptr_t>(ptr) < s_textStart || reinterpret_cast<uintptr_t>(ptr) >= s_textEnd) {
        char buffer[64];
        SStrPrintf(buffer, sizeof(buffer), "Invalid function pointer: %p", ptr);
        SErrDisplayAppFatal(buffer);
    }
}

// OFFSET: 0x0086B600
int32_t IOsParseProcessorFrequency(const char* brand) {
    if (!brand) {
        return 0;
    }

    const char* p = brand + strlen(brand) - 1;

    if (p <= brand || !*p || *p != 'z') {
        return 0;
    }

    p--;

    if (p <= brand || !*p || *p != 'H') {
        return 0;
    }

    p--;

    if (p <= brand) {
        return 0;
    }

    double scale;

    if (*p == 'G') {
        scale = 1000000000.0;
    } else if (*p == 'M') {
        scale = 1000000.0;
    } else if (*p == 'T') {
        scale = 1000000000000.0;
    } else {
        return 0;
    }

    char number[48];
    memset(number, ' ', sizeof(number));
    number[47] = '\0';

    p--;
    char* dst = &number[46];

    while (p > brand && *p && ((*p >= '0' && *p <= '9') || *p == '.')) {
        *dst = *p;
        p--;
        dst--;
    }

    double value = atof(number);

    if (value == 0.0) {
        return 0;
    }

    s_MaxCpuSpeed = static_cast<int64_t>(value * scale);

    return 1;
}

/**
 * Reads the speed the processors are sold at from the power information of the system, which has one record a
 * processor: the highest one counts, as the cores of one computer are not all the same any more.
 */
int32_t IOsGetPowerProfFrequency() {
    struct ProcessorPowerInformation {
        ULONG number;
        ULONG maxMhz;
        ULONG currentMhz;
        ULONG mhzLimit;
        ULONG maxIdleState;
        ULONG currentIdleState;
    };

    using CallNtPowerInformationFunc = LONG (WINAPI*)(int32_t level, void* inputBuffer, ULONG inputBufferLength, void* outputBuffer, ULONG outputBufferLength);
    constexpr int32_t PROCESSOR_INFORMATION_LEVEL = 11;

    const HMODULE library = LoadLibraryA("powrprof.dll");

    if (!library) {
        return 0;
    }

    bool found = false;
    const auto callNtPowerInformation = reinterpret_cast<CallNtPowerInformationFunc>(GetProcAddress(library, "CallNtPowerInformation"));
    std::vector<ProcessorPowerInformation> processors(std::max<DWORD>(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS), 1));

    if (callNtPowerInformation && !callNtPowerInformation(PROCESSOR_INFORMATION_LEVEL, nullptr, 0, processors.data(), static_cast<ULONG>(processors.size() * sizeof(ProcessorPowerInformation)))) {
        ULONG maxMhz = 0;

        for (const ProcessorPowerInformation& processor : processors) {
            maxMhz = std::max(maxMhz, processor.maxMhz);
        }

        if (maxMhz) {
            s_MaxCpuSpeed = static_cast<uint64_t>(maxMhz) * 1000000;
            found = true;
        }
    }

    FreeLibrary(library);
    return found;
}

// OFFSET: 0x0086B780
int32_t OsIsRemoteSession() {
    return GetSystemMetrics(SM_REMOTESESSION);
}

// OFFSET: 0x0086B790
int32_t OsLaunchURL(const char* url) {
    if (!url || !*url) {
        return 0;
    }

    HWND window = GetActiveWindow();

    if (!window) {
        return 0;
    }

    if (SStrLen(url) >= 1024) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    char file[1024];
    char* dst = file;
    const char* src = url + 1;

    for (char c = *url; c; c = *src++, dst++) {
        if (c == '%') {
            char high = *src++;

            if (!high) {
                break;
            }

            char low = *src++;

            if (!low) {
                break;
            }

            *dst = (s_hexDigitValues[high] << 4) | s_hexDigitValues[low];
        } else {
            *dst = c;
        }
    }

    *dst = '\0';

    HINSTANCE result = ShellExecuteA(window, "open", file, nullptr, nullptr, SW_SHOWNORMAL);

    if (reinterpret_cast<uintptr_t>(result) > 32) {
        return 1;
    }

    if (memcmp(url, "file://", 7)) {
        char tempPath[MAX_PATH];

        if (GetTempPathA(MAX_PATH, tempPath)) {
            char tempFile[MAX_PATH];
            SStrPrintf(tempFile, MAX_PATH, "%sTempHTMLFile%x.html", tempPath, OsGetAsyncTimeMs());

            FILE* stream = fopen(tempFile, "wb");

            if (stream) {
                fclose(stream);

                char executable[MAX_PATH];
                result = FindExecutableA(tempFile, nullptr, executable);
                DeleteFileA(tempFile);

                if (reinterpret_cast<uintptr_t>(result) > 32) {
                    result = ShellExecuteA(window, "open", executable, file, nullptr, SW_SHOWNORMAL);
                }
            }
        }
    }

    return reinterpret_cast<uintptr_t>(result) > 32;
}

/**
 * The processor as the code of 2008 asks about it. Every processor that runs this client has a time stamp counter, MMX,
 * SSE and SSE2, so only the vendor and the number of cores are still read.
 */
uint32_t OsGetProcessorFeaturesEx(int32_t& vendor) {
    struct Answer {
        int32_t vendor = OS_PROCESSOR_VENDOR_UNKNOWN;
        uint32_t features = OS_PROCESSOR_FEATURE_TSC | OS_PROCESSOR_FEATURE_MMX | OS_PROCESSOR_FEATURE_SSE | OS_PROCESSOR_FEATURE_SSE2 | OS_PROCESSOR_FEATURE_VALID;
    };

    static const Answer s_answer = [] {
        Answer answer;

        if (Processor::GetVendor() == "GenuineIntel") {
            answer.vendor = OS_PROCESSOR_VENDOR_INTEL;
        } else if (Processor::GetVendor() == "AuthenticAMD") {
            answer.vendor = OS_PROCESSOR_VENDOR_AMD;
        }

        if (Processor::GetLayout().cores.size() > 1) {
            answer.features |= OS_PROCESSOR_FEATURE_MULTICORE;
        }

        WriteCpuLog(answer.vendor, answer.features);
        return answer;
    }();

    vendor = s_answer.vendor;
    return s_answer.features;
}

/** The speed the processor is sold at, from its name or else from the system; 0 when neither tells. */
uint64_t OsGetProcessorTicksPerSecond() {
    static const uint64_t s_speed = [] {
        if (!IOsParseProcessorFrequency(Processor::GetBrand().c_str())) {
            IOsGetPowerProfFrequency();
        }

        return s_MaxCpuSpeed;
    }();

    return s_speed;
}

#endif
