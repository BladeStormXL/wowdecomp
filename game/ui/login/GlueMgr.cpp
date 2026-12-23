#include "game/ui/login/GlueMgr.h"

const char* g_glueScriptEvents[NUM_GLUE_SCRIPT_EVENTS];

void GlueScriptEventsInitialize() {
#define GLUE_SCRIPT_EVENT_NAME(name) g_glueScriptEvents[GLUE_EVENT_##name] = #name;
    GLUE_SCRIPT_EVENTS(GLUE_SCRIPT_EVENT_NAME)
#undef GLUE_SCRIPT_EVENT_NAME
}
