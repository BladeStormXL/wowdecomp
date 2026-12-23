#include <windows.h>
#include "Engine/Source/Gx/NvApi.h"

// NVIDIA's driver exports one function, which gives the others by their interface id.
typedef void* (__cdecl* NvApiQueryInterface)(uint32_t id);

enum NVAPI_INTERFACE_ID : uint32_t {
    NVAPI_ID_INITIALIZE = 0x0150E828,
    NVAPI_ID_GET_ERROR_MESSAGE = 0x6C2D048C,
    NVAPI_ID_STEREO_CREATE_CONFIGURATION_PROFILE_REGISTRY_KEY = 0xBE7692EC,
    NVAPI_ID_STEREO_CREATE_HANDLE_FROM_IUNKNOWN = 0xAC7E37F4,
    NVAPI_ID_STEREO_DESTROY_HANDLE = 0x3A153134,
    NVAPI_ID_STEREO_DISABLE = 0x2EC50C2B,
    NVAPI_ID_STEREO_ENABLE = 0x239C4545,
    NVAPI_ID_STEREO_IS_ENABLED = 0x348FF8E1,
    NVAPI_ID_STEREO_SET_CONVERGENCE = 0x3DD6B54B,
    NVAPI_ID_STEREO_SET_SEPARATION = 0x5C069FA3,
};

static NvApiQueryInterface s_queryInterface;

template <class... Args>
static NvAPI_Status Call(NVAPI_INTERFACE_ID id, Args... args) {
    if (!s_queryInterface) {
        return NVAPI_API_NOT_INITIALIZED;
    }

    auto function = reinterpret_cast<NvAPI_Status (__cdecl*)(Args...)>(s_queryInterface(id));

    return function ? function(args...) : NVAPI_NO_IMPLEMENTATION;
}

NvAPI_Status NvAPI_Initialize() {
    if (!s_queryInterface) {
        HMODULE library = LoadLibraryExA(sizeof(void*) == 8 ? "nvapi64.dll" : "nvapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);

        if (library) {
            s_queryInterface = reinterpret_cast<NvApiQueryInterface>(GetProcAddress(library, "nvapi_QueryInterface"));
        }

        if (!s_queryInterface) {
            return NVAPI_LIBRARY_NOT_FOUND;
        }
    }

    return Call(NVAPI_ID_INITIALIZE);
}

NvAPI_Status NvAPI_GetErrorMessage(NvAPI_Status status, NvAPI_ShortString description) {
    description[0] = 0;
    return Call(NVAPI_ID_GET_ERROR_MESSAGE, status, description);
}

NvAPI_Status NvAPI_Stereo_CreateConfigurationProfileRegistryKey(NV_STEREO_REGISTRY_PROFILE_TYPE type) {
    return Call(NVAPI_ID_STEREO_CREATE_CONFIGURATION_PROFILE_REGISTRY_KEY, type);
}

NvAPI_Status NvAPI_Stereo_CreateHandleFromIUnknown(IUnknown* device, StereoHandle* handle) {
    return Call(NVAPI_ID_STEREO_CREATE_HANDLE_FROM_IUNKNOWN, device, handle);
}

NvAPI_Status NvAPI_Stereo_DestroyHandle(StereoHandle handle) {
    return Call(NVAPI_ID_STEREO_DESTROY_HANDLE, handle);
}

NvAPI_Status NvAPI_Stereo_Disable() {
    return Call(NVAPI_ID_STEREO_DISABLE);
}

NvAPI_Status NvAPI_Stereo_Enable() {
    return Call(NVAPI_ID_STEREO_ENABLE);
}

NvAPI_Status NvAPI_Stereo_IsEnabled(NvU8* enabled) {
    return Call(NVAPI_ID_STEREO_IS_ENABLED, enabled);
}

NvAPI_Status NvAPI_Stereo_SetConvergence(StereoHandle handle, float convergence) {
    return Call(NVAPI_ID_STEREO_SET_CONVERGENCE, handle, convergence);
}

NvAPI_Status NvAPI_Stereo_SetSeparation(StereoHandle handle, float separation) {
    return Call(NVAPI_ID_STEREO_SET_SEPARATION, handle, separation);
}
