#ifndef ENGINE_SOURCE_BASE_CMDLINE_H
#define ENGINE_SOURCE_BASE_CMDLINE_H

#include <cstdint>
#include "engine/base/Types.h"

int32_t CmdLineGetBool(CMDOPT opt);
const char* CmdLineGetString(CMDOPT opt);
int32_t CmdLineProcess();

#endif
