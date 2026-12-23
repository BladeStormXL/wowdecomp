#ifndef ENGINE_SOURCE_STORM_SOURCE_SCMD_H
#define ENGINE_SOURCE_STORM_SOURCE_SCMD_H

#include <cstdint>
#include "engine/storm/stpl.h"
#include "engine/storm/storm.h"

struct CMDDEF : TSLinkedNode<CMDDEF> {
    uint32_t flags;
    uint32_t id;
    char name[16];
    int32_t namelength;
    uint32_t setvalue;
    uint32_t setmask;
    void* variableptr;
    uint32_t variablebytes;
    int32_t (STORMAPI* callback)(_CMDPARAMS*, const char*);
    int32_t found;
    union {
        uint32_t currvalue;
        char* currvaluestr;
    };
};

struct _PROCESSING {
    CMDDEF* ptr;
    char name[16];
    int32_t namelength;
};

void GenerateError(void (STORMAPI* errorcallback)(_CMDERROR*), uint32_t errorcode, const char* itemstring);
int32_t ProcessFile(const char* filename, _PROCESSING* processing, CMDDEF** nextarg, int32_t (STORMAPI* extracallback)(const char*), void (STORMAPI* errorcallback)(_CMDERROR*));
int32_t ProcessString(const char** stringptr, _PROCESSING* processing, CMDDEF** nextarg, int32_t (STORMAPI* extracallback)(const char*), void (STORMAPI* errorcallback)(_CMDERROR*));

#endif
