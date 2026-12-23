#ifndef ENGINE_SOURCE_GX_NVAPI_H
#define ENGINE_SOURCE_GX_NVAPI_H

#include <cstdint>

struct IUnknown;

// The part of NVIDIA's NVAPI the D3D devices use (3D Vision stereo), resolved from the driver's own library at run
// time. Names, values and signatures are NVAPI's.
typedef uint8_t NvU8;
typedef char NvAPI_ShortString[64];
typedef void* StereoHandle;

enum NvAPI_Status : int32_t {
    NVAPI_OK = 0,
    NVAPI_LIBRARY_NOT_FOUND = -2,
    NVAPI_NO_IMPLEMENTATION = -3,
    NVAPI_API_NOT_INITIALIZED = -4,
    NVAPI_NOT_SUPPORTED = -104,
};

enum NV_STEREO_REGISTRY_PROFILE_TYPE : int32_t {
    NVAPI_STEREO_DEFAULT_REGISTRY_PROFILE = 0,
};

NvAPI_Status NvAPI_Initialize();
NvAPI_Status NvAPI_GetErrorMessage(NvAPI_Status status, NvAPI_ShortString description);
NvAPI_Status NvAPI_Stereo_CreateConfigurationProfileRegistryKey(NV_STEREO_REGISTRY_PROFILE_TYPE type);
NvAPI_Status NvAPI_Stereo_CreateHandleFromIUnknown(IUnknown* device, StereoHandle* handle);
NvAPI_Status NvAPI_Stereo_DestroyHandle(StereoHandle handle);
NvAPI_Status NvAPI_Stereo_Disable();
NvAPI_Status NvAPI_Stereo_Enable();
NvAPI_Status NvAPI_Stereo_IsEnabled(NvU8* enabled);
NvAPI_Status NvAPI_Stereo_SetConvergence(StereoHandle handle, float convergence);
NvAPI_Status NvAPI_Stereo_SetSeparation(StereoHandle handle, float separation);

#endif
