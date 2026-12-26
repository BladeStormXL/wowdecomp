#include "game/entities/game-objects/GameObjects.h"
#include "engine/base/CDataStore.h"
#include "engine/base/Status.h"
#include "engine/console/ConsoleVar.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/CImVector.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/data/ModelData.h"
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/GameObjectStats.h"
#include "game/data/cache/GameObjectStats_C.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/GameObjectDisplayInfoRec.h"
#include "game/data/records/SpellEffectCameraShakesRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/ecs/Ecs.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/ObjectEffect.h"
#include "game/entities/game-objects/GameObjectTypes.h"
#include "game/entities/items/Items.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Types.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerLoot.h"
#include "game/entities/players/PlayerQuests.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/UnitTracking.h"
#include <cstdint>
#include <windows.h>
#include "engine/base/Types.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "game/data/cache/CreatureStats.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitState.h"
#include "game/network/Types.h"
#include "game/sound/SoundInterface2.h"
#include "game/network/client-services/ClientServices.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/input/Cursor.h"
#include "game/ui/input/Types.h"
#include "game/ui/inventory/ItemTextFrame.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/ui/world-overlay/WorldText.h"
#include "game/world/World.h"
#include "game/world/camera/Camera.h"
#include "game/world/map/CMap.h"
#include "game/world/map/MapEntity.h"
#include "game/world/queries/CWorldMath.h"
#include <array>

GameObject GameObject::Find(WOWGUID guid) {
    return GameObject::From(ClntObjMgrObjectPtr(guid, TYPE_GAMEOBJECT, __FILE__, __LINE__));
}

GameObject GameObject::From(CGObject_C* object) {
    return object && object->m_behaviour == &GameObjects::g_behaviour ? GameObject(object) : GameObject();
}

// The game object behind what the table of its kind is asked with.
static GameObject Of(const CGObject_C& object) {
    return GameObject::From(const_cast<CGObject_C*>(&object));
}

static Player ActivePlayer() {
    return ClntObjMgrGetActivePlayerObj();
}

// ---- What its template says

const char* GameObjects::GetName(GameObject object) {
    const GameObjectStats* stats = object.State().m_stats;

    return stats ? stats->m_name[0] : "";
}

const char* GameObjects::GetOpenText(GameObject object) {
    const GameObjectStats* stats = object.State().m_stats;

    return stats ? stats->m_castBarCaption : nullptr;
}

const char* GameObjects::GetCloseText(GameObject object) {
    const GameObjectStats* stats = object.State().m_stats;

    return stats ? stats->m_closeText : nullptr;
}

const GameObjectStats* GameObjects::GetTemplate(GameObject object) {
    return object.State().m_stats;
}

uint32_t GameObjects::GetProperty(GameObject object, int32_t property) {
    const GameObjectStats* stats = object.State().m_stats;

    if (!stats) {
        return 0;
    }

    uint32_t index = CGameObjectDef::GetPropNum(object.Fields().m_typeID, property);

    return index < GameObjectStats::NUM_PROP_VALUES ? stats->m_propValue[index] : 0;
}

int32_t GameObjects::GetPageTextID(GameObject object) {
    return GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_TEXTID);
}

int32_t GameObjects::GetPageTextLanguage(GameObject object) {
    return GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_TEXTLANGUAGE);
}

int32_t GameObjects::GetPageTextMaterial(GameObject object) {
    return GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_TEXTMATERIAL);
}

LockRec* GameObjects::GetLockRec(GameObject object) {
    uint32_t lockId = GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_LOCK);

    return lockId ? g_lockDB.GetRecord(lockId) : nullptr;
}

bool GameObjects::IsUsableInCombat(GameObject object) {
    return !GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_NOTINCOMBAT);
}

bool GameObjects::IsUsableMounted(GameObject object) {
    int8_t type = object.Fields().m_typeID;

    if (type == TYPE_MAILBOX) {
        return true;
    }

    if (type == TYPE_BARBER_CHAIR) {
        return false;
    }

    return GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_ALLOWMOUNTED) != 0;
}

bool GameObjects::IsUsableWhileImmune(GameObject object) {
    if (object.Fields().m_typeID == TYPE_CHEST) {
        return false;
    }

    return !GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_NODAMAGEIMMUNE);
}

bool GameObjects::IsCreatorOnlyUse(GameObject object) {
    return GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_ONLYCREATORUSE) != 0;
}

static const char* GetDisplayModelName(GameObject object) {
    int32_t displayId = object.Fields().m_displayID;
    STORM_ASSERT(displayId);
    GameObjectDisplayInfoRec* rec = g_gameObjectDisplayInfoDB.GetRecord(displayId);

    if (rec) {
        return rec->m_modelName;
    }

    SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "Game object id %d is missing its display record %d", object.Entry(), displayId);
    return nullptr;
}

// ---- What hangs on it

static void RemoveLootEffect(GameObject object) {
    CM2Model*& lootEffect = object.State().m_lootEffect;

    if (!lootEffect) {
        return;
    }

    if (lootEffect->m_attachParent) {
        lootEffect->DetachFromParent();
    }

    lootEffect->Release();
    lootEffect = nullptr;
}

static void ShowLootEffect(GameObject object) {
    CM2Model*& lootEffect = object.State().m_lootEffect;
    CM2Model* model = object.Object()->m_worldModel;

    if (lootEffect || !model || !model->IsLoaded(0, 0)) {
        return;
    }

    const SpellVisualEffectNameRec* effect = GetSpecialSpellVisualEffectNameRec(SPECIALEFFECT_LOOTART);
    STORM_ASSERT(effect);
    lootEffect = model->m_scene->CreateModel(effect->m_fileName, 0);

    if (!lootEffect) {
        return;
    }

    lootEffect->AttachToParent(model, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, nullptr, 1);
    C44Matrix matrix;
    matrix.Scale(fclamp(object.Object()->GetScale() * object.Object()->m_height * 1.15f, 1.0f, 5.0f));
    lootEffect->SetWorldTransform(matrix);
}

static void RemoveName(GameObject object) {
    CGObject_C* self = object.Object();

    if (self->m_nameDesc) {
        PlayerNameDelete(self->m_nameDesc);
    }

    self->m_nameDesc = nullptr;
}

void GameObjects::CheckForPassiveHighlight(GameObject object) {
    Player player;

    if ((object.Fields().m_dynamicFlags & CGGameObjectData::DYNFLAG_PASSIVE_HIGHLIGHT) || ((player = ActivePlayer()) != nullptr && Players::CanTrackObject(player, object))) {
        object.Object()->m_modelFlags |= OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_PASSIVE_HIGHLIGHT;
        ShowLootEffect(object);
    } else {
        object.Object()->m_modelFlags &= ~OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_PASSIVE_HIGHLIGHT;
        RemoveLootEffect(object);
    }
}

// Puts the textures and the models of a record on a model, or takes them all off.
static void ApplyArtKit(CM2Model* model, int32_t artKit) {
    GameObjectArtKitRec* rec = g_gameObjectArtKitDB.GetRecord(artKit);

    for (uint32_t i = 0; i < 4; i++) {
        model->DetachAllChildrenById(i);
    }

    if (!rec) {
        return;
    }

    CStatus status;
    CGxTexFlags flags(GxTex_LinearMipNearest, 1, 1, 0, 0, 0, 1, 0, 0, 0);

    for (uint32_t i = 0; i < NUM_GAME_OBJECT_ART_KIT_TEXTURES; i++) {
        if (*rec->m_textureVariation[i]) {
            HTEXTURE texture = TextureCreate(rec->m_textureVariation[i], flags, &status, 0);

            if (texture) {
                model->ReplaceTexture(i + M2TEX_MONSTER_1, texture);
                TextureClose(texture);
            }
        }
    }

    for (uint32_t i = 0; i < NUM_GAME_OBJECT_ART_KIT_MODELS; i++) {
        if (*rec->m_attachModel[i]) {
            CM2Model* child = model->m_scene->CreateModel(rec->m_attachModel[i], 0);

            if (child) {
                child->AttachToParent(model, i, nullptr, 0);
                child->Release();
            }
        }
    }
}

void UpdateEffectAnimState(GameObject object, uint32_t anim) {
    CObjectEffectManager* effects = object.Object()->m_effectManager;

    if (!effects) {
        return;
    }

    OBJECT_EFFECT_STATE state = FindObjectEffectStateFromAnimID(anim, 0);

    if (!state || state == object.State().m_effectAnimState) {
        return;
    }

    effects->ExitState(object.State().m_effectAnimState, 1);
    effects->EnterState(state, 1, 0);

    if (state == OBJECT_EFFECT_STATE_ANIM_DEATH || state == OBJECT_EFFECT_STATE_ANIM_DEAD) {
        static constexpr OBJECT_EFFECT_STATE s_movementStates[] = {
            OBJECT_EFFECT_STATE_MOVEMENT_MOVING,
            OBJECT_EFFECT_STATE_MOVEMENT_NOT_MOVING,
            OBJECT_EFFECT_STATE_MOVEMENT_ASCENDING,
            OBJECT_EFFECT_STATE_MOVEMENT_DESCENDING,
            OBJECT_EFFECT_STATE_MOVEMENT_TURNING,
            OBJECT_EFFECT_STATE_MOVEMENT_NOT_TURNING,
            OBJECT_EFFECT_STATE_MOVEMENT_RUNNING,
            OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD,
            OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD,
            OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT,
            OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT,
            OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_SIDEWAYS,
            OBJECT_EFFECT_STATE_MOVEMENT_WALKING,
            OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD,
            OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD,
            OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT,
            OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT,
            OBJECT_EFFECT_STATE_MOVEMENT_WALKING_SIDEWAYS,
            OBJECT_EFFECT_STATE_MOVEMENT_FLYING,
            OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD,
            OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD,
            OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT,
            OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT,
            OBJECT_EFFECT_STATE_MOVEMENT_FLYING_SIDEWAYS,
        };

        for (OBJECT_EFFECT_STATE movement : s_movementStates) {
            effects->ExitState(movement, 1);
        }
    }

    object.State().m_effectAnimState = state;
}

// ---- What the server says of it

static void OnTemplateKnown(GameObject object, const GameObjectStats_C* stats) {
    object.State().m_stats = stats;
    object.Type().m_postInitWithStats(object);
    GameObjectDisplayInfoRec* display = g_gameObjectDisplayInfoDB.GetRecord(object.State().m_stats->m_displayID);

    if (display && display->m_objectEffectPackageID) {
        void* memory = SMemAlloc(sizeof(CObjectEffectManager), __FILE__, __LINE__, 0);
        object.Object()->m_effectManager = memory ? new (memory) CObjectEffectManager() : nullptr;
        object.Object()->m_effectManager->Init(display->m_objectEffectPackageID, object.Object());
    }

    GameObjects::CheckForPassiveHighlight(object);
}

static void TemplateCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    GameObject object = GameObject::Find(guid);
    STORM_ASSERT(object);
    GameObjectStats_C* stats = g_gameObjectDBCache.GetRecord(id, WOWGUID(), nullptr, nullptr, false);

    if (object && stats) {
        OnTemplateKnown(object, stats);
    }
}

// The object is what the callback is known by, to take it back: it is never followed.
static void AskForTemplate(GameObject object) {
    WOWGUID guid = object.Guid();

    if (GameObjectStats_C* stats = g_gameObjectDBCache.GetRecord(object.Entry(), guid, &TemplateCallback, object.Object(), false)) {
        OnTemplateKnown(object, stats);
    }
}

static void ForgetTemplateCallback(GameObject object) {
    g_gameObjectDBCache.CancelCallback(object.Entry(), &TemplateCallback, object.Object());
}

int32_t GameObjects::GetDisplayState(GameObject object) {
    return object.State().m_displayState;
}

void GameObjects::SetDisplayState(GameObject object, int32_t state) {
    int32_t oldState = object.State().m_displayState;

    // The state of a ship says where it stops: it counts even when it is said again.
    if (state != oldState || object.Fields().m_typeID == TYPE_MO_TRANSPORT) {
        object.State().m_displayState = state;
        object.Type().m_updateState(object, oldState, state);
    }
}

static int32_t OnStateChanged(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    GameObject object = GameObject::Find(guid);
    STORM_ASSERT(object);
    GameObjects::SetDisplayState(object, object.Fields().m_state);
    return 1;
}

static int32_t OnFlagsChanged(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    GameObject object = GameObject::Find(guid);
    STORM_ASSERT(object);
    object.Type().m_onUpdateFlags(object, *static_cast<const uint32_t*>(oldValue) ^ object.Fields().m_flags);
    return 1;
}

static int32_t OnDynamicFlagsChanged(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    GameObject object = GameObject::Find(guid);
    STORM_ASSERT(object);

    if ((static_cast<uint8_t>(object.Fields().m_dynamicFlags) ^ *static_cast<const uint8_t*>(oldValue)) & CGGameObjectData::DYNFLAG_PASSIVE_HIGHLIGHT) {
        GameObjects::CheckForPassiveHighlight(object);
    }

    return 1;
}

static int32_t OnAnimProgressChanged(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    GameObject object = GameObject::Find(guid);
    STORM_ASSERT(object);
    object.Type().m_onUpdateAnimProgress(object);
    return 1;
}

static int32_t OnArtKitChanged(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    GameObject object = GameObject::Find(guid);
    STORM_ASSERT(object);

    if (object.Object()->IsObjectModelLoaded()) {
        ApplyArtKit(object.Object()->m_worldModel, object.Fields().m_artKit);
    }

    return 1;
}

static int32_t Packet_SMSG_GAMEOBJECT_PAGETEXT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);

    if (GameObject object = GameObject::Find(guid)) {
        CGItemText::SetItem(object.Guid(), 0);
    }

    return 1;
}

static int32_t Packet_SMSG_GAMEOBJECT_DESPAWN_ANIM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);

    if (GameObject object = GameObject::Find(guid)) {
        PlayAnimOrWait(object, ANIMSTATE_DESPAWN);
    }

    return 1;
}

static int32_t Packet_SMSG_GAMEOBJECT_CUSTOM_ANIM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    uint32_t anim;
    msg->Get(guid.m_guid);
    msg->Get(anim);
    GameObject object = GameObject::Find(guid);

    if (object && anim < 4) {
        GameObjects::PlayCustomAnim(object, anim);
    }

    return 1;
}

void GameObjects::Initialize() {
    ClientServices::SetMessageHandler(SMSG_PAGE_TEXT, Packet_SMSG_GAMEOBJECT_PAGETEXT, nullptr);
    ClientServices::SetMessageHandler(SMSG_GAME_OBJECT_CUSTOM_ANIM, Packet_SMSG_GAMEOBJECT_CUSTOM_ANIM, nullptr);
    ClientServices::SetMessageHandler(SMSG_GAMEOBJECT_DESPAWN_ANIM, Packet_SMSG_GAMEOBJECT_DESPAWN_ANIM, nullptr);
    ClntObjMgrSetTypeMirrorHandler(ID_GAMEOBJECT, offsetof(CGGameObjectData, m_state), sizeof(int8_t), OnStateChanged, nullptr, HANDLER_PRIORITY_NORMAL, 1);
    ClntObjMgrSetTypeMirrorHandler(ID_GAMEOBJECT, offsetof(CGGameObjectData, m_flags), sizeof(uint32_t), OnFlagsChanged, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_GAMEOBJECT, offsetof(CGGameObjectData, m_artKit), sizeof(int8_t), OnArtKitChanged, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_GAMEOBJECT, offsetof(CGGameObjectData, m_pathProgress), sizeof(uint16_t), OnAnimProgressChanged, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_GAMEOBJECT, offsetof(CGGameObjectData, m_dynamicFlags), sizeof(uint16_t), OnDynamicFlagsChanged, nullptr, HANDLER_PRIORITY_NORMAL, 0);
}

void GameObjects::Shutdown() {
    ClientServices::ClearMessageHandler(SMSG_PAGE_TEXT);
    ClientServices::ClearMessageHandler(SMSG_GAME_OBJECT_CUSTOM_ANIM);
    ClientServices::ClearMessageHandler(SMSG_GAMEOBJECT_DESPAWN_ANIM);
    ClntObjMgrUnsetTypeMirrorHandler(ID_GAMEOBJECT, offsetof(CGGameObjectData, m_state), OnStateChanged, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_GAMEOBJECT, offsetof(CGGameObjectData, m_flags), OnFlagsChanged, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_GAMEOBJECT, offsetof(CGGameObjectData, m_artKit), OnArtKitChanged, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_GAMEOBJECT, offsetof(CGGameObjectData, m_pathProgress), OnAnimProgressChanged, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_GAMEOBJECT, offsetof(CGGameObjectData, m_dynamicFlags), OnDynamicFlagsChanged, nullptr);
}

// ---- Its life

void GameObjects::Born(CGObject_C* self, uint32_t time, const CClientObjCreate& create) {
    const auto& status = create.move.status;
    const CGGameObjectData& fields = static_cast<GameObjectFields*>(self->m_obj)->m_gameObject;
    GameObjectState* state = new GameObjectState(status.transportGuid, status.transportPosition, self->m_obj->m_guid, GetGameObjectType(fields.m_typeID));
    state->m_displayState = fields.m_state;
    state->m_place.SetRotation(C4QuaternionCompressed{ static_cast<int64_t>(create.packedRotation) });

    if (create.updateFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_TRANSPORT) {
        state->m_transportTimeOffset = create.transportTime - time;
    }

    AttachObjectBox(*self, Ecs::BOX_GAME_OBJECT, state);
    self->m_state = state;
    self->m_place = &state->m_place;
    self->m_behaviour = &g_behaviour;
    ClntObjMgrHideObject(self->m_obj->m_guid);

    if (state->m_type == &g_unknownObjectType) {
        SysMsgPrintf(SYSMSG_FATAL, SYSMSG_FILTER_WORLD, "BADBASEGAMEOBJECT|%d", fields.m_typeID);
    }

    state->m_type->m_born(GameObject::From(self));
}

void GameObjects::Dying(GameObject object) {
    CGObject_C* self = object.Object();
    GameObjectState* state = &object.State();

    if (!state->m_stats) {
        ForgetTemplateCallback(object);
    }

    self->m_modelFlags &= ~OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_PASSIVE_HIGHLIGHT;
    RemoveLootEffect(object);
    RemoveName(object);
    state->m_type->m_dying(object);
    // Whoever is still on it is on nothing.
    state->m_own.emplace<std::monostate>();
    state->m_place.m_link.Unlink();

    // From here on the object is a game object for nobody, and it is nowhere.
    self->m_behaviour = &g_commonBehaviour;
    self->m_state = nullptr;
    self->m_place = nullptr;

    // The entity frees the box once the destructor of the object is done. An object without entity has none: it goes now.
    if (!self->m_entity) {
        delete state;
    }
}

static void AnimEventCallback(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param) {
    if (GameObject object = GameObject::Find(WOWGUID{ param })) {
        object.Type().m_handleAnimEvent(object, eventId, data, *position);
    }
}

static void SequenceCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    GameObject object = GameObject::Find(WOWGUID{ param });

    if (!object) {
        return;
    }

    if (interrupted) {
        object.Type().m_handleAnimInterrupted(object);
    } else {
        object.Type().m_handleAnimFinished(object);
    }
}

static CAaBox CollisionBounds(CM2Model* model) {
    if (!(model->m_shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED)) {
        model->WaitForLoad(nullptr);
    }

    return model->m_shared->Model().collisionBounds;
}

static void UpdateSolid(GameObject object) {
    GameObjectState& state = object.State();

    if (object.Type().m_canBeSolid(object)) {
        state.m_solid = !state.m_worldBounds.IsEmpty();
    }
}

void GameObjects::PostInit(GameObject object, uint32_t time, const CClientObjCreate& create, bool reenable) {
    CGObject_C* self = object.Object();
    GameObjectState& state = object.State();
    state.m_place.PostInit(create.move.status.position);
    self->PostInit(time, create, reenable);

    if (CM2Model* model = self->m_worldModel) {
        ClntObjMgrShowObject(object.Guid());
        model->SetEventCallback(&AnimEventCallback, object.Guid().m_guid);
        model->SetSequenceCallback(&SequenceCallback, object.Guid().m_guid);

        if (model->IsLoaded(0, 0)) {
            CAaBox bounds = CollisionBounds(model);
            CWorldMath::TransformAABox(state.m_matrix, bounds, state.m_worldBounds);
            UpdateSolid(object);
        }
    }

    object.Type().m_postInit(object, reenable);
    AskForTemplate(object);
}

static void Disable(CGObject_C& self) {
    ObjectBase::Disable(self);
    GameObject object = Of(self);

    if (object.State().m_stats) {
        object.Type().m_disable(object);
    } else {
        ForgetTemplateCallback(object);
    }

    object.State().m_place.m_link.Unlink();
    RemoveLootEffect(object);
    RemoveName(object);
}

static void Reenable(CGObject_C& self) {
    ObjectBase::Reenable(self);
    GameObject object = Of(self);

    if (object.State().m_stats) {
        object.Type().m_reenable(object);
    } else {
        ClntObjMgrHideObject(object.Guid());
    }

    if (object.Fields().m_typeID == TYPE_DESTRUCTIBLE_BUILDING) {
        RemoveName(object);
        self.m_nameDesc = ObjectNameCreate(object.Guid());
    }
}

static void PostReenable(CGObject_C& self) {
    GameObject object = Of(self);
    object.State().m_place.Reenable();
    ObjectBase::PostReenable(self);

    if (object.State().m_stats) {
        object.Type().m_postReenable(object);
        GameObjects::CheckForPassiveHighlight(object);
        return;
    }

    AskForTemplate(object);
}

// ---- Where it is

static C3Vector GetPosition(const CGObject_C& self) {
    GameObject object = Of(self);
    return object.Type().m_getPosition(object);
}

static C3Vector GetRawPosition(const CGObject_C& self) {
    GameObject object = Of(self);
    return object.Type().m_getRawPosition(object);
}

static float GetFacing(const CGObject_C& self) {
    return self.m_place->GetFacing(self.m_place->GetRawFacingFromRotation());
}

static float GetRawFacing(const CGObject_C& self) {
    return self.m_place->GetRawFacingFromRotation();
}

static C4Quaternion GetRotation(const CGObject_C& self) {
    return self.m_place->GetRotation();
}

static C44Matrix GetMatrix(const CGObject_C& self) {
    return Of(self).State().m_matrix;
}

static float GetSpeed(const CGObject_C& self) {
    GameObject object = Of(self);
    return object.Type().m_getSpeed(object);
}

static void UpdateWorldObject(CGObject_C& self, int32_t skipEntityUpdate) {
    GameObjectState& state = Of(self).State();
    state.m_matrix.Identity();
    state.m_matrix.Translate(self.GetPosition());
    state.m_matrix.Rotate(self.GetRotation());
    state.m_matrix.Scale(self.GetScale());
    CAaBox box(C3Vector(0.0f, 0.0f, 0.0f), C3Vector(0.0f, 0.0f, 0.0f));
    CAaSphere sphere;
    sphere.c = C3Vector(0.0f, 0.0f, 0.0f);
    sphere.r = 0.0f;
    C3Vector center(0.0f, 0.0f, 0.0f);

    if (CM2Model* model = self.m_worldModel) {
        if (model->IsLoaded(0, 0)) {
            CAaBox bounds = CollisionBounds(model);
            CWorldMath::TransformAABox(state.m_matrix, bounds, state.m_worldBounds);
            box = model->GetBoundingBox();
            sphere = model->GetBoundingSphere();
            center = C3Vector((bounds.t.x + bounds.b.x) * 0.5f, (bounds.t.y + bounds.b.y) * 0.5f, 0.5f * (bounds.t.z + bounds.b.z));
        }

        model->SetWorldTransform(state.m_matrix);
    }

    if (self.m_worldObject) {
        CMap::ObjectUpdate(self.m_worldObject, state.m_matrix, box, sphere, center, skipEntityUpdate, 0xFFFFFFFF);
    }
}

CAaBox GameObjects::GetWorldBounds(GameObject object) {
    return object.State().m_worldBounds;
}

// ---- What carries passengers

static bool IsTransport(const CGObject_C& self) {
    return (Of(self).Fields().m_flags & CGGameObjectData::FLAG_TRANSPORT) != 0;
}

static BOOL IsPointInside(const CGObject_C& self, const C3Vector& point) {
    GameObject object = Of(self);
    return object.Type().m_isPointInside(object, point);
}

static int32_t AddPassenger(CGObject_C& self, CPassenger* passenger, int32_t reason) {
    GameObject object = Of(self);
    object.Type().m_addPassenger(object, passenger, reason);
    return 1;
}

void GameObjects::UpdateMovement(GameObject object, uint32_t time, uint32_t elapsed) {
    object.Type().m_updateMovement(object, time, elapsed);
}

uint32_t GameObjects::GetSequenceTime(GameObject object, uint32_t time) {
    return object.Type().m_getSequenceTime(object, time);
}

uint32_t GameObjects::GetTransportUpdateTime(GameObject object) {
    const PlatformState* platform = std::get_if<PlatformState>(&object.State().m_own);
    return platform ? platform->m_transportUpdateTime : 0;
}

uint32_t GameObjects::GetTransportTimeOffset(GameObject object) {
    return object.State().m_transportTimeOffset;
}

void GameObjects::SetTransportTimeOffset(GameObject object, uint32_t offset) {
    object.State().m_transportTimeOffset = offset;
}

CMapBaseObj* GameObjects::GetMapObject(GameObject object) {
    return object.State().m_mapObject;
}

ShipPath* GameObjects::GetShipPath(GameObject object) {
    PlatformState* platform = std::get_if<PlatformState>(&object.State().m_own);
    ShipWay* way = platform ? std::get_if<ShipWay>(&platform->m_way) : nullptr;
    return way ? &way->m_path : nullptr;
}

// ---- Its model

static int32_t GetModelFileName(const CGObject_C& self, const char** name) {
    GameObject object = Of(self);

    switch (object.Fields().m_typeID) {
        case TYPE_TRANSPORT:
        case TYPE_MAP_OBJECT:
        case TYPE_MO_TRANSPORT:
        case TYPE_DESTRUCTIBLE_BUILDING:
        case TYPE_TRAPDOOR:
            return 0;

        default:
            *name = GetDisplayModelName(object);
            return *name != nullptr;
    }
}

static void ModelLoaded(CGObject_C& self, CM2Model* model) {
    STORM_ASSERT(model == self.GetModel());
    GameObject object = Of(self);
    CAaBox box = model->GetBoundingBox();
    self.m_height = box.t.z - box.b.z;

    if ((self.m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_INITED) && !(self.m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLED)) {
        self.UpdateWorldObject(0);
    }

    UpdateSolid(object);
    ApplyArtKit(model, object.Fields().m_artKit);
    object.Type().m_modelLoaded(object);
    self.UpdateInteractIconAttach();

    if (self.m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_PASSIVE_HIGHLIGHT) {
        ShowLootEffect(object);
    }

    if (object.State().m_pendingAnim != ANIMSTATE_NONE) {
        PlayAnimOrWait(object, object.State().m_pendingAnim);
    }

    model->m_runtimeFlags |= M2_FLAGS::M2_FORCE_PROJECTED_TEXTURES;
}

CMapEntity* CreateMapObject(GameObject object, uint64_t guid) {
    const char* name = GetDisplayModelName(object);

    if (!name) {
        return nullptr;
    }

    const CPassenger& place = object.State().m_place;
    C3Vector position = place.GetPosition(place.m_position);
    CMapBaseObj* mapObject = CWorld::ObjectCreate(name, position, object.Object()->GetFacing(), 0, 0, guid, 0, nullptr, nullptr, 0);

    if (!mapObject) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "Game object (%d): failed to load: \"%s\"", object.Entry(), name);
    }

    return static_cast<CMapEntity*>(mapObject);
}

void PlayAnimOrWait(GameObject object, int32_t anim) {
    if (object.Object()->IsObjectModelLoaded()) {
        object.Type().m_playAnim(object, anim);
        object.State().m_pendingAnim = ANIMSTATE_NONE;
    } else {
        object.State().m_pendingAnim = anim;
    }
}

void GameObjects::PlayCustomAnim(GameObject object, uint32_t anim) {
    PlayAnimOrWait(object, anim + ANIMSTATE_CUSTOM0);
}

static int32_t Animate(CGObject_C& self, float elapsed) {
    GameObject object = Of(self);
    return object.Type().m_animate(object, elapsed) != 0;
}

void GameObjects::UpdateDisplay(GameObject object, uint32_t now) {
    object.Type().m_updateDisplay(object, now);

    if (object.Object()->m_worldObject) {
        World::TickObject(object.Object()->m_worldObject);
    }
}

static BOOL ShouldFadeIn(const CGObject_C& self) {
    GameObject object = Of(self);
    return object.Type().m_shouldFadeIn(object);
}

static float GetBaseAlpha(const CGObject_C& self) {
    GameObject object = Of(self);
    return object.Type().m_getBaseAlpha(object);
}

// ---- The sounds of its animations

static void PlayDisplaySound(uint32_t displayId, int32_t index, const C3Vector& position, SI2SoundHandle* sound) {
    if (index == -1) {
        return;
    }

    GameObjectDisplayInfoRec* displayInfo = g_gameObjectDisplayInfoDB.GetRecord(displayId);

    if (!displayInfo) {
        return;
    }

    int32_t soundKitId = displayInfo->m_Sound[index];
    SE2SoundKitProperties properties;

    if (!SI2::IsSoundKitLooping(soundKitId)) {
        properties.ResetToDefaults();
        properties.m_maxAudibleBehavior = SE2_MAX_AUDIBLE_MUTE;
        SI2::PlaySoundKit(soundKitId, &position, nullptr, &properties, 0, nullptr, 1, 0);
        return;
    }

    if (!sound || SI2::IsPlaying(sound) || SI2::IsTooCloseToExistingSoundKit(soundKitId, &position)) {
        return;
    }

    properties.ResetToDefaults();
    properties.m_loopMode = SE2_LOOP_MODE_LOOPING;
    properties.m_streaming = true;
    properties.m_software = 1;
    properties.m_maxAudibleBehavior = SE2_MAX_AUDIBLE_MUTE;
    SI2::PlaySoundKit(soundKitId, &position, sound, &properties, 0, nullptr, 1, 0);
}

void ProcessAnimEvent(uint32_t eventId, uint32_t displayId, uint32_t data, const C3Vector& position, SI2SoundHandle* sound) {
    switch (eventId) {
        case M2_EVENT_ID::GameObjectSound_GO0:
            PlayDisplaySound(displayId, 0, position, sound);
            break;

        case M2_EVENT_ID::GameObjectSound_GO1:
            PlayDisplaySound(displayId, 1, position, sound);
            break;

        case M2_EVENT_ID::GameObjectSound_GO2:
            PlayDisplaySound(displayId, 2, position, sound);
            break;

        case M2_EVENT_ID::GameObjectSound_GO3:
            PlayDisplaySound(displayId, 3, position, sound);
            break;

        case M2_EVENT_ID::GameObjectSound_GO4:
            PlayDisplaySound(displayId, 4, position, sound);
            break;

        case M2_EVENT_ID::GameObjectSound_GO5:
            PlayDisplaySound(displayId, 5, position, sound);
            break;

        case M2_EVENT_ID::GameObjectCustomSound_GC0:
            PlayDisplaySound(displayId, 6, position, sound);
            break;

        case M2_EVENT_ID::GameObjectCustomSound_GC1:
            PlayDisplaySound(displayId, 7, position, sound);
            break;

        case M2_EVENT_ID::GameObjectCustomSound_GC2:
            PlayDisplaySound(displayId, 8, position, sound);
            break;

        case M2_EVENT_ID::GameObjectCustomSound_GC3:
            PlayDisplaySound(displayId, 9, position, sound);
            break;

        case M2_EVENT_ID::PlaySoundKit_SND:
        case M2_EVENT_ID::PlayOneShotSoundKit_DSO:
            SI2::PlaySoundKit(data, &position, nullptr, nullptr, 0, nullptr, 1, 0);
            break;

        case M2_EVENT_ID::PlayLoopingSoundKit_DSL:
            if (sound && !SI2::IsPlaying(sound) && !SI2::IsTooCloseToExistingSoundKit(data, &position)) {
                SE2SoundKitProperties properties;
                properties.ResetToDefaults();
                properties.m_fadeInTime = 1.0f;
                properties.m_fadeOutTime = 1.0f;
                properties.m_loopMode = SE2_LOOP_MODE_LOOPING;
                properties.m_maxAudibleBehavior = SE2_MAX_AUDIBLE_MUTE;
                properties.m_streaming = true;
                properties.m_software = 1;
                SI2::PlaySoundKit(data, &position, sound, &properties, 0, nullptr, 1, 0);
            }

            break;

        case M2_EVENT_ID::CameraShake_SHK: {
            SpellEffectCameraShakesRec* shakes = g_spellEffectCameraShakesDB.GetRecord(data);

            if (shakes) {
                for (int32_t i = 0; i < 3; i++) {
                    CGWorldFrame::GetActiveCamera()->AddShakeById(shakes->m_CameraShake[i], &position);
                }
            }

            break;
        }
    }
}

// ---- Its lock

bool GameObjects::IsValidOpenAction(GameObject object, LOCK_ACTION action) {
    if (action == LOCK_ACTION_UNKNOWN_4) {
        return object.State().m_displayState == GAMEOBJECT_DISPLAY_STATE_DESTROYED;
    }

    int32_t state = object.State().m_displayState;

    if (state == GAMEOBJECT_DISPLAY_STATE_DESTROYED) {
        return false;
    }

    if ((action == LOCK_ACTION_OPEN || action == LOCK_ACTION_UNLOCK || action == LOCK_ACTION_OPEN_IGNORE_LOCK) && state != GAMEOBJECT_DISPLAY_STATE_CLOSED) {
        return false;
    }

    if (action == LOCK_ACTION_OPEN) {
        return !(object.Fields().m_flags & CGGameObjectData::FLAG_LOCKED);
    }

    if (action == LOCK_ACTION_UNLOCK) {
        if (!(object.Fields().m_flags & CGGameObjectData::FLAG_LOCKED)) {
            return false;
        }
    } else if (action == LOCK_ACTION_CLOSE && state) {
        return false;
    }

    return true;
}

bool GameObjects::IsValidTargetForSpell(GameObject object, const WOWGUID& item, int32_t spellId) {
    LockRec* lock = GetLockRec(object);

    if (!lock) {
        return false;
    }

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return false;
    }

    Item key = Item::Find(item);

    for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
        if (spell.m_effect[i] != SPELL_EFFECT_OPEN_LOCK) {
            continue;
        }

        for (int32_t j = 0; j < NUM_LOCK_KEYS; j++) {
            switch (lock->m_type[j]) {
                case LOCK_KEY_ITEM:
                    if (!key || static_cast<int32_t>(key.Entry()) != lock->m_Index[j]) {
                        continue;
                    }

                    break;

                case LOCK_KEY_SKILL:
                    if (spell.m_effectMiscValue[i] != lock->m_Index[j]) {
                        continue;
                    }

                    break;

                case LOCK_KEY_SPELL:
                    if (spell.m_ID != lock->m_Index[j]) {
                        continue;
                    }

                    break;

                default:
                    continue;
            }

            if (IsValidOpenAction(object, lock->m_Action[j])) {
                return true;
            }
        }
    }

    return false;
}

bool GameObjects::IsLocked(GameObject object, int32_t* spellId, int32_t* skillValue, int32_t* requiredSkill, Item* key, uint32_t* entry) {
    Player player = ActivePlayer();

    if (!player) {
        return false;
    }

    LockRec* lock = GetLockRec(object);

    if (!lock) {
        return false;
    }

    bool locked = false;

    for (uint32_t i = 0; i < NUM_LOCK_KEYS; i++) {
        LOCK_KEY_TYPE type = lock->m_type[i];

        if (!type) {
            continue;
        }

        if (type == LOCK_KEY_SKILL) {
            locked = true;

            if (!IsValidOpenAction(object, lock->m_Action[i])) {
                continue;
            }

            auto& spells = s_openLockSpells;

            for (uint32_t j = 0; j < spells.Count(); j++) {
                STORM_ASSERT(g_spellDB.RecordExists(spells[j]));
                SpellRec spell;
                g_spellDB.GetRecord(spells[j], &spell);

                for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
                    if (spell.m_effect[effect] != SPELL_EFFECT_OPEN_LOCK || spell.m_effectMiscValue[effect] != lock->m_Index[i]) {
                        continue;
                    }

                    int32_t required = lock->m_Skill[i] ? lock->m_Skill[i] : 5 * object.Fields().m_level;
                    int32_t minPoints;
                    int32_t maxPoints;
                    Spell_C_GetMinMaxPoints(&spell, effect, &minPoints, &maxPoints, 0, 0, 0, 0);

                    if (spellId) {
                        *spellId = spells[j];
                    }

                    if (skillValue) {
                        *skillValue = minPoints;
                    }

                    if (requiredSkill) {
                        *requiredSkill = required;
                    }

                    if (minPoints >= required) {
                        if (entry) {
                            *entry = i;
                        }

                        return false;
                    }
                }

                if (Spell_C_IsTargeting()) {
                    int32_t castingSpellID = Spell_C_GetTargetingSpell();
                    STORM_ASSERT(g_spellDB.RecordExists(castingSpellID));
                    SpellRec targeting;
                    g_spellDB.GetRecord(castingSpellID, &targeting);

                    for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
                        if (targeting.m_effect[effect] != SPELL_EFFECT_OPEN_LOCK || targeting.m_effectMiscValue[effect] != lock->m_Index[i]) {
                            continue;
                        }

                        int32_t required = lock->m_Skill[i] ? lock->m_Skill[i] : 5 * object.Fields().m_level;
                        int32_t minPoints;
                        int32_t maxPoints;
                        Spell_C_GetMinMaxPoints(&targeting, effect, &minPoints, &maxPoints, 0, 0, 0, 0);

                        if (spellId) {
                            *spellId = castingSpellID;
                        }

                        if (skillValue) {
                            *skillValue = minPoints;
                        }

                        if (requiredSkill) {
                            *requiredSkill = required;
                        }

                        if (minPoints >= required) {
                            if (entry) {
                                *entry = i;
                            }

                            return false;
                        }
                    }
                }
            }
        } else if (type == LOCK_KEY_SPELL) {
            locked = true;

            if (!IsValidOpenAction(object, lock->m_Action[i])) {
                continue;
            }

            SpellRec spell;
            g_spellDB.GetRecord(lock->m_Index[i], &spell);

            for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
                if (spell.m_effect[effect] == SPELL_EFFECT_OPEN_LOCK) {
                    if (spellId) {
                        *spellId = spell.m_ID;
                    }

                    if (entry) {
                        *entry = i;
                    }

                    return false;
                }
            }
        } else if (type == LOCK_KEY_ITEM) {
            locked = true;

            if (!IsValidOpenAction(object, lock->m_Action[i])) {
                continue;
            }

            Item item = player.State().m_items.m_bag.FindItemOfType(lock->m_Index[i], BAG_SEARCH_NONE);

            if (item) {
                if (spellId) {
                    *spellId = Items::GetEnchantmentSpell(item, SPELL_EFFECT_OPEN_LOCK);
                }

                if (key) {
                    *key = item;
                }

                if (entry) {
                    *entry = i;
                }

                return false;
            }
        }
    }

    return locked;
}

// ---- Its use

UNIT_REACTION GameObjects::GetReaction(GameObject object, Unit unit) {
    const CGGameObjectData& fields = object.Fields();
    Unit creator = Unit::Find(fields.m_createdBy);

    if (creator) {
        return Units::UnitReaction(creator, unit);
    }

    if (fields.m_faction) {
        return Units::UnitReaction(fields.m_faction, unit);
    }

    return UNIT_REACTION_NEUTRAL;
}

bool GameObjects::CanUse(GameObject object) {
    return object.Type().m_canUse(object);
}

bool GameObjects::CanUseNow(GameObject object) {
    STORM_ASSERT(object.Type().m_canUse(object));
    return object.Type().m_canUseNow(object, nullptr, nullptr, nullptr);
}

void GameObjects::Use(GameObject object) {
    GAME_ERROR_TYPE error;
    float distance;
    const char* errorText = nullptr;

    if (object.Type().m_canUseNow(object, &error, &distance, &errorText)) {
        object.Type().m_use(object);
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_GAME_OBJ_REPORT_USE));
        msg.Put(object.Guid().m_guid);
        msg.Finalize();
        ClientServices::Send2(&msg);
        return;
    }

    if (error == ERR_USE_TOO_FAR && object.Fields().m_typeID != TYPE_FISHINGNODE) {
        WOWGUID guid = object.Guid();

        if (Units::CTMInteractGO(ClntObjMgrGetActivePlayerObj(), guid, distance)) {
            return;
        }
    }

    if (errorText) {
        CGGameUI::DisplayError(static_cast<UIErrors>(error), errorText);
    } else {
        CGGameUI::DisplayError(static_cast<UIErrors>(error));
    }
}

bool GameObjects::CheckRange(GameObject object) {
    return object.Type().m_checkRange(object);
}

float GameObjects::GetInteractDistanceSquared(GameObject object) {
    float distance = object.Type().m_interactDistance;
    return distance * distance;
}

void GameObjects::StartInteraction(GameObject object) {
    object.Type().m_startInteraction(object);
}

void GameObjects::CloseInteraction(GameObject object) {
    object.Type().m_closeInteraction(object);
}

static void OnRightClick(CGObject_C& self) {
    GameObject object = Of(self);

    if (!GameObjects::CanUse(object)) {
        return;
    }

    CGGameUI::CloseLoot(true, false, false);

    if (Player player = ClntObjMgrGetActivePlayerObj()) {
        Players::SetAutoLoot(player, CGGameUI::IsAutoLooting());
    }

    GameObjects::Use(object);
}

// ---- Under the mouse

// A quest object shows while its quest is in the log.
static BOOL CanHighlight(const CGObject_C& self) {
    GameObject object = Of(self);

    if (!object.Type().m_canHighlight(object)) {
        return 0;
    }

    int32_t questId = static_cast<int32_t>(GameObjects::GetProperty(object, CGameObjectDef::PROPERTY_ID::PROP_QUESTID));

    if (questId <= 0) {
        return 1;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return 0;
    }

    for (uint32_t i = 0; i < MAX_QUESTLOG_QUESTS; i++) {
        if (Players::GetQuestLogEntry(player, i)->m_questId == static_cast<uint32_t>(questId)) {
            return 1;
        }
    }

    return 0;
}

static BOOL IsHighlightSuppressed(const CGObject_C& self) {
    GameObject object = Of(self);
    return object.Type().m_isHighlightSuppressed(object);
}

static BOOL IsSolidSelectable(const CGObject_C& self) {
    return Of(self).State().m_solid || self.CanHighlight();
}

static BOOL IsCollidable(const CGObject_C& self, int32_t flags) {
    GameObject object = Of(self);

    if ((flags & WORLD_QUERY_IGNORE_DOORS) && object.Fields().m_typeID == TYPE_DOOR) {
        return 0;
    }

    return object.State().m_solid;
}

int32_t GameObjects::GetCursor(GameObject object) {
    if (!CanUse(object)) {
        return NO_CURSOR;
    }

    const GameObjectStats* stats = object.State().m_stats;

    if (!stats || !stats->m_iconName || !*stats->m_iconName) {
        return object.Type().m_getCursor(object);
    }

    char name[40];

    if (CanUseNow(object)) {
        SStrCopy(name, stats->m_iconName, sizeof(name));
    } else {
        SStrPrintf(name, sizeof(name), "Unable%s", stats->m_iconName);
    }

    int32_t mode = CursorGetModeFromName(name);
    return mode ? mode : NUM_CURSOR_MODES;
}

void GameObjects::GetCursorFile(GameObject object, char* buffer, uint32_t size) {
    if (const GameObjectStats* stats = object.State().m_stats) {
        SStrPrintf(buffer, size, CanUseNow(object) ? "Interface\\Cursor\\%s.blp" : "Interface\\Cursor\\Unable%s.blp", stats->m_iconName);
    }
}

void GameObjects::AddToolTipInfo(GameObject object, CGTooltip* tooltip) {
    object.Type().m_addToolTipInfo(object, tooltip);
}

static int32_t FloatingTooltip(const CGObject_C& self) {
    return GameObjects::GetProperty(Of(self), CGameObjectDef::PROPERTY_ID::PROP_FLOATINGTOOLTIP) != 0;
}

static const char* GetObjectName(const CGObject_C& self) {
    return GameObjects::GetName(Of(self));
}

static int32_t GetPageTextID(const CGObject_C& self, void (*callback)(int32_t, const WOWGUID&, void*, bool)) {
    return GameObjects::GetPageTextID(Of(self));
}

bool GameObjects::IsTracked(GameObject object) {
    const auto* tracking = CGMinimapFrame::s_trackingInfo;

    return tracking && tracking->m_type == TRACKING_TYPE::TRACKING_TYPE_GAMEOBJECT && tracking->m_npcFlags == static_cast<uint32_t>(object.Fields().m_typeID);
}

// ---- Above it

static C3Vector GetNamePosition(const CGObject_C& self) {
    GameObject object = Of(self);
    return object.Type().m_getNamePosition(object);
}

static BOOL IsQuestGiver(const CGObject_C& self) {
    return Of(self).Fields().m_typeID == TYPE_QUESTGIVER;
}

static void RefreshInteractIcon(CGObject_C& self) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    if (GameObjects::GetReaction(Of(self), player) >= UNIT_REACTION_NEUTRAL && self.IsQuestGiver()) {
        Players::UpdateQuestStatus(player, &self);
    } else {
        self.m_questStatus = QUEST_GIVER_STATUS::QUEST_GIVER_NONE;
        self.m_interactIconType = CGObject_C::INTERACT_ICON_NONE;
        self.RemoveInteractIcon();
    }
}

static void UpdateInteractIcon(CGObject_C& self) {
    ObjectBase::UpdateInteractIcon(self);
    GameObjects::CheckForPassiveHighlight(Of(self));
}

static void UpdateInteractIconAttach(CGObject_C& self) {
    if (!self.m_interactIcon) {
        return;
    }

    CM2Model* worldModel = self.m_worldModel;

    if (!worldModel || !worldModel->IsLoaded(0, 0)) {
        return;
    }

    if (self.m_interactIcon->m_attachParent) {
        self.m_interactIcon->DetachFromParent();
    }

    if (!worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME)) {
        return;
    }

    self.m_interactIcon->AttachToParent(worldModel, MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME, nullptr, 0);
    C44Matrix transform = worldModel->GetAttachmentWorldTransform(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME);

    if (transform.c1 < 0.99f) {
        C44Matrix inverse = transform.AffineInverse();
        inverse.d0 = 0.0f;
        inverse.d1 = 0.0f;
        inverse.d2 = 0.0f;
        self.m_interactIcon->SetWorldTransform(inverse);
    }

    self.UpdateInteractIconScale();
    self.ObjectNameVisibilityChanged();
}

void GameObjects::AddWorldDamageText(GameObject object, int32_t amount) {
    if (amount && g_combatDamageCVar->m_intValue && object.Fields().m_typeID == TYPE_DESTRUCTIBLE_BUILDING) {
        static const CImVector s_buildingDamageColor(0x00, 0x84, 0xFF, 0xFF);
        char text[32];
        SStrPrintf(text, sizeof(text), "%d", amount);
        PlayerNameCreateText(object.Object()->m_nameDesc, WT_BUILDING_DAMAGE, text, &s_buildingDamageColor, nullptr);
    }
}

void GameObjects::AddWorldHealingText(GameObject object, int32_t amount) {
    if (amount && g_combatHealingCVar->m_intValue && object.Fields().m_typeID == TYPE_DESTRUCTIBLE_BUILDING) {
        char text[32];
        SStrPrintf(text, sizeof(text), "+%d", amount);
        PlayerNameCreateText(object.Object()->m_nameDesc, WT_BUILDING_HEAL, text, nullptr, nullptr);
    }
}

constinit const ObjectBehaviour GameObjects::g_behaviour = {
    .m_disable = &Disable,
    .m_reenable = &Reenable,
    .m_postReenable = &PostReenable,
    .m_getMatrix = &GetMatrix,
    .m_getModelFileName = &GetModelFileName,
    .m_modelLoaded = &ModelLoaded,
    .m_animate = &Animate,
    .m_canHighlight = &CanHighlight,
    .m_onRightClick = &OnRightClick,
    .m_getObjectName = &GetObjectName,
    .m_getPageTextID = &::GetPageTextID,
    .m_getPosition = &GetPosition,
    .m_getRawPosition = &GetRawPosition,
    .m_getFacing = &GetFacing,
    .m_getRawFacing = &GetRawFacing,
    .m_getRotation = &GetRotation,
    .m_getNamePosition = &GetNamePosition,
    .m_updateWorldObject = &UpdateWorldObject,
    .m_getSpeed = &GetSpeed,
    .m_shouldFadeIn = &ShouldFadeIn,
    .m_getBaseAlpha = &GetBaseAlpha,
    .m_isQuestGiver = &IsQuestGiver,
    .m_refreshInteractIcon = &RefreshInteractIcon,
    .m_updateInteractIcon = &UpdateInteractIcon,
    .m_updateInteractIconAttach = &UpdateInteractIconAttach,
    .m_isSolidSelectable = &IsSolidSelectable,
    .m_isCollidable = &IsCollidable,
    .m_isHighlightSuppressed = &IsHighlightSuppressed,
    .m_floatingTooltip = &FloatingTooltip,
    .m_isTransport = &IsTransport,
    .m_isPointInside = &IsPointInside,
    .m_addPassenger = &AddPassenger,
};
