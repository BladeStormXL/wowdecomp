#ifndef ENGINE_SOURCE_STORM_SOURCE_SEVT_H
#define ENGINE_SOURCE_STORM_SOURCE_SEVT_H

#include <cstdint>
#include "engine/storm/storm.h"

struct _IDHASHENTRY {
    uint32_t id;
    uint32_t sequence;
    void (STORMAPI* handler)(void*);
    _IDHASHENTRY* next;
};

struct _IDHASHTABLE {
    _IDHASHENTRY** data;
    uint32_t size;
    uint32_t used;
    _IDHASHTABLE* next;
};

struct _TYPEHASHENTRY {
    uint32_t type;
    uintptr_t subtype;
    uint32_t sequence;
    _IDHASHTABLE* idhashtable;
    _TYPEHASHENTRY* next;
};

#endif
