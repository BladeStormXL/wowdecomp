#include "game/entities/game-objects/GameObject.h"
#include "game/entities/objects/MirrorCheck.h"
#include "game/entities/objects/Object.h"
#include "game/entities/game-objects/GameObject_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/items/Item_C.h"
#include <cmath>
#include <cstring>
#include "engine/base/CDataStore.h"
#include "engine/base/Handle.h"
#include "engine/base/Status.h"
#include "engine/base/Types.h"
#include "engine/console/ConsoleVar.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/models/M2Data.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/SysMessage.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/math/cmath.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/db/DBClient.h"
#include "game/data/cache/GameObjectStats_C.h"
#include "game/data/records/DestructibleModelDataRec.h"
#include "game/data/records/GameObjectDisplayInfoRec.h"
#include "game/data/records/SpellEffectCameraShakesRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/ui/world-overlay/WorldText.h"
#include "game/app/LoadingScreen.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/entities/game-objects/GameObjectDef.h"
#include "game/data/cache/GameObjectStats.h"
#include "game/entities/movement/MovementShared.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_AreaDamage.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_AuraGenerator.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_BarberChair.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Binder.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Button.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Camera.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_CapturePoint.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Chair.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Chest.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Door.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_DuelArbiter.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_DungeonDifficulty.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_FishingHole.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_FlagDrop.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_FlagStand.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Generic.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Goober.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Mailbox.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_MapObj.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_MiniGame.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_QuestGiver.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_SpellCaster.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_SpellFocus.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Text.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Transport.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_Trap.h"
#include "game/entities/game-objects/types/CGGameObject_C_Type_TrapDoor.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/effects/ObjectEffect.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/units/Unit_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/entities/movement/Passenger.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/inventory/ItemTextFrame.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/camera/Camera.h"
#include "game/ui/input/Cursor.h"
#include "game/ui/tooltips/Tooltip.h"
#include "game/world/queries/CWorldMath.h"
#include "game/world/time/FrameTime.h"
#include "game/world/map/CMap.h"
#include "game/world/map/MapEntity.h"
#include "game/world/World.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/framework/Types.h"
#include "game/data/records/MapRec.h"
#include "game/ui/input/Types.h"
#include "game/data/records/TransportAnimationRec.h"
#include "game/data/records/TransportRotationRec.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/C33Matrix.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/game-objects/GameObject.h"

// STATIC: 0x00AC5C1C
uint32_t CGGameObject::s_mirrorFieldIndex[CGGameObject::NUM_MIRROR_FIELDS] = {
    CGGameObjectData::FIELD_ID::GAMEOBJECT_FLAGS,
    CGGameObjectData::FIELD_ID::GAMEOBJECT_DYNAMIC,
    CGGameObjectData::FIELD_ID::GAMEOBJECT_BYTES_1,
    CGGameObjectData::FIELD_ID::GAMEOBJECT_END,
};

// VERIFY: 93fc90a3 auto
// OFFSET: 0x004D4300
uint32_t CGGameObject::DescriptorToMirrorOffset(uint32_t offset, uint32_t size, int32_t local, uint32_t base) {
    int32_t total = CGObject::TotalFieldsSaved();

    return (offset & 3) + 4 * (total + CGGameObject::GetSavedIndexFromDataIndex((offset - base) >> 2, (size + 3) >> 2, local));
}

// VERIFY: bd7b79e2 auto
// OFFSET: 0x004F55C0
uint32_t CGGameObject::GetSavedIndexFromDataIndex(uint32_t fieldIndex, uint32_t count, int32_t unused_local) {
#if defined(WOWDECOMP_ASSERTIONS)
    // Assertion builds only: the gameobjectmirror.h checks, see MirrorCheck.h.
    const CGFieldDescriptor* names = &s_gameObjectDescriptors[sizeof(CGObjectData) / sizeof(uint32_t)];
    const uint32_t numNames = ARRSIZE(s_gameObjectDescriptors) - sizeof(CGObjectData) / sizeof(uint32_t);
#endif

    for (uint32_t i = 0; i < ARRSIZE(CGGameObject::s_mirrorFieldIndex); i++) {
        if (CGGameObject::s_mirrorFieldIndex[i] == fieldIndex) {
#if defined(WOWDECOMP_ASSERTIONS)
            MirrorCheckSavedRange(CGGameObject::s_mirrorFieldIndex, ARRSIZE(CGGameObject::s_mirrorFieldIndex), i, fieldIndex, count, "gameobjectmirror.h", names, numNames, __FILE__, __LINE__);
#endif
            return i;
        }
    }

#if defined(WOWDECOMP_ASSERTIONS)
    MirrorReportUnmarked("gameobjectmirror.h", names, numNames, fieldIndex, __FILE__, __LINE__);
#endif
    (void)count;
    return CGGameObjectData::NUM_FIELDS;
}

// VERIFY: 9a0cff15 auto
// OFFSET: 0x004F55B0
int32_t CGGameObject::TotalFieldsSaved() {
    return CGObject::TotalFieldsSaved() + sizeof(CGGameObject::s_mirrorFieldIndex) / sizeof(CGGameObject::s_mirrorFieldIndex[0]);
}

// VERIFY: 9259c9d2 manual
// OFFSET: 0x004F55F0
void GenerateChairPoints(const C44Matrix& matrix, uint32_t slots, C3Vector* out, float offset) {
    STORM_ASSERT(out);
    STORM_ASSERT(slots);
    STORM_ASSERT(slots <= MAX_CHAIR_SLOTS);

    C3Vector point;
    point.x = 0.0f;
    point.y = -((static_cast<float>(slots) - 1.0f) * 0.5f);
    point.z = offset;

    for (; slots; slots--) {
        *out = point * matrix;
        point.y += 1.0f;
        out++;
    }
}
