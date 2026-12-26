#include "game/entities/objects/ObjectEcs.h"
#include "engine/base/Jobs.h"
#include "engine/math/C3Vector.h"
#include "engine/storm/storm.h"
#include "game/ecs/Ecs.h"
#include "game/entities/corpses/Corpses.h"
#include "game/entities/game-objects/GameObjectTypes.h"
#include "game/entities/items/Items.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/DynamicObjects.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/effects/NewerVisualsBox.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitCombatRound.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitThreats.h"
#include "game/entities/units/UnitTint.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include <cstdint>
#include "game/entities/movement/Movement.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFacing.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "engine/platform/TimeManager.h"

// Opened by the first line, so that a client with no extension has no such file.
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
// PostReenable (the one of the items does not call the common one), so it is not asked for one.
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

static uint32_t Now() {
    return OsGetAsyncTimeMs();
}

// The flags of an aura go to extensions as the server sent them.
static_assert(EXT_AURA_EFFECT_1 == AURA_FLAG_EFFECT_0 && EXT_AURA_EFFECT_2 == AURA_FLAG_EFFECT_1 && EXT_AURA_EFFECT_3 == AURA_FLAG_EFFECT_2, "aura flags");
static_assert(EXT_AURA_SELF_CAST == AURA_FLAG_SELF_CAST && EXT_AURA_CANCELABLE == AURA_FLAG_CANCELABLE && EXT_AURA_HAS_DURATION == AURA_FLAG_HAS_DURATION && EXT_AURA_HARMFUL == AURA_FLAG_HARMFUL, "aura flags");

// The slots of a unit that hold a spell, as its aura messages left them: the first `most`, and how many there are.
static uint32_t Auras(void* object, ext_aura* out, uint32_t most) {
    Unit unit = Unit::From(static_cast<CGObject_C*>(object));
    uint32_t total = 0;

    for (uint32_t slot = 0, count = Units::GetAuraCount(unit); slot < count; slot++) {
        const AuraData* aura = Units::GetAura(unit, slot);

        if (!aura->m_spellId) {
            continue;
        }

        if (total < most) {
            ext_aura& to = out[total];
            to.caster = aura->m_creator.m_guid;
            to.spell = static_cast<uint32_t>(aura->m_spellId);
            to.slot = static_cast<uint8_t>(slot);
            to.flags = aura->m_flags;
            to.level = aura->m_level;
            to.stacks = aura->m_stackCount;
            // Both are 0 for an aura that came without a duration.
            to.duration_ms = static_cast<uint32_t>(aura->m_duration);
            to.end_ms = static_cast<uint32_t>(aura->m_endTime);
        }

        total++;
    }

    return total;
}

// What the unit shows of its cast and of its channel, as the cast bars read it.
static void Cast(void* object, ext_cast* out) {
    Unit unit = Unit::From(static_cast<const CGObject_C*>(object));
    const UnitCast& cast = Units::Cast(unit);

    out->target = cast.m_castingObject.m_guid;
    out->spell = cast.m_castingSpellId;
    out->start_ms = cast.m_castStartTime;
    out->end_ms = cast.m_castEndTime;
    out->channel_spell = cast.m_channelSpellId;
    out->channel_start_ms = cast.m_channelStartTime;
    out->channel_end_ms = cast.m_channelEndTime;
    // The number of the cast the unit is in, as the script functions give it with the cast shown.
    out->cast_count = cast.m_castingSpellId ? unit.State().m_spells.m_castCount : 0;
    out->flags = (cast.m_castingSpellId || cast.m_channelSpellId) && Units::IsCastNotInterruptible(unit) ? EXT_CAST_NOT_INTERRUPTIBLE : 0;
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
        case Ecs::BOX_NAME_PLATE: {
            delete static_cast<UnitNamePlate*>(data);
            break;
        }
        case Ecs::BOX_SOUND: {
            // The handles stop the loop and the advanced sound they hold; a plain sound at play ends by itself.
            delete static_cast<UnitSound*>(data);
            break;
        }
        case Ecs::BOX_VEHICLE: {
            static_cast<CVehicle_C*>(data)->ReturnToPool();
            break;
        }
        case Ecs::BOX_PASSENGER: {
            static_cast<CVehiclePassenger_C*>(data)->ReturnToPool();
            break;
        }
        case Ecs::BOX_EFFECTS: {
            // The unit released its effects and deleted its missiles before: only the heads of the lists go.
            delete static_cast<UnitEffects*>(data);
            break;
        }
        case Ecs::BOX_MOUNT: {
            // The unit gave its reference on the model back before: only the memory goes.
            delete static_cast<UnitMount*>(data);
            break;
        }
        case Ecs::BOX_APPEARANCE: {
            // The unit freed or handed on its parts, and gave its references on the models back: only the memory goes.
            delete static_cast<UnitAppearance*>(data);
            break;
        }
        case Ecs::BOX_FADE: {
            delete static_cast<ObjectFade*>(data);
            break;
        }
        case Ecs::BOX_ITEM: {
            delete static_cast<ItemState*>(data);
            break;
        }
        case Ecs::BOX_BAG: {
            delete static_cast<CGBag_C*>(data);
            break;
        }
        case Ecs::BOX_DYNAMIC_OBJECT: {
            // Its sound and what falls on it were stopped before.
            delete static_cast<DynamicObjectState*>(data);
            break;
        }
        case Ecs::BOX_CORPSE: {
            // The corpse gave its parts and its effect back before: only the memory goes.
            delete static_cast<CorpseState*>(data);
            break;
        }
        case Ecs::BOX_GAME_OBJECT: {
            // The game object gave its models, its sounds and its place among the transports back before: only the
            // memory goes.
            delete static_cast<GameObjectState*>(data);
            break;
        }
        case Ecs::BOX_UNIT: {
            // The unit gave its models back before: only the memory goes.
            delete static_cast<UnitState*>(data);
            break;
        }
        case Ecs::BOX_PLAYER: {
            // The player gave its models back and emptied its lists before.
            delete static_cast<PlayerState*>(static_cast<UnitState*>(data));
            break;
        }
        case Ecs::BOX_NEWER_VISUALS: {
            delete static_cast<RunningNewerVisuals*>(data);
            break;
        }
        case Ecs::BOX_TINT: {
            delete static_cast<UnitTint*>(data);
            break;
        }
        case Ecs::BOX_FACING: {
            delete static_cast<UnitFacing*>(data);
            break;
        }
        case Ecs::BOX_MOVEMENT: {
            // The unit took it out of the list of movers, off its transport and off its path in its destructor.
            delete static_cast<CMovement_C*>(data);
            break;
        }
        case Ecs::BOX_COMBAT_ROUND: {
            delete static_cast<UnitCombatRound*>(data);
            break;
        }
        case Ecs::BOX_THREAT: {
            // The entries of a list still full stay in their pool, as they did when the list was a member of the unit.
            delete static_cast<UnitThreats*>(data);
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
    client.now = Now;
    client.auras = Auras;
    client.cast = Cast;
    client.freeBox = FreeBox;
    Ecs::SetClient(client);
}
