#include "game/entities/units/Units.h"
#include <cstdint>
#include <cstring>
#include <new>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/base/ObjectAlloc.h"
#include "engine/base/Types.h"
#include "engine/console/ConsoleVar.h"
#include "engine/math/C3Vector.h"
#include "engine/math/cmath.h"
#include "engine/models/M2Model.h"
#include "engine/models/data/ModelData.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/db2/Animations.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/EnvironmentalDamageRec.h"
#include "game/data/records/ItemRec.h"
#include "game/data/records/MapRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/VehicleRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/data/db2/CreatureLooks.h"
#include "game/ecs/Ecs.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/Missile_C.h"
#include "game/entities/effects/ObjectEffect.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/objects/Object.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerDeath.h"
#include "game/entities/players/PlayerGroup.h"
#include "game/entities/players/PlayerLook.h"
#include "game/entities/players/PlayerQuests.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitCombatRound.h"
#include "game/entities/units/UnitCombat_C.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFacing.h"
#include "game/entities/units/UnitFieldChanges.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitMissileTrajectory_C.h"
#include "game/entities/units/UnitMissiles.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMovePackets.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitPower.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitThreats.h"
#include "game/entities/units/UnitTint.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/sound/SoundInterface2.h"
#include "game/sound/UnitSound_C.h"
#include "game/spells/NewerVisuals.h"
#include "game/spells/Spell_C.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/pvp/BattlefieldInfo.h"
#include "game/ui/unit-frames/TotemInfo.h"
#include "game/ui/world-overlay/NamePlateFrame.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/world/World.h"
#include "game/world/camera/Camera.h"
#include "game/world/camera/VehicleCamera_C.h"
#include "game/world/time/FrameTime.h"
#include "game/world/weather/MapWeather.h"

BOOL Units::s_initialized;

void Units::RegisterMirrorHandlers() {
    for (uint32_t offset = offsetof(CGUnitData, unitVirtualItemSlotId); offset < offsetof(CGUnitData, unitVirtualItemSlotId) + sizeof(CGUnitData::unitVirtualItemSlotId); offset += sizeof(uint32_t)) {
        ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offset, sizeof(uint32_t), VirtualItemIDMirrorHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldLevel), sizeof(uint32_t), UnitLevelUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_OBJECT, offsetof(CGObjectData, m_entryID), sizeof(uint32_t), UnitModeUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldHealth), sizeof(int32_t), UnitHealthUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);

    for (uint32_t offset = offsetof(CGUnitData, unitFieldMaxpower); offset < offsetof(CGUnitData, unitFieldMaxpower) + sizeof(CGUnitData::unitFieldMaxpower); offset += sizeof(uint32_t)) {
        ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offset - (offsetof(CGUnitData, unitFieldMaxpower) - offsetof(CGUnitData, unitFieldPower)), sizeof(uint32_t), UnitPowerUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
        ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offset, sizeof(uint32_t), UnitMaxPowerUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    }

    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, displayPower), sizeof(uint8_t), UnitDisplayPowerUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldAurastate), sizeof(uint32_t), AuraStateUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldFlags), sizeof(uint32_t), UnitFlagUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldFlags2), sizeof(uint32_t), UnitFlag2UpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, visFlags), sizeof(uint8_t), UnitVisFlagUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, pvpFlags), sizeof(uint8_t), UnitPvPFlagUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, animTier), sizeof(uint8_t), AnimTierChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldMountdisplayid), sizeof(uint32_t), MountDisplayIDUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldFactiontemplate), sizeof(uint32_t), UnitFactionUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldCharmedby), 2 * sizeof(WOWGUID), UnitCharmedUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldDisplayid), sizeof(uint32_t), DisplayIDUpdateHandler, nullptr, HANDLER_PRIORITY_HIGH, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, standState), sizeof(uint8_t), StandStateUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitNpcFlags), sizeof(uint32_t), NPCFlagsHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitNpcEmotestate), sizeof(uint32_t), EmoteStateUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldPetNameTimestamp), sizeof(uint32_t), PetNameChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitDynamicFlags), sizeof(uint32_t), DynamicFlagsChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldChannelObject), sizeof(WOWGUID) + sizeof(uint32_t), ChannelSpellOrObjectChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 1);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldPetnumber), sizeof(uint32_t), PetNumberChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_OBJECT, offsetof(CGObjectData, m_scale), sizeof(float), UnitScaleUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, sheatheState), sizeof(uint8_t), SheatheStateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldTarget), sizeof(WOWGUID), TargetChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldHoverheight), sizeof(float), HoverHeightChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
}

void Units::UnregisterMirrorHandlers() {
    for (uint32_t offset = offsetof(CGUnitData, unitVirtualItemSlotId); offset < offsetof(CGUnitData, unitVirtualItemSlotId) + sizeof(CGUnitData::unitVirtualItemSlotId); offset += sizeof(uint32_t)) {
        ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offset, VirtualItemIDMirrorHandler, nullptr);
    }

    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldLevel), UnitLevelUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_OBJECT, offsetof(CGObjectData, m_entryID), UnitModeUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldHealth), UnitHealthUpdateHandler, nullptr);

    for (uint32_t offset = offsetof(CGUnitData, unitFieldMaxpower); offset < offsetof(CGUnitData, unitFieldMaxpower) + sizeof(CGUnitData::unitFieldMaxpower); offset += sizeof(uint32_t)) {
        ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offset - (offsetof(CGUnitData, unitFieldMaxpower) - offsetof(CGUnitData, unitFieldPower)), UnitPowerUpdateHandler, nullptr);
        ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offset, UnitMaxPowerUpdateHandler, nullptr);
    }

    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, displayPower), UnitDisplayPowerUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldAurastate), AuraStateUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldFlags), UnitFlagUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldFlags2), UnitFlag2UpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, visFlags), UnitVisFlagUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, pvpFlags), UnitPvPFlagUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, animTier), AnimTierChangeHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldMountdisplayid), MountDisplayIDUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldFactiontemplate), UnitFactionUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldCharmedby), UnitCharmedUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldDisplayid), DisplayIDUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, standState), StandStateUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitNpcFlags), NPCFlagsHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitNpcEmotestate), EmoteStateUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldPetNameTimestamp), PetNameChangeHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitDynamicFlags), DynamicFlagsChangeHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldChannelObject), ChannelSpellOrObjectChangeHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldPetnumber), PetNumberChangeHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_OBJECT, offsetof(CGObjectData, m_scale), UnitScaleUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_OBJECT, offsetof(CGUnitData, sheatheState), SheatheStateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldHoverheight), HoverHeightChangeHandler, nullptr);
}

void Units::Initialize() {
    ClientServices::SetMessageHandler(MSG_MOVE_START_FORWARD, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_START_BACKWARD, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_STOP, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_START_STRAFE_LEFT, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_START_STRAFE_RIGHT, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_STOP_STRAFE, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_START_ASCEND, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_START_DESCEND, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_STOP_ASCEND, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_JUMP, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_START_TURN_LEFT, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_START_TURN_RIGHT, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_STOP_TURN, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_START_PITCH_UP, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_START_PITCH_DOWN, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_STOP_PITCH, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_RUN_MODE, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_WALK_MODE, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_TELEPORT, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_FACING, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_PITCH, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_TOGGLE_COLLISION_CHEAT, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_GRAVITY_CHNG, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_RUN_SPEED, Units::HandleSpeedChangePacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_RUN_BACK_SPEED, Units::HandleSpeedChangePacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_WALK_SPEED, Units::HandleSpeedChangePacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_SWIM_SPEED, Units::HandleSpeedChangePacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_SWIM_BACK_SPEED, Units::HandleSpeedChangePacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_FLIGHT_SPEED, Units::HandleSpeedChangePacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_FLIGHT_BACK_SPEED, Units::HandleSpeedChangePacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_TURN_RATE, Units::HandleSpeedChangePacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_PITCH_RATE, Units::HandleSpeedChangePacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_SET_COLLISION_HGT, Units::HandleSpeedChangePacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_ROOT, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_UNROOT, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_START_SWIM, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_STOP_SWIM, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_START_SWIM_CHEAT, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_STOP_SWIM_CHEAT, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_HEARTBEAT, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_FALL_LAND, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_UPDATE_CAN_FLY, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_UPDATE_CAN_TRANSITION_BETWEEN_SWIM_AND_FLY, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_TELEPORT_ACK, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_TIME_SKIPPED, Packet_MSG_MOVE_TIME_SKIPPED, nullptr);
    ClientServices::SetMessageHandler(SMSG_ON_MONSTER_MOVE, Units::HandleMonsterMovePacket, nullptr);
    ClientServices::SetMessageHandler(SMSG_MONSTER_MOVE_TRANSPORT, Units::HandleMonsterMovePacket, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_RUN_SPEED_CHANGE, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_RUN_BACK_SPEED_CHANGE, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_SWIM_SPEED_CHANGE, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_SWIM_BACK_SPEED_CHANGE, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_FLIGHT_SPEED_CHANGE, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_FLIGHT_BACK_SPEED_CHANGE, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_WALK_SPEED_CHANGE, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_TURN_RATE_CHANGE, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_PITCH_RATE_CHANGE, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_MOVE_ROOT, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_MOVE_UNROOT, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SET_WATER_WALK, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SET_LAND_WALK, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SET_FEATHER_FALL, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SET_NORMAL_FALL, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SET_HOVERING, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_UNSET_HOVERING, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_DISABLE_GRAVITY, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_ENABLE_GRAVITY, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SET_COLLISION_HGT, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SET_CAN_FLY, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_UNSET_CAN_FLY, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_ENABLE_TRANSITION_BETWEEN_SWIM_AND_FLY, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_DISABLE_TRANSITION_BETWEEN_SWIM_AND_FLY, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_KNOCK_BACK, Packet_MoveMode, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOUNT_SPECIAL_ANIM, Packet_SMSG_MOUNTSPECIAL_ANIM, nullptr);
    ClientServices::SetMessageHandler(SMSG_AI_REACTION, Packet_SMSG_AI_REACTION, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_KNOCK_BACK, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_HOVER, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_FEATHER_FALL, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(MSG_MOVE_WATER_WALK, Units::HandleMovementPacket, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_ACTION_SOUND, Packet_SMSG_PET_ACTION_SOUND, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_DISMISS_SOUND, Packet_SMSG_PET_DISMISS_SOUND, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_ROOT, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_DISABLE_GRAVITY, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_ENABLE_GRAVITY, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_UNROOT, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_FEATHER_FALL, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_NORMAL_FALL, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_HOVER, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_UNSET_HOVER, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_WATER_WALK, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_LAND_WALK, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_START_SWIM, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_STOP_SWIM, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_RUN_MODE, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_WALK_MODE, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_FLYING, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_UNSET_FLYING, Packet_SplineMoveEffect, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_RUN_SPEED, Packet_SplineSpeedChange, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_RUN_BACK_SPEED, Packet_SplineSpeedChange, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_SWIM_SPEED, Packet_SplineSpeedChange, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_SWIM_BACK_SPEED, Packet_SplineSpeedChange, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_FLIGHT_SPEED, Packet_SplineSpeedChange, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_FLIGHT_BACK_SPEED, Packet_SplineSpeedChange, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_WALK_BACK_SPEED, Packet_SplineSpeedChange, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_TURN_RATE, Packet_SplineSpeedChange, nullptr);
    ClientServices::SetMessageHandler(SMSG_MOVE_SPLINE_SET_PITCH_RATE, Packet_SplineSpeedChange, nullptr);
    ClientServices::SetMessageHandler(SMSG_STAND_STATE_UPDATE, Packet_SMSG_STANDSTATE_UPDATE, nullptr);
    ClientServices::SetMessageHandler(SMSG_COMPRESSED_MOVES, Packet_SMSG_COMPRESSED_MOVES, nullptr);
    ClientServices::SetMessageHandler(SMSG_MULTIPLE_MOVES, Packet_SMSG_MULTIPLE_MOVES, nullptr);
    ClientServices::SetMessageHandler(SMSG_CONTROL_UPDATE, Packet_SMSG_CLIENT_CONTROL_UPDATE, nullptr);
    ClientServices::SetMessageHandler(SMSG_FLIGHT_SPLINE_SYNC, Packet_SMSG_FLIGHT_SPLINE_SYNC, nullptr);
    ClientServices::SetMessageHandler(SMSG_AURA_UPDATE_ALL, Packet_AuraUpdate, nullptr);
    ClientServices::SetMessageHandler(SMSG_AURA_UPDATE, Packet_AuraUpdate, nullptr);
    ClientServices::SetMessageHandler(SMSG_DISMOUNT, Packet_SMSG_DISMOUNT, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_LIST, Packet_SMSG_LOOT_LIST, nullptr);
    ClientServices::SetMessageHandler(SMSG_MIRRORIMAGE_DATA, Packet_SMSG_MIRRORIMAGE_DATA, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_DISPLAY_UPDATE, Packet_SMSG_FORCE_DISPLAY_UPDATE, nullptr);
    ClientServices::SetMessageHandler(SMSG_CANCEL_AUTO_REPEAT, Packet_SMSG_CANCEL_AUTO_REPEAT, nullptr);
    ClientServices::SetMessageHandler(SMSG_HEALTH_UPDATE, Packet_SMSG_HEALTH_UPDATE, nullptr);
    ClientServices::SetMessageHandler(SMSG_POWER_UPDATE, Packet_SMSG_POWER_UPDATE, nullptr);
    ClientServices::SetMessageHandler(SMSG_HIGHEST_THREAT_UPDATE, Packet_ThreatUpdate, nullptr);
    ClientServices::SetMessageHandler(SMSG_THREAT_UPDATE, Packet_ThreatUpdate, nullptr);
    ClientServices::SetMessageHandler(SMSG_THREAT_REMOVE, Packet_SMSG_THREAT_REMOVE, nullptr);
    ClientServices::SetMessageHandler(SMSG_THREAT_CLEAR, Packet_SMSG_THREAT_CLEAR, nullptr);
    ClientServices::SetMessageHandler(SMSG_PRE_RESSURECT, Packet_SMSG_PRE_RESURRECT, nullptr);
    ClientServices::SetMessageHandler(SMSG_PLAYER_VEHICLE_DATA, Packet_SMSG_PLAYER_VEHICLE_DATA, nullptr);
    ClientServices::SetMessageHandler(SMSG_MULTIPLE_PACKETS_2, Packet_SMSG_MULTIPLE_PACKETS, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCE_ANIM, Packet_SMSG_UNKNOWN_1240, nullptr);
    UnitSoundInitialize();
    Spell_C_Initialize();
    UnitCombatClientInitialize();
    Units::RegisterMirrorHandlers();
    Units::CacheEmoteRecords();

    memset(g_environmentalDamageVisualKits, 0, sizeof(g_environmentalDamageVisualKits));

    int32_t index = g_environmentalDamageDB.GetNumRecords();

    while (index--) {
        EnvironmentalDamageRec* rec = g_environmentalDamageDB.GetRecordByIndex(index);

        if (static_cast<uint32_t>(rec->m_enumID) < sizeof(g_environmentalDamageVisualKits) / sizeof(g_environmentalDamageVisualKits[0])) {
            g_environmentalDamageVisualKits[rec->m_enumID] = rec->m_visualkitID;
        }
    }

    Units::s_trackingType = TRACKTYPE_NONE;
    Units::s_trackingStuckCount = 0;
    Units::s_pendingAttackTarget = WOWGUID();
    Units::s_pendingLootTarget = WOWGUID();
    Units::s_pendingUseObject = WOWGUID();
    Units::s_pendingSkinTarget = WOWGUID();
    Units::s_pendingInteractTarget = WOWGUID();
    Units::s_activeMover = WOWGUID();
    CMissile::Initialize();
    CVehicle_C::InitSystem();
    CVehiclePassenger_C::InitSystem();
    CVehicleCamera_C::InitSystem();
    Units::InitMissileTrajectorySystem();
    Units::VehiclePassengerInitWorldCameraState();
    Units::s_unitThreatPool = new (__FILE__, __LINE__) UnitThreatHeap{ ObjectAllocAddHeap(sizeof(UnitThreat), 16, "Unit Threat", true) };
    Units::s_deferredClientControlUpdateGUID = WOWGUID();
    Units::s_deferredClientControlUpdateState = 0;
    Units::s_initialized = 1;
}

void Units::Shutdown() {
    Units::s_initialized = 0;
    CMissile::RemoveMissiles();
    ClientServices::ClearMessageHandler(MSG_MOVE_START_FORWARD);
    ClientServices::ClearMessageHandler(MSG_MOVE_START_BACKWARD);
    ClientServices::ClearMessageHandler(MSG_MOVE_STOP);
    ClientServices::ClearMessageHandler(MSG_MOVE_START_STRAFE_LEFT);
    ClientServices::ClearMessageHandler(MSG_MOVE_START_STRAFE_RIGHT);
    ClientServices::ClearMessageHandler(MSG_MOVE_STOP_STRAFE);
    ClientServices::ClearMessageHandler(MSG_MOVE_START_ASCEND);
    ClientServices::ClearMessageHandler(MSG_MOVE_START_DESCEND);
    ClientServices::ClearMessageHandler(MSG_MOVE_STOP_ASCEND);
    ClientServices::ClearMessageHandler(MSG_MOVE_JUMP);
    ClientServices::ClearMessageHandler(MSG_MOVE_START_TURN_LEFT);
    ClientServices::ClearMessageHandler(MSG_MOVE_START_TURN_RIGHT);
    ClientServices::ClearMessageHandler(MSG_MOVE_STOP_TURN);
    ClientServices::ClearMessageHandler(MSG_MOVE_START_PITCH_UP);
    ClientServices::ClearMessageHandler(MSG_MOVE_START_PITCH_DOWN);
    ClientServices::ClearMessageHandler(MSG_MOVE_STOP_PITCH);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_RUN_MODE);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_WALK_MODE);
    ClientServices::ClearMessageHandler(MSG_MOVE_TELEPORT);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_FACING);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_PITCH);
    ClientServices::ClearMessageHandler(MSG_MOVE_TOGGLE_COLLISION_CHEAT);
    ClientServices::ClearMessageHandler(MSG_MOVE_GRAVITY_CHNG);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_RUN_SPEED);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_RUN_BACK_SPEED);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_WALK_SPEED);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_SWIM_SPEED);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_SWIM_BACK_SPEED);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_FLIGHT_SPEED);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_FLIGHT_BACK_SPEED);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_TURN_RATE);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_PITCH_RATE);
    ClientServices::ClearMessageHandler(MSG_MOVE_SET_COLLISION_HGT);
    ClientServices::ClearMessageHandler(MSG_MOVE_ROOT);
    ClientServices::ClearMessageHandler(MSG_MOVE_UNROOT);
    ClientServices::ClearMessageHandler(MSG_MOVE_START_SWIM);
    ClientServices::ClearMessageHandler(MSG_MOVE_STOP_SWIM);
    ClientServices::ClearMessageHandler(MSG_MOVE_START_SWIM_CHEAT);
    ClientServices::ClearMessageHandler(MSG_MOVE_STOP_SWIM_CHEAT);
    ClientServices::ClearMessageHandler(MSG_MOVE_HEARTBEAT);
    ClientServices::ClearMessageHandler(MSG_MOVE_FALL_LAND);
    ClientServices::ClearMessageHandler(MSG_MOVE_UPDATE_CAN_FLY);
    ClientServices::ClearMessageHandler(MSG_MOVE_UPDATE_CAN_TRANSITION_BETWEEN_SWIM_AND_FLY);
    ClientServices::ClearMessageHandler(MSG_MOVE_TELEPORT_ACK);
    ClientServices::ClearMessageHandler(MSG_MOVE_TIME_SKIPPED);
    ClientServices::ClearMessageHandler(SMSG_ON_MONSTER_MOVE);
    ClientServices::ClearMessageHandler(SMSG_MONSTER_MOVE_TRANSPORT);
    ClientServices::ClearMessageHandler(SMSG_FORCE_RUN_SPEED_CHANGE);
    ClientServices::ClearMessageHandler(SMSG_FORCE_RUN_BACK_SPEED_CHANGE);
    ClientServices::ClearMessageHandler(SMSG_FORCE_SWIM_SPEED_CHANGE);
    ClientServices::ClearMessageHandler(SMSG_FORCE_SWIM_BACK_SPEED_CHANGE);
    ClientServices::ClearMessageHandler(SMSG_FORCE_FLIGHT_SPEED_CHANGE);
    ClientServices::ClearMessageHandler(SMSG_FORCE_FLIGHT_BACK_SPEED_CHANGE);
    ClientServices::ClearMessageHandler(SMSG_FORCE_WALK_SPEED_CHANGE);
    ClientServices::ClearMessageHandler(SMSG_FORCE_TURN_RATE_CHANGE);
    ClientServices::ClearMessageHandler(SMSG_FORCE_PITCH_RATE_CHANGE);
    ClientServices::ClearMessageHandler(SMSG_FORCE_MOVE_ROOT);
    ClientServices::ClearMessageHandler(SMSG_FORCE_MOVE_UNROOT);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SET_WATER_WALK);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SET_LAND_WALK);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SET_FEATHER_FALL);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SET_NORMAL_FALL);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SET_HOVERING);
    ClientServices::ClearMessageHandler(SMSG_MOVE_UNSET_HOVERING);
    ClientServices::ClearMessageHandler(SMSG_MOVE_DISABLE_GRAVITY);
    ClientServices::ClearMessageHandler(SMSG_MOVE_ENABLE_GRAVITY);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SET_COLLISION_HGT);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SET_CAN_FLY);
    ClientServices::ClearMessageHandler(SMSG_MOVE_UNSET_CAN_FLY);
    ClientServices::ClearMessageHandler(SMSG_MOVE_ENABLE_TRANSITION_BETWEEN_SWIM_AND_FLY);
    ClientServices::ClearMessageHandler(SMSG_MOVE_DISABLE_TRANSITION_BETWEEN_SWIM_AND_FLY);
    ClientServices::ClearMessageHandler(SMSG_MOVE_KNOCK_BACK);
    ClientServices::ClearMessageHandler(SMSG_MOUNT_SPECIAL_ANIM);
    ClientServices::ClearMessageHandler(SMSG_AI_REACTION);
    ClientServices::ClearMessageHandler(MSG_MOVE_KNOCK_BACK);
    ClientServices::ClearMessageHandler(MSG_MOVE_HOVER);
    ClientServices::ClearMessageHandler(MSG_MOVE_FEATHER_FALL);
    ClientServices::ClearMessageHandler(MSG_MOVE_WATER_WALK);
    ClientServices::ClearMessageHandler(SMSG_PET_ACTION_SOUND);
    ClientServices::ClearMessageHandler(SMSG_PET_DISMISS_SOUND);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_ROOT);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_DISABLE_GRAVITY);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_ENABLE_GRAVITY);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_UNROOT);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_FEATHER_FALL);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_NORMAL_FALL);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_HOVER);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_UNSET_HOVER);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_WATER_WALK);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_LAND_WALK);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_START_SWIM);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_STOP_SWIM);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_RUN_MODE);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_WALK_MODE);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_FLYING);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_UNSET_FLYING);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_RUN_SPEED);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_RUN_BACK_SPEED);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_SWIM_SPEED);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_SWIM_BACK_SPEED);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_FLIGHT_SPEED);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_FLIGHT_BACK_SPEED);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_WALK_BACK_SPEED);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_TURN_RATE);
    ClientServices::ClearMessageHandler(SMSG_MOVE_SPLINE_SET_PITCH_RATE);
    ClientServices::ClearMessageHandler(SMSG_STAND_STATE_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_COMPRESSED_MOVES);
    ClientServices::ClearMessageHandler(SMSG_MULTIPLE_MOVES);
    ClientServices::ClearMessageHandler(SMSG_CONTROL_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_FLIGHT_SPLINE_SYNC);
    ClientServices::ClearMessageHandler(SMSG_AURA_UPDATE_ALL);
    ClientServices::ClearMessageHandler(SMSG_AURA_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_DISMOUNT);
    ClientServices::ClearMessageHandler(SMSG_LOOT_LIST);
    ClientServices::ClearMessageHandler(SMSG_MIRRORIMAGE_DATA);
    ClientServices::ClearMessageHandler(SMSG_FORCE_DISPLAY_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_CANCEL_AUTO_REPEAT);
    ClientServices::ClearMessageHandler(SMSG_HEALTH_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_POWER_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_HIGHEST_THREAT_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_THREAT_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_THREAT_REMOVE);
    ClientServices::ClearMessageHandler(SMSG_THREAT_CLEAR);
    ClientServices::ClearMessageHandler(SMSG_PRE_RESSURECT);
    ClientServices::ClearMessageHandler(SMSG_PLAYER_VEHICLE_DATA);
    ClientServices::ClearMessageHandler(SMSG_MULTIPLE_PACKETS_2);
    ClientServices::ClearMessageHandler(SMSG_FORCE_ANIM);
    UnitSoundShutdown();
    Spell_C_Destroy();
    UnitCombatClientShutdown();
    Units::UnregisterMirrorHandlers();

    if (Units::s_unitThreatPool) {
        delete Units::s_unitThreatPool;
        Units::s_unitThreatPool = nullptr;
    }
}

float Units::GetDistanceToPos(Unit unit, const C3Vector& pos) {
    C3Vector position = unit->GetPosition();
    float dy = position.y - pos.y;
    float dz = position.z - pos.z;
    float dx = position.x - pos.x;
    return dx * dx + dz * dz + dy * dy;
}

VehicleRec* Units::GetVehicleRec(Unit unit) {
    if (unit.State().m_vehicle) {
        return unit.State().m_vehicle->m_vehicleRec;
    }

    return nullptr;
}

VehicleSeatRec* Units::GetVehicleSeatRec(Unit unit, uint8_t seat) {
    if (unit.State().m_vehicle) {
        return unit.State().m_vehicle->GetVehicleSeatRec(seat);
    }

    return nullptr;
}

void Units::FreeComponent(Unit unit) {
    if (unit.State().m_appearance->m_characterComponent) {
        CCharacterComponent::FreeComponent(unit.State().m_appearance->m_characterComponent);
        unit.State().m_appearance->m_characterComponent = nullptr;
        unit.State().m_clientFlags = (unit.State().m_clientFlags & ~(UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MIRROR_IMAGE_DATA_PENDING | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING)) | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING;
    }
}

const char* Units::GetFrameScriptText(Unit unit, const char* token, int32_t count) {
    UNIT_SEX sex;

    if (Units::IsActivePlayer(unit)) {
        sex = static_cast<UNIT_SEX>(Player::From(unit).PlayerData().sex);
    } else {
        sex = static_cast<UNIT_SEX>(unit.Fields().sex);
    }

    return FrameScript_GetText(token, count, sex == UNITSEX_FEMALE ? GENDER_FEMALE : GENDER_MALE);
}

// The same text for a caller that formats it.
const char* Units::GetFrameScriptFormat(Unit unit, const char* token, int32_t count) {
    bool female = Units::IsActivePlayer(unit) ? Player::From(unit).PlayerData().sex == UNITSEX_FEMALE : unit.Fields().sex == UNITSEX_FEMALE;
    return FrameScript_GetFormat(token, count, female ? GENDER_FEMALE : GENDER_MALE);
}

BOOL Packet_SMSG_UNKNOWN_1240(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    char text[512];
    msg->Get(guid.m_guid);
    msg->GetString(text, sizeof(text));
    return TRUE;
}

bool UnitBase::IsTransport(const CGObject_C& object) {
    return true;
}

bool UnitBase::IsDeadOrGhost(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return unit.Fields().unitFieldHealth <= 0;
}

constinit const UnitBehaviour g_unitBehaviour;

void Units::Born(CGObject_C* object, const CClientObjCreate& create, PlayerState* player) {
    Unit unit = Unit::Of(*object);
    unit->m_behaviour = &g_unitBehaviour;

    // What the client keeps of the unit lives in boxes of its entity, which frees them once the destructor of the object
    // is done. Their addresses never change. A unit without entity frees them itself.
    UnitState* state = player ? player : new UnitState();
    state->m_power.m_predictedHealth = unit.Fields().unitFieldHealth;
    unit->m_state = state;
    AttachObjectBox(*unit, player ? Ecs::BOX_PLAYER : Ecs::BOX_UNIT, state);

    state->m_movement = new CMovement_C(create.move.status.position, create.move.status.facing, unit->m_obj->m_guid, unit);
    AttachObjectBox(*unit, Ecs::BOX_MOVEMENT, state->m_movement);
    unit->m_place = state->m_movement;

    state->m_appearance = new UnitAppearance();
    state->m_appearance->m_previousSheatheState = static_cast<WEAPONMODE>(unit.Fields().sheatheState);
    state->m_appearance->m_sheatheState = static_cast<WEAPONMODE>(unit.Fields().sheatheState);
    AttachObjectBox(*unit, Ecs::BOX_APPEARANCE, state->m_appearance);

    state->m_facing = new UnitFacing();
    state->m_facing->m_renderFacing = state->m_movement->GetRawFacing();
    AttachObjectBox(*unit, Ecs::BOX_FACING, state->m_facing);

    Units::SetClientInitData(unit, create, false);

    if (static_cast<float>(unit.Fields().unitFieldHealth) / static_cast<int32_t>(unit.Fields().unitFieldMaxhealth) < 0.2f && unit.Fields().unitFieldHealth > 0 && state->m_appearance->m_bloodRec) {
        state->m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOW_HEALTH_BLOOD_POOL;
    }

    state->m_fight.m_targetChangeTime = FrameTime::s_curTimeMs - 1000;

    Units::InitPredictedPower(unit);

    for (int32_t i = 0; i < NUM_VIRTUAL_MONSTER_SLOTS; i++) {
        ItemRec* rec = g_itemDB.GetRecord(unit.Fields().unitVirtualItemSlotId[i]);
        CGUnitVirtualItem item;

        if (rec) {
            unit.State().m_weapons.m_virtualItemDisplayId[i] = rec->m_displayInfoID;
            item.m_classID = rec->m_classID;
            item.m_subclassID = rec->m_subclassID;
            item.m_soundOverrideSubclassID = rec->m_soundOverrideSubclassID;
            item.m_material = rec->m_material;
            item.m_inventoryType = rec->m_inventoryType;
            item.m_sheatheType = rec->m_sheatheType;
        } else {
            item.m_classID = 0;
            item.m_subclassID = 0;
            item.m_soundOverrideSubclassID = 0;
            item.m_material = 0;
            item.m_inventoryType = INVTYPE_NON_EQUIP;
            item.m_sheatheType = 0;
            unit.State().m_weapons.m_virtualItemDisplayId[i] = 0;
        }

        item.m_pad[0] = 0;
        item.m_pad[1] = 0;
        unit.State().m_weapons.m_virtualItem[i] = item;
    }

    Units::RefreshDataPointers(unit);

    if (create.updateFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_SELF) {
        Units::InitializeActivePlayerComponent(unit);
    }
}

void Units::SetClientInitData(Unit unit, const CClientObjCreate& create, bool reenable) {
    unit.State().m_fight.m_combat.SetClientInitData(create);

    if (create.updateFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_VEHICLE) {
        Units::CreateVehicleData(unit, &create, create.vehicleId);
    }

    if (reenable) {
        return;
    }

    BOOL activePlayer = create.updateFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_SELF;
    Units::SetUpdateInfo(unit, create.move, activePlayer);

    if (create.updateFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_SELF) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FALL_UPDATE_PENDING;
        Weather* weather = World::s_weather;
        C3Vector position = unit->GetPosition();
        weather->m_positionX = position.x;
        weather->m_positionY = position.y;
        weather->m_positionZ = position.z;
    }

    if (create.updateFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_NO_BIRTH_ANIM) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SUPPRESS_SPECIAL_IDLE_ANIM;
    }
}

void Units::RefreshDataPointers(Unit unit) {
    const int32_t displayId = Units::GetLookId(unit);
    unit.State().m_appearance->m_displayInfo = CreatureLooks::FindDisplay(displayId);

    if (!unit.State().m_appearance->m_displayInfo) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "NOUNITDISPLAYID|%d|%s", displayId, Units::GetUnitName(unit, nullptr, 1));
        unit.State().m_appearance->m_displayInfo = CreatureLooks::First().display;
    }

    STORM_ASSERT(unit.State().m_appearance->m_displayInfo);

    const CreatureDisplayRow* displayInfo = unit.State().m_appearance->m_displayInfo;
    unit.State().m_appearance->m_displayInfoExtra = CreatureLooks::ExtraOf(displayInfo);

    // The race and the sex of a DBC row are indexes into the tables of the looks of characters: a row that names a
    // race the client has no row for, or a sex it does not know, is taken as no row. Those of a newer row have a model.
    if (unit.State().m_appearance->m_displayInfoExtra && !CreatureLooks::IsNewer(*unit.State().m_appearance->m_displayInfoExtra) && (!g_chrRacesDB.GetRecord(unit.State().m_appearance->m_displayInfoExtra->raceId) || unit.State().m_appearance->m_displayInfoExtra->sexId >= UNITSEX_NONE)) {
        unit.State().m_appearance->m_displayInfoExtra = nullptr;
    }

    const CreatureModelRow* modelData = Units::ModelOfLook(unit, *displayInfo);
    unit.State().m_appearance->m_modelData = modelData;
    STORM_ASSERT(unit.State().m_appearance->m_modelData);

    // The sounds and the blood are those the DBC files give the look: the newer files name rows of tables the
    // client does not read.
    const CreatureDisplayRow* stockDisplay = CreatureLooks::Stock(displayInfo);
    const CreatureModelRow* stockModel = CreatureLooks::Stock(displayInfo, modelData);
    unit.State().m_appearance->m_soundData = stockDisplay ? g_creatureSoundDataDB.GetRecord(stockDisplay->soundId) : nullptr;

    if (!unit.State().m_appearance->m_soundData) {
        unit.State().m_appearance->m_soundData = stockModel ? g_creatureSoundDataDB.GetRecord(stockModel->soundId) : nullptr;
    }

    unit.State().m_appearance->m_bloodRec = stockDisplay ? g_unitBloodLevelsDB.GetRecord(stockDisplay->bloodId) : nullptr;

    if (!unit.State().m_appearance->m_bloodRec) {
        unit.State().m_appearance->m_bloodRec = stockModel ? g_unitBloodLevelsDB.GetRecord(stockModel->bloodId) : nullptr;

        if (!unit.State().m_appearance->m_bloodRec) {
            unit.State().m_appearance->m_bloodRec = g_unitBloodLevelsDB.GetRecordByIndex(0);
        }
    }

    STORM_ASSERT(unit.State().m_appearance->m_bloodRec);

    if (unit->m_obj->m_type == (TYPE_UNIT | TYPE_OBJECT)) {
        unit.State().m_stats = g_creatureDBCache.GetRecord(unit->m_obj->m_entryID, unit->m_obj->m_guid, &CreatureQueryCallback, nullptr, false);
    }

    if (unit.Fields().unitFieldNativedisplayid == unit.Fields().unitFieldDisplayid) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_USING_NATIVE_DISPLAY;
    } else {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_USING_NATIVE_DISPLAY;
    }

    if (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::NO_TORSO_SPLIT) {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_NO_TORSO_SPLIT;
    } else {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_NO_TORSO_SPLIT;
    }

    if (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::DISABLE_HIGHLIGHT) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HIGHLIGHT_SUPPRESSED;
    } else {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HIGHLIGHT_SUPPRESSED;
    }
}

void Units::InitializeActivePlayerComponent(Unit unit) {
    CCharacterComponent* component = CCharacterComponent::m_activePlayerComponent;

    if (!component) {
        return;
    }

    if (unit.State().m_appearance->m_modelData && (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL) && Players::s_displayId == unit.Fields().unitFieldDisplayid) {
        Units::SetCharacterModel(unit, CCharacterComponent::m_activePlayerComponent->m_data.model2);
        unit.State().m_appearance->m_characterComponent = component;
        CCharacterComponent::m_activePlayerComponent = nullptr;
        component->Follow(Units::SubjectOf(unit));
    } else {
        CCharacterComponent::FreeComponent(CCharacterComponent::m_activePlayerComponent);
        CCharacterComponent::m_activePlayerComponent = nullptr;
    }
}

void Units::PostInit(Unit unit, uint32_t time, const CClientObjCreate& create, bool reenable) {
    unit.State().m_movement->UpdateTransportStatus(create);
    unit.State().m_appearance->m_modelScale = Units::GetModelScale(unit, unit.Fields().unitFieldDisplayid);

    if (!(unit->m_obj->m_type & TYPE_PLAYER)) {
        Units::OnMoveUpdate(unit, time, 1, 1);
    }

    Units::UpdateSelectionRadius(unit);
    unit->UpdateEffectAttachments();
    unit->PostInit(time, create, reenable);
    Units::VehiclePassengerInit(unit);
    MovementUpdateCameraYaw(unit->m_obj->m_guid, unit.State().m_movement->GetTransportGUID());

    STORM_ASSERT(Units::GetCharacterModel(unit));

    CM2Model* model = Units::GetCharacterModel(unit);
    model->SetSequenceCallback(&Units::AnimEndCallback, unit->m_obj->m_guid.m_guid);
    model->SetEventCallback(&Units::AnimEventCallback, unit->m_obj->m_guid.m_guid);

    if (unit.State().m_appearance->m_displayInfo) {
        CCharacterComponent::ApplyMonsterGeosets(unit->m_worldModel, unit.State().m_appearance->m_displayInfo);
        CCharacterComponent::ReplaceMonsterSkin(unit->m_worldModel, unit.State().m_appearance->m_displayInfo, unit.State().m_appearance->m_modelData);

        if (unit.State().m_appearance->m_modelData) {
            unit->m_worldModel->m_runtimeFlags = (unit->m_worldModel->m_runtimeFlags & ~M2_FLAGS::M2_FORCE_PROJECTED_TEXTURES) | ((unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::FORCE_PROJECTED_TEXTURES) ? M2_FLAGS::M2_FORCE_PROJECTED_TEXTURES : M2_FLAGS::M2_NONE);
        }
    }

    Units::SetMountDisplayId(unit, unit.Fields().unitFieldMountdisplayid);

    STORM_ASSERT(unit.State().m_appearance->m_modelData);

    const CreatureModelRow* modelData = unit.State().m_appearance->m_modelData;
    const CreatureModelRow* stockModel = CreatureLooks::Stock(unit.State().m_appearance->m_displayInfo, modelData);
    unit.State().m_steps.m_footprintTextureId = stockModel ? stockModel->footprintTextureId : 0;
    unit.State().m_steps.m_footprintLength = modelData->footprintTextureWidth * 0.027777778f;
    unit.State().m_steps.m_footprintWidth = modelData->footprintTextureLength * 0.027777778f;
    unit.State().m_steps.m_footprintParticleScale = modelData->footprintParticleScale;

    Units::CheckLoopSound(unit);

    if ((create.updateFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_SELF) && unit.State().m_appearance->m_modelData && (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL) && Players::s_displayId == unit.Fields().unitFieldDisplayid && unit.State().m_appearance->m_characterComponent) {
        unit.State().m_clientFlags &= ~(UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MIRROR_IMAGE_DATA_PENDING | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING);
        unit.State().m_appearance->m_characterComponent->Follow(Units::SubjectOf(unit));
        Players::RefreshVisibleItems(Player::From(unit));
    } else {
        if (unit.State().m_appearance->m_characterComponent) {
            CCharacterComponent::FreeComponent(unit.State().m_appearance->m_characterComponent);
            unit.State().m_appearance->m_characterComponent = nullptr;
            unit.State().m_clientFlags = (unit.State().m_clientFlags & ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MIRROR_IMAGE_DATA_PENDING) | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING;
        }

        unit.State().m_clientFlags = (unit.State().m_clientFlags & ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MIRROR_IMAGE_DATA_PENDING) | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING;
    }

    Units::UpdateUnitCollisionBox(unit, 1, 1);

    ChrRacesRec* race = g_chrRacesDB.GetRecord(unit.Fields().raceID);

    if (race) {
        unit.State().m_water.m_splashSoundKitId = race->m_SplashSoundID;
    }

    unit.State().m_facing->m_smoothTarget.m_value = CMath::normalizeangle0to2pi_(unit->GetRawFacing());
    unit.State().m_facing->m_smoothTarget.m_velocity = 0.0f;
    for (uint32_t i = 0; i < NUM_SAVED_FACING_DELTAS; i++) {
        unit.State().m_facing->m_turnDelta[i] = 0.0f;
    }
    unit->Animate(0.0f);

    if (unit.Fields().unitFieldHealth > 0) {
        if (static_cast<int32_t>(unit.Fields().unitFieldMountdisplayid) > 0) {
            Units::CreateUnitMount(unit, 1, 1);
        }
    } else {
        unit.State().m_loot.m_lootableTime = time;
        unit->ClearEffectList(0);
        Units::ShowLootEffect(unit);
    }

    int32_t groundType;

    if (!ClntObjMgrGetPlayerType() && World::QueryGroundType(unit->m_worldObject, &groundType)) {
        unit.State().m_steps.m_terrainTypeId = groundType;
    }

    Units::UpdateScriptRegistration(unit);

    Units::RecreateNamePlate(unit);
    Units::UpdateBreathState(unit, FrameTime::s_curTimeMs);
    Units::UpdateChannelEffects(unit);

    if (!unit->ShouldFadeIn()) {
        unit->m_fade->m_fadeDuration = 0;
        unit->m_fade->m_alpha = unit->m_fade->m_fadeEndAlpha;
    }

    unit.State().m_animation.m_animTier = unit.Fields().animTier;
    unit.State().m_movement->UpdateHoverState(unit.State().m_animation.m_animTier == ANIM_TIER_HOVER, 0);
    unit.State().m_movement->m_hoverHeight = unit.Fields().unitFieldHoverheight;
    Units::CreateOrDestroyObjectEffectManager(unit);

    if (reenable && !(unit->m_obj->m_type & TYPE_PLAYER)) {
        unit.State().m_animation.m_animStandState = UNIT_STANDSTATE_UNINITIALIZED;
    }

    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);

    uint32_t sequenceId;

    if (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        if (unit.State().m_animation.m_splitBone == -1 || (sequenceId = unit->m_worldModel->GetBoneSequenceId(unit.State().m_animation.m_splitBone)) == 0xFFFFFFFF) {
            sequenceId = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
        }
    } else {
        sequenceId = INVALID_ANIMATION;
    }

    if (Animations::BehaviorOf(sequenceId) == ANIM_BIRTH) {
        unit->m_fade->m_fadeDuration = 0;
        unit->m_fade->m_alpha = unit->m_fade->m_fadeEndAlpha;
    }

    const WOWGUID& charmedBy = unit.Fields().unitFieldCharmedby;

    if (charmedBy) {
        Script_SendUnitSignal(charmedBy, SCRIPT_EVENT_UNIT_PET);
    }

    const WOWGUID& summonedBy = unit.Fields().unitFieldSummonedby;

    if (summonedBy) {
        Script_SendUnitSignal(summonedBy, SCRIPT_EVENT_UNIT_PET_2);
    }

    Units::UpdatePartyMemberPetState(unit);

    TotemInfo* totem = CGGameUI::GetTotemInfo(unit->m_obj->m_guid);

    if (totem) {
        totem->m_name = Units::GetUnitName(unit, nullptr, 1);
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_TOTEM_UPDATE, "%d", totem->m_slot + 1);
    }

    unit.State().m_movement->SnapToGroundIfCloseEnough();

    VehicleRec* vehicleRec = unit.State().m_vehicle ? unit.State().m_vehicle->m_vehicleRec : nullptr;

    if (vehicleRec && (vehicleRec->m_flags & VehicleRec::FLAGS::BATTLEFIELD_VEHICLE)) {
        WOWGUID vehicleGuid = unit->m_obj->m_guid;
        CGBattlefieldInfo::AddVehicle(vehicleGuid);
    }

    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_POST_INIT_COMPLETE;

    if (Units::s_deferredClientControlUpdateGUID == unit->m_obj->m_guid) {
        Units::ExecuteClientControlUpdate(unit, Units::s_deferredClientControlUpdateGUID, Units::s_deferredClientControlUpdateState);
        Units::s_deferredClientControlUpdateGUID = WOWGUID();
    }

    CMissileCollision::MaybeAddUnitToSystem(unit);

    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (CGBattlefieldInfo::m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD
        && unit.Fields().unitFieldPetnumber
        && player
        && Units::IsHatedTowards(player, unit)) {
        WOWGUID petGuid = unit->m_obj->m_guid;
        const WOWGUID* owner = unit.Fields().unitFieldCharmedby ? &unit.Fields().unitFieldCharmedby : &unit.Fields().unitFieldCreatedby;
        CGBattlefieldInfo::AddArenaOpponentPet(petGuid, *owner);
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && Units::IsActivePlayer(unit)) {
        Units::SignalPlayerGainsVehicleDataEvent(unit);
    }
}

void UnitBase::Reenable(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    ObjectBase::Reenable(object);

    Units::RecreateNamePlate(unit);

    float facing = unit.State().m_movement->GetRawFacing();
    unit.State().m_facing->m_smoothTarget.m_value = CMath::normalizeangle0to2pi_(facing);
    unit.State().m_facing->m_smoothTarget.m_velocity = 0.0f;
    for (uint32_t i = 0; i < NUM_SAVED_FACING_DELTAS; i++) {
        unit.State().m_facing->m_turnDelta[i] = 0.0f;
    }
    unit.State().m_facing->m_renderFacing = facing;
    unit.State().m_facing->m_facingVelocity = 0.0f;
    unit.State().m_facing->m_facingBlend = 1.0f;

    unit.State().m_power.m_predictedHealth = unit.Fields().unitFieldHealth;
    Units::InitPredictedPower(unit);
    unit.State().m_power.m_powerRegenRemainder = 0;
    unit.State().m_power.m_manaRegenInterruptTime = 0;

    if (static_cast<float>(unit.Fields().unitFieldHealth) / static_cast<int32_t>(unit.Fields().unitFieldMaxhealth) < 0.2f && !Units::IsDeadOrGhost(unit) && unit.State().m_appearance->m_bloodRec) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOW_HEALTH_BLOOD_POOL;
    }

    unit.State().m_animation.m_animFlags &= ~(UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_FULL_BODY_ACTION);

    Units::DeleteMissiles(unit);

    while (Units::Effects(unit).m_pendingMissiles) {
        Units::Effects(unit).m_pendingMissiles->DeleteSelf();
    }

    unit->ClearEffectList(3);

    if (unit->m_worldModel) {
        unit->m_worldModel->m_lastAnimTime = 0;
    }

    Units::ShowLootEffect(unit);

    for (int32_t i = 0; i < NUM_VIRTUAL_MONSTER_SLOTS; i++) {
        ItemRec* rec = g_itemDB.GetRecord(unit.Fields().unitVirtualItemSlotId[i]);
        CGUnitVirtualItem item;

        if (rec) {
            unit.State().m_weapons.m_virtualItemDisplayId[i] = rec->m_displayInfoID;
            item.m_classID = rec->m_classID;
            item.m_subclassID = rec->m_subclassID;
            item.m_soundOverrideSubclassID = rec->m_soundOverrideSubclassID;
            item.m_material = rec->m_material;
            item.m_inventoryType = rec->m_inventoryType;
            item.m_sheatheType = rec->m_sheatheType;
        } else {
            item.m_classID = 0;
            item.m_subclassID = 0;
            item.m_soundOverrideSubclassID = 0;
            item.m_material = 0;
            item.m_inventoryType = INVTYPE_NON_EQUIP;
            item.m_sheatheType = 0;
            unit.State().m_weapons.m_virtualItemDisplayId[i] = 0;
        }

        item.m_pad[0] = 0;
        item.m_pad[1] = 0;
        unit.State().m_weapons.m_virtualItem[i] = item;
    }

    VehicleRec* vehicleRec = unit.State().m_vehicle ? unit.State().m_vehicle->m_vehicleRec : nullptr;

    if (vehicleRec && (vehicleRec->m_flags & VehicleRec::FLAGS::BATTLEFIELD_VEHICLE)) {
        WOWGUID vehicleGuid = unit->m_obj->m_guid;
        CGBattlefieldInfo::AddVehicle(vehicleGuid);
    }

    unit.State().m_appearance->m_previousSheatheState = unit.State().m_appearance->m_sheatheState;
    Units::UpdateObjectEffectMovementStates(unit);
}

void UnitBase::PostReenable(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    ObjectBase::PostReenable(object);
    Units::CheckLoopSound(unit);
    Units::UpdateChannelEffects(unit);

    if (!unit->ShouldFadeIn()) {
        unit->m_fade->m_fadeDuration = 0;
        unit->m_fade->m_alpha = unit->m_fade->m_fadeEndAlpha;
    }

    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    Units::DestroyUnitMount(unit, 1);
    unit->UpdateDisplayInfo(0);

    // A unit that left while it was not known whether its newer model can be drawn is asked again.
    if (unit.State().m_appearance->m_modelData && CreatureLooks::IsNewer(*unit.State().m_appearance->m_modelData)) {
        Units::SettleLookLater(unit->m_obj->m_guid);
    }

    if (static_cast<int32_t>(unit.Fields().unitFieldMountdisplayid) > 0) {
        Units::CreateUnitMount(unit, 1, 1);
    }

    Units::UpdateScriptRegistration(unit);
    Units::UpdatePartyMemberPetState(unit);
    Units::UpdateBreathState(unit, FrameTime::s_curTimeMs);

    if (unit.Fields().unitFieldHealth <= 0 && !unit.State().m_loot.m_lootableTime) {
        unit.State().m_loot.m_lootableTime = FrameTime::s_curTimeMs;
        Units::ShowLootEffect(unit);
    }

    unit.State().m_movement->SnapToGroundIfCloseEnough();
    Units::VehiclePassengerInit(unit);

    if (Units::s_deferredClientControlUpdateGUID == unit->m_obj->m_guid) {
        Units::ExecuteClientControlUpdate(unit, Units::s_deferredClientControlUpdateGUID, Units::s_deferredClientControlUpdateState);
        Units::s_deferredClientControlUpdateGUID = WOWGUID();
    }

    unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = 0;
    unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = 0;

    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (CGBattlefieldInfo::m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD
        && unit.Fields().unitFieldPetnumber
        && player
        && Units::IsHatedTowards(player, unit)) {
        WOWGUID petGuid = unit->m_obj->m_guid;
        const WOWGUID* owner = unit.Fields().unitFieldCharmedby ? &unit.Fields().unitFieldCharmedby : &unit.Fields().unitFieldCreatedby;
        CGBattlefieldInfo::AddArenaOpponentPet(petGuid, *owner);
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        unit.State().m_vehicle->UpdateFreeSeatMask();
    }
}

void Units::OnDeath(Unit unit) {
    if (unit->m_obj->m_type & TYPE_PLAYER) {
        Players::OnDeath(Player::From(unit));
    }

    unit.State().m_fight.m_combat.m_attacking = WOWGUID();
    unit.State().m_fight.m_combat.m_attackSent = 0;
    unit.State().m_fight.m_stopAttackSent = 0;

    if (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        unit->m_worldModel->m_lastAnimTime = 0;
    }

    if (!unit.State().m_vehiclePassenger || unit.State().m_vehiclePassenger->m_state != CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING || (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_PLAY_DEATH_ANIMATION)) {
        Units::OnDeathAnimate(unit);
    }

    WOWGUID guid;

    if (!(unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) || (guid = unit->m_obj->m_guid, !CGGameUI::IsRaidMemberOrPet(guid))) {
        guid = unit->m_obj->m_guid;
        Spell_C_CancelSpellByTarget(guid, 109);
    }

    Units::DropTargetOnDeath(unit);

    if (!unit.State().m_stats || !(unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_INTERACT_WHILE_DEAD)) {
        unit->RemoveInteractIcon();
    }

    Units::UpdateUnitNameColor(unit);

    while (Units::Effects(unit).m_missileList) {
        Units::Effects(unit).m_missileList->DeleteSelf();
    }

    while (Units::Effects(unit).m_pendingMissiles) {
        Units::Effects(unit).m_pendingMissiles->DeleteSelf();
    }

    // What the emotes show goes with the other effects: the box forgets it too, for a unit that comes back to start anew.
    NewerVisuals::ShowEmotes(unit, RunningNewerVisuals::Emotes());
    unit->ClearEffectList(0);

    if (unit.State().m_sound) {
        SI2::StopSound(&unit.State().m_sound->m_npcInteract, 1, -1.0f, 1);
        SI2::StopSound(&unit.State().m_sound->m_reaction, 1, -1.0f, 1);
        Units::ReleaseSoundIfSilent(unit);
    }

    Units::ClearTrackingTarget(unit, false, true);

    guid = unit->m_obj->m_guid;
    CGGameUI::ClearInteractTarget(guid, 1);
}

void Units::Dying(Unit unit) {
    Units::DeleteMissiles(unit);

    while (Units::Effects(unit).m_pendingMissiles) {
        Units::Effects(unit).m_pendingMissiles->DeleteSelf();
    }

    Units::RemoveMountModel(unit);

    if (unit.State().m_sound) {
        SI2::StopSound(&unit.State().m_sound->m_npcInteract, 1, -1.0f, 1);
    }

    Units::KillCreatureLoopSound(unit);
    Units::DestroyNamePlate(unit);

    Units::ChatBubbleRemove(unit);

    if (unit->m_obj->m_guid == Units::s_activeMover) {
        Units::s_trackingType = TRACKTYPE_NONE;
        Units::s_trackingStuckCount = 0;
        Units::s_activeMover = WOWGUID();
    }

    if (unit->m_nameDesc) {
        PlayerNameDelete(unit->m_nameDesc);
    }

    unit->m_nameDesc = nullptr;

    if (Units::IsActivePlayer(unit)) {
        if (unit->m_worldModel) {
            unit->m_worldModel->m_lastAnimTime = 0;
        }

        // The parts of the character outlive the unit: they are handed on here, and the box that still names them frees
        // nothing but itself.
        CCharacterComponent::m_activePlayerComponent = unit.State().m_appearance->m_characterComponent;

        if (CCharacterComponent::m_activePlayerComponent) {
            CCharacterComponent::m_activePlayerComponent->Follow({});
        }

        Players::s_displayId = unit.Fields().unitFieldDisplayid;
    } else {
        Units::FreeComponent(unit);
    }

    Units::ClearWeaponTrailHandles(unit);

    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_LOOT_ART) {
            effect->MoveToDestroyList();
            break;
        }
    }

    while (Units::Effects(unit).m_auraEffects) {
        Units::Effects(unit).m_auraEffects->Release();
    }

    while (Units::Effects(unit).m_procEffects) {
        Units::Effects(unit).m_procEffects->Release();
    }

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    if (Units::Effects(unit).unk_0988) {
        Units::Effects(unit).unk_0988->DeleteSelf();
    }

    if (unit.State().m_appearance->m_rangedWeaponModel) {
        unit.State().m_appearance->m_rangedWeaponModel->SetLoadedCallback(nullptr, nullptr);
        unit.State().m_appearance->m_rangedWeaponModel->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_20;
        unit.State().m_appearance->m_rangedWeaponModel->m_drawCallback = nullptr;
        unit.State().m_appearance->m_rangedWeaponModel->m_drawArg = nullptr;
        unit.State().m_appearance->m_rangedWeaponModel->Release();
    }

    if (unit.State().m_appearance->m_ammoModel) {
        unit.State().m_appearance->m_ammoModel->Release();
    }

    g_nameDBCache.CancelCallback(unit->m_obj->m_guid.m_guid, &NameQueryCallback, nullptr);
    g_petNameCache.CancelCallback(unit.Fields().unitFieldPetnumber, &NameQueryCallback, nullptr);

    if (unit.State().m_spells.m_precastMissileModel) {
        if (unit.State().m_spells.m_precastMissileModel->m_attachParent) {
            unit.State().m_spells.m_precastMissileModel->DetachFromParent();
        }

        unit.State().m_spells.m_precastMissileModel->Release();
        unit.State().m_spells.m_precastMissileModel = nullptr;
        unit.State().m_spells.m_precastCastCount = 0;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
#if defined(WOWDECOMP_ASSERTIONS)
    if (unit.State().m_vehicle) {
        STORM_ASSERT(unit.State().m_vehicle->GetPassengerList().IsEmpty());
    }
#endif
    Units::DestroyVehicleData(unit, 0);

    if (unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger->Free();
    }

    // The movement leaves the list of movers, its transport and its path here. Its memory goes with the other boxes.
    unit.State().m_movement->Disable();

    // From here on the object is a unit for nobody, and it is nowhere. Its entity frees the boxes once the destructor of
    // the object is done. An object without entity has none: they go now. The effects that the destructor of the object
    // ends do not reach them through the unit: the manager took it out of its tables before, so a search by its GUID
    // gives nothing.
    UnitState* state = &unit.State();
    unit->m_behaviour = &g_commonBehaviour;
    unit->m_state = nullptr;
    unit->m_place = nullptr;

    if (!unit->m_entity) {
        delete state->m_auras;
        delete state->m_cast;
        delete state->m_threats;
        delete state->m_attackRound;
        delete state->m_sound;
        delete state->m_effects;
        delete state->m_tint;
        delete state->m_mount;
        delete state->m_appearance;
        delete state->m_facing;
        delete state->m_movement;

        if (unit->m_typeId == ID_PLAYER) {
            delete static_cast<PlayerState*>(state);
        } else {
            delete state;
        }
    }
}

void UnitBase::Disable(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    ObjectBase::Disable(object);

    // A player kept aside is not there for its choices. It takes them again when it comes back.
    if (unit.State().m_appearance->m_characterComponent) {
        unit.State().m_appearance->m_characterComponent->Follow({});
    }

    CMissileCollision::RemoveUnitFromSystem(unit);

    VehicleRec* vehicleRec = unit.State().m_vehicle ? unit.State().m_vehicle->m_vehicleRec : nullptr;

    if (vehicleRec && (vehicleRec->m_flags & VehicleRec::FLAGS::BATTLEFIELD_VEHICLE)) {
        WOWGUID guid = unit->m_obj->m_guid;
        CGBattlefieldInfo::RemoveVehicle(guid);
    }

    Units::DestroyVehicleCamera(unit);

    if (unit.State().m_vehicle) {
        unit.State().m_vehicle->RemoveAllPassengersLocally();
    }

    unit.State().m_spells.m_chainSpellTargets.Clear();
    Units::KillCreatureLoopSound(unit);
    NewerVisuals::Gone(unit.Object());

    if (unit->m_effectManager) {
        for (int32_t i = OBJECT_EFFECT_STATE_ALWAYS; i < NUM_OBJECT_EFFECT_STATES; i++) {
            unit->m_effectManager->ExitState(static_cast<OBJECT_EFFECT_STATE>(i), 0);
        }
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOW_HEALTH_BLOOD_POOL;
    Units::ClearThreatList(unit);

    Units::DestroyNamePlate(unit);
    Units::ChatBubbleRemove(unit);

    if (unit->m_nameDesc) {
        PlayerNameDelete(unit->m_nameDesc);
    }

    unit->m_nameDesc = nullptr;

    WOWGUID guid = unit->m_obj->m_guid;

    if (!CGGameUI::IsRaidMemberOrPet(guid) || Units::IsDuelingWith(unit, Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__)))) {
        CGGameUI::BreakTarget(unit->m_obj->m_guid);
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera->m_targetGUID == unit->m_obj->m_guid) {
        camera->MakeRelativeTo(WOWGUID());
    }

    unit.State().m_movement->Disable();

    if (unit->m_obj->m_guid == Units::s_activeMover) {
        if (Units::s_trackingType != TRACKTYPE_NONE) {
            Units::ClearTrackingTarget(unit, false, true);
        }

        Units::s_activeMover = WOWGUID();
    }

    guid = unit->m_obj->m_guid;
    Spell_C_CancelSpellByCaster(guid);

    if (unit.State().m_spells.m_castSpellId) {
        Units::SetCastingSpell(unit, 0, 0);
        Units::ResetUICastingSpell(unit);

        SpellRec spell;

        if (g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spell)) {
            guid = unit->m_obj->m_guid;
            Script_SendUnitSpellSignal(guid, unit.State().m_spells.m_castCount, &spell, SCRIPT_EVENT_UNIT_SPELLCAST_STOP);
        }
    }

    if (unit.Fields().unitChannelSpell) {
        // A unit that shows neither cast nor channel has no times to move.
        if (unit.State().m_cast) {
            uint32_t elapsed = unit.State().m_cast->m_channelEndTime - unit.State().m_cast->m_channelStartTime;
            uint32_t now = OsGetAsyncTimeMs();
            unit.State().m_cast->m_channelEndTime = now;
            unit.State().m_cast->m_channelStartTime = now - elapsed;
        }

        Units::ResetUICastingSpell(unit);
        Units::ClearUIChannel(unit);

        SpellRec spell;

        if (g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell)) {
            guid = unit->m_obj->m_guid;
            Script_SendUnitSpellSignal(guid, 0, &spell, SCRIPT_EVENT_UNIT_SPELLCAST_CHANNEL_STOP);
        }
    }

    int32_t index;
    guid = unit->m_obj->m_guid;

    if (CGPartyInfo::IsMemberPet(guid, &index) && index >= 0) {
        CGPartyMemberState* member = CGPartyInfo::GetMemberState(index);
        Units::FillPartyMemberPetState(unit, &member->m_pet);

        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_REQUEST_PARTY_MEMBER_STATS));
        msg.Put(member->m_guid.m_guid);
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    guid = unit->m_obj->m_guid;

    if (CGRaidInfo::IsPetInRaid(guid, &index) && index >= 0) {
        CGPartyMemberState* member = CGRaidInfo::GetMemberState(index);
        Units::FillPartyMemberPetState(unit, &member->m_pet);

        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_REQUEST_PARTY_MEMBER_STATS));
        msg.Put(member->m_guid.m_guid);
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    if (unit.State().m_scriptRegistration) {
        unit.State().m_scriptRegistration = 0;
        ScriptEventsUnregisterUnit(unit);
    }

    while (Units::Effects(unit).m_auraEffects) {
        Units::Effects(unit).m_auraEffects->Release();
    }

    while (Units::Effects(unit).m_procEffects) {
        Units::Effects(unit).m_procEffects->Release();
    }

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    if (Units::Effects(unit).unk_0988) {
        Units::Effects(unit).unk_0988->DeleteSelf();
    }

    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_LOOT_ART) {
            effect->MoveToDestroyList();
            break;
        }
    }

    Units::DeleteMissiles(unit);

    while (Units::Effects(unit).m_pendingMissiles) {
        Units::Effects(unit).m_pendingMissiles->DeleteSelf();
    }

    unit->ClearEffectList(2);

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        unit.State().m_auras->m_handItemSpellIds[i] = 0;
    }

    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT;

    Units::ClearWeaponTrailHandles(unit);

    if (unit.State().m_sound) {
        SI2::StopSound(&unit.State().m_sound->m_npcInteract, 0, 2.0f, 1);
        Units::ReleaseSoundIfSilent(unit);
    }

    Units::ClearTrackingTarget(unit, false, true);

    unit.State().m_weapons.m_pendingWeaponTrailDuration = 0;
    unit.State().m_animation.m_emoteQueue[0].delay = 0;
    unit.State().m_animation.m_emoteQueue[1].delay = 0;
    unit.State().m_animation.m_emoteQueue[1].emoteID = 0;
    unit.State().m_animation.m_emoteQueue[2].delay = 0;
    unit.State().m_animation.m_emoteQueue[2].emoteID = 0;
    unit.State().m_animation.m_emoteQueue[3].delay = 0;
    unit.State().m_animation.m_emoteQueue[3].emoteID = 0;
    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESTORE_SHEATHE_ON_ANIM_END;
    unit.State().m_animation.m_emoteQueue[0].emoteID = -1;

    TotemInfo* totem = CGGameUI::GetTotemInfo(unit->m_obj->m_guid);

    if (totem) {
        CGGameUI::DestroyTotem(totem->m_slot);
    }

    g_nameDBCache.CancelCallback(unit->m_obj->m_guid.m_guid, &NameQueryCallback, nullptr);
    g_petNameCache.CancelCallback(unit.Fields().unitFieldPetnumber, &NameQueryCallback, nullptr);

    if (unit.State().m_spells.m_precastMissileModel) {
        if (unit.State().m_spells.m_precastMissileModel->m_attachParent) {
            unit.State().m_spells.m_precastMissileModel->DetachFromParent();
        }

        unit.State().m_spells.m_precastMissileModel->Release();
        unit.State().m_spells.m_precastMissileModel = nullptr;
        unit.State().m_spells.m_precastCastCount = 0;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;

    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (Units::GetControllingPlayer(unit) == player) {
        Spell_C_RemovePeriodicClientTrigger(unit->m_obj->m_guid, 0);
    }

    if (unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger->Uninit();
        unit.State().m_vehiclePassenger = nullptr;
    }
}

void Units::RegisterScript(Unit unit, uint32_t flags) {
    if (!unit.State().m_scriptRegistration) {
        ScriptEventsRegisterUnit(unit);
    }

    unit.State().m_scriptRegistration |= flags;
}

void Units::UnregisterScript(Unit unit, uint32_t flags) {
    if (unit.State().m_scriptRegistration) {
        unit.State().m_scriptRegistration &= ~flags;

        if (!unit.State().m_scriptRegistration) {
            ScriptEventsUnregisterUnit(unit);
        }
    }
}

bool Units::IsOutdoors(Unit unit) {
    return World::QueryOutdoors(unit->m_worldObject) != 0;
}

void Units::OnLife(Unit unit, bool deadFlagCleared) {
    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SCRIPTED_FACING;
    Units::CheckLoopSound(unit);
    unit.State().m_loot.m_lootableTime = 0;
    Units::SetKeyBoneSequenceSpeed(unit, unit->m_worldModel, M2_KEY_BONE_NONE, 1.0f, 0);
    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    Units::UpdateUnitNameColor(unit);

    if (Units::IsActivePlayer(unit) && !deadFlagCleared) {
        SendQuestGiverStatusMultipleQuery();
        CGGameUI::UnlockAllItems();
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_ALIVE, nullptr);
    }
}

void Units::UpdateScriptRegistration(Unit unit) {
    Player player = ClntObjMgrGetActivePlayerObj();
    uint32_t flags = SCRIPT_REGISTRATION_NONE;

    if (Units::IsActivePlayer(unit)) {
        flags = SCRIPT_REGISTRATION_PLAYER;
    }

    if (player) {
        const WOWGUID& pet = player.Fields().unitFieldCharm.m_guid ? player.Fields().unitFieldCharm : player.Fields().unitFieldSummon;

        if (pet == unit->m_obj->m_guid) {
            flags |= SCRIPT_REGISTRATION_PET;
        }
    }

    if (!(flags & SCRIPT_REGISTRATION_PLAYER)) {
        WOWGUID guid = unit->m_obj->m_guid;

        if (CGPartyInfo::IsMember(guid)) {
            flags |= SCRIPT_REGISTRATION_PARTY;
        }
    }

    if (!(flags & SCRIPT_REGISTRATION_PET)) {
        WOWGUID guid = unit->m_obj->m_guid;

        if (CGPartyInfo::IsMemberPet(guid, nullptr)) {
            flags |= SCRIPT_REGISTRATION_PARTY_PET;
        }
    }

    WOWGUID guid = unit->m_obj->m_guid;

    if (IsGuidInMyRaid(guid)) {
        flags |= SCRIPT_REGISTRATION_RAID;
    }

    guid = unit->m_obj->m_guid;

    if (CGRaidInfo::IsPetInRaid(guid, nullptr)) {
        flags |= SCRIPT_REGISTRATION_RAID_PET;
    }

    if (CGGameUI::m_lockedTarget == unit->m_obj->m_guid) {
        flags |= SCRIPT_REGISTRATION_TARGET;
    }

    guid = unit->m_obj->m_guid;

    if (Units::IsArenaOpponent(guid)) {
        flags |= SCRIPT_REGISTRATION_ARENA;
    }

    if (flags == unit.State().m_scriptRegistration) {
        return;
    }

    if (!unit.State().m_scriptRegistration) {
        ScriptEventsRegisterUnit(unit);
    } else if (!flags) {
        ScriptEventsUnregisterUnit(unit);
    }

    unit.State().m_scriptRegistration = flags;
}

void Units::UpdatePartyMemberPetState(Unit unit) {
    WOWGUID guid = unit->m_obj->m_guid;
    CGPartyMemberState* partyState = nullptr;
    CGPartyMemberState* raidState = nullptr;
    int32_t index;

    if (CGPartyInfo::IsMemberPet(guid, &index) && index >= 0) {
        partyState = CGPartyInfo::GetMemberState(index);
    }

    guid = unit->m_obj->m_guid;

    if (CGRaidInfo::IsPetInRaid(guid, &index) && index >= 0) {
        raidState = CGRaidInfo::GetMemberState(index);
    }

    CGPartyMemberState oldState;
    CGPartyMemberState* source;

    if (partyState) {
        oldState = *partyState;
        source = partyState;
    } else {
        if (!raidState) {
            return;
        }

        oldState = *raidState;
        source = &oldState;
    }

    CGPartyMemberState newState = *source;
    Units::FillPartyMemberPetState(unit, &newState.m_pet);
    uint32_t changes = Players::BuildPartyMemberStatsChanges(&oldState, &newState);
    Players::DispatchPartyMemberStatsChanges(newState.m_guid, changes, &oldState, &newState);
}

void Units::PostShutdown() {
    CMissile::Destroy();
    CGNamePlateFrame* plate = Units::s_unusedNamePlates.Head();

    while (!Units::s_unusedNamePlates.IsEnd(plate)) {
        CGNamePlateFrame* next = Units::s_unusedNamePlates.RawNext(plate);
        Units::s_unusedNamePlates.UnlinkNode(plate);
        delete plate;
        plate = next;
    }

    Units::s_lastNPCSoundGUID = WOWGUID();
    CVehicle_C::UninitSystem();
    CVehiclePassenger_C::UninitSystem();
    CVehicleCamera_C::UninitSystem();
    Units::ShutdownMissileTrajectorySystem();
}

void CreatureQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    CreatureStats_C* stats = g_creatureDBCache.GetRecord(id, WOWGUID(), nullptr, nullptr, false);

    if (!stats) {
        return;
    }

    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::DestroyNamePlate(unit);
        unit.State().m_stats = stats;

        if (stats->m_family) {
            Units::UpdateModelScale(unit, nullptr);
        }

        Units::UpdateUnitCollisionBox(unit, 1, 0);
    }

    CGGameUI::UnitNameUpdate(guid);
    Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_CLASSIFICATION_CHANGED);
    TotemInfo* totem = CGGameUI::GetTotemInfo(guid);

    if (totem) {
        totem->m_name = Units::GetUnitName(unit, nullptr, 1);
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_TOTEM_UPDATE, "%d", totem->m_slot + 1);
    }
}

void Units::FillPartyMemberPetState(Unit unit, CGPartyPetState* state) {
    state->m_guid = unit->m_obj->m_guid;
    SStrCopy(state->m_name, Units::GetUnitName(unit, nullptr, 1), sizeof(state->m_name));
    state->m_displayId = unit.Fields().unitFieldDisplayid;
    state->m_health = unit.Fields().unitFieldHealth;
    state->m_maxHealth = unit.Fields().unitFieldMaxhealth;
    uint8_t powerType = unit.Fields().displayPower;
    state->m_powerType = powerType;
    state->m_power = unit.Fields().unitFieldPower[powerType];
    state->m_maxPower = unit.Fields().unitFieldMaxpower[powerType];

    uint32_t count = 0;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        AuraData* aura = Units::GetAura(unit, i);

        if (aura->m_spellId && (aura->m_flags & AURA_FLAG_EFFECT_MASK)) {
            state->m_auras[count] = aura->m_spellId;
            state->m_auraFlags[count] = aura->m_flags;
            count++;

            if (count == MAX_PARTY_MEMBER_AURAS) {
                return;
            }
        }
    }

    memset(&state->m_auras[count], 0, sizeof(state->m_auras[0]) * (MAX_PARTY_MEMBER_AURAS - count));
}

void Units::ClientInitialize() {
    Units::s_showFootPrintParticles = CVar::Register("showfootprintparticles", "toggles rendering of footprint particles", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, 1, false, nullptr, false);
    Units::s_cvPathingDistTolerance = CVar::Register("pathDistTol", "Sets acceptable distance from pathing destination in yards", CVAR_FLAGS::CVAR_NONE, "1", nullptr, 4, false, nullptr, false);
}
