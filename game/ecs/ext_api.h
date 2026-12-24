#ifndef EXT_API_H
#define EXT_API_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EXT_ABI 1u
#define EXT_EXPORT __declspec(dllexport)

typedef uint64_t ext_entity;    /* 0: none */
typedef uint64_t ext_component; /* 0: none */
typedef uint64_t ext_phase;     /* 0: none */
typedef struct ext_api ext_api;

enum {
    EXT_OK = 0,
    EXT_ERR_ARGUMENT = -1, /* bad pointer, size, name or flag */
    EXT_ERR_STATE = -2,    /* not allowed at this moment, see "when" of each function */
    EXT_ERR_ENTITY = -3,   /* no such entity */
    EXT_ERR_ACCESS = -4    /* not yours, or read only */
};

/* Kinds, exact: a player is EXT_KIND_PLAYER and not EXT_KIND_UNIT. */
enum {
    EXT_KIND_ITEM = 1 << 1,
    EXT_KIND_CONTAINER = 1 << 2,
    EXT_KIND_UNIT = 1 << 3,
    EXT_KIND_PLAYER = 1 << 4,
    EXT_KIND_GAME_OBJECT = 1 << 5,
    EXT_KIND_DYNAMIC_OBJECT = 1 << 6,
    EXT_KIND_CORPSE = 1 << 7
};

/* ---- Published by the client, read only. A new need makes "client.Transform.2", these never change. */

typedef struct ext_guid { /* "client.Guid.1", every entity */
    uint64_t guid;
} ext_guid;

enum { EXT_KIND_FLAG_SELF = 1 }; /* the player of this client */

typedef struct ext_kind { /* "client.Kind.1", every entity */
    uint32_t kind; /* one EXT_KIND_* */
    uint32_t flags;
} ext_kind;

typedef struct ext_transform { /* "client.Transform.1", every kind but items and containers */
    float x, y, z;      /* world, transport and seat included */
    float facing;       /* radians */
    float scale;
    uint32_t reserved;
    uint64_t transport; /* guid, 0: none */
} ext_transform;

/* "client.Auras.1" and "client.Cast.1" are copies of what the client keeps elsewhere. component_find makes them: before a
 * table has found the name no entity carries the component, and a name found inside a phase serves from the next frame.
 * A system is given the values written at the end of the network poll of its frame, for the units and players in range;
 * `get` writes the one it returns at the call. */

/* An aura slot of a unit that holds a spell. */
enum {
    EXT_AURA_EFFECT_1 = 0x01,     /* the first effect of the spell is at work, then the second and the third */
    EXT_AURA_EFFECT_2 = 0x02,
    EXT_AURA_EFFECT_3 = 0x04,
    EXT_AURA_SELF_CAST = 0x08,    /* the unit is the caster */
    EXT_AURA_CANCELABLE = 0x10,   /* the player may cancel it */
    EXT_AURA_HAS_DURATION = 0x20, /* duration_ms and end_ms are set */
    EXT_AURA_HARMFUL = 0x80       /* a debuff */
};

typedef struct ext_aura {
    uint64_t caster;      /* guid, 0: not told */
    uint32_t spell;       /* spell id, never 0 */
    uint8_t slot;         /* the number the server gave the slot, 0 to 255 */
    uint8_t flags;        /* EXT_AURA_* */
    uint8_t level;        /* level of the caster */
    uint8_t stacks;       /* doses */
    uint32_t duration_ms; /* whole duration, 0 without EXT_AURA_HAS_DURATION */
    uint32_t end_ms;      /* when it ends, on the clock of now_ms; 0 without EXT_AURA_HAS_DURATION */
} ext_aura;

enum { EXT_AURAS_MOST = 64 };

typedef struct ext_auras { /* "client.Auras.1", units and players */
    uint32_t count;    /* entries of `aura` that are filled, in the order of their slots: EXT_AURAS_MOST at most */
    uint32_t total;    /* slots of the unit that hold a spell; more than count: the list is full, the last slots are left out */
    uint32_t now_ms;   /* the clock of the client when this was written, the one end_ms is counted on */
    uint32_t reserved; /* 0 */
    ext_aura aura[EXT_AURAS_MOST]; /* entries from count on hold nothing to read */
} ext_auras;

typedef struct ext_cast { /* "client.Cast.1", units and players: the cast and the channel the client shows for the unit */
    uint64_t object;           /* guid the cast is aimed at, as its start told it; 0: none. To read only while spell is not 0 */
    uint32_t spell;            /* spell with a cast time being cast, 0: none */
    uint32_t start_ms;         /* start and end of that cast on the clock of now_ms; a delay moves both */
    uint32_t end_ms;           /* may be in the past: the client waits for the server to end a cast */
    uint32_t channel_spell;    /* spell being channelled, 0: none */
    uint32_t channel_start_ms; /* start and end of the channel on the clock of now_ms */
    uint32_t channel_end_ms;
    uint32_t now_ms;           /* the clock of the client when this was written */
    uint32_t reserved;         /* 0 */
} ext_cast;

/* ---- Systems */

enum {
    EXT_READ = 0,
    EXT_WRITE = 1,    /* your components only */
    EXT_OPTIONAL = 2, /* add to one of the two: rows without it come too, base is null */
    EXT_NOT = 4       /* alone: only rows without it */
};

typedef struct ext_term {
    ext_component component;
    uint32_t access;
    uint32_t reserved;
} ext_term;

typedef struct ext_column {
    void* base;      /* null: absent from these rows */
    uint32_t stride; /* 0: base is an array of pointers */
    uint32_t size;
} ext_column;

/* The value of a column at a row. Never index base yourself. */
#define EXT_AT(type, column, row)                                                     \
    ((type*)((column).stride ? (void*)((char*)(column).base + (size_t)(column).stride * (row)) \
                             : ((void**)(column).base)[row]))

typedef struct ext_rows {
    uint32_t struct_size;
    uint32_t count;
    const ext_entity* entities;
    const ext_column* columns; /* one for each term, in your order */
    uint32_t column_count;
    float delta; /* seconds since this phase last ran, 0 the first time */
    void* user;
    const ext_api* api;
} ext_rows;

typedef void (*ext_system_fn)(const ext_rows* rows);

/* ---- Events */

enum {
    EXT_LIFE_WORLD_ENTER = 1, /* count 0 */
    EXT_LIFE_ENTER = 2,
    EXT_LIFE_LEAVE = 3,
    EXT_LIFE_WORLD_LEAVE = 4 /* count 0 */
};

typedef struct ext_life {
    uint32_t struct_size;
    uint32_t event;
    uint32_t count;
    uint32_t map_id;
    const ext_entity* entities;
    void* user;
    const ext_api* api;
} ext_life;

typedef void (*ext_life_fn)(const ext_life* life);

typedef struct ext_field_change { /* one word of an object's fields */
    ext_entity entity;
    uint32_t field;
    uint32_t before;
    uint32_t now;
    uint32_t reserved;
} ext_field_change;

typedef struct ext_field_changes {
    uint32_t struct_size;
    uint32_t count;
    const ext_field_change* changes;
    void* user;
    const ext_api* api;
} ext_field_changes;

typedef void (*ext_field_fn)(const ext_field_changes* changes);

/* ---- The table. It grows at its end only. */

enum { EXT_LOG_INFO = 0, EXT_LOG_WARNING = 1, EXT_LOG_ERROR = 2 };

struct ext_api {
    uint32_t abi;
    uint32_t struct_size;
    void* host; /* yours alone: pass this table, never another extension's */

    /* Setup: from the moment you have the table, on the main thread, outside your callbacks. */
    ext_component (*component_register)(const ext_api* api, const char* name, uint32_t size, uint32_t align, uint32_t kinds);
    ext_component (*component_find)(const ext_api* api, const char* name);
    ext_phase (*phase)(const ext_api* api, const char* name);
    int32_t (*system_create)(const ext_api* api, const char* name, ext_phase phase, const ext_term* terms, uint32_t term_count, ext_system_fn fn, void* user);
    int32_t (*on_life)(const ext_api* api, uint32_t kinds, ext_life_fn fn, void* user);
    int32_t (*on_field)(const ext_api* api, uint32_t kinds, uint32_t first, uint32_t count, ext_field_fn fn, void* user);

    /* Reading: in every callback, and outside them on the main thread. */
    ext_entity (*self)(const ext_api* api);
    ext_entity (*entity_of)(const ext_api* api, uint64_t guid);
    uint64_t (*guid_of)(const ext_api* api, ext_entity entity);
    uint32_t (*kind_of)(const ext_api* api, ext_entity entity);
    int32_t (*is_alive)(const ext_api* api, ext_entity entity);
    const void* (*get)(const ext_api* api, ext_entity entity, ext_component component);
    uint32_t (*field_count)(const ext_api* api, ext_entity entity);
    uint32_t (*field_u32)(const ext_api* api, ext_entity entity, uint32_t field);
    uint32_t (*fields_copy)(const ext_api* api, ext_entity entity, uint32_t first, uint32_t count, uint32_t* out);

    /* Your components: in every callback but leave, world leave and ext_unload. */
    int32_t (*set)(const ext_api* api, ext_entity entity, ext_component component, const void* value);
    void* (*edit)(const ext_api* api, ext_entity entity, ext_component component);
    int32_t (*unset)(const ext_api* api, ext_entity entity, ext_component component);

    /* Any time you are called. `log` alone may also be called from any thread of yours. */
    void (*log)(const ext_api* api, int32_t level, const char* text);
    const char* (*last_error)(const ext_api* api);
    const void* (*find_table)(const ext_api* api, const char* name, uint32_t version);
};

/* ---- What your DLL exports, for the loader that gives you the table. */

typedef struct ext_manifest {
    uint32_t struct_size;
    uint32_t abi;            /* EXT_ABI */
    uint32_t api_size;       /* the smallest table you accept, see EXT_NEEDS */
    uint32_t version;        /* yours, free */
    const char* name;        /* [a-z0-9_-], 1 to 31 characters */
} ext_manifest;

/* api_size of an extension whose last used function is `member`. */
#define EXT_NEEDS(member) ((uint32_t)(offsetof(ext_api, member) + sizeof(((ext_api*)0)->member)))

/* ---- Sizes, x64. A packing option of your compiler that changes one of them stops the build here. */

#define EXT_SIZE_IS(type, size) typedef char type##_size_is_##size[sizeof(type) == (size) ? 1 : -1]

EXT_SIZE_IS(ext_term, 16);
EXT_SIZE_IS(ext_column, 16);
EXT_SIZE_IS(ext_transform, 32);
EXT_SIZE_IS(ext_aura, 24);
EXT_SIZE_IS(ext_auras, 1552);
EXT_SIZE_IS(ext_cast, 40);
EXT_SIZE_IS(ext_rows, 48);
EXT_SIZE_IS(ext_life, 40);
EXT_SIZE_IS(ext_field_change, 24);
EXT_SIZE_IS(ext_field_changes, 32);
EXT_SIZE_IS(ext_manifest, 24);
EXT_SIZE_IS(ext_api, 184);

EXT_EXPORT const ext_manifest* ext_describe(void);
EXT_EXPORT int32_t ext_load(const ext_api* api); /* EXT_OK, or anything else to refuse */
EXT_EXPORT void ext_unload(const ext_api* api);

#ifdef __cplusplus
}
#endif

#endif
