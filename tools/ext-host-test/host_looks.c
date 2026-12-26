/*
 * An extension host that gives a character its choices: a list for one player at the first frame, read back with what
 * became of each entry, then cleared. It sees the public headers alone. ExtHostTest gives it a table "looks" of its own,
 * ExtTablesTest the one of the client.
 */
#include "ext_host_api.h"
#include "ext_tables.h"
#include <stdio.h>

static const uint64_t s_player = 0x700000002ull;
static const ext_host_api* s_api;
static const ext_api* s_table;
static const ext_looks_api* s_looks;
static int s_done;

static void OnShown(uint64_t subject, uint32_t revision) {
    char text[80];
    snprintf(text, sizeof(text), "shown %d revision %d", subject == s_player, revision > 0);
    s_table->log(s_table, EXT_LOG_INFO, text);
}

static void OnFrame(void) {
    /* One named with its option, one alone, one no table has. */
    static const ext_look_choice choices[3] = { { 10, 100 }, { 0, 110 }, { 0, 999 } };
    ext_look_choice list[EXT_LOOK_CHOICES_MAX];
    uint32_t fates[EXT_LOOK_CHOICES_MAX] = { 0 };
    ext_look_state state;
    uint32_t revision, count, cleared;
    char text[160];

    if (s_done) {
        return;
    }

    s_done = 1;
    revision = s_looks->set(s_player, choices, 3);
    count = s_looks->list(s_player, list, fates, EXT_LOOK_CHOICES_MAX);

    if (!revision || count != 3 || !s_looks->state(s_player, &state, sizeof(state))) {
        s_table->log(s_table, EXT_LOG_ERROR, "no list");
        return;
    }

    snprintf(text, sizeof(text), "revision %d drawn %u newer %u set %u kept %u fates %u %u %u last %u:%u", state.revision == revision, (unsigned)state.drawn, (unsigned)state.newer,
        (unsigned)state.set_count, (unsigned)state.kept_count, (unsigned)fates[0], (unsigned)fates[1], (unsigned)fates[2], (unsigned)list[2].option, (unsigned)list[2].choice);
    s_table->log(s_table, EXT_LOG_INFO, text);
    cleared = s_looks->clear(s_player);
    count = s_looks->list(s_player, NULL, NULL, 0);
    snprintf(text, sizeof(text), "cleared %d left %u", cleared > revision, (unsigned)count);
    s_table->log(s_table, EXT_LOG_INFO, text);
}

int32_t ext_host_start(const ext_host_api* api) {
    if (api->abi != EXT_HOST_ABI || api->struct_size < EXT_HOST_NEEDS(get)) {
        return 0;
    }

    s_looks = (const ext_looks_api*)api->get("looks", EXT_LOOKS_VERSION);

    if (!s_looks || s_looks->struct_size < EXT_TABLE_NEEDS(ext_looks_api, set_shown)) {
        return 0;
    }

    s_table = api->open("host-looks");

    if (!s_table) {
        return 0;
    }

    s_api = api;
    s_done = 0;
    s_looks->set_shown(OnShown);
    api->set_frame(OnFrame);
    return 1;
}

void ext_host_stop(void) {
    s_api->close(s_table);
}
