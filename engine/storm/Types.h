#ifndef ENGINE_SOURCE_STORM_H_TYPES_H
#define ENGINE_SOURCE_STORM_H_TYPES_H

#include <cstdint>

#define STORMAPI __stdcall

struct _CMDPARAMS {
    uint32_t flags;
    uint32_t id;
    const char* name;
    void* variable;
    uint32_t setvalue;
    uint32_t setmask;
    union {
        int32_t boolvalue;
        int32_t signedvalue;
        uint32_t unsignedvalue;
        const char* stringvalue;
    };
};

struct _ARGLIST {
    uint32_t flags;
    uint32_t id;
    const char* name;
    int32_t (STORMAPI* callback)(_CMDPARAMS*, const char*);
};

enum ArgumentSize {
    e_unspecified = 0,
    e_intSized = 1,
    e_pointerSized = 2,
    e_longLongSized = 3,
    e_doubleSized = 4,
    e_takesNoSpace = 5,
};

enum : uint32_t {
    SMEM_ALLOCATOR_SYSTEM = 2,
};

enum SMEMREPORTTYPE {
    SMEM_REPORT_BY_CALLER = 0,
    SMEM_REPORT_HISTOGRAM = 1,
};

struct HSRGN__ {
    int32_t unused;
};

typedef HSRGN__* HSRGN;

struct RECTF {
    float left;
    float bottom;
    float right;
    float top;
};

struct HSLOG__ {
    int32_t unused;
};

typedef HSLOG__* HSLOG;

struct SARC4Key {
    uint8_t m_state [256];
    uint8_t m_x;
    uint8_t m_y;
};

struct _CMDERROR {
    uint32_t errorcode;
    const char* itemstr;
    const char* errorstr;
};

#endif
