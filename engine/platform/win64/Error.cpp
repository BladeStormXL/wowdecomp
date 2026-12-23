#include <windows.h>
#include "engine/platform/Error.h"

char* OsGetLastErrorStr() {
    char* buffer;
    FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, GetLastError(), MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), reinterpret_cast<char*>(&buffer), 0, nullptr);
    return buffer;
}

void OsFreeLastErrorStr(char* str) {
    LocalFree(str);
}
