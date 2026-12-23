/*
 * Two DLLs the client must refuse. Without HOST_NEEDS: a DLL that exports something, but no ext_host_start. With it: a
 * DLL that is right but imports from one that is not there.
 */
#include "game/ecs/ext_host_api.h"

#ifdef HOST_NEEDS
__declspec(dllimport) int host_gone_value(void);

int32_t ext_host_start(const ext_host_api* api) {
    (void)api;
    return host_gone_value();
}
#else
EXT_EXPORT int32_t ext_host_begin(const ext_host_api* api);

int32_t ext_host_begin(const ext_host_api* api) {
    (void)api;
    return 1;
}
#endif
