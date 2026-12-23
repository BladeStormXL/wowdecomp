#pragma once

#include <cstdint>
#include "game/app/Types.h"

void ConsoleDetectDetectHardware(Hardware& hardware, bool& changed);
void ConsoleDetectSaveHardware(const Hardware& hardware, bool& changed);
void ConsoleDetectSetDefaults(DefaultSettings& defaults, const Hardware& hardware);
void ConsoleDetectSetDefaultsFormat(DefaultSettings& defaults, const Hardware& hardware);
