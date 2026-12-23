#pragma once

#include <cstdint>
#include "engine/base/Types.h"

int32_t CmdLineGetBool(CMDOPT opt);
const char* CmdLineGetString(CMDOPT opt);
int32_t CmdLineProcess();
