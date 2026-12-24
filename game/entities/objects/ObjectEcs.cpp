#include "game/entities/objects/ObjectEcs.h"
#include "engine/base/Jobs.h"
#include "engine/math/C3Vector.h"
#include "engine/storm/storm.h"
#include "game/ecs/Ecs.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitCast.h"

// Port: opened by the first line, so that a client with no extension has no such file.
static HSLOG s_log;

// The words of an object as packets count them: 6 of object, then those of its type. Another player's private fields
// are past the end.
static uint32_t FieldCount(void* object) {
    static const uint32_t counts[NUM_CLIENT_OBJECT_TYPES] = { 6, 64, 138, 148, 324, 18, 12, 36 };
    const CGObject_C* self = static_cast<const CGObject_C*>(object);

    if (self->m_typeId == ID_PLAYER && self->m_obj->m_guid == ClntObjMgrGetActivePlayer()) {
        return 1326;
    }

    return counts[self->m_typeId];
}

static const uint32_t* Fields(void* object) {
    return reinterpret_cast<const uint32_t*>(static_cast<const CGObject_C*>(object)->m_obj);
}

// Complete: PostInit has run, and PostReenable for an object that came back. An item never clears the flag of a pending
// PostReenable (CGItem_C::PostReenable does not call its base), so it is not asked for one.
static bool Ready(void* object) {
    const CGObject_C* self = static_cast<const CGObject_C*>(object);
    uint32_t flags = self->m_modelFlags;

    if (!(flags & OBJECT_MODEL_FLAG_POST_INITED)) {
        return false;
    }

    return (self->m_obj->m_type & TYPE_ITEM) || !(flags & OBJECT_MODEL_FLAG_POST_REENABLE_PENDING);
}

static void Transform(void* object, ext_transform* out) {
    const CGObject_C* self = static_cast<const CGObject_C*>(object);
    C3Vector position = self->GetPosition();

    out->x = position.x;
    out->y = position.y;
    out->z = position.z;
    out->facing = self->GetFacing();
    out->scale = self->GetScale();
    out->reserved = 0;
    out->transport = self->GetTransportGUID();
}

static uint64_t Find(uint64_t guid) {
    JOBS_ASSERT_SERIAL();
    CGObject_C* object = ClntObjMgrObjectPtr(WOWGUID{ guid }, TYPE_OBJECT, __FILE__, __LINE__);
    return object ? object->m_entity : 0;
}

// The entity that owned a box died or released it: its memory goes, and nothing else is touched.
static void FreeBox(uint32_t box, void* data) {
    switch (box) {
        case Ecs::BOX_AURAS: {
            delete static_cast<UnitAuras*>(data);
            break;
        }
        case Ecs::BOX_CAST: {
            delete static_cast<UnitCast*>(data);
            break;
        }
    }
}

static void Log(const char* name, int32_t level, const char* text) {
    static const char* const levels[3] = { "", "warning: ", "error: " };

    if (!s_log) {
        SLogCreate("Logs\\Extensions.log", 0, &s_log);
    }

    SLogWrite(s_log, "%s: %s%s", name ? name : "client", level >= 1 && level <= 2 ? levels[level] : "", text);
}

#if defined(WOWDECOMP_DEBUG_FEATURES)
// A failed assertion of the entity library, reported as the client's own: in the log and in the error window.
static void Fatal(const char* file, int32_t line, const char* text) {
    SErrDisplayError(STORM_ERROR_ASSERTION, file, line, text, 0, 1, 0x11111111);
}
#endif

void EcsClientInitialize() {
#if defined(WOWDECOMP_DEBUG_FEATURES)
    Ecs::SetFatal(Fatal);
#endif

    Ecs::Client client = {};
    client.ready = Ready;
    client.fieldCount = FieldCount;
    client.fields = Fields;
    client.transform = Transform;
    client.find = Find;
    client.log = Log;
    client.freeBox = FreeBox;
    Ecs::SetClient(client);
}
