#include <cstdint>
#include <cstdlib>
#include <process.h>
#include <windows.h>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/storm/storm.h"

static int32_t s_exitcode;

static int32_t s_exitcount;

static void StormAtExit() {
    if (s_exitcount++ == 0) {
        _cexit();
        StormRtlDestroy();
        _exit(s_exitcode);
    }
}

void STORMAPI StormInitialize() {
    SStrInitialize();
    SErrInitialize();
    SServerInitialize();
    SFile::Initialize();
}

void STORMAPI StormDestroy() {
    SRgnDestroy();
    SMsgDestroy();
    SEvtDestroy();
    SCmdDestroy();
    SFile::Destroy();
    SCompDestroy();
    SStrDestroy();
    atexit(StormAtExit);
}

HINSTANCE STORMAPI StormGetInstance() {
    return GetModuleHandleA(nullptr);
}

void StormExit(int32_t code) {
    s_exitcode = code;
    exit(code);
}

void StormExitProcess(int32_t code) {
    s_exitcode = code;
    ExitProcess(code);
}
