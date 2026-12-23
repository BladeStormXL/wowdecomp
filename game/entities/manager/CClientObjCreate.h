#ifndef WOW_SOURCE_OBJECTMGRCLIENT_CCLIENTOBJCREATE_H
#define WOW_SOURCE_OBJECTMGRCLIENT_CCLIENTOBJCREATE_H

#include <cstddef>
#include <cstdint>
#include "game/entities/movement/CClientMoveUpdate.h"

class CDataStore;

// Object-creation payload flags: uint16 on the wire, widened to uint32 in the client.
// The extra DWORDs at 0x0008/0x0010 retain their existing legacy field names;
// those names do not establish high/low GUID semantics.
enum OBJECT_UPDATE_FLAGS : uint32_t {
    UPDATEFLAG_NONE                 = 0x0000,
    UPDATEFLAG_SELF                 = 0x0001,
    UPDATEFLAG_TRANSPORT            = 0x0002,
    UPDATEFLAG_HAS_TARGET           = 0x0004,
    UPDATEFLAG_UNKNOWN              = 0x0008,
    UPDATEFLAG_LOWGUID              = 0x0010,
    UPDATEFLAG_LIVING               = 0x0020,
    UPDATEFLAG_STATIONARY_POSITION  = 0x0040,
    UPDATEFLAG_VEHICLE              = 0x0080,
    UPDATEFLAG_POSITION             = 0x0100,
    UPDATEFLAG_ROTATION             = 0x0200,
    UPDATEFLAG_NO_BIRTH_ANIM        = 0x0400,
};

struct CClientObjCreate {
    CClientMoveUpdate move;
    uint32_t updateFlags;
    uint32_t lowGuid;
    uint32_t highGuid;
    uint32_t unknown_02B4;
    WOWGUID attackTarget;
    uint32_t transportTime;
    uint32_t vehicleId;
    float vehicleOrientation;
    uint32_t unknown_02CC;
    uint64_t packedRotation;

    static void Skip(CDataStore* msg);

    CClientObjCreate();
    int32_t Get(CDataStore* msg);
};

#endif
