#include <cstdint>
#include <cstring>
#include <ctime>
#include <malloc.h>
#include <new>
#include <vector>
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ecs/Ecs.h"
#include "game/data/records/MapRec.h"
#include "game/data/tables/CreatureLooks.h"
#include "engine/base/CDataStore.h"
#include "engine/base/ObjectAlloc.h"
#include "engine/base/Jobs.h"
#include "engine/console/ConsoleCommand.h"
#include "engine/console/IConsole.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/network/connection/NetClient.h"
#include "game/entities/items/Container.h"
#include "game/entities/corpses/Corpse.h"
#include "game/entities/objects/DynamicObject.h"
#include "game/entities/game-objects/GameObject.h"
#include "game/entities/items/Item.h"
#include "game/entities/corpses/Corpse_C.h"
#include "game/entities/objects/DynamicObject_C.h"
#include "game/entities/game-objects/GameObject_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/units/Unit_C.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Unit.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/FieldObservers.h"
#include "game/ui/pvp/BattlefieldInfo.h"
#include "game/ui/framework/GameUI.h"
#include "game/network/connection/RealmConnection.h"
#include "game/network/connection/WDataStore.h"
#include "game/network/client-services/ClientServices.h"

static thread_local ObjectMgr* s_curMgr;

// Port: counts the objects taken out of m_visibleObjects, for ClntObjMgrForEachVisible.
static uint32_t s_visibleUnlinks;
#if defined(WOWDECOMP_ASSERTIONS)
static thread_local uint32_t s_localPlayerUpdates;
#endif

static ObjectMgr* s_savMgr;

static CFieldObserverTable s_typeObservers[NUM_CLIENT_OBJECT_TYPES];

static uint32_t s_objHeapIds[NUM_CLIENT_OBJECT_TYPES];

static int32_t s_heapsAllocated;

static const char* s_objNames[NUM_CLIENT_OBJECT_TYPES] = { "CGObject_C", "Item", "Container", "CGUnit_C", "CGPlayer_C", "CGGameObject_C", "CGDynamicObject_C", "CGCorpse_C" };

static const uint32_t s_objHeapSize[NUM_CLIENT_OBJECT_TYPES] = { 0, 512, 32, 64, 64, 64, 32, 32 };

static const uint32_t s_objDwordCount[NUM_CLIENT_OBJECT_TYPES] = { OBJECT_FIELDS::OBJECT_END, OBJECT_FIELDS::OBJECT_END + CGItemData::FIELD_ID::ITEM_END, OBJECT_FIELDS::OBJECT_END + CGItemData::FIELD_ID::ITEM_END + CGContainerData::FIELD_ID::CONTAINER_END, OBJECT_FIELDS::OBJECT_END + CGUnitData::FIELD_ID::UNIT_END, OBJECT_FIELDS::OBJECT_END + CGUnitData::FIELD_ID::UNIT_END + CGPlayerLocalData::FIELD_ID::PLAYER_END, OBJECT_FIELDS::OBJECT_END + CGGameObjectData::FIELD_ID::GAMEOBJECT_END, OBJECT_FIELDS::OBJECT_END + CGDynamicObjectData::FIELD_ID::DYNAMICOBJECT_END, OBJECT_FIELDS::OBJECT_END + CGCorpseData::FIELD_ID::CORPSE_END, };

uint32_t s_objTotalSize[NUM_CLIENT_OBJECT_TYPES] = {
    sizeof(CGObject_C) + sizeof(CGObjectData) + CGObject::TotalFieldsSaved() * sizeof(uint32_t),
    sizeof(CGObject_C) + sizeof(ItemFields) + ItemFields::TotalFieldsSaved() * sizeof(uint32_t),
    sizeof(CGObject_C) + sizeof(ContainerFields) + ContainerFields::TotalFieldsSaved() * sizeof(uint32_t),
    sizeof(CGUnit_C) + sizeof(CGObjectData) + sizeof(CGUnitData) + CGUnit::TotalFieldsSaved() * sizeof(uint32_t),
    sizeof(CGPlayer_C) + sizeof(CGObjectData) + sizeof(CGUnitData) + sizeof(CGPlayerData) + CGPlayer::TotalRemoteFieldsSaved() * sizeof(uint32_t),
    sizeof(CGGameObject_C) + sizeof(CGObjectData) + sizeof(CGGameObjectData) + CGGameObject::TotalFieldsSaved() * sizeof(uint32_t),
    sizeof(CGDynamicObject_C) + sizeof(CGObjectData) + sizeof(CGDynamicObjectData) + CGDynamicObject::TotalFieldsSaved() * sizeof(uint32_t),
    sizeof(CGCorpse_C) + sizeof(CGObjectData) + sizeof(CGCorpseData) + CGCorpse::TotalFieldsSaved() * sizeof(uint32_t),
};

static uint32_t GetObjectTypeFieldByteOffset(OBJECT_TYPE_ID typeId) {
    switch (typeId) {
        case ID_ITEM:
        case ID_UNIT:
        case ID_GAMEOBJECT:
        case ID_DYNAMICOBJECT:
        case ID_CORPSE: {
            return OBJECT_END * sizeof(uint32_t);
        }

        case ID_CONTAINER: {
            return 0x100;
        }

        case ID_PLAYER: {
            return 0x250;
        }

        default: {
            return 0;
        }
    }
}

static uint32_t TypeDescriptorToMirrorOffset(OBJECT_TYPE_ID typeId, uint32_t dataOffset, uint32_t size) {
    switch (typeId) {
        case ID_ITEM: {
            STORM_ASSERT(dataOffset < ItemFields::GetDataSize());
            return ItemFields::DescriptorToMirrorOffset(dataOffset, size, 0);
        }

        case ID_CONTAINER: {
            STORM_ASSERT(dataOffset < ContainerFields::GetDataSize());
            return ContainerFields::DescriptorToMirrorOffset(dataOffset, size, 0);
        }

        case ID_UNIT: {
            STORM_ASSERT(dataOffset < CGUnit::GetDataSize());
            return CGUnit::DescriptorToMirrorOffset(dataOffset, size, 0, 0);
        }

        case ID_PLAYER: {
            STORM_ASSERT(dataOffset < CGPlayer::GetDataSize());
            return CGPlayer::DescriptorToMirrorOffset(dataOffset, size, 0, 0);
        }

        case ID_GAMEOBJECT: {
            STORM_ASSERT(dataOffset < CGGameObject::GetDataSize());
            return CGGameObject::DescriptorToMirrorOffset(dataOffset, size, 0, 0);
        }

        case ID_DYNAMICOBJECT: {
            STORM_ASSERT(dataOffset < CGDynamicObject::GetDataSize());
            return CGDynamicObject::DescriptorToMirrorOffset(dataOffset, size, 0, 0);
        }

        case ID_CORPSE: {
            STORM_ASSERT(dataOffset < CGCorpse::GetDataSize());
            return CGCorpse::DescriptorToMirrorOffset(dataOffset, size, 0, 0);
        }

        default: {
            STORM_ASSERT(dataOffset < CGObject::GetDataSize());
            return (dataOffset & 3) + 4 * CGObject::GetSavedIndexFromDataIndex(dataOffset >> 2, (size + 3) >> 2, 0);
        }
    }
}

// The saved fields of a type itself, without its parent's: words from the start of the object's saved fields.
static void GetSavedFieldRange(OBJECT_TYPE_ID typeId, bool local, uint32_t* first, uint32_t* end) {
    switch (typeId) {
        case ID_ITEM: {
            *first = CGObject::TotalFieldsSaved();
            *end = ItemFields::TotalFieldsSaved();
            break;
        }

        case ID_CONTAINER: {
            *first = ItemFields::TotalFieldsSaved();
            *end = ContainerFields::TotalFieldsSaved();
            break;
        }

        case ID_UNIT: {
            *first = CGObject::TotalFieldsSaved();
            *end = CGUnit::TotalFieldsSaved();
            break;
        }

        case ID_PLAYER: {
            *first = CGUnit::TotalFieldsSaved();
            *end = local ? CGPlayer::TotalFieldsSaved() : CGPlayer::TotalRemoteFieldsSaved();
            break;
        }

        case ID_GAMEOBJECT: {
            *first = CGObject::TotalFieldsSaved();
            *end = CGGameObject::TotalFieldsSaved();
            break;
        }

        case ID_DYNAMICOBJECT: {
            *first = CGObject::TotalFieldsSaved();
            *end = CGDynamicObject::TotalFieldsSaved();
            break;
        }

        case ID_CORPSE: {
            *first = CGObject::TotalFieldsSaved();
            *end = CGCorpse::TotalFieldsSaved();
            break;
        }

        default: {
            *first = 0;
            *end = CGObject::TotalFieldsSaved();
            break;
        }
    }
}

static void AddFieldObserver(CFieldObserverTable* table, OBJECT_TYPE_ID typeId, bool local, uint32_t fieldOffset, uint32_t fieldSize, uint32_t savedOffset, MIRRORHANDLERFUNC function, void* param, HANDLER_PRIORITY priority, int32_t alwaysFire) {
    uint32_t first;
    uint32_t end;
    GetSavedFieldRange(typeId, local, &first, &end);

    // A field without a saved copy gets an offset past the ones of its type: the copy would go over something else.
    bool isSaved = savedOffset >= first * sizeof(uint32_t) && savedOffset + fieldSize <= end * sizeof(uint32_t);
    STORM_ASSERT(function);
    STORM_ASSERT(isSaved);

    if (!isSaved) {
        return;
    }

    uint32_t typeOffset = GetObjectTypeFieldByteOffset(typeId);
    FieldObserver observer = {};
    observer.func = function;
    observer.param = param;
    observer.byteOffset = static_cast<uint16_t>(typeOffset + fieldOffset);
    observer.savedOffset = static_cast<uint16_t>(savedOffset);
    observer.byteSize = static_cast<uint16_t>(fieldSize);
    observer.typeOffset = static_cast<uint16_t>(typeOffset);
    observer.flags = (priority == HANDLER_PRIORITY_HIGH ? FIELD_OBSERVER_HIGH : 0) | (alwaysFire ? FIELD_OBSERVER_ALWAYS : 0);
    table->Add(observer);
}

static FieldObserverTarget ObserverTarget(CGObject_C* object, WOWGUID guid, uint32_t numBlocks) {
    FieldObserverTarget target = {};
    target.guid = guid;
    target.fields = reinterpret_cast<const uint8_t*>(object->m_obj);
    target.saved = static_cast<uint8_t*>(object->m_objMirror);
    target.numBlocks = numBlocks;
    target.object = &object->m_observers;

    // The type comes from the server. A set of bits that is not one of the known types has no blocks: nothing is saved
    // and nothing is called for it, and it may have more bits than there are places here.
    if (!numBlocks) {
        return target;
    }

    // The type ids go up from the base type to the object's own.
    uint32_t count = 0;

    for (uint32_t typeId = 0; typeId < NUM_CLIENT_OBJECT_TYPES && count < FieldObserverTarget::MAX_TYPES; typeId++) {
        if (object->m_obj->m_type & (1u << typeId)) {
            target.types[count++] = &s_typeObservers[typeId];
        }
    }

    return target;
}

void NetClient::PushObjMgr(ClntObjMgr* mgr) {
    STORM_ASSERT(s_savMgr == NULL);

    if (s_savMgr) {
        return;
    }

    ObjectMgr* current = s_curMgr;

    if (reinterpret_cast<ObjectMgr*>(mgr) != current) {
        s_savMgr = current;
        s_curMgr = reinterpret_cast<ObjectMgr*>(mgr);
    }
}

void NetClient::PopObjMgr() {
    if (s_savMgr) {
        s_curMgr = s_savMgr;
        s_savMgr = nullptr;
    }
}

int32_t ClntObjMgrIsValid(uint32_t flags) {
    ObjectMgr* mgr = s_curMgr;
    return mgr && SMemIsValidPointer(mgr, sizeof(ObjectMgr), flags);
}

WOWGUID ClntObjMgrGetActivePlayer() {
    ObjectMgr* mgr = s_curMgr;

    if (!mgr) {
        return WOWGUID();
    }

    return mgr->m_playerGuid;
}

CGObject_C* ClntObjMgrObjectPtr(WOWGUID guid, OBJECT_TYPE mask, const char* fileName, int32_t lineNumber) {
    // Port: s_curMgr belongs to each thread, so a loop of the jobs would find no object, with no error.
    JOBS_ASSERT_SERIAL();
    ObjectMgr* mgr = s_curMgr;

    if (!mgr || !guid) {
        return nullptr;
    }

    CGObject_C* object = mgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (object && !(object->m_obj->m_type & mask)) {
        return nullptr;
    }

    return object;
}

int32_t ClntObjMgrEnumVisibleObjects(OBJECTENUMFUNC func, void* param) {
    for (CGObject_C* object = s_curMgr->m_visibleObjects.Head(); object; object = s_curMgr->m_visibleObjects.Next(object)) {
        if (!func(object->m_key.m_guid, param)) {
            return 0;
        }
    }

    return 1;
}

CGObject_C* ClntObjMgrVisibleHead() {
    return s_curMgr->m_visibleObjects.Head();
}

CGObject_C* ClntObjMgrVisibleNext(CGObject_C* object) {
    return s_curMgr->m_visibleObjects.Next(object);
}

// The number of objects taken out of the visible list so far.
uint32_t ClntObjMgrVisibleUnlinkCount() {
    return s_visibleUnlinks;
}

#ifdef WOWDECOMP_DEBUG_FEATURES
// Debug feature: the object a walk is about to handle must be the one the original found by its GUID.
void ClntObjMgrCheckVisible(CGObject_C* object) {
    WOWGUID guid = object->m_key.m_guid;
    CGObject_C* found = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

    if (found != object) {
        ConsoleWriteA("ClntObjMgrForEachVisible: object %p, GUID %016llX, is %p by its GUID", ERROR_COLOR, object, static_cast<unsigned long long>(guid.m_guid), found);
    }
}
#endif

ObjectMgr* ClntObjMgrGetCurrent() {
    return s_curMgr;
}

uint32_t ClntObjMgrGetMapID() {
    ObjectMgr* mgr = s_curMgr;

    if (!mgr) {
        return 0;
    }

    return mgr->m_mapId;
}

CMovementGlobals* ClntObjMgrGetMovementGlobals() {
    ObjectMgr* mgr = s_curMgr;

    if (!mgr) {
        return nullptr;
    }

    return mgr->m_movement;
}

uint32_t ClntObjMgrGetPlayerType() {
    return s_curMgr->m_type;
}

void ClntObjMgrHideObject(WOWGUID guid) {
    ObjectMgr* mgr = s_curMgr;
    CGObject_C* object = mgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (object && mgr->m_visibleObjects.IsLinked(object)) {
        mgr->m_visibleObjects.UnlinkNode(object);
        s_visibleUnlinks++;
    }
}

void ClntObjMgrLinkInNewObject(CGObject_C* object) {
    WOWGUID guid = object->m_obj->m_guid;
    s_curMgr->m_objects.Insert(object, guid.GetLow(), CHashKeyGUID(guid.m_guid));
}

void ClntObjMgrLockObject(WOWGUID guid) {
    CGObject_C* object = s_curMgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (object) {
        object->SetObjectLocked(1);
    }
}

void ClntObjMgrSetMovementGlobals(CMovementGlobals* globals) {
    ObjectMgr* mgr = s_curMgr;

    if (mgr) {
        mgr->m_movement = globals;
    }
}

void ClntObjMgrSetTypeMirrorHandler(OBJECT_TYPE_ID type, uint32_t fieldOffset, uint32_t fieldSize, MIRRORHANDLERFUNC function, void* param, HANDLER_PRIORITY priority, int32_t alwaysFire) {
    STORM_ASSERT(type < NUM_CLIENT_OBJECT_TYPES);

    uint32_t savedOffset = TypeDescriptorToMirrorOffset(type, fieldOffset, fieldSize);
    AddFieldObserver(&s_typeObservers[type], type, false, fieldOffset, fieldSize, savedOffset, function, param, priority, alwaysFire);
}

void ClntObjMgrShowObject(WOWGUID guid) {
    ObjectMgr* mgr = s_curMgr;
    CGObject_C* object = mgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (object && !mgr->m_visibleObjects.IsLinked(object)) {
        mgr->m_visibleObjects.LinkToTail(object);
    }
}

void ClntObjMgrUnsetTypeMirrorHandler(OBJECT_TYPE_ID typeId, uint32_t fieldOffset, MIRRORHANDLERFUNC function, void* param) {
    s_typeObservers[typeId].Remove((fieldOffset + GetObjectTypeFieldByteOffset(typeId)) >> 2, function, param);
}

static uint32_t GetNumDwordBlocks(uint32_t type, WOWGUID guid) {
    switch (type) {
        case HEIR_TYPE_OBJECT: {
            return 6;
        }

        case HEIR_TYPE_ITEM: {
            return 64;
        }

        case HEIR_TYPE_CONTAINER: {
            return 138;
        }

        case HEIR_TYPE_UNIT: {
            return 148;
        }

        case HEIR_TYPE_PLAYER: {
            return guid == ClntObjMgrGetActivePlayer() ? 1326 : 324;
        }

        case HEIR_TYPE_GAMEOBJECT: {
            return 18;
        }

        case HEIR_TYPE_DYNAMICOBJECT: {
            return 12;
        }

        case HEIR_TYPE_CORPSE: {
            return 36;
        }

        default: {
            return 0;
        }
    }
}

// Update packets carry at most 42 dirty-mask words (1344 fields); PLAYER_END needs 37.
static const uint32_t MAX_DIRTY_MASK_BLOCKS = 42;

// INLINED: one dirty bit per update field.
static bool IsFieldDirty(const uint32_t* masks, uint32_t field) {
    return (masks[field >> 5] & (1 << (field & 0x1F))) != 0;
}

static int32_t ExtractDirtyMasks(CDataStore* msg, uint8_t* blockCount, uint32_t* masks) {
    uint8_t count;
    msg->Get(count);
    *blockCount = count;

    if (count > MAX_DIRTY_MASK_BLOCKS) {
        return 0;
    }

    int32_t i = 0;

    for (; i < count; i++) {
        msg->Get(masks[i]);
    }

    if (i < MAX_DIRTY_MASK_BLOCKS) {
        memset(&masks[i], 0, sizeof(uint32_t) * (MAX_DIRTY_MASK_BLOCKS - i));
    }

    return 1;
}

static int32_t SkipPartialObjectUpdate(CDataStore* msg) {
    uint32_t masks[MAX_DIRTY_MASK_BLOCKS];
    uint8_t blockCount;

    if (!ExtractDirtyMasks(msg, &blockCount, masks)) {
        return 0;
    }

    for (uint32_t i = 0; i < 32u * blockCount; i++) {
        if (IsFieldDirty(masks, i)) {
            uint32_t value;
            msg->Get(value);
        }
    }

    return 1;
}

static void InitObject(CGObject_C* object, const CClientObjCreate& create, uint32_t time) {
    switch (object->m_typeId) {
        case ID_ITEM:
        case ID_CONTAINER: {
            new (object) CGObject_C(time, create);
            Items::Born(object);
            break;
        }

        case ID_UNIT: {
            new (object) CGUnit_C(time, create);
            object->AddWorldObject();
            break;
        }

        case ID_PLAYER: {
            new (object) CGPlayer_C(time, create);
            object->AddWorldObject();
            break;
        }

        case ID_GAMEOBJECT: {
            new (object) CGGameObject_C(time, create);
            object->AddWorldObject();
            break;
        }

        case ID_DYNAMICOBJECT: {
            new (object) CGDynamicObject_C(time, create);
            object->AddWorldObject();
            break;
        }

        case ID_CORPSE: {
            new (object) CGCorpse_C(time, create);
            object->AddWorldObject();
            break;
        }
    }
}

static void DestroyRemovedObject(CGObject_C* object) {
    int32_t activePlayer = object->m_obj->m_guid == ClntObjMgrGetActivePlayer();
    // Port: the object is still whole. Extensions that know its entity are told now.
    Ecs::ObjectDying(object->m_entity);

    // What the object was made as decides, not its type field, which a packet fills.
    switch (object->m_typeId) {
        case ID_ITEM:
        case ID_CONTAINER: {
            Items::Dying(Item::From(object));
            object->~CGObject_C();
            break;
        }
        case ID_OBJECT:
        case ID_UNIT:
        case ID_PLAYER:
        case ID_GAMEOBJECT:
        case ID_DYNAMICOBJECT:
        case ID_CORPSE: {
            object->~CGObject_C();
            break;
        }
        default: {
            // Port: no destructor runs for a type that is none of these, and the memory goes all the same: its entity
            // goes with it.
            Ecs::ObjectDead(object->m_entity);
            object->m_entity = 0;
            break;
        }
    }

    if (activePlayer) {
        SMemFree(object, __FILE__, __LINE__, 0);
    } else {
        ObjectFree(s_objHeapIds[object->m_typeId], object->m_heapIndex);
    }
}

static void SkipSetOfObjects(CDataStore* msg) {
    uint32_t count = msg->heldCount<uint32_t>(1);

    for (uint32_t i = 0; i < count; i++) {
        SmartGUID guid;
        *msg >> guid;
    }
}

static uint32_t ObjDescriptorToMirrorOffset(OBJECT_TYPE_ID typeId, int32_t local, uint32_t offset, uint32_t size) {
    switch (typeId) {
        case ID_CONTAINER: {
            if (offset >= 0x100) {
                return ContainerFields::DescriptorToMirrorOffset(offset, size, 0x100);
            }
        }

        case ID_ITEM: {
            if (offset >= 0x18) {
                return ItemFields::DescriptorToMirrorOffset(offset, size, 0x18);
            }

            break;
        }

        case ID_PLAYER: {
            if (offset >= 0x250) {
                return CGPlayer::DescriptorToMirrorOffset(offset, size, local, 0x250);
            }
        }

        case ID_UNIT: {
            if (offset >= 0x18) {
                return CGUnit::DescriptorToMirrorOffset(offset, size, local, 0x18);
            }

            break;
        }

        case ID_GAMEOBJECT: {
            if (offset >= 0x18) {
                return CGGameObject::DescriptorToMirrorOffset(offset, size, 0, 0x18);
            }

            break;
        }

        case ID_DYNAMICOBJECT: {
            if (offset >= 0x18) {
                return CGDynamicObject::DescriptorToMirrorOffset(offset, size, 0, 0x18);
            }

            break;
        }

        case ID_CORPSE: {
            if (offset >= 0x18) {
                return CGCorpse::DescriptorToMirrorOffset(offset, size, 0, 0x18);
            }

            break;
        }
    }

    return (offset & 3) + 4 * CGObject::GetSavedIndexFromDataIndex(offset >> 2, (size + 3) >> 2, local);
}

static void SetupObjectStorage(CGObject_C* object, OBJECT_TYPE_ID typeId, WOWGUID guid) {
    uint8_t* base = reinterpret_cast<uint8_t*>(object);

    switch (typeId) {
        case ID_OBJECT: {
            uint32_t size = sizeof(CGObjectData);
            uint32_t* storage = reinterpret_cast<uint32_t*>(base + sizeof(CGObject_C));
            object->SetStorage(storage, reinterpret_cast<uint32_t*>(base + sizeof(CGObject_C) + size));
            memset(storage, 0, size);
            break;
        }

        case ID_ITEM:
        case ID_CONTAINER: {
            uint32_t size = typeId == ID_CONTAINER ? sizeof(ContainerFields) : sizeof(ItemFields);
            // The fields follow the object in its block, then what is saved of them.
            void* behind = object + 1;
            uint32_t* storage = static_cast<uint32_t*>(behind);
            object->SetStorage(storage, storage + size / sizeof(uint32_t));
            memset(storage, 0, size);
            break;
        }

        case ID_UNIT: {
            uint32_t size = sizeof(CGObjectData) + sizeof(CGUnitData);
            uint32_t* storage = reinterpret_cast<uint32_t*>(base + sizeof(CGUnit_C));
            static_cast<CGUnit_C*>(object)->SetStorage(storage, reinterpret_cast<uint32_t*>(base + sizeof(CGUnit_C) + size));
            memset(storage, 0, size);
            break;
        }

        case ID_PLAYER: {
            CGPlayer_C* player = static_cast<CGPlayer_C*>(object);
            uint32_t size;

            if (guid == ClntObjMgrGetActivePlayer()) {
                size = sizeof(CGObjectData) + sizeof(CGUnitData) + sizeof(CGPlayerLocalData);
            } else {
                size = sizeof(CGObjectData) + sizeof(CGUnitData) + sizeof(CGPlayerData);
            }

            uint32_t* storage = reinterpret_cast<uint32_t*>(base + sizeof(CGPlayer_C));
            player->SetStorage(storage, reinterpret_cast<uint32_t*>(base + sizeof(CGPlayer_C) + size));
            memset(storage, 0, size);
            break;
        }

        case ID_GAMEOBJECT: {
            uint32_t size = sizeof(CGObjectData) + sizeof(CGGameObjectData);
            uint32_t* storage = reinterpret_cast<uint32_t*>(base + sizeof(CGGameObject_C));
            static_cast<CGGameObject_C*>(object)->SetStorage(storage, reinterpret_cast<uint32_t*>(base + sizeof(CGGameObject_C) + size));
            memset(storage, 0, size);
            break;
        }

        case ID_DYNAMICOBJECT: {
            uint32_t size = sizeof(CGObjectData) + sizeof(CGDynamicObjectData);
            uint32_t* storage = reinterpret_cast<uint32_t*>(base + sizeof(CGDynamicObject_C));
            static_cast<CGDynamicObject_C*>(object)->SetStorage(storage, reinterpret_cast<uint32_t*>(base + sizeof(CGDynamicObject_C) + size));
            memset(storage, 0, size);
            break;
        }

        case ID_CORPSE: {
            uint32_t size = sizeof(CGObjectData) + sizeof(CGCorpseData);
            uint32_t* storage = reinterpret_cast<uint32_t*>(base + sizeof(CGCorpse_C));
            static_cast<CGCorpse_C*>(object)->SetStorage(storage, reinterpret_cast<uint32_t*>(base + sizeof(CGCorpse_C) + size));
            memset(storage, 0, size);
            break;
        }
    }
}

static void ExpireOldObjects(uint32_t expireTime, OBJECT_TYPE_ID typeId) {
    CGObject_C* object = s_curMgr->m_lazyCleanupFifo[typeId - 1].Head();

    if (object && static_cast<int32_t>(OsGetAsyncTimeMs() - object->m_disableTime - expireTime) >= 0) {
        s_curMgr->m_lazyCleanupObjects.Unlink(object);
        object->m_link.Unlink();
        DestroyRemovedObject(object);
    }
}

CGObject_C* ClntObjMgrAllocObject(OBJECT_TYPE_ID type, WOWGUID guid) {
    STORM_ASSERT(type > 0);
    STORM_ASSERT(type < NUM_CLIENT_OBJECT_TYPES);

    if (guid == ClntObjMgrGetActivePlayer()) {
        return static_cast<CGObject_C*>(SMemAlloc(sizeof(CGPlayer_C) + s_objDwordCount[ID_PLAYER] * sizeof(uint32_t) + CGPlayer::TotalFieldsSaved() * sizeof(uint32_t), __FILE__, __LINE__, 0));
    }

    ExpireOldObjects(10000, type);

    uint32_t memHandle;

    if (!ObjectAlloc(s_objHeapIds[type], &memHandle, nullptr, false)) {
        return nullptr;
    }

    CGObject_C* object = static_cast<CGObject_C*>(ObjectPtr(s_objHeapIds[type], memHandle));
    object->m_heapIndex = memHandle;
    return object;
}

static int32_t CCommand_ObjUsage(const char* command, const char* arguments) {
    ObjectMgr* mgr = s_curMgr;
    uint32_t visible = 0;
    uint32_t active = 0;
    uint32_t lazy = 0;
    uint32_t typeObservers = 0;
    uint32_t typeObserverBytes = 0;
    uint32_t observedObjects = 0;
    uint32_t objectObservers = 0;
    uint32_t objectObserverBytes = 0;

    for (CGObject_C* object = mgr->m_visibleObjects.Head(); object; object = mgr->m_visibleObjects.Next(object)) {
        visible++;
    }

    for (CGObject_C* object = mgr->m_objects.m_fulllist.Head(); object; object = mgr->m_objects.m_fulllist.Next(object)) {
        active++;

        if (object->m_observers) {
            observedObjects++;
            objectObservers += object->m_observers->Count();
            objectObserverBytes += object->m_observers->Bytes();
        }
    }

    for (CGObject_C* object = mgr->m_lazyCleanupObjects.m_fulllist.Head(); object; object = mgr->m_lazyCleanupObjects.m_fulllist.Next(object)) {
        lazy++;
    }

    for (const CFieldObserverTable& observers : s_typeObservers) {
        typeObservers += observers.Count();
        typeObserverBytes += observers.Bytes();
    }

    ConsoleWrite("Object manager list status:", HIGHLIGHT_COLOR);
    ConsoleWriteA("    Active objects:              %u objects (%u visible)", HIGHLIGHT_COLOR, active, visible);
    ConsoleWriteA("    Objects waiting to be freed: %u objects", HIGHLIGHT_COLOR, lazy);
    ConsoleWriteA("    Field observers of types:    %u observers (%u bytes)", HIGHLIGHT_COLOR, typeObservers, typeObserverBytes);
    ConsoleWriteA("    Field observers of objects:  %u observers (%u bytes) on %u objects", HIGHLIGHT_COLOR, objectObservers, objectObserverBytes, observedObjects);
    return 1;
}

void ClntObjMgrInitializeShared() {
    if (!s_heapsAllocated) {
        for (uint32_t i = ID_ITEM; i < NUM_CLIENT_OBJECT_TYPES; i++) {
            s_objHeapIds[i] = ObjectAllocAddHeap(s_objTotalSize[i], s_objHeapSize[i], s_objNames[i], true);
        }

        s_heapsAllocated = 1;
    }

    MirrorInitialize();
    ConsoleCommandRegister("ObjUsage", CCommand_ObjUsage, CATEGORY_GAME, nullptr);
}

static int32_t FillInPartialObjectData(CGObject_C* obj, WOWGUID guid, CDataStore* msg, bool skipMirrorUpdate, bool zeroFillAbsent) {
    STORM_ASSERT(obj);
    STORM_ASSERT(msg);

    uint32_t masks[MAX_DIRTY_MASK_BLOCKS];
    uint8_t blockCount;

    if (!ExtractDirtyMasks(msg, &blockCount, masks)) {
        return 0;
    }

    uint32_t numBlocks = GetNumDwordBlocks(obj->m_obj->m_type, guid);
    // Port: the words an extension watches on this object; null for nearly every object.
    const uint8_t* watched = skipMirrorUpdate ? nullptr : Ecs::WatchedFields(obj->m_entity);

    // A new object is filled before its constructor runs: it has no observers yet, and m_observers is not set.
    if (!skipMirrorUpdate) {
        FieldObserversSave(ObserverTarget(obj, guid, numBlocks));
    }

    for (uint32_t i = 0; i < numBlocks; i++) {
        uint32_t value;

        if (IsFieldDirty(masks, i)) {
            msg->GetArray(reinterpret_cast<uint8_t*>(&value), sizeof(value));
        } else if (zeroFillAbsent) {
            value = 0;
        } else {
            continue;
        }

        // The first words are the identity of the object: its guid and its type. They follow the object the
        // update was matched to, whatever the packet says, since the size of the object comes from them.
        if (i == 0) {
            value = static_cast<uint32_t>(guid.m_guid);
        } else if (i == 1) {
            value = static_cast<uint32_t>(guid.m_guid >> 32);
        } else if (i == 2) {
            value = obj->m_obj->m_type;
        }

        if (watched && (watched[i >> 3] & (1u << (i & 7)))) {
            Ecs::NoteField(obj->m_entity, i, reinterpret_cast<const uint32_t*>(obj->m_obj)[i]);
        }

        obj->SetBlock(i, value);
    }

    return 1;
}

static int32_t CallMirrorHandlers(CDataStore* msg, bool postInit, WOWGUID guid) {
    if (!postInit) {
        SmartGUID smartGuid;
        *msg >> smartGuid;
        guid = smartGuid;
    }

    CGObject_C* object = s_curMgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (!object) {
        return SkipPartialObjectUpdate(msg);
    }

    uint32_t masks[MAX_DIRTY_MASK_BLOCKS];
    uint8_t blockCount;

    if (!ExtractDirtyMasks(msg, &blockCount, masks)) {
        return 0;
    }

    uint32_t numBlocks = GetNumDwordBlocks(object->m_obj->m_type, guid);

    for (uint32_t i = 0; i < numBlocks; i++) {
        if (IsFieldDirty(masks, i)) {
            uint32_t value = 0;
            msg->Get(value);
        }
    }

    FieldObserversCall(ObserverTarget(object, guid, numBlocks), masks, postInit);
    return 1;
}

static void ClearMirrorLists(CGObject_C* object) {
    delete object->m_observers;
    object->m_observers = nullptr;
}

static void DestroyAllObjects() {
    CGObject_C* object;

    while ((object = s_curMgr->m_objects.m_fulllist.Head()) != nullptr) {
        s_curMgr->m_objects.Unlink(object);

        if (s_curMgr->m_visibleObjects.IsLinked(object)) {
            s_curMgr->m_visibleObjects.UnlinkNode(object);
            s_visibleUnlinks++;
        }

        ClearMirrorLists(object);
        DestroyRemovedObject(object);
    }

    while ((object = s_curMgr->m_lazyCleanupObjects.m_fulllist.Head()) != nullptr) {
        s_curMgr->m_lazyCleanupObjects.Unlink(object);
        object->m_link.Unlink();
        DestroyRemovedObject(object);
    }

    s_curMgr->m_realmConnection->ResetHandler(SMSG_UPDATE_OBJECT);
    s_curMgr->m_realmConnection->ResetHandler(SMSG_COMPRESSED_UPDATE_OBJECT);
    s_curMgr->m_realmConnection->ResetHandler(SMSG_DESTROY_OBJECT);
}

void ClntObjMgrSetObjMirrorHandler(WOWGUID guid, OBJECT_TYPE_ID typeId, uint32_t fieldOffset, uint32_t fieldSize, MIRRORHANDLERFUNC function, void* param, HANDLER_PRIORITY priority, int32_t alwaysFire) {
    ObjectMgr* mgr = s_curMgr;
    CGObject_C* object = mgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (!object) {
        return;
    }

    bool isType = (object->m_obj->m_type & (1u << typeId)) != 0;
    STORM_ASSERT(isType);

    if (!isType) {
        return;
    }

    bool local = guid == ClntObjMgrGetActivePlayer();
    uint32_t savedOffset = ObjDescriptorToMirrorOffset(object->m_typeId, local, fieldOffset + GetObjectTypeFieldByteOffset(typeId), fieldSize);

    if (!object->m_observers) {
        object->m_observers = new CFieldObserverTable;
    }

    AddFieldObserver(object->m_observers, typeId, local, fieldOffset, fieldSize, savedOffset, function, param, priority, alwaysFire);
}

void ClntObjMgrUnsetObjMirrorHandler(WOWGUID guid, OBJECT_TYPE_ID typeId, uint32_t fieldOffset, MIRRORHANDLERFUNC function, void* param) {
    CGObject_C* object = s_curMgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (object && object->m_observers) {
        // 12213 checks object->IsA(typeId) here through the Object.h type-id IsA.
        STORM_ASSERT(typeId < NUM_OBJECT_TYPES);
        object->m_observers->Remove((fieldOffset + GetObjectTypeFieldByteOffset(typeId)) >> 2, function, param);
    }
}

void ClntObjMgrDestroyShared() {
    for (CFieldObserverTable& observers : s_typeObservers) {
        observers.Clear();
    }

    ConsoleCommandUnregister("ObjUsage");
}

ObjectMgr::ObjectMgr(uint32_t type) {
    this->m_type = type;
    this->m_playerGuid = WOWGUID();
    this->m_mapId = 0;
    this->m_realmConnection = nullptr;
    this->m_movement = nullptr;
}

ObjectMgr::~ObjectMgr() {
    if (this->m_realmConnection) {
        this->m_realmConnection->SetObjectManager(nullptr);
    }

    if (this == s_savMgr) {
        s_savMgr = nullptr;
    }
}

// An object leaves the world in sight and comes back to it. What an item does then is with the items, not in a class.
static void DisableObject(CGObject_C* object) {
    if (Item item = Item::From(object)) {
        Items::Disable(item);
    } else {
        object->Disable();
    }
}

static void ReenableObject(CGObject_C* object) {
    if (Item item = Item::From(object)) {
        Items::Reenable(item);
    } else {
        object->Reenable();
    }
}

static void PostReenableObject(CGObject_C* object) {
    if (Item item = Item::From(object)) {
        Items::PostReenable(item);
    } else {
        object->PostReenable();
    }
}

static int32_t PostInitObject(uint32_t time, CDataStore* msg, bool reenable) {
    SmartGUID guid;
    *msg >> guid;

    uint8_t typeId;
    msg->Get(typeId);

    if (!guid.m_guid) {
        return 0;
    }

    CGObject_C* object = s_curMgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (!object) {
        return 0;
    }

    // The object is set up as the type it was made with, not as the one this block names.
    if (typeId != object->m_typeId) {
        return 0;
    }

    CClientObjCreate create;

    if (!create.Get(msg)) {
        return 0;
    }

    if ((object->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_REENABLE_PENDING) && (object->m_obj->m_type & TYPE_UNIT)) {
      static_cast<CGUnit_C*>(object)->SetClientInitData(create, object->m_obj->m_guid == ClntObjMgrGetActivePlayer());
    }

    if (object->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_INITED) {
        return CallMirrorHandlers(msg, true, guid);
    }

    switch (typeId) {
        case ID_OBJECT: {
            object->PostInit(time, create, reenable);
            break;
        }

        case ID_ITEM:
        case ID_CONTAINER: {
            Items::PostInit(Item::From(object), time, create, reenable);
            break;
        }

        case ID_UNIT: {
            static_cast<CGUnit_C*>(object)->PostInit(time, create, reenable);
            break;
        }

        case ID_PLAYER: {
            static_cast<CGPlayer_C*>(object)->PostInit(time, create, reenable);
            break;
        }

        case ID_GAMEOBJECT: {
            static_cast<CGGameObject_C*>(object)->PostInit(time, create, reenable);
            break;
        }

        case ID_DYNAMICOBJECT: {
            static_cast<CGDynamicObject_C*>(object)->PostInit(time, create, reenable);
            break;
        }

        case ID_CORPSE: {
            static_cast<CGCorpse_C*>(object)->PostInit(time, create, reenable);
            break;
        }

        default: {
            DebugLog("PostInitObject: unknown object type %d", typeId);
            return 0;
        }
    }

    return SkipPartialObjectUpdate(msg);
}

void ClntObjMgrDestroy() {
    if (!s_curMgr) {
        return;
    }

    // Port: the world of entities was left before, while every object was whole.
    STORM_ASSERT(!Ecs::WorldPresent());
    DestroyAllObjects();
    STORM_ASSERT(Ecs::ObjectCount() == 0);

    STORM_ASSERT(s_curMgr->m_movement == nullptr);
    ObjectMgr* mgr = s_curMgr;
    s_curMgr = nullptr;
    // What was seen of the models of creatures holds for the world that is left.
    CreatureLooks::ForgetMap();
    delete mgr;
}

static CGObject_C* GetUpdateObject(WOWGUID guid, int32_t* reenabled) {
    STORM_ASSERT(s_curMgr);

    *reenabled = 0;

    ObjectMgr* mgr = s_curMgr;
    CGObject_C* object = mgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (object) {
        object->SetDisablePending(0);
        return object;
    }

    object = mgr->m_lazyCleanupObjects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (!object) {
        return nullptr;
    }

    mgr->m_lazyCleanupObjects.Unlink(object);
    object->m_link.Unlink();
    mgr->m_objects.Insert(object, guid.GetLow(), CHashKeyGUID(guid.m_guid));
    Ecs::ObjectReturned(object->m_entity);

    ObjectMgr* current = s_curMgr;

    if (!current->m_visibleObjects.IsLinked(object) && !current->m_reenabledObjects.IsLinked(object)) {
        *reenabled = 1;
        current->m_reenabledObjects.LinkToTail(object);
    }

    return object;
}

void ClntObjMgrReenableObject(WOWGUID guid) {
    int32_t reenabled;
    CGObject_C* object = GetUpdateObject(guid, &reenabled);

    if (object && reenabled) {
        ReenableObject(object);
    }
}

static int32_t CreateObject(CDataStore* msg, uint32_t time) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;

    uint8_t typeId;
    msg->Get(typeId);

    if (typeId == ID_OBJECT || typeId >= NUM_CLIENT_OBJECT_TYPES) {
        return 0;
    }

    int32_t reenabled;
    CGObject_C* object = GetUpdateObject(guid, &reenabled);

    if (object) {
        CClientObjCreate::Skip(msg);

        if (!FillInPartialObjectData(object, object->m_obj->m_guid, msg, false, true)) {
            return 0;
        }

        if (reenabled) {
            ReenableObject(object);
        }

        return 1;
    }

    CClientObjCreate create;

    if (!create.Get(msg)) {
        return 0;
    }

    // An object has a guid, and the guid of the character decides where the memory of an object comes from and goes
    // back to: it is given once, by a player.
    if (!guid.m_guid) {
        return 0;
    }

    if (create.updateFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_SELF) {
        if (typeId != ID_PLAYER || (s_curMgr->m_playerGuid.m_guid && s_curMgr->m_playerGuid != guid)) {
            return 0;
        }

        s_curMgr->m_playerGuid = guid;
    } else if (guid == s_curMgr->m_playerGuid && typeId != ID_PLAYER) {
        return 0;
    }

    object = ClntObjMgrAllocObject(static_cast<OBJECT_TYPE_ID>(typeId), guid);

    if (!object) {
        return 0;
    }

    SetupObjectStorage(object, static_cast<OBJECT_TYPE_ID>(typeId), guid);
    object->SetTypeID(static_cast<OBJECT_TYPE_ID>(typeId));

    if (!FillInPartialObjectData(object, guid, msg, true, false)) {
        return 0;
    }

    InitObject(object, create, time);
    s_curMgr->m_visibleObjects.LinkToTail(object);
    return 1;
}

static void PostMovementUpdate(CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;

    CClientMoveUpdate update;
    *msg >> update;

    if (guid == CGUnit_C::s_activeMover) {
        return;
    }

    int32_t reenabled;
    CGObject_C* object = GetUpdateObject(guid, &reenabled);

    if (!object) {
        DebugLog("Failed to update object movement.  Object (0x%016I64X) unknown to client!", guid.m_guid);
        return;
    }

    if (!(object->m_obj->m_type & TYPE_UNIT)) {
        return;
    }

    static_cast<CGUnit_C*>(object)->SetUpdateInfo(update, object->m_obj->m_guid == CGUnit_C::s_activeMover);

    if (reenabled) {
        ReenableObject(object);
    }
}

static int32_t PartialUpdateFromFullUpdate(CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;

#if defined(WOWDECOMP_ASSERTIONS)
    if (guid == ClntObjMgrGetActivePlayer()) {
        ++s_localPlayerUpdates;
    }
#endif

    int32_t reenabled;
    CGObject_C* object = GetUpdateObject(guid, &reenabled);

    if (!object) {
        DebugLog("Failed to update object data.  Object (0x%016I64X) unknown to client!", guid.m_guid);
        return SkipPartialObjectUpdate(msg);
    }

    if (!FillInPartialObjectData(object, object->m_obj->m_guid, msg, false, false)) {
        return 0;
    }

    if (reenabled) {
        ReenableObject(object);
    }

    return 1;
}

static void UpdateInRangeObjects(CDataStore* msg) {
    uint32_t count;
    msg->Get(count);
    STORM_ASSERT(count > 0);
    count = msg->clampCount(count, 1);

    while (count) {
        count--;

        SmartGUID guid;
        *msg >> guid;

        if (guid != ClntObjMgrGetActivePlayer()) {
            int32_t reenabled;
            CGObject_C* object = GetUpdateObject(guid, &reenabled);

            if (object && reenabled) {
                ReenableObject(object);
            }
        }
    }
}

static void ObjDelete(CGObject_C* object) {
    ClearMirrorLists(object);

    ObjectMgr* mgr = s_curMgr;
    mgr->m_objects.Unlink(object);

    CHashKeyGUID key = object->m_key;
    uint32_t hashval = object->m_hashval;

    if (mgr->m_visibleObjects.IsLinked(object)) {
        mgr->m_visibleObjects.UnlinkNode(object);
        s_visibleUnlinks++;
    }

    mgr->m_lazyCleanupObjects.Insert(object, hashval, key);
    s_curMgr->m_lazyCleanupFifo[object->m_typeId - 1].LinkToTail(object);
    Ecs::ObjectAbsent(object->m_entity);
}

// SMSG_UPDATE_OBJECT block type. Names follow the 0.5.3 symbols; 3.3.5 adds
// a second full-update type at 3 (passed to PostInitObject as reenable),
// moving OUT_OF_RANGE and IN_RANGE up by one.
enum OBJECT_UPDATE_TYPE : uint8_t {
    UPDATE_PARTIAL = 0,
    UPDATE_MOVEMENT = 1,
    UPDATE_FULL = 2,
    UPDATE_FULL_UNKNOWN_3 = 3,
    UPDATE_OUT_OF_RANGE = 4,
    UPDATE_IN_RANGE = 5,
};

static int32_t ObjectUpdateFirstPass(uint32_t index, CDataStore* msg, uint32_t time, uint32_t count) {
    for (; index < count; index++) {
        if (msg->failed()) {
            return 0;
        }

        OBJECT_UPDATE_TYPE type;
        msg->Get(reinterpret_cast<uint8_t&>(type));

        switch (type) {
            case UPDATE_PARTIAL: {
                if (!PartialUpdateFromFullUpdate(msg)) {
                    return 0;
                }

                break;
            }

            case UPDATE_MOVEMENT: {
                SmartGUID guid;
                *msg >> guid;
                CClientMoveUpdate::Skip(msg);
                break;
            }

            case UPDATE_FULL:
            case UPDATE_FULL_UNKNOWN_3: {
                if (!CreateObject(msg, time)) {
                    return 0;
                }

                break;
            }

            case UPDATE_IN_RANGE: {
                UpdateInRangeObjects(msg);
                break;
            }

            default: {
                DebugLog("Unknown client update packet type (%d)!", type);
                return 0;
            }
        }
    }

    return 1;
}

static int32_t ObjectUpdateSecondPass(CDataStore* msg, uint32_t time, uint32_t count) {
    for (uint32_t i = 0; i < count && !msg->failed(); i++) {
        OBJECT_UPDATE_TYPE type;
        msg->Get(reinterpret_cast<uint8_t&>(type));

        switch (type) {
            case UPDATE_PARTIAL: {
                if (!CallMirrorHandlers(msg, false, WOWGUID())) {
                    return 0;
                }

                break;
            }

            case UPDATE_MOVEMENT: {
                PostMovementUpdate(msg);
                break;
            }

            case UPDATE_FULL:
            case UPDATE_FULL_UNKNOWN_3: {
                if (!PostInitObject(time, msg, type == UPDATE_FULL_UNKNOWN_3)) {
                    return 0;
                }

                break;
            }

            case UPDATE_OUT_OF_RANGE:
            case UPDATE_IN_RANGE: {
                SkipSetOfObjects(msg);
                break;
            }
        }
    }

    CGObject_C* object;

    while ((object = s_curMgr->m_reenabledObjects.Head()) != nullptr) {
        s_curMgr->m_visibleObjects.LinkToTail(object);
        PostReenableObject(object);
    }

    return 1;
}

static void UpdateOutOfRangeObjects(CDataStore* msg) {
    uint32_t count;
    msg->Get(count);
    STORM_ASSERT(count > 0);
    count = msg->clampCount(count, 1);

    CVehiclePassenger_C::StartAddingPendingRescueTransitions();

    uint32_t read = msg->m_read;

    for (uint32_t i = count; i; i--) {
        SmartGUID guid;
        *msg >> guid;

        if (guid == ClntObjMgrGetActivePlayer()) {
            continue;
        }

        CGObject_C* object = s_curMgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

        if (!object) {
            continue;
        }

        if (CGBattlefieldInfo::m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD) {
            WOWGUID objectGuid = object->m_obj->m_guid;
            CGBattlefieldInfo::OnArenaUnitOutOfRange(objectGuid);
        }

        object->HandleOutOfRange(OUT_OF_RANGE_UPDATE);

        if (object->IsObjectLocked()) {
            object->SetDisablePending(1);
        } else {
            object->SetDisablePending(0);
            DisableObject(object);
        }
    }

    msg->m_read = read;

    for (uint32_t i = count; i; i--) {
        SmartGUID guid;
        *msg >> guid;

        if (guid == ClntObjMgrGetActivePlayer()) {
            continue;
        }

        CGObject_C* object = s_curMgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

        if (object && !object->IsObjectLocked()) {
            ObjDelete(object);
        }
    }

    CVehiclePassenger_C::ExecutePendingRescueTransitions();
}

static int32_t Packet_SMSG_UPDATE_OBJECT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t count;
    msg->Get(count);

    uint32_t read = msg->m_read;
    uint32_t index = 0;

    OBJECT_UPDATE_TYPE type = UPDATE_PARTIAL;
    msg->Get(reinterpret_cast<uint8_t&>(type));

    if (type == UPDATE_OUT_OF_RANGE) {
        UpdateOutOfRangeObjects(msg);
        index = 1;
    } else {
        msg->m_read = read;
    }

    int32_t result = 0;

#if defined(WOWDECOMP_ASSERTIONS)
    s_localPlayerUpdates = 0;
#endif
    if (ObjectUpdateFirstPass(index, msg, time, count)) {
        STORM_ASSERT(s_localPlayerUpdates <= 1);
        msg->m_read = read;
        result = ObjectUpdateSecondPass(msg, time, count);
    }

    for (uint32_t typeId = ID_ITEM; typeId < NUM_CLIENT_OBJECT_TYPES; typeId++) {
        ExpireOldObjects(120000, static_cast<OBJECT_TYPE_ID>(typeId));
    }

    return result;
}

// The most a packed update may unpack to.
static const uint32_t MAX_UNPACKED_UPDATE = 16 * 1024 * 1024;

static int32_t Packet_SMSG_COMPRESSED_UPDATE_OBJECT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t origSize;
    msg->Get(origSize);

    std::optional<std::vector<uint8_t>> buffer = SCompUnpackAnnounced(msg->bytes(msg->remaining()), origSize, MAX_UNPACKED_UPDATE);

    if (!buffer) {
        return 0;
    }

    STORM_ASSERT(buffer->size() == origSize);

    WDataStore data;
    data.PutData(buffer->data(), static_cast<uint32_t>(buffer->size()));
    data.m_read = 0;
    return Packet_SMSG_UPDATE_OBJECT(nullptr, SMSG_UPDATE_OBJECT, time, &data);
}

static int32_t Packet_SMSG_DESTROY_OBJECT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);

    uint8_t death;
    msg->Get(death);

    CGObject_C* object = s_curMgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (!object) {
        return 1;
    }

    if (death && (object->m_obj->m_type & TYPE_UNIT) && static_cast<CGUnit_C*>(object)->m_unit->unitFieldHealth > 0) {
        static_cast<CGUnit_C*>(object)->OnDeath();
    }

    object->HandleOutOfRange(OUT_OF_RANGE_DESTROYED);

    if (object->IsObjectLocked()) {
        object->SetDisablePending(1);
        return 1;
    }

    object->SetDisablePending(0);
    DisableObject(object);
    ObjDelete(object);
    return 1;
}

void ClntObjMgrInitialize() {
    STORM_ASSERT(s_curMgr);

    s_curMgr->m_realmConnection->SetMessageHandler(SMSG_UPDATE_OBJECT, Packet_SMSG_UPDATE_OBJECT, nullptr);
    s_curMgr->m_realmConnection->SetMessageHandler(SMSG_COMPRESSED_UPDATE_OBJECT, Packet_SMSG_COMPRESSED_UPDATE_OBJECT, nullptr);
    s_curMgr->m_realmConnection->SetMessageHandler(SMSG_DESTROY_OBJECT, Packet_SMSG_DESTROY_OBJECT, nullptr);
}

void ClntObjMgrInitializeStd(uint32_t mapId) {
    CGGameUI::SetLastInstanceTime(static_cast<int32_t>(time(nullptr)), CGGameUI::m_iCurrentMapID, mapId);

    STORM_ASSERT(g_clientConnection != NULL);
    STORM_ASSERT(s_curMgr == NULL);

    ObjectMgr* mgr = new (__FILE__, __LINE__) ObjectMgr(PLAYER_NORMAL);
    g_clientConnection->SetObjectManager(reinterpret_cast<ClntObjMgr*>(mgr));
    s_curMgr = mgr;
    STORM_ASSERT(s_curMgr);
    mgr->m_realmConnection = g_clientConnection;
    ClntObjMgrInitialize();
    s_curMgr->m_mapId = mapId;
    // Which models of creatures can be drawn changes with the map.
    CreatureLooks::ForgetMap();
}

void ClntObjMgrUnlockObject(WOWGUID guid, const char* fileName, int32_t lineNumber) {
    CGObject_C* object = s_curMgr->m_objects.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (!object) {
        return;
    }

    object->SetObjectLocked(0);

    if (object->IsObjectLocked() || !(object->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLE_PENDING)) {
        return;
    }

    object->HandleOutOfRange(OUT_OF_RANGE_UNLOCKED);

    if (object->IsObjectLocked()) {
        object->SetDisablePending(1);
    } else {
        object->SetDisablePending(0);
        DisableObject(object);
        ObjDelete(object);
    }
}

CGPlayer_C* ClntObjMgrGetActivePlayerObj() {
    return static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));
}

