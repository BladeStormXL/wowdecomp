#include "engine/math/C33Matrix.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/cmath.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/AsyncFile.h"
#include "engine/storm/storm.h"
#include "game/app/LoadingScreen.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/TransportAnimationRec.h"
#include "game/data/records/TransportRotationRec.h"
#include "game/entities/effects/ObjectEffect.h"
#include "game/entities/game-objects/GameObjectTypes.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/movement/MovementShared.h"
#include "game/entities/movement/Movement_C.h"
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/World.h"
#include "game/world/camera/Camera.h"
#include "game/world/map/MapEntity.h"
#include <cmath>

// What the field of the progress of a way is multiplied by: 1 at its end.
static constexpr float PROGRESS_SCALE = 0.000015259022f;

/** What carries passengers: they are found again where it goes, at each of its moves. */
namespace Platform {
    static PlatformState& Own(GameObject object) {
        return object.Own<PlatformState>();
    }

    static CMapEntity* MapObjectOf(GameObject object) {
        return object.State().m_mapObject;
    }

    static void Born(GameObject object) {
        const CPassenger& place = object.State().m_place;
        PlatformState& own = object.State().m_own.emplace<PlatformState>(object.Object());
        own.m_position = place.GetPosition(place.m_position);
    }

    static void StartMoving(GameObject object) {
        MapObject::Create(object);

        if (MapObjectOf(object)) {
            MovementAddTransport(Own(object).m_moving);
        }
    }

    static void StopMoving(GameObject object) {
        if (MapObjectOf(object)) {
            MovementRemoveTransport(Own(object).m_moving);
        }

        MapObject::Destroy(object);
    }

    static void Reenable(GameObject object) {
        Own(object).m_currentState = -1;
        Own(object).m_mapObjectReady = false;
    }

    // It goes and leaves its passengers where they are.
    static void Disable(GameObject object) {
        PlatformState& own = Own(object);
        CGCamera* camera = CGWorldFrame::GetActiveCamera();
        uint32_t time = OsGetAsyncTimeMs();

        for (CPassenger* passenger = own.m_passengers.Head(); passenger;) {
            CPassenger* next = own.m_passengers.Next(passenger);

            if (camera->m_targetGUID == *passenger->m_ownerGuid) {
                camera->MakeRelativeTo(WOWGUID());
            }

            if (passenger->m_passengerFlags & CPassenger::PASSENGER_MOVEMENT) {
                CMovement_C* movement = static_cast<CMovement_C*>(passenger);
                movement->ClearSplineEnabled();

                if (*passenger->m_ownerGuid == Units::s_activeMover) {
                    movement->OnFallLocal(time);
                } else {
                    movement->TryStartFallingLocal();
                }

                movement->ForceSetTransport(WOWGUID(), 255, 1);
            } else {
                passenger->SetTransport(WOWGUID());
            }

            passenger = next;
        }

        StopMoving(object);
    }

    static C3Vector GetPosition(GameObject object) {
        return Own(object).m_position;
    }

    static float GetSpeed(GameObject object) {
        return Own(object).m_speed;
    }

    static bool IsPointInside(GameObject object, const C3Vector& point) {
        CMapEntity* mapObject = MapObjectOf(object);
        return !mapObject || World::ObjectTestConvexVolume(mapObject, point);
    }

    static void AddPassenger(GameObject object, CPassenger* passenger, int32_t reason) {
        STORM_ASSERT(passenger);
        PlatformState& own = Own(object);
        CMapEntity* mapObject = MapObjectOf(object);
        passenger->m_link.Unlink();
        own.m_passengers.LinkToTail(passenger);

        // Without its floor there is nothing to stand on yet: the unit follows its path until then.
        if (reason && (passenger->m_passengerFlags & CPassenger::PASSENGER_MOVEMENT) && (!mapObject || !World::ObjectIsLoaded(mapObject))) {
            static_cast<CMovementShared*>(passenger)->SetSplineEnabled();
        }

        if (*passenger->m_ownerGuid == Units::s_activeMover) {
            MovementSetTransportUpdateTime(own.m_transportUpdateTime);
        }
    }

    // ---- For its ways

    // How fast it goes to `position`, and which way. Gives back how far that is.
    static float UpdateSpeed(GameObject object, uint32_t elapsed, const C3Vector& position, C3Vector* direction) {
        PlatformState& own = Own(object);
        float dx = position.x - own.m_position.x;
        float dy = position.y - own.m_position.y;
        float dz = position.z - own.m_position.z;
        float distance = CMath::sqrt_(dx * dx + dy * dy + dz * dz);
        float speed = distance / (static_cast<float>(elapsed) * 0.001f);

        if (own.m_speed != speed && object.Object()->m_effectManager) {
            object.Object()->m_effectManager->PropertyChanged(1);
        }

        own.m_speed = speed;

        if (direction && !(fabs(distance) < 2.3841858e-7f)) {
            float scale = 1.0f / distance;
            direction->x = dx * scale;
            direction->y = dy * scale;
            direction->z = scale * dz;
        }

        return distance;
    }

    // Where it stands and how it is turned, for its map object and its passengers.
    static C44Matrix& PlaceMatrix(GameObject object) {
        const C3Vector& position = Own(object).m_position;
        C44Matrix& matrix = object.State().m_matrix;
        matrix = object.Object()->GetRotation();
        matrix.d0 = position.x;
        matrix.d1 = position.y;
        matrix.d2 = position.z;
        return matrix;
    }

    static void HandleSequences(GameObject object) {
        World::ObjectSetSequenceFinishedCallback(MapObjectOf(object), &MapObject::SequenceFinished, 0, 0);
    }

    // The passengers go where it has gone. Says whether the camera looks at one of them.
    static bool MovePassengers(GameObject object) {
        PlatformState& own = Own(object);
        CMapEntity* mapObject = MapObjectOf(object);
        C44Matrix& matrix = object.State().m_matrix;
        BOOL isWMO = 0;

        if (mapObject) {
            World::ObjectUpdate(mapObject, matrix);
            isWMO = World::ObjectIsWMO(mapObject);
        }

        bool cameraTargetCarried = false;
        WOWGUID cameraTarget = CGWorldFrame::GetActiveCamera()->m_targetGUID;
        Unit mover = Unit::Find(Units::s_activeMover);

        for (CPassenger* passenger = own.m_passengers.Head(); passenger; passenger = own.m_passengers.Next(passenger)) {
            WOWGUID guid = *passenger->m_ownerGuid;

            if (own.m_mapObjectReady && (passenger->m_passengerFlags & CPassenger::PASSENGER_MOVEMENT)) {
                CMovementShared* movement = static_cast<CMovementShared*>(passenger);

                if (movement->m_flags & MOVEMENTFLAG_SPLINE_ENABLED) {
                    movement->ClearSplineEnabled();
                }
            }

            if (guid == cameraTarget) {
                cameraTargetCarried = true;
            }

            CGObject_C* carried = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

            if (!carried) {
                continue;
            }

            if (guid.IsVehicle() || guid.IsPlayer()) {
                CVehicle_C* vehicle = Unit::From(carried).State().m_vehicle;

                if (vehicle && vehicle->m_vehicleRec) {
                    vehicle->BuildWorldMatrix(&matrix);
                }
            }

            carried->UpdateWorldObject(carried != mover.Object() && isWMO);
            carried->SetFrameOfReference(&matrix);
        }

        if (mover && mover->GetTransportGUID() == object.Guid().m_guid) {
            MovementSetTransportUpdateTime(own.m_transportUpdateTime);
        }

        return cameraTargetCarried;
    }

    constexpr GameObjectType Table() {
        GameObjectType type = MapObject::Table(ERR_USE_LOCKED);
        type.m_born = &Born;
        type.m_dying = &StopMoving;
        type.m_postInitWithStats = &StartMoving;
        type.m_reenable = &Reenable;
        type.m_disable = &Disable;
        type.m_postReenable = &StartMoving;
        type.m_getPosition = &GetPosition;
        type.m_getRawPosition = &GetPosition;
        type.m_getSpeed = &GetSpeed;
        type.m_isPointInside = &IsPointInside;
        type.m_addPassenger = &AddPassenger;
        return type;
    }
}

/**
 * A lift goes over the keys of its entry. One with a level has two states: the level says when the first of its two
 * ways is over, and its state which way it goes. Without a level it goes round and round.
 */
namespace Lift {
    // The keys of an entry follow each other in the table, from the first one.
    template <typename Record>
    static const Record* FindKeys(const RecordTable<Record>& table, int32_t Record::*owner, int32_t entry, uint32_t& count) {
        int32_t total = table.GetNumRecords();
        int32_t low = 0;
        int32_t high = total;
        count = 0;

        if (total <= 0) {
            return nullptr;
        }

        const Record* records = table.GetRecordByIndex(0);

        while (low < high) {
            int32_t middle = (high + low) / 2;

            if (records[middle].*owner >= entry) {
                high = middle;
            } else {
                low = middle + 1;
            }
        }

        while (low + static_cast<int32_t>(count) < total && records[low + count].*owner == entry) {
            count++;
        }

        STORM_ASSERT(!count || records[low].m_TimeIndex == 0);
        return count ? &records[low] : nullptr;
    }

    static uint32_t EndTime(const LiftWay& way) {
        return way.m_moves[way.m_moveCount - 1].m_TimeIndex;
    }

    // The time on its keys, as the state it is in or another one would have it.
    static uint32_t SequenceTime(GameObject object, int32_t state, uint32_t time) {
        const LiftWay& way = object.Own<LiftWay>();

        if (!way.m_moveCount) {
            return time;
        }

        uint32_t period = object.Fields().m_level;

        if (!period) {
            uint32_t end = EndTime(way);
            return end ? time % end : 0;
        }

        uint32_t elapsed = time - way.m_stateChangeTime;
        int32_t currentState = object.Own<PlatformState>().m_currentState;
        uint32_t result;

        if (state == currentState) {
            result = way.m_stateChangeSequenceTime + elapsed;
        } else if (elapsed < way.m_stateChangeSequenceTime) {
            result = way.m_stateChangeSequenceTime - elapsed;
        } else {
            result = 0;
        }

        if (currentState) {
            result += period;

            if (result >= EndTime(way)) {
                return 0;
            }
        } else if (result > period) {
            return period;
        }

        return result;
    }

    static uint32_t GetSequenceTime(GameObject object, uint32_t time) {
        return SequenceTime(object, object.Fields().m_state, time);
    }

    static uint32_t GetStateDuration(GameObject object, int32_t state) {
        const LiftWay& way = object.Own<LiftWay>();

        if (!way.m_moveCount) {
            return 0;
        }

        uint32_t period = object.Fields().m_level;

        if (!period) {
            return EndTime(way);
        }

        return state ? EndTime(way) - period : period;
    }

    // It stands at the end of its way: at the time of the keys where its state ends.
    static uint32_t ResetStateChange(GameObject object, uint32_t time) {
        LiftWay& way = object.Own<LiftWay>();
        uint32_t period = object.Fields().m_level;
        int32_t state = object.Fields().m_state;
        STORM_ASSERT(period && way.m_moveCount);
        object.Own<PlatformState>().m_currentState = state;
        way.m_stateChangeSequenceTime = 0;

        if (state) {
            way.m_stateChangeTime = time + period - EndTime(way);
            return 0;
        }

        way.m_stateChangeTime = time - period;
        return period;
    }

    // From where it was placed.
    static C3Vector GetMove(GameObject object, uint32_t time) {
        LiftWay& way = object.Own<LiftWay>();

        if (way.m_moveCount <= 1) {
            return C3Vector(0.0f, 0.0f, 0.0f);
        }

        uint32_t next = way.m_moveCount != way.m_currentMove + 1 ? way.m_currentMove + 1 : 0;
        const TransportAnimationRec* current;
        const TransportAnimationRec* following;

        // The time comes from a period the server gives: when no pair of keys holds it, after one turn of the keys, the
        // lift stands at the key it is on.
        uint32_t turns = 0;

        while (true) {
            following = &way.m_moves[next];
            current = &way.m_moves[way.m_currentMove];

            if (time >= static_cast<uint32_t>(current->m_TimeIndex) && time < static_cast<uint32_t>(following->m_TimeIndex)) {
                break;
            }

            if (++turns > way.m_moveCount) {
                time = current->m_TimeIndex;
                break;
            }

            way.m_currentMove = next;
            next = way.m_moveCount != next + 1 ? next + 1 : 0;
        }

        float t = following->m_TimeIndex != current->m_TimeIndex ? static_cast<float>(time - current->m_TimeIndex) / static_cast<float>(static_cast<uint32_t>(following->m_TimeIndex - current->m_TimeIndex)) : 0.0f;
        uint32_t sequence = current->m_sequenceID;

        if (Platform::MapObjectOf(object) && sequence != way.m_lastSequence) {
            way.m_lastSequence = sequence;
            World::ObjectSetSequence(Platform::MapObjectOf(object), sequence, 0, 0);
            UpdateEffectAnimState(object, sequence);
        }

        C33Matrix rotation(object.Fields().m_parentRotation);
        float inverse = 1.0f - t;
        float x = t * following->m_pos[0] + current->m_pos[0] * inverse;
        float y = following->m_pos[1] * t + current->m_pos[1] * inverse;
        float z = inverse * current->m_pos[2] + following->m_pos[2] * t;
        C3Vector result;
        result.x = rotation.c0 * z + rotation.b0 * y + x * rotation.a0;
        result.y = rotation.c1 * z + rotation.b1 * y + rotation.a1 * x;
        result.z = z * rotation.c2 + y * rotation.b2 + x * rotation.a2;
        return result;
    }

    static C4Quaternion RotationOf(const TransportRotationRec& key) {
        C4Quaternion rotation;
        rotation.x = key.m_rot[0];
        rotation.y = key.m_rot[1];
        rotation.z = key.m_rot[2];
        rotation.w = key.m_rot[3];
        return rotation;
    }

    static C4Quaternion GetTurn(GameObject object, uint32_t time) {
        LiftWay& way = object.Own<LiftWay>();

        if (way.m_turnCount <= 1) {
            return object.Object()->GetRotation();
        }

        // The first key ends the last one: at the end of the moves.
        auto endOf = [&way](const TransportRotationRec& key) -> uint32_t {
            return !key.m_TimeIndex && way.m_moves ? EndTime(way) : key.m_TimeIndex;
        };
        uint32_t next = way.m_currentTurn + 1 != way.m_turnCount ? way.m_currentTurn + 1 : 0;
        const TransportRotationRec* current = &way.m_turns[way.m_currentTurn];
        const TransportRotationRec* following = &way.m_turns[next];

        // As for the moves: one turn of the keys at most.
        uint32_t turns = 0;

        while (!(time >= static_cast<uint32_t>(current->m_TimeIndex) && time < endOf(*following))) {
            if (++turns > way.m_turnCount) {
                time = current->m_TimeIndex;
                break;
            }

            way.m_currentTurn = next;
            next = way.m_turnCount != next + 1 ? next + 1 : 0;
            current = &way.m_turns[way.m_currentTurn];
            following = &way.m_turns[next];
        }

        float t = following->m_TimeIndex != current->m_TimeIndex ? static_cast<float>(time - current->m_TimeIndex) / static_cast<float>(following->m_TimeIndex - current->m_TimeIndex) : 0.0f;
        return C4Quaternion::Slerp(t, RotationOf(*current), RotationOf(*following)) * object.Fields().m_parentRotation;
    }

    // Where it is and how it is turned at a time of the server.
    static void Interpolate(GameObject object, uint32_t time, C3Vector& position, C4Quaternion& rotation) {
        int32_t state = object.Fields().m_state;
        int32_t current = object.Own<PlatformState>().m_currentState;
        uint32_t sequenceTime = SequenceTime(object, state, time);

        // It changed its mind on the way: once at the end it starts from there.
        if (object.Own<LiftWay>().m_stateChangeSequenceTime) {
            bool arrived = current != state || current ? !sequenceTime : sequenceTime == object.Fields().m_level;

            if (arrived) {
                sequenceTime = ResetStateChange(object, time);
            }
        }

        C3Vector move = GetMove(object, sequenceTime);
        rotation = GetTurn(object, sequenceTime);
        const CPassenger& place = object.State().m_place;
        C3Vector base = place.GetPosition(place.m_position);
        position = C3Vector(base.x + move.x, base.y + move.y, base.z + move.z);
    }

    static void StartWay(GameObject object) {
        PlatformState& own = object.Own<PlatformState>();
        LiftWay& way = object.Own<LiftWay>();
        const CGGameObjectData& fields = object.Fields();
        own.m_currentState = fields.m_state;
        uint32_t time = object.State().m_transportTimeOffset + OsGetAsyncTimeMs();

        if (fields.m_level && way.m_moveCount) {
            float elapsed = GetStateDuration(object, fields.m_state) * (fields.m_pathProgress * PROGRESS_SCALE);
            way.m_stateChangeTime = time - static_cast<uint32_t>(elapsed);
        }

        own.m_pathTime = time;
        C4Quaternion rotation;
        Interpolate(object, time, own.m_position, rotation);
        object.State().m_place.SetRotation(rotation);
        Platform::PlaceMatrix(object);
    }

    // ---- Its life

    static void Born(GameObject object) {
        Platform::Born(object);
        LiftWay& way = object.Own<PlatformState>().m_way.emplace<LiftWay>();
        way.m_moves = FindKeys(g_transportAnimationDB, &TransportAnimationRec::m_TransportID, object.Entry(), way.m_moveCount);
        way.m_turns = FindKeys(g_transportRotationDB, &TransportRotationRec::m_gameObjectsID, object.Entry(), way.m_turnCount);
        StartWay(object);
    }

    static void PostInitWithStats(GameObject object) {
        Platform::StartMoving(object);

        if (CMapEntity* mapObject = Platform::MapObjectOf(object)) {
            Platform::HandleSequences(object);
            World::ObjectUpdate(mapObject, object.Object()->GetMatrix());
        }
    }

    static void Reenable(GameObject object) {
        Platform::Reenable(object);
        StartWay(object);
    }

    static void PostReenable(GameObject object) {
        object.Own<LiftWay>().m_lastSequence = ANIM_COUNT;
        Platform::StartMoving(object);

        if (Platform::MapObjectOf(object)) {
            Platform::HandleSequences(object);
        }
    }

    // ---- Its moves

    static void UpdateMovement(GameObject object, uint32_t time, uint32_t elapsed) {
        PlatformState& own = object.Own<PlatformState>();
        LiftWay& way = object.Own<LiftWay>();
        GameObjectState& state = object.State();
        CMapEntity* mapObject = state.m_mapObject;

        if (!own.m_mapObjectReady && mapObject && World::ObjectIsLoaded(mapObject)) {
            own.m_mapObjectReady = true;

            if (!way.m_moveCount && !way.m_turnCount) {
                World::ObjectUpdate(mapObject, object.Object()->GetMatrix());
                return;
            }
        }

        constexpr uint32_t LONGEST_STEP = 250;
        uint32_t step = elapsed;
        C4Quaternion rotation;

        // After a long frame it goes at once to where it was a quarter of a second ago, and its passengers with it.
        if (elapsed > LONGEST_STEP) {
            step = LONGEST_STEP;
            own.m_pathTime = state.m_transportTimeOffset + time - LONGEST_STEP;

            if (object.Fields().m_level && static_cast<int32_t>(way.m_stateChangeTime - own.m_pathTime) >= 0) {
                own.m_pathTime = way.m_stateChangeTime;
            }

            Interpolate(object, own.m_pathTime, own.m_position, rotation);
            state.m_place.SetRotation(rotation);
        }

        own.m_pathTime = state.m_transportTimeOffset + time;
        own.m_transportUpdateTime = SequenceTime(object, own.m_currentState, own.m_pathTime);
        C3Vector position;
        Interpolate(object, own.m_pathTime, position, rotation);
        C3Vector direction(0.0f, 0.0f, 0.0f);
        float distance = Platform::UpdateSpeed(object, step, position, &direction);

        if (!own.m_passengers.Head()) {
            own.m_position = position;
            state.m_place.SetRotation(rotation);
            C44Matrix& matrix = Platform::PlaceMatrix(object);

            if (mapObject) {
                World::ObjectUpdate(mapObject, matrix);
            }

            return;
        }

        if (fabs(distance) >= 0.00000095367432f) {
            // The floor of a model pushes those who stand on it. The one of a building holds them.
            if (mapObject && !World::ObjectIsWMO(mapObject)) {
                C44Matrix& matrix = Platform::PlaceMatrix(object);

                for (CPassenger* passenger = own.m_passengers.Head(); passenger; passenger = own.m_passengers.Next(passenger)) {
                    if (passenger->m_passengerFlags & CPassenger::PASSENGER_MOVEMENT) {
                        static_cast<CMovement_C*>(passenger)->PassengerMove(time, step, distance, direction, matrix);
                    }
                }
            }

            own.m_position = position;
        }

        state.m_place.SetRotation(rotation);
        Platform::PlaceMatrix(object);
        Platform::MovePassengers(object);
    }

    // How far it is on the way of its state, as `state` would have it.
    static float GetStateProgress(GameObject object, uint32_t time, int32_t state) {
        uint32_t sequenceTime = SequenceTime(object, state, time);
        int32_t current = object.Own<PlatformState>().m_currentState;
        uint32_t duration = GetStateDuration(object, current);

        if (current) {
            if (!sequenceTime) {
                sequenceTime = EndTime(object.Own<LiftWay>());
            }

            sequenceTime -= object.Fields().m_level;
        }

        float elapsed = state == current ? static_cast<float>(sequenceTime) : static_cast<float>(duration - sequenceTime);
        return elapsed / static_cast<float>(duration);
    }

    static void UpdateState(GameObject object, int32_t oldState, int32_t newState) {
        PlatformState& own = object.Own<PlatformState>();
        LiftWay& way = object.Own<LiftWay>();

        if (!object.Fields().m_level || !way.m_moveCount || own.m_currentState == newState) {
            return;
        }

        uint32_t time = object.State().m_transportTimeOffset + OsGetAsyncTimeMs();
        float progress = GetStateProgress(object, time, oldState);
        way.m_stateChangeTime = time;

        if (progress >= 0.95f) {
            own.m_currentState = newState;
            way.m_stateChangeSequenceTime = 0;
        } else {
            // It turns back on its way.
            float elapsed = progress * GetStateDuration(object, oldState);
            way.m_stateChangeSequenceTime = CMath::fint_(elapsed - 0.5f);
        }
    }
}

LiftWay::LiftWay() : m_lastSequence(ANIM_COUNT) {}

/** A ship goes along a taxi path from map to map. It is drawn while it is on the one of the character. */
namespace Ship {
    static void ShowEffects(GameObject object, uint32_t anim) {
        CObjectEffectManager* effects = object.Object()->m_effectManager;
        OBJECT_EFFECT_STATE entered;

        if (!effects) {
            return;
        }

        switch (anim) {
            case ANIM_GAMEOBJ_STAND:
                entered = OBJECT_EFFECT_STATE_TRANSPORT_STOPPED;
                break;
            case ANIM_SHIP_START:
                entered = OBJECT_EFFECT_STATE_TRANSPORT_ACCELERATING;
                break;
            case ANIM_SHIP_MOVING:
                entered = OBJECT_EFFECT_STATE_TRANSPORT_MOVING;
                break;
            case ANIM_SHIP_STOP:
                entered = OBJECT_EFFECT_STATE_TRANSPORT_DECELERATING;
                break;
            default:
                return;
        }

        effects->EnterState(entered, 1, 0);

        for (OBJECT_EFFECT_STATE state : { OBJECT_EFFECT_STATE_TRANSPORT_ACCELERATING, OBJECT_EFFECT_STATE_TRANSPORT_STOPPED, OBJECT_EFFECT_STATE_TRANSPORT_MOVING, OBJECT_EFFECT_STATE_TRANSPORT_DECELERATING }) {
            if (state != entered) {
                effects->ExitState(state, 1);
            }
        }
    }

    static bool CanStop(GameObject object) {
        return GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_ALLOW_STOPPING) != 0;
    }

    static uint32_t GetSequenceTime(GameObject object, uint32_t time) {
        return object.Own<ShipWay>().m_path.GetPathTime(time);
    }

    // The character sees another part of the world at once: it is loaded behind the loading screen.
    static void LoadAroundCamera(GameObject object, uint32_t leg) {
        Unit target = Unit::Find(CGWorldFrame::GetActiveCamera()->m_targetGUID);
        AsyncFileReadSetProgressCallback(LoadingScreenAsyncCallback, nullptr);
        World::SetLoadProgressCallback(LoadingScreenWorldCallback, nullptr);
        LoadingScreenEnableShipLeg(object.Entry(), leg);
        World::Preload(target->GetPosition(), 0);
        CGObject_C::UpdateAllWorldObjects();
        LoadingScreenDisable();
        AsyncFileReadSetProgressCallback(nullptr, nullptr);
        World::SetLoadProgressCallback(nullptr, nullptr);
    }

    static void UpdateMovement(GameObject object, uint32_t time, uint32_t elapsed) {
        PlatformState& own = object.Own<PlatformState>();
        ShipWay& way = object.Own<ShipWay>();
        GameObjectState& state = object.State();
        C3Vector position(0.0f, 0.0f, 0.0f);
        int32_t mapId = -1;
        bool first = own.m_currentState == -1;
        uint32_t pathTime = state.m_transportTimeOffset + time;
        uint32_t sequence;
        float facing;
        uint32_t leg;
        float roll;
        float pitch;
        way.m_path.GetPosition(pathTime, elapsed, &mapId, &sequence, &position, &facing, &leg, &roll, &pitch, 0);

        if (mapId != static_cast<int32_t>(ClntObjMgrGetMapID())) {
            Unit mover = Unit::Find(Units::s_activeMover);

            if (mover && mover->GetTransportGUID() == object.Guid().m_guid) {
                MovementSetTransportUpdateTime(own.m_transportUpdateTime);
            }

            return;
        }

        own.m_pathTime = pathTime;
        own.m_transportUpdateTime = way.m_path.GetPathTime(pathTime);
        Platform::UpdateSpeed(object, elapsed, position, nullptr);
        own.m_position = position;
        C44Matrix& matrix = state.m_matrix;
        matrix.Identity();
        matrix.d0 = position.x;
        matrix.d1 = position.y;
        matrix.d2 = position.z;
        matrix.RotateAroundZ(facing);
        matrix.RotateAroundY(pitch);
        matrix.RotateAroundX(roll);
        C4Quaternion rotation;
        rotation.x = 0.0f;
        rotation.y = 0.0f;
        rotation.z = 0.0f;
        rotation.w = 0.0f;
        rotation.FromRotationMatrix(matrix);
        state.m_place.SetRotation(rotation);

        if (CMapEntity* mapObject = state.m_mapObject) {
            World::ObjectUpdate(mapObject, matrix);

            if (!own.m_mapObjectReady && World::ObjectIsLoaded(mapObject)) {
                Platform::HandleSequences(object);
                own.m_mapObjectReady = true;
            }

            if (own.m_mapObjectReady && own.m_currentState != static_cast<int32_t>(sequence)) {
                World::ObjectSetSequence(mapObject, sequence, 0, 0);
                own.m_currentState = sequence;
                ShowEffects(object, sequence);
            }
        }

        bool cameraTargetCarried = Platform::MovePassengers(object);
        uint32_t previousLeg = way.m_currentLeg;

        if (previousLeg == leg) {
            return;
        }

        way.m_currentLeg = leg;

        if (cameraTargetCarried && !first) {
            LoadAroundCamera(object, previousLeg);
        }
    }

    static void StartWay(GameObject object) {
        const CGGameObjectData& fields = object.Fields();
        ShipPath& path = object.Own<ShipWay>().m_path;
        uint32_t time = OsGetAsyncTimeMs();

        if (CanStop(object)) {
            uint32_t pathTime = time + object.State().m_transportTimeOffset;
            path.SetTimeOffset(pathTime, fields.m_pathProgress * PROGRESS_SCALE);

            if (fields.m_dynamicFlags & CGGameObjectData::DYNFLAG_STOP_AT_CURRENT_LOCATION) {
                path.WaitAtCurrentLocation(pathTime);
            } else {
                path.WaitAtNextPausePoint(pathTime, fields.m_state == GAMEOBJECT_DISPLAY_STATE_CLOSED);
            }
        }

        UpdateMovement(object, time, 0);
    }

    static void Born(GameObject object) {
        Platform::Born(object);
        object.Own<PlatformState>().m_way.emplace<ShipWay>();
    }

    static void PostInitWithStats(GameObject object) {
        Platform::StartMoving(object);
        ShipPath& path = object.Own<ShipWay>().m_path;
        TransportPhysicsRec* physics = g_transportPhysicsDB.GetRecord(GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_TRANSPORTPHYSICS));
        int32_t acceleration = GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_ACCELRATE);
        int32_t speed = GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_MOVESPEED);
        path.Init(GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_TAXIPATHID), static_cast<float>(speed), static_cast<float>(acceleration), physics);
        path.SetTotalPathTime(object.Fields().m_level);
        StartWay(object);

        if (CMapEntity* mapObject = Platform::MapObjectOf(object)) {
            World::ObjectUpdate(mapObject, object.Object()->GetMatrix());
        }
    }

    static void PostReenable(GameObject object) {
        Platform::StartMoving(object);
        StartWay(object);
    }

    static void UpdateState(GameObject object, int32_t oldState, int32_t newState) {
        if (!CanStop(object)) {
            return;
        }

        ShipPath& path = object.Own<ShipWay>().m_path;
        uint32_t pathTime = object.Own<PlatformState>().m_pathTime;
        bool closed = newState == GAMEOBJECT_DISPLAY_STATE_CLOSED;

        // The same state again: it leaves the place where it waits, then takes the order.
        if (oldState == newState) {
            path.WaitAtNextPausePoint(pathTime, !closed);
        }

        path.WaitAtNextPausePoint(pathTime, closed);
    }
}

/** A trap door has no way: it opens under those who stand on it. */
namespace TrapDoor {
    static void UpdateState(GameObject object, int32_t oldState, int32_t newState) {
        CMapEntity* mapObject = Platform::MapObjectOf(object);
        PlatformState& own = object.Own<PlatformState>();

        if (!mapObject) {
            return;
        }

        if (newState) {
            World::ObjectSetSequence(mapObject, ANIM_GAMEOBJ_CLOSE, 0, 0);
            object.State().m_solid = true;
            World::ObjectEnableCollision(mapObject, 1);
            return;
        }

        CGCamera* camera = CGWorldFrame::GetActiveCamera();
        CPassenger* next;

        for (CPassenger* passenger = own.m_passengers.Head(); passenger; passenger = next) {
            next = own.m_passengers.Next(passenger);

            if (camera->m_targetGUID == *passenger->m_ownerGuid) {
                camera->MakeRelativeTo(WOWGUID());
            }

            if (*passenger->m_ownerGuid == Units::s_activeMover) {
                CMovement_C* movement = static_cast<CMovement_C*>(passenger);
                movement->OnFallLocal(OsGetAsyncTimeMs());
                movement->ForceSetTransport(WOWGUID(), 255, 0);
            }
        }

        World::ObjectSetSequence(mapObject, ANIM_GAMEOBJ_OPEN, 0, 0);
        object.State().m_solid = false;
        World::ObjectEnableCollision(mapObject, 0);
    }

    static void PostInitWithStats(GameObject object) {
        Platform::StartMoving(object);
        CMapEntity* mapObject = Platform::MapObjectOf(object);

        if (!mapObject) {
            return;
        }

        C44Matrix& matrix = Platform::PlaceMatrix(object);
        Platform::HandleSequences(object);
        World::ObjectUpdate(mapObject, matrix);

        if (object.Fields().m_state != GAMEOBJECT_DISPLAY_STATE_CLOSED) {
            UpdateState(object, GAMEOBJECT_DISPLAY_STATE_CLOSED, GAMEOBJECT_DISPLAY_STATE_OPEN);
        }
    }

    static void PostReenable(GameObject object) {
        Platform::StartMoving(object);

        if (Platform::MapObjectOf(object)) {
            Platform::HandleSequences(object);
        }
    }

    static void UpdateMovement(GameObject object, uint32_t time, uint32_t elapsed) {
        PlatformState& own = object.Own<PlatformState>();
        CMapEntity* mapObject = Platform::MapObjectOf(object);

        if (!mapObject) {
            return;
        }

        if (!own.m_mapObjectReady && World::ObjectIsLoaded(mapObject)) {
            own.m_mapObjectReady = true;
            Platform::MovePassengers(object);
            return;
        }

        World::ObjectUpdate(mapObject, object.Object()->GetMatrix());
    }
}

constinit const GameObjectType g_liftType = [] {
    GameObjectType type = Platform::Table();
    type.m_born = &Lift::Born;
    type.m_postInitWithStats = &Lift::PostInitWithStats;
    type.m_reenable = &Lift::Reenable;
    type.m_postReenable = &Lift::PostReenable;
    type.m_updateState = &Lift::UpdateState;
    type.m_updateMovement = &Lift::UpdateMovement;
    type.m_getSequenceTime = &Lift::GetSequenceTime;
    return type;
}();

constinit const GameObjectType g_shipType = [] {
    GameObjectType type = Platform::Table();
    type.m_born = &Ship::Born;
    type.m_postInitWithStats = &Ship::PostInitWithStats;
    type.m_postReenable = &Ship::PostReenable;
    type.m_updateState = &Ship::UpdateState;
    type.m_updateMovement = &Ship::UpdateMovement;
    type.m_getSequenceTime = &Ship::GetSequenceTime;
    return type;
}();

constinit const GameObjectType g_trapDoorType = [] {
    GameObjectType type = Platform::Table();
    type.m_postInitWithStats = &TrapDoor::PostInitWithStats;
    type.m_postReenable = &TrapDoor::PostReenable;
    type.m_updateState = &TrapDoor::UpdateState;
    type.m_updateMovement = &TrapDoor::UpdateMovement;
    return type;
}();
