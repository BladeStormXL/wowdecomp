#include "engine/platform/OsClipboard.h"
#include "engine/graphics/device/CGxDevice.h"

char* OsClipboardGetString() {
    return IOsClipboardGetString(g_theGxDevicePtr->DeviceWindow());
}

int32_t OsClipboardPutString(const char* string) {
    return IOsClipboardPutString(string, g_theGxDevicePtr->DeviceWindow());
}
