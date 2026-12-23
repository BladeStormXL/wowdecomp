#ifndef ENGINE_SOURCE_STORM_SOURCE_SOPTION_H
#define ENGINE_SOURCE_STORM_SOURCE_SOPTION_H

#include <cstdint>

struct _STORMOPTIONS {
    int32_t smemleaksilentwarning;
    int32_t serrleaksilentwarning;
    uint32_t wavechunksize;
    int32_t alignstreamingwavedata;
    int32_t echotooutputdebugstring;
    int32_t serrsuppresslogs;
    int32_t crcenabled;
    int32_t orderedprintfenabled;
    int32_t unicodeenabled;
    int32_t unused_0024;
    int32_t unk_0028;
};

extern _STORMOPTIONS g_opt;

#endif
