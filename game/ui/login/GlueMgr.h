#pragma once

#include "game/ui/login/Types.h"

extern const char* g_glueScriptEvents[NUM_GLUE_SCRIPT_EVENTS];

void GlueScriptEventsInitialize();
void GlueScriptEventsRegisterFunctions();
void GlueScriptEventsUnregisterFunctions();
