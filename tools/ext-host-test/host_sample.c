/* The smallest complete extension host: it logs each stage of the start and a few frames. */
#include "ext_host_api.h"
#include <stdio.h>

static const ext_host_api* s_api;
static const ext_api* s_table; /* a table of its own, only to log through the client */
static uint32_t s_frames;

static void Say(const char* text) {
    s_table->log(s_table, EXT_LOG_INFO, text);
}

static void OnStage(uint32_t stage) {
    switch (stage) {
    case EXT_HOST_STAGE_ARCHIVES:
        Say("stage: the archives are about to be opened");
        break;
    case EXT_HOST_STAGE_ENGINE:
        Say("stage: the engine starts, no graphics device yet");
        break;
    case EXT_HOST_STAGE_CLOSING:
        Say("stage: the client closes");
        break;
    default: /* a later client may tell more */
        break;
    }
}

static void OnFrame(void) {
    s_frames++;

    if (s_frames <= 3 || s_frames % 100 == 0) {
        char text[64];
        snprintf(text, sizeof(text), "frame %u", (unsigned)s_frames);
        Say(text);
    }
}

int32_t ext_host_start(const ext_host_api* api) {
    if (api->abi != EXT_HOST_ABI || api->struct_size < EXT_HOST_NEEDS(get)) {
        return 0;
    }

    s_table = api->open("host-sample");

    if (!s_table) {
        return 0;
    }

    s_api = api;
    api->set_stage(OnStage);
    api->set_frame(OnFrame);
    Say("started");
    return 1;
}

void ext_host_stop(void) {
    char text[64];
    snprintf(text, sizeof(text), "stopped after %u frames", (unsigned)s_frames);
    Say(text);
    s_api->close(s_table);
}
