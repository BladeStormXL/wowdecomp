#include <windows.h>
#include "engine/platform/OsLibrary.h"

void* OsLoadLibrary(const char* fileName) {
    return LoadLibraryA(fileName);
}

void OsFreeLibrary(void* module) {
    FreeLibrary(static_cast<HMODULE>(module));
}

void* OsGetLibraryEntryPoint(void* module, const char* name) {
    return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(module), name));
}
