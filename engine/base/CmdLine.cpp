#include <cstdint>
#include "engine/base/CmdLine.h"
#include "engine/storm/storm.h"

// (port) d3d, d3d9ex, opengl and swtnl have no effect any more. They stay: the arguments after an unknown one are not read.
static const _ARGLIST s_argList[] = {
    { SCMD_TYPE_BOOL, CMD_D3D, "d3d", nullptr },
    { SCMD_TYPE_BOOL, CMD_D3D9EX, "d3d9ex", nullptr },
    { SCMD_TYPE_STRING, CMD_DATA_DIR, "datadir", nullptr },
    { SCMD_TYPE_BOOL, CMD_NO_LAG_FIX, "nolagfix", nullptr },
    { SCMD_TYPE_STRING, CMD_LOADFILE, "loadfile", nullptr },
    { SCMD_TYPE_STRING, CMD_GAMETYPE, "gametype", nullptr },
    { SCMD_TYPE_BOOL, CMD_OPENGL, "opengl", nullptr },
    { SCMD_TYPE_BOOL, CMD_SW_TNL, "swtnl", nullptr },
    { SCMD_TYPE_BOOL, CMD_TIMEDEMO, "timedemo", nullptr },
    { SCMD_TYPE_STRING, CMD_DEMOREZ, "rez", nullptr },
    { SCMD_TYPE_STRING, CMD_DEMODEPTH, "depth", nullptr },
    { SCMD_TYPE_STRING, CMD_DEMODETAIL, "detail", nullptr },
    { SCMD_TYPE_STRING, CMD_DEMOSOUND, "sound", nullptr },
    { SCMD_TYPE_BOOL, CMD_FULL_SCREEN, "fullscreen", nullptr },
    { SCMD_TYPE_BOOL, CMD_22050HZ, "22050", nullptr },
    { SCMD_TYPE_BOOL, CMD_NO_WARNINGS, "nowarnings", nullptr },
};

int32_t CmdLineGetBool(CMDOPT opt) {
    return SCmdGetBool(opt);
}

const char* CmdLineGetString(CMDOPT opt) {
    static char buffer[260];

    SCmdGetString(opt, buffer, sizeof(buffer));
    return buffer;
}

int32_t CmdLineProcess() {
    SCmdRegisterArgList(s_argList, sizeof(s_argList) / sizeof(s_argList[0]));
    return SCmdProcessCommandLine(nullptr, nullptr);
}
