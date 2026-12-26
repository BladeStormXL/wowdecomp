#include "engine/math/cmath.h"
#include "engine/models/M2Model.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/GameObjectStats.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/DestructibleModelDataRec.h"
#include "game/data/records/GameObjectDisplayInfoRec.h"
#include "game/entities/game-objects/GameObjectTypes.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include <cstdint>
#include "engine/base/Types.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "game/data/cache/CreatureStats.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/world/World.h"
#include "game/world/map/CMap.h"
#include "game/world/map/MapEntity.h"
#include "game/world/time/FrameTime.h"
#include <algorithm>
#include <bit>

// ---- What is drawn as an object of the map

void MapObject::Create(GameObject object) {
    GameObjectState& state = object.State();
    int8_t type = object.Fields().m_typeID;
    STORM_ASSERT(!state.m_mapObject);

    // Only what carries passengers is found by its GUID.
    bool carries = type == TYPE_TRANSPORT || type == TYPE_MO_TRANSPORT || type == TYPE_TRAPDOOR;
    state.m_mapObject = CreateMapObject(object, carries ? object.Guid().m_guid : 0);

    if (state.m_mapObject && type == TYPE_TRANSPORT) {
        World::ObjectSetMoveable(state.m_mapObject, 1);
    }
}

void MapObject::Destroy(GameObject object) {
    CMapEntity*& mapObject = object.State().m_mapObject;

    if (mapObject) {
        CWorld::ObjectDestroy(mapObject);
        mapObject = nullptr;
    }
}

bool MapObject::No(GameObject object) {
    return false;
}

void MapObject::SequenceFinished(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    if (interrupted) {
        return;
    }

    uint32_t next;

    switch (sequenceId) {
        case ANIM_GAMEOBJ_CLOSE:
            next = ANIM_GAMEOBJ_CLOSED;
            break;
        case ANIM_GAMEOBJ_OPEN:
            next = ANIM_GAMEOBJ_OPENED;
            break;
        case ANIM_SHIP_START:
            next = ANIM_SHIP_MOVING;
            break;
        case ANIM_SHIP_STOP:
            next = ANIM_GAMEOBJ_STAND;
            break;
        default:
            return;
    }

    model->SetBoneSequence(M2_KEY_BONE_NONE, next, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
}

constinit const GameObjectType g_mapObjectType = MapObject::Table(ERR_USE_LOCKED);

/**
 * A building that breaks and is built again. It is four objects of the map at one place, one for each of
 * DESTRUCTIBLE_STATE, and shows one of them. Each has sets of doodads: those of its fall, of a blow and of its ruin.
 */
namespace Building {
    // The state in the flags of its object. They come from a packet and have room for more states than a building has.
    static uint32_t GetFlagState(GameObject object) {
        return (object.Fields().m_flags >> CGGameObjectData::DESTRUCTIBLE_STATE_SHIFT) & CGGameObjectData::DESTRUCTIBLE_STATE_VALUE_MASK;
    }

    // The same for its looks: a state it does not have is taken as intact.
    static uint32_t GetLook(GameObject object) {
        uint32_t state = GetFlagState(object);
        return state < NUM_DESTRUCTIBLE_STATES ? state : static_cast<uint32_t>(DESTRUCTIBLE_STATE_INTACT);
    }

    static uint16_t GetImpactDoodads(const BuildingState& own, uint32_t state) {
        if (own.m_modelData) {
            switch (state) {
                case DESTRUCTIBLE_STATE_INTACT:
                    return own.m_modelData->m_state0ImpactEffectDoodadSet;
                case DESTRUCTIBLE_STATE_DAMAGED:
                    return own.m_modelData->m_state1ImpactEffectDoodadSet;
                case DESTRUCTIBLE_STATE_DESTROYED:
                    return own.m_modelData->m_state2ImpactEffectDoodadSet;
            }
        }

        return 0;
    }

    static uint16_t GetDestructionDoodads(const BuildingState& own, uint32_t state) {
        if (own.m_modelData) {
            switch (state) {
                case DESTRUCTIBLE_STATE_DAMAGED:
                    return own.m_modelData->m_state1DestructionDoodadSet;
                case DESTRUCTIBLE_STATE_DESTROYED:
                    return own.m_modelData->m_state2DestructionDoodadSet;
                case DESTRUCTIBLE_STATE_REBUILDING:
                    return own.m_modelData->m_state3InitDoodadSet;
            }
        }

        return 0;
    }

    static uint16_t GetAmbientDoodads(const BuildingState& own, uint32_t state) {
        if (own.m_modelData) {
            switch (state) {
                case DESTRUCTIBLE_STATE_INTACT:
                    return own.m_modelData->m_state0AmbientDoodadSet;
                case DESTRUCTIBLE_STATE_DAMAGED:
                    return own.m_modelData->m_state1AmbientDoodadSet;
                case DESTRUCTIBLE_STATE_DESTROYED:
                    return own.m_modelData->m_state2AmbientDoodadSet;
                case DESTRUCTIBLE_STATE_REBUILDING:
                    return own.m_modelData->m_state3AmbientDoodadSet;
            }
        }

        return 0;
    }

    // ---- The animations of its doodads

    static void PlayNext(CM2Model* model, uint32_t sequence) {
        model->SetBoneSequence(M2_KEY_BONE_NONE, sequence, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }

    static void AmbientFinished(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
        if (!interrupted && sequenceId != ANIM_GAMEOBJ_CUSTOM1) {
            PlayNext(model, ANIM_GAMEOBJ_CUSTOM1);
        }
    }

    static void DestructionFinished(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
        if (!interrupted && sequenceId) {
            PlayNext(model, ANIM_GAMEOBJ_STAND);
        }
    }

    static void ImpactFinished(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
        if (!interrupted) {
            PlayNext(model, sequenceId == ANIM_GAMEOBJ_CUSTOM0 ? ANIM_GAMEOBJ_CUSTOM1 : ANIM_GAMEOBJ_STAND);
        }
    }

    // Of the doodads of a look that is left: they end on the next one.
    static void MovedFinished(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
        if (interrupted) {
            return;
        }

        if (sequenceId == ANIM_GAMEOBJ_CUSTOM0 || sequenceId == ANIM_GAMEOBJ_CUSTOM1) {
            PlayNext(model, ANIM_GAMEOBJ_CUSTOM2);
        } else if (sequenceId == ANIM_GAMEOBJ_CUSTOM2) {
            PlayNext(model, ANIM_GAMEOBJ_STAND);
        }
    }

    static void DoodadEvent(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param) {
        if (GameObject object = GameObject::Find(WOWGUID{ param })) {
            object.Type().m_handleAnimEvent(object, eventId, data, *position);
        }
    }

    using FinishedHandler = void (*)(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param);

    static void PlayDoodads(GameObject object, uint16_t set, FinishedHandler finished) {
        CMapEntity* mapObject = object.State().m_mapObject;

        if (!set) {
            return;
        }

        World::ObjectSetDoodadsEnabled(mapObject, 1, set);
        World::ObjectSetSequence(mapObject, ANIM_GAMEOBJ_CUSTOM0, 0, set);
        World::ObjectSetSequenceFinishedCallback(mapObject, finished, set, set);
        World::ObjectSetEventCallback(mapObject, &DoodadEvent, object.Guid().m_guid, set);
    }

    static void HandleAnimEvent(GameObject object, uint32_t eventId, uint32_t data, const C3Vector& position) {
        ProcessAnimEvent(eventId, object.Fields().m_displayID, data, position, &object.Own<BuildingState>().m_sound);
    }

    // ---- Its life

    static void Show(CMapEntity* mapObject, bool shown) {
        World::ObjectSetRenderEnabled(mapObject, shown);
        World::ObjectEnableCollision(mapObject, shown);
    }

    static void Born(GameObject object) {
        object.State().m_own.emplace<BuildingState>();
    }

    static void PostInit(GameObject object, bool reenable) {
        CDestructibleProxy& proxy = object.Own<BuildingState>().m_proxy;

        if (GameObjectDisplayInfoRec* display = g_gameObjectDisplayInfoDB.GetRecord(object.Fields().m_displayID)) {
            const CPassenger& place = object.State().m_place;
            auto reach = [display](uint32_t axis) {
                float low = display->m_geoBoxMin[axis] * display->m_geoBoxMin[axis];
                float high = display->m_geoBoxMax[axis] * display->m_geoBoxMax[axis];
                return CMath::sqrt_(std::max(low, high));
            };
            float x = reach(0);
            float y = reach(1);
            float z = reach(2);
            proxy.m_sphere.c = place.GetPosition(place.m_position);
            proxy.m_sphere.r = CMath::sqrt_(z * z + y * y + x * x);
            // This value in the place of the first number of its rotation: it stands where the map has a building already.
            constexpr uint32_t OF_THE_MAP = 0x5476ED;
            proxy.m_uniqueId = std::bit_cast<uint32_t>(object.Fields().m_parentRotation.x) == OF_THE_MAP ? OF_THE_MAP : 0;

            if (proxy.m_sphere.r < 0.001f) {
                proxy.m_sphere.r = 50.0f;
                SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "Destructible building WMO(%s) has invalid geobox", display->m_modelName);
            }

            World::FindOrCreateDestructibleProxy(&proxy);
        }

        object.Object()->UpdateWorldObject(0);
    }

    static void FindLooks(GameObject object) {
        BuildingState& own = object.Own<BuildingState>();
        BuildingLook& intact = own.m_looks[DESTRUCTIBLE_STATE_INTACT];
        intact.m_displayId = object.State().m_stats->m_displayID;

        if (GameObjectDisplayInfoRec* display = g_gameObjectDisplayInfoDB.GetRecord(intact.m_displayId)) {
            intact.m_modelName = display->m_modelName;
        } else {
            SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "Destructible building - Game object id %d is missing its display record %d", object.Entry(), object.Fields().m_displayID);
        }

        own.m_modelData = g_destructibleModelDataDB.GetRecord(GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_DESTRUCTIBLE_DATA));

        if (!own.m_modelData) {
            return;
        }

        own.m_looks[DESTRUCTIBLE_STATE_DAMAGED].m_displayId = own.m_modelData->m_state1WMO;
        own.m_looks[DESTRUCTIBLE_STATE_DESTROYED].m_displayId = own.m_modelData->m_state2WMO;
        own.m_looks[DESTRUCTIBLE_STATE_REBUILDING].m_displayId = own.m_modelData->m_state3WMO;

        for (int32_t i = DESTRUCTIBLE_STATE_DAMAGED; i < NUM_DESTRUCTIBLE_STATES; i++) {
            BuildingLook& look = own.m_looks[i];

            if (look.m_displayId) {
                if (GameObjectDisplayInfoRec* display = g_gameObjectDisplayInfoDB.GetRecord(look.m_displayId)) {
                    look.m_modelName = display->m_modelName;
                    continue;
                }

                SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "Destructible building - Game object id %d is missing its display record %d for state %d", object.Entry(), object.Fields().m_displayID, i);
            }

            // Without a look of its own it keeps the one of the state before.
            look.m_displayId = own.m_looks[i - 1].m_displayId;
            look.m_modelName = own.m_looks[i - 1].m_modelName;
        }
    }

    static void PostInitWithStats(GameObject object) {
        BuildingState& own = object.Own<BuildingState>();
        GameObjectState& state = object.State();
        CGObject_C* self = object.Object();
        FindLooks(object);
        C3Vector position = state.m_place.GetPosition(state.m_place.m_position);
        uint64_t guid = object.Guid().m_guid;

        for (uint32_t i = 0; i < NUM_DESTRUCTIBLE_STATES; i++) {
            BuildingLook& look = own.m_looks[i];

            if (look.m_mapObject || !look.m_modelName) {
                continue;
            }

            int16_t doodadSets[3] = { static_cast<int16_t>(GetDestructionDoodads(own, i)), static_cast<int16_t>(GetImpactDoodads(own, i)), static_cast<int16_t>(GetAmbientDoodads(own, i)) };
            look.m_mapObject = static_cast<CMapEntity*>(CWorld::ObjectCreate(look.m_modelName, position, self->GetFacing(), 0, 0, guid, 3, doodadSets, &own.m_proxy.m_sphere.r, i ? 0 : own.m_proxy.m_uniqueId));

            if (look.m_mapObject) {
                Show(look.m_mapObject, false);
            }

            look.m_loading = true;
        }

        state.m_mapObject = own.m_looks[GetLook(object)].m_mapObject;

        if (state.m_mapObject) {
            Show(state.m_mapObject, true);
        }

        own.m_loadPending = true;

        if (own.m_modelData) {
            if (int32_t displayId = own.m_modelData->m_repairGroundFx) {
                if (GameObjectDisplayInfoRec* display = g_gameObjectDisplayInfoDB.GetRecord(displayId)) {
                    own.m_rebuildEffect = static_cast<CMapEntity*>(CWorld::ObjectCreate(display->m_modelName, position, self->GetFacing(), 0, 0, 0, 0, nullptr, nullptr, 0));

                    if (own.m_rebuildEffect) {
                        World::ObjectSetAlwaysExterior(own.m_rebuildEffect, 1);
                        Show(own.m_rebuildEffect, false);
                    }
                } else {
                    SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "Destructible building - Game object id %d is missing its rebuild FX display record %d", object.Entry(), object.Fields().m_displayID);
                }
            }

            if (const char* intact = own.m_looks[DESTRUCTIBLE_STATE_INTACT].m_modelName) {
                own.m_baseCollision = static_cast<CMapEntity*>(CWorld::ObjectCreate(intact, position, self->GetFacing(), 0, 0, guid, 0, nullptr, nullptr, 0));

                if (own.m_baseCollision) {
                    Show(own.m_baseCollision, false);
                }
            }
        }

        if (self->m_nameDesc) {
            PlayerNameDelete(self->m_nameDesc);
        }

        self->m_nameDesc = ObjectNameCreate(object.Guid());

        if (!own.m_proxy.m_uniqueId || !(self->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLED)) {
            World::FreeDestructibleProxy(&own.m_proxy);
        }
    }

    static void Disable(GameObject object) {
        CDestructibleProxy& proxy = object.Own<BuildingState>().m_proxy;
        CMapEntity* mapObject = object.State().m_mapObject;

        if (!mapObject) {
            return;
        }

        Show(mapObject, false);

        if (proxy.m_uniqueId) {
            World::FindOrCreateDestructibleProxy(&proxy);
        }
    }

    static void PostReenable(GameObject object) {
        CDestructibleProxy& proxy = object.Own<BuildingState>().m_proxy;
        CMapEntity* mapObject = object.State().m_mapObject;

        if (!mapObject) {
            return;
        }

        Show(mapObject, true);

        if (proxy.m_uniqueId) {
            World::FreeDestructibleProxy(&proxy);
        }
    }

    static void Destroy(CMapEntity*& mapObject) {
        if (mapObject) {
            CWorld::ObjectDestroy(mapObject);
            mapObject = nullptr;
        }
    }

    static void Dying(GameObject object) {
        BuildingState& own = object.Own<BuildingState>();

        if (own.m_proxy.m_uniqueId) {
            World::FindOrCreateDestructibleProxy(&own.m_proxy);
        }

        for (BuildingLook& look : own.m_looks) {
            Destroy(look.m_mapObject);
        }

        Destroy(own.m_rebuildEffect);
        object.State().m_mapObject = nullptr;
        Destroy(own.m_baseCollision);
        SI2::StopSound(&own.m_sound, 0, -1.0f, 1);
    }

    // ---- How it breaks and is built

    static CAaBox GetExtents(CMapEntity* mapObject) {
        CAaBox extents;
        extents.b = C3Vector(0.0f, 0.0f, 0.0f);
        extents.t = C3Vector(0.0f, 0.0f, 0.0f);
        World::ObjectGetExtents(mapObject, &extents);
        return extents;
    }

    // The floors go: who is inside falls.
    static void DropMover(GameObject object) {
        Unit mover = Unit::Find(Units::s_activeMover);

        if (!mover || Units::HasVehicleTransport(mover) || (mover.State().m_movement->m_flags & MOVEMENTFLAG_FLYING)) {
            return;
        }

        CAaBox extents = GetExtents(object.State().m_mapObject);
        C44Matrix inverse = object.Object()->GetMatrix().AffineInverse();

        if (extents.ContainsPointExclusive(mover->GetPosition() * inverse)) {
            Units::OnFallLocal(mover, OsGetAsyncTimeMs());
        }
    }

    // What burns on the look that is left goes on over the next one, in sets with numbers of its own.
    static uint16_t MovedDoodads(int32_t look, uint16_t set) {
        return set + 100 * (look + 1);
    }

    static void MoveDoodads(GameObject object, int32_t from, CMapEntity* to) {
        const BuildingState& own = object.Own<BuildingState>();
        CMapEntity* mapObject = object.State().m_mapObject;

        for (uint16_t set : { GetImpactDoodads(own, from), GetAmbientDoodads(own, from) }) {
            if (!set) {
                continue;
            }

            uint16_t moved = MovedDoodads(from, set);
            World::ObjectSetSequence(mapObject, ANIM_GAMEOBJ_CUSTOM2, 0, set);
            World::ObjectSetSequenceFinishedCallback(mapObject, &MovedFinished, moved, set);
            World::ObjectSetEventCallback(mapObject, &DoodadEvent, object.Guid().m_guid, set);
            World::ObjectMoveDoodads(mapObject, set, to, moved);
            World::ObjectSetDoodadsEnabled(to, 1, moved);
        }
    }

    // Those the present look had from the one before go back to it, for the next time it shows.
    static void GiveDoodadsBack(GameObject object) {
        const BuildingState& own = object.Own<BuildingState>();
        CMapEntity* mapObject = object.State().m_mapObject;

        if (own.m_previousLook == -1) {
            return;
        }

        CMapEntity* previous = own.m_looks[own.m_previousLook].m_mapObject;

        for (uint16_t set : { GetImpactDoodads(own, own.m_previousLook), GetAmbientDoodads(own, own.m_previousLook) }) {
            if (!set) {
                continue;
            }

            World::ObjectMoveDoodads(mapObject, MovedDoodads(own.m_previousLook, set), previous, set);
            World::ObjectSetSequenceFinishedCallback(previous, nullptr, 0, set);
            World::ObjectSetDoodadsEnabled(previous, 0, set);
            World::ObjectSetSequence(previous, ANIM_GAMEOBJ_STAND, 0, set);
            World::ObjectSetEventCallback(mapObject, &DoodadEvent, object.Guid().m_guid, set);
        }
    }

    // The new look comes up from the ground, over the one before when the record says so.
    static void StartRising(GameObject object) {
        BuildingState& own = object.Own<BuildingState>();
        CMapEntity* mapObject = object.State().m_mapObject;
        float healSpeed = static_cast<float>(own.m_modelData->m_healEffectSpeed);
        float speed = healSpeed > 0.0f ? healSpeed : 12.0f;
        int32_t effect = own.m_modelData->m_healEffect;

        if (effect == 4) {
            return;
        }

        CAaBox extents = GetExtents(mapObject);
        own.m_sinkDepth = extents.t.z - extents.b.z;
        float z = object.Object()->GetPosition().z;
        C3Vector position(z, z, z);
        World::ObjectUpdate(mapObject, &position, object.Object()->GetFacing(), 0.0f, 0.0f, 0);
        own.m_animating = true;
        own.m_baseZ = position.z;
        own.m_animStartTime = FrameTime::s_curTimeMs;
        own.m_animDuration = static_cast<uint32_t>(own.m_sinkDepth / (speed * 0.33333334f) * 1000.0f);

        if (own.m_previousLook != -1 && effect != 3) {
            CMapEntity* previous = own.m_looks[own.m_previousLook].m_mapObject;
            World::ObjectGetExtents(previous, &extents);
            own.m_previousSinkDepth = extents.t.z - extents.b.z;
            Show(previous, true);
        }

        if (own.m_baseCollision) {
            World::ObjectEnableCollision(own.m_baseCollision, 1);
        }
    }

    static void ChangeLook(GameObject object) {
        BuildingState& own = object.Own<BuildingState>();
        CMapEntity*& shown = object.State().m_mapObject;
        int32_t current = DESTRUCTIBLE_STATE_INTACT;

        while (current < NUM_DESTRUCTIBLE_STATES && own.m_looks[current].m_mapObject != shown) {
            current++;
        }

        int32_t next = GetLook(object);

        if (next == current) {
            return;
        }

        // No look is the one that shows: the building is taken as intact, so that the look left behind is one it has.
        if (current >= NUM_DESTRUCTIBLE_STATES) {
            current = DESTRUCTIBLE_STATE_INTACT;
        }

        SI2::StopSound(&own.m_sound, 0, -1.0f, 1);
        BuildingLook& look = own.m_looks[next];

        if (look.m_mapObject) {
            Show(look.m_mapObject, true);
        }

        if (shown) {
            Show(shown, false);

            if (next > current && next != DESTRUCTIBLE_STATE_REBUILDING) {
                DropMover(object);
            }
        }

        MoveDoodads(object, current, look.m_mapObject);
        GiveDoodadsBack(object);
        shown = look.m_mapObject;
        own.m_previousLook = current;
        look.m_animate = next == DESTRUCTIBLE_STATE_INTACT || next == DESTRUCTIBLE_STATE_REBUILDING;

        if (!shown || look.m_loading || !own.m_modelData) {
            return;
        }

        if (look.m_animate) {
            StartRising(object);
        } else {
            PlayDoodads(object, GetDestructionDoodads(own, GetFlagState(object)), &DestructionFinished);
        }

        PlayDoodads(object, GetAmbientDoodads(own, GetFlagState(object)), &AmbientFinished);
    }

    static void OnUpdateFlags(GameObject object, uint32_t changed) {
        const BuildingState& own = object.Own<BuildingState>();

        if (!own.m_modelData || !(changed & CGGameObjectData::FLAG_DESTRUCTIBLE_DATA_MASK)) {
            return;
        }

        if (changed & CGGameObjectData::FLAG_DESTRUCTIBLE_IMPACT_TOGGLE) {
            PlayDoodads(object, GetImpactDoodads(own, GetFlagState(object)), &ImpactFinished);
        }

        ChangeLook(object);
    }

    // The doodads of a look wait for its model: none of them plays until it is there.
    static void FinishLoading(GameObject object) {
        BuildingState& own = object.Own<BuildingState>();
        own.m_loadPending = false;

        for (uint32_t i = 0; i < NUM_DESTRUCTIBLE_STATES; i++) {
            BuildingLook& look = own.m_looks[i];

            if (!look.m_loading || !look.m_mapObject) {
                continue;
            }

            if (!World::ObjectIsLoaded(look.m_mapObject)) {
                own.m_loadPending = true;
                continue;
            }

            look.m_loading = false;

            for (uint16_t set : { GetDestructionDoodads(own, i), GetImpactDoodads(own, i), GetAmbientDoodads(own, i) }) {
                if (set) {
                    World::ObjectSetDoodadEmittersIgnoresDistance(look.m_mapObject, 1, set);
                    World::ObjectSetDoodadsEnabled(look.m_mapObject, 0, set);
                }
            }

            if (look.m_mapObject == object.State().m_mapObject) {
                PlayDoodads(object, GetAmbientDoodads(own, GetFlagState(object)), &AmbientFinished);
            }
        }
    }

    static float Cube(float value) {
        return value * (value * value);
    }

    static void MoveTo(GameObject object, CMapEntity* mapObject, float z) {
        C3Vector position = object.Object()->GetPosition();
        position.z = z;
        World::ObjectUpdate(mapObject, &position, object.Object()->GetFacing(), 0.0f, 0.0f, 0);
    }

    static void Rise(GameObject object, float progress) {
        const BuildingState& own = object.Own<BuildingState>();
        CMapEntity* mapObject = object.State().m_mapObject;
        CMapEntity* previous = own.m_previousLook != -1 ? own.m_looks[own.m_previousLook].m_mapObject : nullptr;
        int32_t effect = own.m_modelData ? own.m_modelData->m_healEffect : 4;

        if (effect == 0) {
            // The one before goes down, then the new one comes up.
            float risen = progress > 0.5f ? 1.0f - Cube(1.0f - ((progress - 0.5f) + (progress - 0.5f))) : 0.0f;
            MoveTo(object, mapObject, own.m_baseZ - (1.0f - risen) * own.m_sinkDepth);

            if (own.m_previousLook != -1) {
                float sunk = progress >= 0.5f ? 1.0f : Cube(progress) * 8.0f;
                MoveTo(object, previous, own.m_baseZ - own.m_previousSinkDepth * sunk);
            }

            return;
        }

        MoveTo(object, mapObject, own.m_baseZ - (1.0f - (1.0f - Cube(1.0f - progress))) * own.m_sinkDepth);

        if (own.m_previousLook != -1 && effect == 2) {
            MoveTo(object, previous, own.m_baseZ - Cube(progress) * own.m_previousSinkDepth);
        }
    }

    static void UpdateDisplay(GameObject object, uint32_t now) {
        BuildingState& own = object.Own<BuildingState>();

        if (own.m_loadPending) {
            FinishLoading(object);
            return;
        }

        if (!own.m_animating) {
            return;
        }

        float z = object.Object()->GetPosition().z;

        if (now < own.m_animStartTime + own.m_animDuration) {
            Rise(object, static_cast<float>(now - own.m_animStartTime) / static_cast<float>(own.m_animDuration));

            if (own.m_rebuildEffect) {
                Show(own.m_rebuildEffect, true);
                MoveTo(object, own.m_rebuildEffect, z);
            }

            return;
        }

        if (own.m_rebuildEffect) {
            MoveTo(object, own.m_rebuildEffect, z);
            Show(own.m_rebuildEffect, false);
        }

        MoveTo(object, object.State().m_mapObject, own.m_baseZ);
        own.m_animating = false;

        if (own.m_previousLook != -1) {
            CMapEntity* previous = own.m_looks[own.m_previousLook].m_mapObject;
            Show(previous, false);
            MoveTo(object, previous, own.m_baseZ);
        }

        if (own.m_baseCollision) {
            World::ObjectEnableCollision(own.m_baseCollision, 0);
        }
    }

    // ---- Under the mouse

    // Never from the inside.
    static bool CanHighlight(GameObject object) {
        const BuildingState& own = object.Own<BuildingState>();
        Player player = ClntObjMgrGetActivePlayerObj();

        if (player && object.Guid().m_guid == World::QueryObjectParentParam64(player->m_worldObject)) {
            return false;
        }

        return own.m_modelData && !own.m_modelData->m_doNotHighlight;
    }

    static bool IsHighlightSuppressed(GameObject object) {
        const BuildingState& own = object.Own<BuildingState>();
        return (own.m_modelData && own.m_modelData->m_doNotHighlight) || object.State().m_displayState != GAMEOBJECT_DISPLAY_STATE_CLOSED;
    }

    static C3Vector GetNamePosition(GameObject object) {
        // The type in its fields may have changed since its birth.
        if (object.Fields().m_typeID != TYPE_DESTRUCTIBLE_BUILDING) {
            return AnyType::GetNamePosition(object);
        }

        C3Vector position = object.Type().m_getPosition(object);

        if (CMapEntity* mapObject = object.Own<BuildingState>().m_looks[GetLook(object)].m_mapObject) {
            CAaBox extents = GetExtents(mapObject);
            position.z = extents.t.y - extents.b.y + position.z;
        }

        return position;
    }
}

constinit const GameObjectType g_buildingType = [] {
    GameObjectType type = MapObject::Table(ERR_USE_LOCKED);
    type.m_born = &Building::Born;
    type.m_dying = &Building::Dying;
    type.m_postInit = &Building::PostInit;
    type.m_postInitWithStats = &Building::PostInitWithStats;
    type.m_disable = &Building::Disable;
    type.m_postReenable = &Building::PostReenable;
    type.m_canHighlight = &Building::CanHighlight;
    type.m_isHighlightSuppressed = &Building::IsHighlightSuppressed;
    type.m_getNamePosition = &Building::GetNamePosition;
    type.m_updateDisplay = &Building::UpdateDisplay;
    type.m_onUpdateFlags = &Building::OnUpdateFlags;
    type.m_handleAnimEvent = &Building::HandleAnimEvent;
    return type;
}();
