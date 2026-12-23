#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <windows.h>
#include "engine/storm/SMsg.h"
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"

static TSList<WNDREC> s_wndlist;

static RECT s_defaultwindowrect;

static HWND s_defaultwindow;

static WNDREC* FindWindow(HWND window) {
    for (WNDREC* rec = s_wndlist.Head(); !TSList<WNDREC>::IsEnd(rec); rec = s_wndlist.RawNext(rec)) {
        if (rec->window == window) {
            return rec;
        }
    }

    return nullptr;
}

HWND STORMAPI SMsgGetDefaultWindow() {
    return s_defaultwindow;
}

static void DeleteWindow(HWND window) {
    if (window == s_defaultwindow) {
        s_defaultwindow = nullptr;
        s_defaultwindowrect.left = 0;
        s_defaultwindowrect.top = 0;
        s_defaultwindowrect.right = 0;
        s_defaultwindowrect.bottom = 0;
    }

    WNDREC* rec = FindWindow(window);

    if (rec) {
        SEvtUnregisterType('SMSG', reinterpret_cast<uintptr_t>(window));
        SEvtUnregisterType('SMSH', reinterpret_cast<uintptr_t>(window));
        SEvtUnregisterType('SMSI', reinterpret_cast<uintptr_t>(window));
        SEvtUnregisterType('SMSK', reinterpret_cast<uintptr_t>(window));
        SEvtUnregisterType('SMSJ', reinterpret_cast<uintptr_t>(window));
        s_wndlist.DeleteNode(rec);
    }
}

int32_t STORMAPI SMsgDestroy() {
    WNDREC* rec;

    while ((rec = s_wndlist.Head()) != nullptr) {
        DeleteWindow(rec->window);
    }

    return 1;
}

void SDebugPrintf(const char* format, ...) {
    char buffer[4096];
    va_list arglist;
    va_start(arglist, format);
    _vsnprintf(buffer, sizeof(buffer), format, arglist);
    OutputDebugStringA(buffer);
}
