/* An extension that uses every function of the table rightly and wrongly, and counts what it sees. */
#include <string.h>
#include "tools/ecs-host-test/probe.h"

static probe_state s_state;
static const ext_api* s_api;
static ext_component s_mark, s_tag, s_guid, s_kind, s_transform;
static ext_phase s_phases[8];
static uint32_t s_updateStep;

typedef struct mark {
    uint32_t seen;
    uint32_t value;
} mark;

static void Fail(const char* text) {
    if (!s_state.failures++) {
        strncpy(s_state.first_failure, text, sizeof(s_state.first_failure) - 1);
    }
}

#define STR2(x) #x
#define STR(x) STR2(x)
#define CHECK(condition) do { s_state.checks++; if (!(condition)) Fail("line " STR(__LINE__) ": " #condition); } while (0)
/* A refused call: the value of a refusal, and a reason. */
#define REFUSED(call, value) do { CHECK((call) == (value)); CHECK(s_api->last_error(s_api) && s_api->last_error(s_api)[0]); } while (0)

EXT_EXPORT probe_state* probe_get(void) {
    return &s_state;
}

static void Nothing(const ext_rows* rows) {
    (void)rows;
}

static void NoLife(const ext_life* life) {
    (void)life;
}

static void NoField(const ext_field_changes* changes) {
    (void)changes;
}

/* Setup is refused inside every callback. */
static void SetupInCallback(const ext_api* api) {
    ext_term term = { 0, EXT_READ, 0 };
    term.component = s_guid;
    REFUSED(api->component_register(api, "probe.Late", 4, 4, 0), 0u);
    REFUSED(api->component_find(api, "client.Guid.1"), 0u);
    REFUSED(api->phase(api, "Update"), 0u);
    REFUSED(api->system_create(api, "late", s_phases[5], &term, 1, Nothing, NULL), EXT_ERR_STATE);
    REFUSED(api->on_life(api, 0, NoLife, NULL), EXT_ERR_STATE);
    REFUSED(api->on_field(api, EXT_KIND_UNIT, 0, 1, NoField, NULL), EXT_ERR_STATE);
}

static void WrongEntities(const ext_api* api, ext_entity real, int writes) {
    ext_entity wrong[5];
    uint32_t i, out[2];
    mark value = { 1, 2 };

    wrong[0] = 0;
    wrong[1] = ~(uint64_t)0;
    wrong[2] = 123456789u;
    wrong[3] = real ^ ((uint64_t)1 << 32); /* another generation */
    wrong[4] = s_mark;                     /* an id of another sort */

    for (i = 0; i < 5; i++) {
        CHECK(api->is_alive(api, wrong[i]) == 0);
        REFUSED(api->guid_of(api, wrong[i]), 0u);
        REFUSED(api->kind_of(api, wrong[i]), 0u);
        REFUSED(api->get(api, wrong[i], s_guid), NULL);
        REFUSED(api->field_count(api, wrong[i]), 0u);
        REFUSED(api->field_u32(api, wrong[i], 0), 0u);
        REFUSED(api->fields_copy(api, wrong[i], 0, 2, out), 0u);

        if (writes) {
            REFUSED(api->set(api, wrong[i], s_mark, &value), EXT_ERR_ENTITY);
            REFUSED(api->edit(api, wrong[i], s_mark), NULL);
            REFUSED(api->unset(api, wrong[i], s_mark), EXT_ERR_ENTITY);
        }
    }

    REFUSED(api->get(api, real, 0), NULL);
    REFUSED(api->get(api, real, 987654321u), NULL);
    REFUSED(api->get(api, real, real), NULL);
    REFUSED(api->fields_copy(api, real, 0, 2, NULL), 0u);
    CHECK(api->entity_of(api, 0) == 0);
    CHECK(api->entity_of(api, 0xDEADu) == 0);

    if (writes) {
        REFUSED(api->set(api, real, s_guid, &value), EXT_ERR_ACCESS);
        REFUSED(api->set(api, real, 0, &value), EXT_ERR_ACCESS);
        REFUSED(api->edit(api, real, s_transform), NULL);
        REFUSED(api->unset(api, real, s_kind), EXT_ERR_ACCESS);
    }
}

static uint32_t FieldCountOf(uint32_t kind, uint32_t flags) {
    switch (kind) {
        case EXT_KIND_ITEM: return 64;
        case EXT_KIND_CONTAINER: return 138;
        case EXT_KIND_UNIT: return 148;
        case EXT_KIND_PLAYER: return (flags & EXT_KIND_FLAG_SELF) ? 1326 : 324;
        case EXT_KIND_GAME_OBJECT: return 18;
        case EXT_KIND_DYNAMIC_OBJECT: return 12;
        case EXT_KIND_CORPSE: return 36;
    }
    return 0;
}

static void OnLife(const ext_life* life) {
    const ext_api* api = life->api;
    uint32_t i;
    static int setupTried[5];

    CHECK(life->struct_size == sizeof(ext_life));
    CHECK(life->user == &s_state);

    if (life->event < 5 && !setupTried[life->event]) {
        setupTried[life->event] = 1;
        SetupInCallback(api);
    }

    switch (life->event) {
        case EXT_LIFE_WORLD_ENTER:
            s_state.world_enters++;
            s_state.last_map = life->map_id;
            CHECK(life->count == 0);
            return;
        case EXT_LIFE_WORLD_LEAVE:
            s_state.world_leaves++;
            CHECK(life->count == 0);
            CHECK(api->self(api) != 0 || 1);
            return;
        case EXT_LIFE_ENTER:
            s_state.enters++;
            s_state.entered_entities += life->count;

            if (s_state.command == PROBE_FAULT_ENTER) {
                *(volatile int*)0 = 1;
            }

            if (s_state.command == PROBE_CLOSE_ENTER) {
                s_state.command = PROBE_NONE;
                s_state.close_me();
                return;
            }
            break;
        case EXT_LIFE_LEAVE:
            s_state.leaves++;
            s_state.left_entities += life->count;
            break;
        default:
            Fail("unknown life event");
            return;
    }

    CHECK(life->count > 0);

    for (i = 0; i < life->count; i++) {
        ext_entity entity = life->entities[i];
        uint64_t guid = api->guid_of(api, entity);
        uint32_t kind = api->kind_of(api, entity);
        const ext_kind* kindValue = (const ext_kind*)api->get(api, entity, s_kind);
        const ext_guid* guidValue = (const ext_guid*)api->get(api, entity, s_guid);
        const ext_transform* transform = (const ext_transform*)api->get(api, entity, s_transform);
        const mark* value = (const mark*)api->get(api, entity, s_mark);
        int unit = kind == EXT_KIND_UNIT || kind == EXT_KIND_PLAYER;
        uint32_t words[4] = { 9, 9, 9, 9 };
        uint32_t count;

        CHECK(api->is_alive(api, entity) == 1);
        CHECK(guid != 0);
        CHECK(guidValue && guidValue->guid == guid);
        CHECK(kindValue && kindValue->kind == kind);
        count = kindValue ? FieldCountOf(kind, kindValue->flags) : 0;
        CHECK(api->field_count(api, entity) == count);
        CHECK(api->field_u32(api, entity, 0) == (uint32_t)guid);
        CHECK(api->field_u32(api, entity, 1) == (uint32_t)(guid >> 32));
        CHECK(api->field_u32(api, entity, count) == 0);
        CHECK(api->fields_copy(api, entity, count - 2, 4, words) == 2 && words[2] == 9);
        CHECK(api->fields_copy(api, entity, count, 4, words) == 0);
        CHECK((transform != NULL) == (kind != EXT_KIND_ITEM && kind != EXT_KIND_CONTAINER));
        CHECK(!transform || transform->x == (float)(guid & 0xFFFF));
        CHECK((value != NULL) == unit);

        if (kindValue && (kindValue->flags & EXT_KIND_FLAG_SELF)) {
            CHECK(api->self(api) == entity);
        }

        if (life->event == EXT_LIFE_ENTER) {
            mark seven = { 0, 7 };
            mark* edited;

            CHECK(api->entity_of(api, guid) == entity);
            /* Fresh at each enter. */
            CHECK(!value || (value->seen == 0 && value->value == 0));
            CHECK(api->get(api, entity, s_tag) == NULL);
            CHECK(!unit || api->set(api, entity, s_mark, &seven) == EXT_OK);
            edited = (mark*)api->edit(api, entity, s_mark);
            CHECK(!unit || (edited && edited->value == 7));
            CHECK(api->set(api, entity, s_tag, NULL) == EXT_OK);
            CHECK(api->get(api, entity, s_tag) && *(const uint8_t*)api->get(api, entity, s_tag) == 0);
            CHECK(api->unset(api, entity, s_tag) == EXT_OK);
            CHECK(api->unset(api, entity, s_tag) == EXT_OK);
            CHECK(api->get(api, entity, s_tag) == NULL);

            if (i == 0) {
                WrongEntities(api, entity, 1);
            }
        } else {
            mark one = { 1, 1 };

            CHECK(!unit || (value && value->value >= 7));
            REFUSED(api->set(api, entity, s_mark, &one), EXT_ERR_STATE);
            REFUSED(api->edit(api, entity, s_mark), NULL);
            REFUSED(api->unset(api, entity, s_mark), EXT_ERR_STATE);

            if (i == 0) {
                WrongEntities(api, entity, 0);
            }
        }
    }
}

static void OnField(const ext_field_changes* changes) {
    const ext_api* api = changes->api;
    static int setupTried;
    uint32_t i;

    CHECK(changes->struct_size == sizeof(ext_field_changes));
    CHECK(changes->count > 0);
    s_state.field_calls++;
    s_state.field_records += changes->count;

    if (!setupTried) {
        setupTried = 1;
        SetupInCallback(api);
    }

    if (s_state.command == PROBE_FAULT_FIELD) {
        *(volatile int*)0 = 1;
    }

    for (i = 0; i < changes->count; i++) {
        const ext_field_change* change = &changes->changes[i];
        mark* value = (mark*)api->edit(api, change->entity, s_mark);

        CHECK(change->field == 24 || change->field == 25);
        CHECK(change->before != change->now);
        CHECK(api->field_u32(api, change->entity, change->field) == change->now);
        CHECK(value != NULL);

        if (value) {
            value->value = 7 + change->now;
        }

        s_state.last_change = *change;
    }
}

/* One in each phase: Guid read, Mark write, Transform optional, Tag not. */
static void Count(const ext_rows* rows) {
    const ext_api* api = rows->api;
    uint32_t phase = (uint32_t)(size_t)rows->user;
    uint32_t i;
    static int setupTried;

    CHECK(rows->struct_size == sizeof(ext_rows));
    CHECK(rows->column_count == 4 && rows->count > 0);
    CHECK(rows->columns[0].base && rows->columns[0].size == sizeof(ext_guid));
    CHECK(rows->columns[1].base && rows->columns[1].size == sizeof(mark));
    CHECK(rows->columns[3].base == NULL);
    s_state.system_runs[phase]++;
    s_state.system_rows[phase] += rows->count;
    s_state.last_delta[phase] = rows->delta;

    if (phase == 5) {
        s_updateStep = 1;

        if (s_state.command == PROBE_FAULT_SYSTEM) {
            *(volatile int*)0 = 1;
        }

        if (s_state.command == PROBE_CLOSE_SYSTEM) {
            s_state.command = PROBE_NONE;
            s_state.close_me();
            return;
        }
    }

    if (!setupTried) {
        setupTried = 1;
        SetupInCallback(api);
        WrongEntities(api, rows->entities[0], 1);
    }

    for (i = 0; i < rows->count; i++) {
        const ext_guid* guid = EXT_AT(const ext_guid, rows->columns[0], i);
        mark* value = EXT_AT(mark, rows->columns[1], i);

        CHECK(guid->guid == api->guid_of(api, rows->entities[i]));
        CHECK(value->value >= 7);
        value->seen++;

        if (rows->columns[2].base) {
            const ext_transform* transform = EXT_AT(const ext_transform, rows->columns[2], i);
            CHECK(transform->x == (float)(guid->guid & 0xFFFF) && transform->scale == 1.0f);
        }
    }
}

/* Update, created after Count: sets a tag on its first row, which must wait for the end of the system. */
static void Writer(const ext_rows* rows) {
    const ext_api* api = rows->api;
    ext_entity entity = rows->entities[0];
    uint8_t one = 1;

    if (s_updateStep == 2) {
        return;
    }

    if (s_updateStep != 1) {
        s_state.order_errors++;
        return;
    }

    s_updateStep = 2;
    CHECK(api->get(api, entity, s_tag) == NULL);
    CHECK(api->set(api, entity, s_tag, &one) == EXT_OK);
    CHECK(api->get(api, entity, s_tag) == NULL);
    REFUSED(api->edit(api, entity, s_tag), NULL);
    /* Another value of the same entity is not waiting. */
    CHECK(api->edit(api, entity, s_mark) != NULL);
}

/* Update, created last: sees the tag, and takes it off again. */
static void After(const ext_rows* rows) {
    const ext_api* api = rows->api;
    uint32_t i, tagged = 0;

    if (s_updateStep == 2) {
        s_updateStep = 3;
    } else if (s_updateStep != 3) {
        s_state.order_errors++;
    }

    for (i = 0; i < rows->count; i++) {
        const uint8_t* tag = (const uint8_t*)api->get(api, rows->entities[i], s_tag);

        if (tag) {
            CHECK(*tag == 1);
            CHECK(api->unset(api, rows->entities[i], s_tag) == EXT_OK);
            CHECK(api->get(api, rows->entities[i], s_tag) != NULL);
            REFUSED(api->edit(api, rows->entities[i], s_tag), NULL);
            tagged++;
        }
    }

    s_state.system_rows[0] += tagged;
}

const ext_manifest* ext_describe(void) {
    static const ext_manifest manifest = { sizeof(ext_manifest), EXT_ABI, EXT_NEEDS(find_table), 1, "probe" };
    return &manifest;
}

int32_t ext_load(const ext_api* api) {
    static const char* const names[8] = { NULL, "BeginFrame", "AfterNetwork", "AfterMove", "BeforeCamera", "Update", "AfterEntities", "AfterAnimate" };
    static char longName[80];
    static char longText[2000];
    const uint32_t units = EXT_KIND_UNIT | EXT_KIND_PLAYER;
    const uint32_t all = 0xFE;
    ext_term terms[17];
    mark value = { 0, 0 };
    uint32_t i;

    memset(&s_state.failures, 0, sizeof(s_state) - offsetof(probe_state, failures));
    s_api = api;
    s_updateStep = 0;
    CHECK(api->abi == EXT_ABI && api->struct_size >= EXT_NEEDS(find_table) && api->host);
    CHECK(api->last_error(api) != NULL);

    memset(longName, 'a', 70);
    memcpy(longName, "probe.", 6);
    memset(longText, 'x', sizeof(longText) - 1);
    longText[100] = '\n';

    /* Components. */
    REFUSED(api->component_register(api, NULL, 4, 4, 0), 0u);
    REFUSED(api->component_register(api, "", 4, 4, 0), 0u);
    REFUSED(api->component_register(api, "other.Mark", 4, 4, 0), 0u);
    REFUSED(api->component_register(api, "client.Mark", 4, 4, 0), 0u);
    REFUSED(api->component_register(api, "probe", 4, 4, 0), 0u);
    REFUSED(api->component_register(api, "probe.", 4, 4, 0), 0u);
    REFUSED(api->component_register(api, "probe.a b", 4, 4, 0), 0u);
    REFUSED(api->component_register(api, longName, 4, 4, 0), 0u);
    REFUSED(api->component_register(api, "probe.Mark", 0, 4, 0), 0u);
    REFUSED(api->component_register(api, "probe.Mark", 4097, 4, 0), 0u);
    REFUSED(api->component_register(api, "probe.Mark", 4, 0, 0), 0u);
    REFUSED(api->component_register(api, "probe.Mark", 4, 3, 0), 0u);
    REFUSED(api->component_register(api, "probe.Mark", 4, 32, 0), 0u);
    REFUSED(api->component_register(api, "probe.Mark", 4, 4, 1), 0u);
    REFUSED(api->component_register(api, "probe.Mark", 4, 4, 0x100), 0u);
    s_mark = api->component_register(api, "probe.Mark", sizeof(mark), 4, units);
    CHECK(s_mark != 0);
    REFUSED(api->component_register(api, "probe.Mark", sizeof(mark), 4, units), 0u);
    s_tag = api->component_register(api, "probe.Tag", 1, 1, 0);
    CHECK(s_tag != 0 && s_tag != s_mark);
    CHECK(api->component_register(api, "probe.Big", 4096, 16, EXT_KIND_GAME_OBJECT) != 0);

    s_guid = api->component_find(api, "client.Guid.1");
    s_kind = api->component_find(api, "client.Kind.1");
    s_transform = api->component_find(api, "client.Transform.1");
    CHECK(s_guid && s_kind && s_transform && s_guid != s_kind && s_kind != s_transform);
    CHECK(api->component_find(api, "probe.Mark") == s_mark);
    REFUSED(api->component_find(api, "sample.Hits"), 0u);
    REFUSED(api->component_find(api, "client.Guid.2"), 0u);
    REFUSED(api->component_find(api, NULL), 0u);

    /* Phases. */
    for (i = 1; i < 8; i++) {
        s_phases[i] = api->phase(api, names[i]);
        CHECK(s_phases[i] != 0 && (i == 1 || s_phases[i] != s_phases[i - 1]));
    }

    REFUSED(api->phase(api, "Nope"), 0u);
    REFUSED(api->phase(api, NULL), 0u);

    /* Systems. */
    for (i = 0; i < 17; i++) {
        terms[i].component = s_guid;
        terms[i].access = EXT_READ;
        terms[i].reserved = 0;
    }

    REFUSED(api->system_create(api, NULL, s_phases[5], terms, 1, Nothing, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->system_create(api, "a b", s_phases[5], terms, 1, Nothing, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->system_create(api, "s", 0, terms, 1, Nothing, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->system_create(api, "s", 99, terms, 1, Nothing, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->system_create(api, "s", s_mark, terms, 1, Nothing, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->system_create(api, "s", s_phases[5], NULL, 1, Nothing, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->system_create(api, "s", s_phases[5], terms, 0, Nothing, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->system_create(api, "s", s_phases[5], terms, 17, Nothing, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->system_create(api, "s", s_phases[5], terms, 1, NULL, NULL), EXT_ERR_ARGUMENT);
    terms[0].component = 0;
    REFUSED(api->system_create(api, "s", s_phases[5], terms, 1, Nothing, NULL), EXT_ERR_ACCESS);
    terms[0].component = 12345678u;
    REFUSED(api->system_create(api, "s", s_phases[5], terms, 1, Nothing, NULL), EXT_ERR_ACCESS);
    terms[0].component = s_guid;
    terms[0].access = EXT_WRITE;
    REFUSED(api->system_create(api, "s", s_phases[5], terms, 1, Nothing, NULL), EXT_ERR_ACCESS);
    terms[0].access = 8;
    REFUSED(api->system_create(api, "s", s_phases[5], terms, 1, Nothing, NULL), EXT_ERR_ARGUMENT);
    terms[0].access = EXT_NOT | EXT_WRITE;
    REFUSED(api->system_create(api, "s", s_phases[5], terms, 1, Nothing, NULL), EXT_ERR_ARGUMENT);
    terms[0].access = EXT_NOT;
    terms[1].access = EXT_OPTIONAL;
    REFUSED(api->system_create(api, "s", s_phases[5], terms, 2, Nothing, NULL), EXT_ERR_ARGUMENT);
    terms[0].access = EXT_READ;
    terms[1].access = EXT_READ;
    CHECK(api->system_create(api, "sixteen", s_phases[7], terms, 16, Nothing, NULL) == EXT_OK);

    terms[1].component = s_mark;
    terms[1].access = EXT_WRITE;
    terms[2].component = s_transform;
    terms[2].access = EXT_READ | EXT_OPTIONAL;
    terms[3].component = s_tag;
    terms[3].access = EXT_NOT;

    for (i = 1; i < 8; i++) {
        CHECK(api->system_create(api, names[i], s_phases[i], terms, 4, Count, (void*)(size_t)i) == EXT_OK);
    }

    REFUSED(api->system_create(api, "Update", s_phases[5], terms, 4, Count, NULL), EXT_ERR_ARGUMENT);
    CHECK(api->system_create(api, "writer", s_phases[5], terms, 2, Writer, NULL) == EXT_OK);
    CHECK(api->system_create(api, "after", s_phases[5], terms, 2, After, NULL) == EXT_OK);

    /* Events. */
    REFUSED(api->on_life(api, all, NULL, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->on_life(api, 1, OnLife, NULL), EXT_ERR_ARGUMENT);
    CHECK(api->on_life(api, all, OnLife, &s_state) == EXT_OK);
    REFUSED(api->on_field(api, units, 24, 2, NULL, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->on_field(api, 0, 24, 2, OnField, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->on_field(api, 1, 24, 2, OnField, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->on_field(api, units, 24, 0, OnField, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->on_field(api, units, 1326, 1, OnField, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->on_field(api, units, 1000, 400, OnField, NULL), EXT_ERR_ARGUMENT);
    REFUSED(api->on_field(api, units, 5, 0xFFFFFFFFu, OnField, NULL), EXT_ERR_ARGUMENT);
    CHECK(api->on_field(api, units, 24, 2, OnField, NULL) == EXT_OK);

    /* Outside a callback: reads answer, nothing is known yet, writes are refused. */
    CHECK(api->self(api) == 0);
    CHECK(api->is_alive(api, 1) == 0);
    CHECK(api->entity_of(api, 1) == 0);
    REFUSED(api->set(api, 1, s_mark, &value), EXT_ERR_STATE);
    REFUSED(api->edit(api, 1, s_mark), NULL);
    REFUSED(api->unset(api, 1, s_mark), EXT_ERR_STATE);
    REFUSED(api->find_table(api, "lua", 1), NULL);
    REFUSED(api->find_table(api, NULL, 0), NULL);

    api->log(api, EXT_LOG_INFO, NULL);
    api->log(api, EXT_LOG_INFO, longText);
    api->log(api, 99, "probe loaded");
    return EXT_OK;
}

void ext_unload(const ext_api* api) {
    (void)api;
    s_state.unloads++;
}
