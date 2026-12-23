#include "ext_api.h"
#include <stdio.h>

enum { FIELD_HEALTH = 6 + 18 };

typedef struct hits {
    uint32_t count;
    float idle;
} hits;

static ext_component s_hits;

static void OnHealth(const ext_field_changes* changes) {
    const ext_api* api = changes->api;
    uint32_t i;

    for (i = 0; i < changes->count; i++) {
        const ext_field_change* change = &changes->changes[i];

        if (change->now < change->before) {
            hits* value = (hits*)api->edit(api, change->entity, s_hits);

            if (value) {
                value->count++;
                value->idle = 0.0f;
            }
        }
    }
}

static void Forget(const ext_rows* rows) {
    uint32_t i;

    for (i = 0; i < rows->count; i++) {
        hits* value = EXT_AT(hits, rows->columns[0], i);
        value->idle += rows->delta;

        if (value->idle > 60.0f) {
            value->count = 0;
        }
    }
}

static void OnLife(const ext_life* life) {
    const ext_api* api = life->api;
    uint32_t i;

    if (life->event != EXT_LIFE_LEAVE) {
        return;
    }

    for (i = 0; i < life->count; i++) {
        const hits* value = (const hits*)api->get(api, life->entities[i], s_hits);

        if (value && value->count) {
            char text[80];
            snprintf(text, sizeof(text), "%016llx was hit %u times", (unsigned long long)api->guid_of(api, life->entities[i]), (unsigned)value->count);
            api->log(api, EXT_LOG_INFO, text);
        }
    }
}

const ext_manifest* ext_describe(void) {
    static const ext_manifest manifest = { sizeof(ext_manifest), EXT_ABI, EXT_NEEDS(find_table), 1, "sample" };
    return &manifest;
}

int32_t ext_load(const ext_api* api) {
    const uint32_t kinds = EXT_KIND_UNIT | EXT_KIND_PLAYER;
    ext_term terms[1] = { { 0, EXT_WRITE, 0 } };

    s_hits = api->component_register(api, "sample.Hits", sizeof(hits), 4, kinds);
    terms[0].component = s_hits;

    if (!s_hits || api->on_field(api, kinds, FIELD_HEALTH, 1, OnHealth, NULL) != EXT_OK || api->on_life(api, kinds, OnLife, NULL) != EXT_OK
        || api->system_create(api, "forget", api->phase(api, "Update"), terms, 1, Forget, NULL) != EXT_OK) {
        api->log(api, EXT_LOG_ERROR, api->last_error(api));
        return EXT_ERR_STATE;
    }

    return EXT_OK;
}

void ext_unload(const ext_api* api) {
    (void)api;
}
