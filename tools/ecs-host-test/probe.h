#ifndef TOOLS_ECS_HOST_TEST_PROBE_H
#define TOOLS_ECS_HOST_TEST_PROBE_H

#include "game/ecs/ext_api.h"

/* What the probe extension and the test program share. */

enum {
    PROBE_NONE = 0,
    PROBE_FAULT_SYSTEM,
    PROBE_FAULT_ENTER,
    PROBE_FAULT_FIELD,
    PROBE_CLOSE_SYSTEM,
    PROBE_CLOSE_ENTER
};

typedef struct probe_state {
    /* Set by the test. */
    uint32_t command;
    void (*close_me)(void);

    /* Counted by the probe. */
    uint32_t failures;
    char first_failure[160];
    uint32_t checks;
    uint32_t world_enters, world_leaves, enters, leaves, entered_entities, left_entities;
    uint32_t last_map;
    uint32_t field_calls, field_records;
    ext_field_change last_change;
    uint32_t system_runs[8]; /* by phase, 1 to 7 */
    uint32_t system_rows[8];
    float last_delta[8];
    uint32_t order_errors;
    uint32_t unloads;
} probe_state;

typedef probe_state* (*probe_get_fn)(void);

#endif
