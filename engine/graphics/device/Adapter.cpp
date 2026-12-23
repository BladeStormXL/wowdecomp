#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <windows.h>
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/Vulkan/Context.h"
#include "Engine/Source/Storm/H/storm.h"

// OFFSET: 0x00684D70
int32_t CGxDevice::AdjustWindowRectToWorkArea(float aspectRatio, C2iVector* adjust, tagRECT* rect) {
    POINT origin = { 0, 0 };
    HMONITOR monitor = MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);

    MONITORINFO info;
    info.cbSize = sizeof(info);

    if (!GetMonitorInfoA(monitor, &info)) {
        return 0;
    }

    int32_t height = rect->bottom - rect->top;
    int32_t width = rect->right - rect->left;

    rect->top = info.rcWork.top;
    rect->left = info.rcWork.left;
    rect->right = width + info.rcWork.left + adjust->x;
    rect->bottom = height + info.rcWork.top + adjust->y;

    if (rect->right > info.rcWork.right) {
        rect->right = info.rcWork.right;

        if (aspectRatio != 0.0f) {
            int32_t workWidth = info.rcWork.right - info.rcWork.left;
            int32_t maxWidth = workWidth - adjust->x;
            int32_t newWidth = maxWidth;
            float invAspect = 1.0f / aspectRatio;

            for (; newWidth >= width / 2; newWidth--) {
                float newHeight = newWidth * invAspect;

                if (newHeight - floor(newHeight) < 0.01f) {
                    break;
                }
            }

            double newHeight;

            if (newWidth < width / 2) {
                newHeight = maxWidth / aspectRatio + 0.5f;
            } else {
                workWidth = newWidth + adjust->x;
                newHeight = newWidth * invAspect;
            }

            rect->right = info.rcWork.left + workWidth;
            rect->bottom = info.rcWork.top + static_cast<int32_t>(adjust->y + floor(newHeight));
        }
    }

    if (rect->bottom > info.rcWork.bottom) {
        rect->bottom = info.rcWork.bottom;

        if (aspectRatio != 0.0f) {
            int32_t workHeight = info.rcWork.bottom - info.rcWork.top;
            int32_t maxHeight = workHeight - adjust->y;
            int32_t newHeight = maxHeight;

            for (; newHeight >= height / 2; newHeight--) {
                float newWidth = newHeight * aspectRatio;

                if (newWidth - floor(newWidth) < 0.01f) {
                    break;
                }
            }

            int32_t newWidth;

            if (newHeight < height / 2) {
                newWidth = static_cast<int32_t>(floor(maxHeight * aspectRatio + 0.5f));
            } else {
                workHeight = adjust->y + newHeight;
                newWidth = static_cast<int32_t>(floor(newHeight * aspectRatio));
            }

            rect->right = info.rcWork.left + adjust->x + newWidth;
            rect->bottom = info.rcWork.top + workHeight;
        }
    }

    int32_t spaceY = info.rcWork.bottom - rect->bottom;
    int32_t spaceX = info.rcWork.right - rect->right;

    rect->right += spaceX / 2;
    rect->left = spaceX / 2 + info.rcWork.left;
    rect->bottom += spaceY / 2;
    rect->top = spaceY / 2 + info.rcWork.top;
    rect->right -= adjust->x;
    rect->bottom -= adjust->y;

    return 1;
}

// OFFSET: 0x00689B90
static uint16_t HToI(const char* h, int32_t count) {
    uint16_t value = 0;

    while (count) {
        char c = *h;
        count--;
        value *= 16;
        h++;

        if (isxdigit(c)) {
            if (isdigit(c)) {
                value = c - '0' + value;
            } else {
                value = value + toupper(c) - 55;
            }
        }
    }

    return value;
}

// OFFSET: 0x00689C10
// (port) Without the identifiers of the display device, the first GPU Vulkan lists stands in.
int32_t CGxDevice::DeviceAdapterID(uint16_t& vendorID, uint16_t& deviceID, uint32_t& driverVersionHi, uint32_t& driverVersionLo) {
    int32_t result = 0;
    vendorID = 0xFFFF;
    deviceID = 0xFFFF;
    driverVersionHi = 0;
    driverVersionLo = 0;

    DISPLAY_DEVICEA device;
    memset(&device, 0, sizeof(device));
    device.cb = sizeof(device);

    for (DWORD i = 0; EnumDisplayDevicesA(nullptr, i, &device, 0); i++) {
        if (device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) {
            if (strlen(device.DeviceID) >= 21) {
                uint16_t vendor = HToI(device.DeviceID + 8, 4);
                uint16_t id = HToI(device.DeviceID + 17, 4);

                if (vendor && id) {
                    vendorID = vendor;
                    deviceID = id;
                    result = 1;
                }
            }

            break;
        }
    }

    if (!result) {
        std::vector<VkPhysicalDeviceProperties> adapters;

        if (GxVk::Context::EnumerateAdapters(adapters)) {
            vendorID = static_cast<uint16_t>(adapters[0].vendorID);
            deviceID = static_cast<uint16_t>(adapters[0].deviceID);
            driverVersionLo = adapters[0].driverVersion;
            result = 1;
        }
    }

    CGxDevice::Log("CGxDevice::DeviceAdapterID(): RET: %d, VID: %x, DID: %x, DVER: %x.%x", result, vendorID, deviceID, driverVersionHi, driverVersionLo);

    return result;
}

// OFFSET: 0x00689DB0
// (port) The class of the card is the best one, shader model 2 and above, for every GPU Vulkan runs on.
int32_t CGxDevice::DeviceAdapterInfer(uint16_t& deviceID) {
    std::vector<VkPhysicalDeviceProperties> adapters;
    int32_t result = GxVk::Context::EnumerateAdapters(adapters);
    deviceID = result ? 3 : 0;
    CGxDevice::Log("CGxDevice::DeviceAdapterInfer(): RET: %d, DID: %x", result, deviceID);

    return result;
}

// OFFSET: 0x00689E80
static int CGxMonitorModeSort(const void* a, const void* b) {
    const CGxMonitorMode* modeA = static_cast<const CGxMonitorMode*>(a);
    const CGxMonitorMode* modeB = static_cast<const CGxMonitorMode*>(b);

    return modeA->size.x * modeA->size.y - modeB->size.x * modeB->size.y;
}

// OFFSET: 0x00689EA0
static int32_t FindDisplayDevice(PDISPLAY_DEVICEA dd, uint32_t flag) {
    STORM_ASSERT(dd); // 3.0: "dd"

    DWORD i = 0;
    dd->cb = sizeof(DISPLAY_DEVICEA);

    if (!EnumDisplayDevicesA(nullptr, 0, dd, 0)) {
        return 0;
    }

    while ((flag & dd->StateFlags) != flag) {
        if (!EnumDisplayDevicesA(nullptr, ++i, dd, 0)) {
            return 0;
        }
    }

    return 1;
}

// OFFSET: 0x00689F20
int32_t CGxDevice::AdapterDesktopMode(CGxMonitorMode& mode) {
    DISPLAY_DEVICEA device;

    if (!FindDisplayDevice(&device, DISPLAY_DEVICE_ATTACHED_TO_DESKTOP | DISPLAY_DEVICE_PRIMARY_DEVICE)) {
        return 0;
    }

    DEVMODEA devMode;
    devMode.dmSize = sizeof(devMode);
    devMode.dmDriverExtra = 0;

    if (!EnumDisplaySettingsA(device.DeviceName, ENUM_CURRENT_SETTINGS, &devMode)) {
        return 0;
    }

    mode.size.x = devMode.dmPelsWidth;
    mode.size.y = devMode.dmPelsHeight;
    mode.refreshRate = devMode.dmDisplayFrequency;
    mode.bpp = devMode.dmBitsPerPel;

    return 1;
}

// OFFSET: 0x0068A4C0
int32_t CGxDevice::AdapterMonitorModes(TSGrowableArray<CGxMonitorMode>& modes) {
    modes.SetCount(0);

    DISPLAY_DEVICEA device;

    if (!FindDisplayDevice(&device, DISPLAY_DEVICE_PRIMARY_DEVICE)) {
        return 0;
    }

    DEVMODEA devMode;
    devMode.dmSize = sizeof(devMode);
    devMode.dmDriverExtra = 0;

    for (DWORD i = 0; EnumDisplaySettingsA(device.DeviceName, i, &devMode); i++) {
        if (devMode.dmPelsWidth >= 640 && devMode.dmPelsHeight >= 480 && devMode.dmBitsPerPel >= 16) {
            CGxMonitorMode* mode = modes.New();
            mode->size.x = devMode.dmPelsWidth;
            mode->size.y = devMode.dmPelsHeight;
            mode->bpp = devMode.dmBitsPerPel;
            mode->refreshRate = devMode.dmDisplayFrequency;
        }
    }

    qsort(modes.Ptr(), modes.Count(), sizeof(CGxMonitorMode), CGxMonitorModeSort);

    return modes.Count() != 0;
}

// OFFSET: 0x00682B00
/**
 * Lists the formats of a back buffer: the depth formats are the ones every GPU has, and the sample counts those the first
 * GPU has for both colour and depth.
 *
 * A format has no size nor refresh rate: AdapterMonitorModes lists these.
 */
int32_t CGxDevice::AdapterFormats(TSGrowableArray<CGxFormat>& formats) {
    static const CGxFormat::Format s_colorFormats[] = { CGxFormat::Fmt_Rgb565, CGxFormat::Fmt_ArgbX888 };
    static const CGxFormat::Format s_depthFormats[] = { CGxFormat::Fmt_Ds160, CGxFormat::Fmt_Ds24X, CGxFormat::Fmt_Ds248 };

    formats.SetCount(0);

    std::vector<VkPhysicalDeviceProperties> adapters;

    if (!GxVk::Context::EnumerateAdapters(adapters)) {
        return 0;
    }

    const VkPhysicalDeviceLimits& limits = adapters[0].limits;
    const VkSampleCountFlags samples = limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts & limits.framebufferStencilSampleCounts;

    for (CGxFormat::Format colorFormat : s_colorFormats) {
        for (CGxFormat::Format depthFormat : s_depthFormats) {
            // A sample count is its own bit.
            for (uint32_t count = 1; count <= 16; count *= 2) {
                if (!(samples & count)) {
                    continue;
                }

                CGxFormat format;
                memset(&format, 0, sizeof(format));
                format.colorFormat = colorFormat;
                format.depthFormat = depthFormat;
                format.multisampleCount = count;
                *formats.New() = format;
            }
        }
    }

    return formats.Count() != 0;
}

