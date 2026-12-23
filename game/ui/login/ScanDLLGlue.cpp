#include "engine/ui/script/FrameScript.h"
#include "game/ui/login/CGlueMgr.h"
#include "game/ui/login/Types.h"

// No scan library is fetched or loaded: the scan always counts as done, with nothing found.

void CGlueMgr::ScanDLLContinueAnyway() {
}

bool CGlueMgr::IsScanDLLFinished() {
    return true;
}

// Answers at once what a clean scan answered. The two addresses are not used.
void CGlueMgr::ScanDLLStart(const char*, const char*) {
    FrameScript_SignalEvent(GLUE_EVENT_SCANDLL_FINISHED, "%s%s%d", "OK", "", 0);
}
