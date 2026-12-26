#include <algorithm>
#include <array>
#include <span>
#include <vector>
#include <iterator>
#include "game/spells/NewerVisuals.h"
#include "game/spells/Types.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/objects/Types.h"
#include "game/data/Types.h"
#include "game/entities/units/Unit_C.h"
#include "game/ecs/Ecs.h"
#include <cfloat>
#include <cmath>
#include <new>
#include <typeinfo>
#include <cstring>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/data/ModelData.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "engine/math/C33Matrix.h"
#include "engine/math/cmath.h"
#include "engine/math/crandom.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/db/DBClient.h"
#include "game/data/tables/CharacterLooks.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/data/records/AnimationDataRec.h"
#include "game/data/records/AreaGroupRec.h"
#include "game/data/records/AreaTableRec.h"
#include "game/data/records/ChrClassesRec.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/CreatureDisplayInfoRec.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/CreatureMovementInfoRec.h"
#include "game/data/records/CreatureSoundDataRec.h"
#include "game/data/records/EmotesRec.h"
#include "game/data/records/FactionRec.h"
#include "game/data/records/FactionTemplateRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/ItemRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/data/records/UnitBloodLevelsRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/effects/CDrawBowString.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/ui/world-overlay/WorldText.h"
#include "game/spells/Spell_C.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/SpellVisuals.h"
#include "game/network/connection/NetClient.h"
#include "game/network/Types.h"
#include "game/entities/movement/SplineMove.h"
#include "game/data/cache/CreatureStats.h"
#include "game/entities/objects/Object.h"
#include "game/entities/corpses/Corpses.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/items/Items.h"
#include "game/entities/effects/Missile_C.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/effects/ObjectEffect.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/units/UnitMissileTrajectory_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/world/camera/VehicleCamera_C.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/pvp/BattlefieldInfo.h"
#include "game/ui/chat/ChatBubbleFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/ui/world-overlay/NamePlateFrame.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/framework/Types.h"
#include "game/world/AreaList.h"
#include "game/world/weather/MapWeather.h"
#include "game/world/World.h"
#include <malloc.h>
#include "engine/console/ConsoleVar.h"
#include "engine/ui/frames/CLayoutFrame.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/math/geometry/CAaSphere.h"
#include "third-party/zlib/zlib.h"
#include "game/data/cache/GameObjectStats_C.h"
#include "game/data/records/CreatureFamilyRec.h"
#include "game/data/records/EnvironmentalDamageRec.h"
#include "game/data/records/MapRec.h"
#include "game/data/records/SkillLineAbilityRec.h"
#include "game/data/records/SkillRaceClassInfoRec.h"
#include "game/data/records/SoundEntriesRec.h"
#include "game/data/records/SpellDispelTypeRec.h"
#include "game/data/records/SpellMissileMotionRec.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/data/records/TerrainTypeRec.h"
#include "game/data/records/UnitBloodRec.h"
#include "game/data/records/VehicleRec.h"
#include "game/data/names/NameCache.h"
#include "game/data/names/PetNameCache.h"
#include "game/world/shadows/ProjectTex.h"
#include "game/data/db/tables.h"
#include "game/entities/effects/WTOBJECT.h"
#include "game/world/time/GameTime.h"
#include "game/entities/effects/ViolenceLevels.h"
#include "game/ui/character-select/ComponentData.h"
#include "game/spells/SpellTable.h"
#include "game/spells/Spell.h"
#include "game/entities/movement/CMovementStatus.h"
#include "game/entities/movement/MovementShared.h"
#include "game/entities/units/UnitCombat_C.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include "game/sound/UnitSound_C.h"
#include "game/entities/objects/WGUID.h"
#include "engine/memory/ObjectAlloc.h"
#include "game/ui/character/BarberShop.h"
#include "game/ui/inventory/CGBankInfo.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/abilities/ClassTrainerFrame.h"
#include "game/ui/pvp/DuelInfo.h"
#include "game/ui/quests/GossipInfo.h"
#include "game/ui/guild/GuildBankFrame.h"
#include "game/ui/trade/MailInfo.h"
#include "game/ui/action-bars/PetInfo.h"
#include "game/ui/quests/QuestFrame.h"
#include "game/ui/character/ReputationInfo.h"
#include "game/ui/unit-frames/RuneInfo.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/character/StableInfo.h"
#include "game/ui/map/TaxiMapFrame.h"
#include "game/ui/unit-frames/TotemInfo.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/camera/Camera.h"
#include "game/ui/input/Cursor.h"
#include "game/ui/input/InputControl.h"
#include "game/ui/world-overlay/SmartScreenRect.h"
#include "game/ui/tooltips/Tooltip.h"
#include "game/world/time/FrameTime.h"
#include "game/world/map/CMap.h"
#include "game/network/client-services/ClientServices.h"
#include <climits>
#include "game/data/records/OverrideSpellDataRec.h"
#include "game/data/records/SpellDifficultyRec.h"
#include "game/data/cache/ItemStats.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/units/Unit_C.h"
#include "engine/math/C44Matrix.h"
#include "game/ui/abilities/TradeSkillFrame.h"
#include "game/data/records/SpellMissileRec.h"
#include "game/ui/inventory/ContainerFrame.h"
#include "game/data/records/SpellCategoryRec.h"
#include "game/data/records/LockRec.h"
#include "game/data/records/SpellCastTimesRec.h"
#include "game/data/records/SpellDurationRec.h"
#include "game/data/records/SpellRangeRec.h"
#include "game/data/records/SpellRuneCostRec.h"
#include "game/data/records/SummonPropertiesRec.h"
#include "game/entities/game-objects/GameObject.h"
#include "game/entities/corpses/Corpse.h"
#include "game/ui/character/PaperDollInfoFrame.h"
#include "game/network/connection/WDataStore.h"
#include "game/data/records/SpellRadiusRec.h"
#include "third-party/lua-5.1/src/lua.h"
#include "game/ui/trade/TradeFrame.h"
#include "game/data/records/ItemSubClassRec.h"
#include "game/data/records/ItemSubClassMaskRec.h"
#include "game/data/records/PowerDisplayRec.h"
#include "game/data/records/SpellFocusObjectRec.h"
#include "game/data/records/SpellMechanicRec.h"
#include "game/data/records/ItemLimitCategoryRec.h"
#include "game/data/records/TotemCategoryRec.h"
#include "game/data/records/SkillLineRec.h"
#include "game/ui/abilities/TalentInfo.h"
#include "game/ui/macros/UIMacros.h"
#include "engine/event/Event.h"
#include "engine/console/IConsole.h"
#include "game/data/records/GameObjectDisplayInfoRec.h"
#include "game/data/cache/GameObjectStats.h"
#include "engine/ui/frames/CSimpleTop.h"
#include "game/data/records/GlyphPropertiesRec.h"
#include "game/data/records/GlyphSlotRec.h"
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lauxlib.h"

// Packed movement messages: the largest size they may unpack to.
static const uint32_t MAX_UNPACKED_MESSAGES = 16 * 1024 * 1024;

// Counts the packets of packets being read, one inside the other, and refuses more than a few levels.
class MessageNesting {
    public:
    MessageNesting() {
        s_depth++;
    }

    ~MessageNesting() {
        s_depth--;
    }

    MessageNesting(const MessageNesting&) = delete;
    MessageNesting& operator=(const MessageNesting&) = delete;

    bool Allowed() const {
        return s_depth <= MAX_DEPTH;
    }

    private:
    static const uint32_t MAX_DEPTH = 4;
    static inline uint32_t s_depth = 0;
};

static const float UNDERWATER_BUBBLE_THRESHOLD = 5.0f;
static const float MOUSE_LOOK_SEND_FACING_DELTA = 0.1f;

static const float TRACKMOVE_THRESHOLD_DISTANCE = 4.5f;
static const int32_t DEFAULT_MODEL_FADE_TIME = 1000;

static const float MAX_NAMEPLATE_DIST_SQUARED = 1681.0f;


static INVENTORY_SLOTS s_virtualItemInvSlots[2] = { INVSLOT_MAINHAND, INVSLOT_OFFHAND };

static char s_objectNameBuffers[2][305];

static uint32_t s_objectNameIndex;

static int32_t s_baseSpiritRegenCap = 50;

static const char* s_genderSuffix[2] = { "M", "F" };

static WOWGUID s_pendingInteractTarget;

static WOWGUID s_pendingSkinTarget;

static WOWGUID s_pendingUseObject;

static WOWGUID s_pendingLootTarget;

static WOWGUID s_pendingAttackTarget;

int32_t g_environmentalDamageVisualKits[ENVIRONMENTAL_DAMAGE_TYPE::NUM_ENVIRONMENTAL_DAMAGE_TYPES];

static EmotesRec* s_talkEmotes[TALKANIM_NUMTALKANIMS];

static UnitThreatHeap* s_unitThreatPool;

BOOL Units::s_initialized;

WOWGUID Units::s_activeMover;

uint32_t Units::s_trackingType;

static int32_t s_attackFlashToggle;

static uint32_t s_attackFlashTime;

extern const uint32_t s_environmentalDamageSchools[ENVIRONMENTAL_DAMAGE_TYPE::NUM_ENVIRONMENTAL_DAMAGE_TYPES] = { SPELL_SCHOOL::SPELL_SCHOOL_PHYSICAL, SPELL_SCHOOL::SPELL_SCHOOL_PHYSICAL, SPELL_SCHOOL::SPELL_SCHOOL_PHYSICAL, SPELL_SCHOOL::SPELL_SCHOOL_FIRE, SPELL_SCHOOL::SPELL_SCHOOL_NATURE, SPELL_SCHOOL::SPELL_SCHOOL_FIRE };

static const int32_t s_animCategoryFallbacks[ANIM_TIER_COUNT] = { ANIM_TIER_GROUND, ANIM_TIER_GROUND, ANIM_TIER_FLY, ANIM_TIER_GROUND, ANIM_TIER_GROUND };

static float s_trackCursorMinSize = 0.5f;

static float s_trackCursorMaxSize = 0.75f;

static uint32_t s_trackCursorPeriod = 500;

// Units::CreateRipple ripple type, chosen from the movement flags or the trigger.
enum RIPPLE_TYPE : uint32_t {
    RIPPLE_IDLE = 0,
    RIPPLE_TURN = 1,
    RIPPLE_MOVE = 2,
    RIPPLE_SPLASH = 3, // From RIPPLE_TRIGGER_UNKNOWN_201; its only producer also plays the splash sound.
    NUM_RIPPLE_TYPES = 4,
};

// Units::CreateRipple trigger. Nonzero values restart the ripple timer; 201 is sent when the
// unit crosses 40% of its collision height in liquid. The meaning of the value itself is unknown.
enum RIPPLE_TRIGGER : uint32_t {
    RIPPLE_TRIGGER_UPDATE = 0,
    RIPPLE_TRIGGER_UNKNOWN_201 = 201,
};

static uint8_t s_rippleDirectional[NUM_RIPPLE_TYPES] = { 0, 0, 1, 0 };

static uint8_t s_attackTargetColor[4] = { 0x00, 0x00, 0xFF, 0xFF };

float Units::s_trackingFacing;

uint32_t Units::s_namePlateFlags;

uint32_t Units::s_missileTrajectoryTargetingSpell;

uint32_t Units::s_pitchMissileTrajectoryTargetingNextFrame;

const uint32_t Units::s_impactTypes[4] = { 0, 8, 7, 9 };

C3Vector Units::s_trackingPosition;

float Units::s_trackingDirection;

VehicleSeatRec* Units::s_vehiclePassengerCameraSeat;

VehicleRec* Units::s_vehiclePassengerCameraVehicle;

uint32_t Units::s_vehiclePassengerCameraActive;

int32_t Units::s_dismountSoundKitId;

WOWGUID Units::s_lastNPCSoundGUID;

WOWGUID Units::s_deferredClientControlUpdateGUID;

uint8_t Units::s_deferredClientControlUpdateState;

uint32_t Units::s_flightStatusTime;

float Units::s_unknown_CA11D0;

uint32_t Units::s_trackingStuckCount;

WOWGUID Units::s_trackingGUID;

uint32_t Units::s_trackingFlags;

CGNamePlateFrame* Units::s_namePlateFocus;

static TSList<CGNamePlateFrame> s_namePlates;

static TSList<CGNamePlateFrame> s_unusedNamePlates;

static ClickToMoveActionInfo s_clickToMoveActions[TRACKTYPE_NUMTRACKTYPES] = {
    { 0, { 0, 0, 0 }, 0.0f, 0, 0, { 0, 0 } },
    { 0, { 0, 0, 0 }, 0.0f, 0, 0, { 0, 0 } },
    { 0, { 0, 0, 0 }, 0.0f, 0, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 900.0f, 0, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 0.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 6400.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 6400.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 6400.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 0.0f, 1, 1, { 0, 0 } },
    { 1, { 0, 0, 0 }, 6400.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 6400.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 0.0f, 1, 0, { 0, 0 } },
};

static const uint32_t s_effectAttachmentIds[16] = { MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_HEAD, MODEL_ATTACHMENT_ID::ATTACH_TORSOSPELL, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPELLLEFTHAND, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPELLRIGHTHAND, MODEL_ATTACHMENT_ID::ATTACH_BREATH, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPECIAL1, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPECIAL2, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPECIAL3, MODEL_ATTACHMENT_ID::ATTACH_TORSOBLOODFRONT, MODEL_ATTACHMENT_ID::ATTACH_TORSOBLOODBACK, MODEL_ATTACHMENT_ID::ATTACH_SPELLHANDOMNI, MODEL_ATTACHMENT_ID::ATTACH_SPELLHANDDIRECTED, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPELLRIGHTHAND, MODEL_ATTACHMENT_ID::ATTACH_LEFTFOOT, MODEL_ATTACHMENT_ID::ATTACH_RIGHTFOOT };

static int32_t s_lastNPCSoundCount;

static float s_forcedRunSpeed;

static float s_trackingTurnRate;

static float s_trackingInteractDistanceSq;

static float s_trackingInteractDistance;

static float s_trackingObjectRange;

static uint32_t s_trackingLastTime;

static C3Vector s_trackingStartPosition;

static float s_trackingStuckDistanceSq = 7.71604937e-06f;

static float s_trackingFollowDistance = 2.77777767f;

static float s_trackingFollowDistanceSq = 9.0f;

static float s_trackingTerrainDistanceSq = 0.25f;

static float s_trackingDefaultInteractDistanceSq = s_trackingFollowDistance * s_trackingFollowDistance;

static uint32_t s_spellInterruptTrackingMask = 1;

static const char* s_combatTextTokens[MISS_NUMMISSTYPES] = { "COMBAT_TEXT_NONE", "COMBAT_TEXT_MISS", "COMBAT_TEXT_RESIST", "COMBAT_TEXT_DODGE", "COMBAT_TEXT_PARRY", "COMBAT_TEXT_BLOCK", "COMBAT_TEXT_EVADE", "COMBAT_TEXT_IMMUNE", "COMBAT_TEXT_IMMUNE", "COMBAT_TEXT_DEFLECT", "COMBAT_TEXT_ABSORB", "COMBAT_TEXT_REFLECT" };

static const WORLDTEXT_STYLE s_combatTextTypes[MISS_NUMMISSTYPES] = { NUM_WORLDTEXTTYPES, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_ABSORB, WT_MISS };


static uint32_t s_petSpellDamageColor = 0xFFFFDE00;

static uint32_t s_petMeleeDamageColor = 0xFFFF8400;

int32_t AuraStateUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    if (guid == ClntObjMgrGetActivePlayer() || guid == CGGameUI::m_lockedTarget) {
        CGSpellBook::UpdateUsable();
        FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE_USABLE, nullptr);
    }

    return 1;
}

int32_t DisplayIDUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        if ((unit->m_obj->m_type & TYPE_PLAYER) && unit.State().m_appearance->m_shapeshiftSuppressed && unit.State().m_appearance->m_displayId == unit.Fields().unitFieldNativedisplayid) {
            unit.State().m_appearance->m_displayId = 0;
        }

        if (Units::IsActivePlayer(unit) && CGBarberShop::IsEnabled()) {
            CGBarberShop::DisableBarberShop();
        }

        unit->UpdateDisplayInfo(0);
    }

    return 1;
}

int32_t NPCFlagsHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::NPCFlagChanged(unit, *static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

int32_t UnitPowerUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);
    POWER_TYPE powerType = static_cast<POWER_TYPE>((fieldOffset - offsetof(CGUnitData, unitFieldPower)) / sizeof(uint32_t));

    if (g_predictedPowerCVar->m_intValue && (guid == ClntObjMgrGetActivePlayer() || guid == CGPetInfo::GetPet(0))) {
        int32_t power = powerType == POWER_TYPE_HEALTH ? unitPtr.Fields().unitFieldHealth : unitPtr.Fields().unitFieldPower[powerType];
        int32_t predicted = g_predictedPowerCVar->m_intValue ? unitPtr.State().m_power.m_predictedPower[powerType] : (powerType == POWER_TYPE_HEALTH ? unitPtr.Fields().unitFieldHealth : unitPtr.Fields().unitFieldPower[powerType]);

        if (power <= predicted) {
            return 1;
        }
    }

    if (powerType == POWER_TYPE_HEALTH) {
        Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldHealth);
        return 1;
    }

    Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldPower[powerType]);

    return 1;
}

int32_t UnitMaxPowerUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);
    POWER_TYPE powerType = static_cast<POWER_TYPE>((fieldOffset - offsetof(CGUnitData, unitFieldMaxpower)) / sizeof(uint32_t));

    if (powerType == POWER_TYPE_HEALTH) {
        Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldHealth);
        return 1;
    }

    Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldPower[powerType]);

    return 1;
}

int32_t UnitDisplayPowerUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);
    POWER_TYPE powerType = static_cast<POWER_TYPE>(unitPtr.Fields().displayPower);

    if (powerType == POWER_TYPE_HEALTH) {
        Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldHealth);
        return 1;
    }

    Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldPower[powerType]);

    return 1;
}

int32_t UnitFactionUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::UpdateReaction(unit, false);
    }

    return 1;
}

int32_t UnitPvPFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);

    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        Units::OnPvPFlagChanged(unitPtr, *static_cast<const uint8_t*>(oldValue));
    }

    return 1;
}

int32_t UnitCharmedUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        if (unit->m_nameDesc) {
            PlayerNameTriggerNameRegenerate(unit->m_nameDesc);
        }

        if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
            namePlate->UpdateNameDisplay(unit);
        }

        Units::UpdateReaction(unit, false);
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_CONTROLLED_BY_VIEWER;
    }

    if (*static_cast<const WOWGUID*>(oldValue) == ClntObjMgrGetActivePlayer()) {
        Spell_C_RemovePeriodicClientTrigger(guid, 0);
        return 1;
    }

    if (unit.Fields().unitFieldCharmedby == ClntObjMgrGetActivePlayer()) {
        Units::CheckApplyPeriodicClientTriggers(unit);
    }

    return 1;
}

int32_t VirtualItemIDMirrorHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::OnVirtualItemChanged(unit, static_cast<VIRTUAL_MONSTER_SLOT>((fieldOffset - offsetof(CGUnitData, unitVirtualItemSlotId)) / sizeof(uint32_t)), *static_cast<const int32_t*>(oldValue));
    }

    return 1;
}

int32_t UnitModeUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (!unit) {
        return 1;
    }

    CreatureStats_C* stats = g_creatureDBCache.GetRecord(unit->m_obj->m_entryID, guid, CreatureQueryCallback, nullptr, false);

    if (stats) {
        Units::DestroyNamePlate(unit);
        unit.State().m_stats = stats;
        CGGameUI::UnitNameUpdate(guid);
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_CLASSIFICATION_CHANGED);

        TotemInfo* totem = CGGameUI::GetTotemInfo(guid);

        if (totem) {
            totem->m_name = Units::GetUnitName(unit, nullptr, 1);
            FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_TOTEM_UPDATE, "%d", totem->m_slot + 1);
        }
    }

    return 1;
}

int32_t PetNameChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::GetUnitName(unit, nullptr, 1);

        const WOWGUID* owner = unit.Fields().unitFieldCharmedby ? &unit.Fields().unitFieldCharmedby : &unit.Fields().unitFieldSummonedby;

        if (*owner == ClntObjMgrGetActivePlayer()) {
            FrameScript_SignalEvent(SCRIPT_EVENT_LOCALPLAYER_PET_RENAMED, nullptr);
        }
    }

    return 1;
}

int32_t PetNumberChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::GetUnitName(unit, nullptr, 1);
        Units::UpdateModelScale(unit, nullptr);
        Units::DestroyNamePlate(unit);
    }

    Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_CLASSIFICATION_CHANGED);

    if (guid == CGPetInfo::GetPet(0)) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PET_UI_UPDATE, nullptr);
    }

    return 1;
}

int32_t UnitScaleUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::HandleScaleUpdate(unit, *static_cast<const float*>(oldValue));
    }

    return 1;
}

void Units::ReleaseMissiles(Unit unit) {
    C3Vector position;
    position = Units::GetMissileFirePosition(unit);
    Units::ReleaseMissiles(unit, position);
}

int32_t UnitLevelUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    uint32_t oldLevel = *static_cast<const uint32_t*>(oldValue);
    Unit unit = Unit::Find(guid);

    if (unit && unit.Fields().unitFieldLevel != oldLevel) {
        Units::OnLevelChange(unit);
    }

    return 1;
}

int32_t SheatheStateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (!unit) {
        return 1;
    }

    // The field is one byte: what lies beside the old value is not part of it.
    uint32_t oldState = *static_cast<const uint8_t*>(oldValue);

    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || unit.State().m_appearance->m_sheatheState == oldState) {
        Units::SetSheatheState(unit, static_cast<WEAPONMODE>(unit.Fields().sheatheState), TRUE, TRUE);
    }

    return 1;
}

int32_t UnitFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);

    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        Units::OnFlagChanged(unitPtr, *static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

int32_t UnitFlag2UpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);

    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        Units::OnFlag2Changed(unitPtr, *static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

int32_t UnitVisFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);

    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        Units::OnVisFlagChanged(unitPtr, *static_cast<const uint8_t*>(oldValue));
    }

    return 1;
}

int32_t UnitHealthUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);
    unitPtr.State().m_power.m_predictedHealth = unitPtr.Fields().unitFieldHealth;

    STORM_ASSERT(Units::GetMaxHealth(unitPtr));

    if (!(static_cast<float>(unitPtr.Fields().unitFieldHealth) / static_cast<int32_t>(unitPtr.Fields().unitFieldMaxhealth) < 0.2f) || Units::IsDeadOrGhost(unitPtr)) {
        unitPtr.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOW_HEALTH_BLOOD_POOL;
    } else if (unitPtr.State().m_appearance->m_bloodRec) {
        unitPtr.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOW_HEALTH_BLOOD_POOL;
    }

    int32_t oldHealth = *static_cast<const int32_t*>(oldValue);

    if (oldHealth > unitPtr.Fields().unitFieldHealth) {
        Units::TriggerDamageFeedback(unitPtr);
    }

    int32_t health = unitPtr.Fields().unitFieldHealth;

    if (health <= 0) {
        if (oldHealth > 0) {
            if (guid == Units::s_activeMover) {
                CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
            }

            Units::OnDeath(unitPtr);
        }
    } else if (oldHealth <= 0) {
        if (guid == Units::s_activeMover) {
            CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
        }

        Units::OnLife(unitPtr, false);
    }

    if (Units::IsActivePlayer(unitPtr)) {
        CGSpellBook::UpdateUsable();
    }

    return 1;
}

int32_t StandStateUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    if (guid != ClntObjMgrGetActivePlayer()) {
        Unit unit = Unit::Find(guid);

        if (unit) {
            Units::UpdateClientStandState(unit, Units::GetClientStandState(unit));
        }
    }

    return 1;
}

int32_t EmoteStateUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }

    return 1;
}

int32_t ChannelSpellOrObjectChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        const WOWGUID* oldObject = static_cast<const WOWGUID*>(oldValue);
        int32_t oldSpell = *reinterpret_cast<const int32_t*>(oldObject + 1);
        Units::OnChannelObjectChanged(unit, *oldObject, oldSpell);
        Units::OnChannelSpellChanged(unit, oldSpell);
    }

    return 1;
}

int32_t MountDisplayIDUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        Units::OnMountDisplayChanged(unitPtr, unitPtr.Fields().unitFieldMountdisplayid);
    }

    return 1;
}

int32_t DynamicFlagsChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::OnDynamicFlagsChanged(unit, *static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

// Port: what a unit keeps for its name plate is in a box that exists only while it shows one. The entity of the unit owns
// the box when there is one; a unit without entity frees it itself.
void Units::MakeNamePlate(Unit unit, CGNamePlateFrame* frame) {
    unit.State().m_namePlate = new UnitNamePlate();
    unit.State().m_namePlate->m_frame = frame;

    if (unit->m_entity) {
        bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_NAME_PLATE, unit.State().m_namePlate);
        STORM_ASSERT(attached);
        static_cast<void>(attached);
    }
}

void Units::ReleaseNamePlate(Unit unit) {
    if (!unit.State().m_namePlate) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_NAME_PLATE);
    } else {
        delete unit.State().m_namePlate;
    }

    unit.State().m_namePlate = nullptr;
}

void Units::DestroyNamePlate(Unit unit) {
    CGNamePlateFrame* frame = Units::GetNamePlateFrame(unit);

    if (!frame) {
        return;
    }

    if (Units::s_namePlateFocus == frame) {
        Units::s_namePlateFocus = nullptr;
    }

    s_unusedNamePlates.LinkToTail(frame);
    // The scripts of the interface run inside: the unit still has its plate for them.
    frame->Hide();
    Units::ReleaseNamePlate(unit);
    unit->ObjectNameVisibilityChanged();
}

void Units::PostAnimate(Unit unit, CGWorldFrame* worldFrame) {
    C3Vector cameraPos(0.0f, 0.0f, 0.0f);

    if (Units::ShouldShowNamePlate(unit, worldFrame, &cameraPos)) {
        Units::NamePlateAddOrUpdate(unit, cameraPos, worldFrame);
    } else {
        Units::DestroyNamePlate(unit);
    }
}

void Units::UpdateDisplay(Unit unit, uint32_t now) {
    Units::ReleaseSoundIfSilent(unit);
    Units::ReleaseEffectsIfNone(unit);
    Units::UpdateCritterDisplay(unit);

    if ((unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_BOUNDS_DIRTY) && unit->GetObjectModel()->IsLoaded(0, 0)) {
        unit->ModelChanged();
    }

    if (Units::Effects(unit).m_missileList) {
        if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_ANIM_EVENT_POSITION) {
            Units::ReleaseMissiles(unit, unit.State().m_animation.m_animEventPosition);
        }

        if (static_cast<int32_t>(now - unit.State().m_spells.m_lastMissileTime - 2000) >= 0) {
            C3Vector position(0.0f, 0.0f, 0.0f);
            position = Units::GetMissileFirePosition(unit);
            Units::ReleaseMissiles(unit, position);
        }

        if (unit.State().m_animation.m_specialIdleAnim == INVALID_ANIMATION || !IsSpecialIdleAnim(unit.State().m_animation.m_specialIdleAnim)) {
            C3Vector position(0.0f, 0.0f, 0.0f);
            position = Units::GetMissileFirePosition(unit);
            Units::ReleaseMissiles(unit, position);
        }
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_ANIM_EVENT_POSITION;

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MISSILE_RELEASE_PENDING) {
        if (Units::Effects(unit).m_missileList && Units::Effects(unit).m_missileList->m_model) {
            if (Units::Effects(unit).m_missileList->m_model->IsLoaded(0, 0)) {
                Units::ReleaseMissiles(unit);
                unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MISSILE_RELEASE_PENDING;
            }
        } else {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MISSILE_RELEASE_PENDING;
        }
    }

    if (!unit->m_worldObject || !unit->GetObjectModel() || !unit->GetObjectModel()->IsLoaded(0, 0)) {
        return;
    }

    if (!World::QueryObjectVisible(unit->m_worldObject)) {
        Units::DestroyNamePlate(unit);
    }

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOW_HEALTH_BLOOD_POOL) {
        Units::HandleBloodPool(unit, now);
    }

    World::TickObject(unit->m_worldObject);

    if (unit->m_obj->m_guid == Units::s_activeMover && !(unit->m_obj->m_type & TYPE_PLAYER) && Units::IsAutoTracking(unit)) {
        Units::HandleTracking(unit, 0.0f, 0.0f);
    }

    if (unit.State().m_vehiclePassenger && (unit.State().m_vehiclePassenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_USE_MODEL_TRANSFORM)) {
        unit->UpdateWorldObject(0);
    }

    for (CEffect* effect = unit->m_effectList; effect; ) {
        CEffect* next = effect->m_next;
        effect->EffectUpdate();
        effect = next;
    }
}

static float GetExtraDisplayScale(const CreatureDisplayRow* displayInfo) {
    const CreatureExtraRow* extra = CreatureLooks::ExtraOf(displayInfo);

    if (!extra) {
        return 1.0f;
    }

    ChrRacesRec* race = g_chrRacesDB.GetRecord(extra->raceId);

    if (!race) {
        return 1.0f;
    }

    int32_t displayId = 0;

    switch (extra->sexId) {
        case UNITSEX_MALE: {
            displayId = race->m_MaleDisplayId;
            break;
        }

        case UNITSEX_FEMALE: {
            displayId = race->m_FemaleDisplayId;
            break;
        }
    }

    const CreatureDisplayRow* rec = CreatureLooks::FindDisplay(displayId);

    return rec ? rec->modelScale : 1.0f;
}

float Units::GetModelScale(Unit unit, const CreatureDisplayRow* displayInfo, const CreatureModelRow* modelData) {
    STORM_ASSERT(displayInfo);
    STORM_ASSERT(modelData);

    CreatureFamilyRec* family = g_creatureFamilyDB.GetRecord(unit.State().m_stats ? unit.State().m_stats->m_family : 0);
    float scale = GetExtraDisplayScale(displayInfo) * displayInfo->modelScale * modelData->modelScale;
    float fraction = 0.0f;

    if (scale <= 0.0f) {
        scale = 1.0f;
    }

    if (family) {
        int32_t level = unit.Fields().unitFieldLevel;
        int32_t delta = level < family->m_minScaleLevel ? 0 : level - family->m_minScaleLevel;
        int32_t range = family->m_maxScaleLevel - family->m_minScaleLevel;

        if (delta > range) {
            delta = range;
        }

        if (range) {
            fraction = static_cast<float>(delta) / range;
        }

        float familyScale = fraction * (family->m_maxScale - family->m_minScale) + family->m_minScale;

        if (familyScale > scale || unit.Fields().unitFieldPetnumber) {
            return familyScale;
        }
    }

    return scale;
}

void UnitBase::UpdateWorldObject(CGObject_C& object, int32_t skipEntityUpdate) {
    Unit unit = Unit::Of(object);

    if (unit->m_worldObject) {
        C44Matrix matrix;
        CM2Model* model = unit->GetObjectModel();

        if (unit.State().m_vehiclePassenger
            && unit.State().m_vehiclePassenger->m_state
            && (unit.State().m_vehiclePassenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_USE_MODEL_TRANSFORM)
            && model
            && (model->m_runtimeFlags & M2_FLAGS::M2_WORLD_TRANSFORM_VALID)) {
            matrix = model->GetAnimatedWorldTransform();
        } else {
            matrix = unit->GetMatrix();
            matrix.Scale(unit->GetTrueScale());
        }

        CAaBox box(C3Vector(0.0f, 0.0f, 0.0f), C3Vector(0.0f, 0.0f, 0.0f));
        CAaSphere sphere;
        sphere.c = C3Vector(0.0f, 0.0f, 0.0f);
        sphere.r = 0.0f;
        C3Vector vec(0.0f, 0.0f, unit.State().m_movement->m_collisionHeight * 0.5f);

        if (model && model->IsLoaded(0, 0)) {
            if (model->IsLoaded(0, 1)) {
                box = model->GetMaxBoundingBoxPlusAttachments();
                sphere = model->GetMaxBoundingSpherePlusAttachments();
            } else {
                box = model->GetBoundingBox();
                sphere = model->GetBoundingSphere();
            }

            if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
                float radius = unit.State().m_vehicle->m_largestPassengerBoundsRadius + unit.State().m_vehicle->m_largestPassengerBoundsRadius;

                if (box.IsValid()) {
                    box.Expand(radius);
                } else {
                    box.Set(-radius, radius);
                }

                sphere.r = sphere.r + radius;
            }
        }

        CMap::ObjectUpdate(unit->m_worldObject, matrix, box, sphere, vec, skipEntityUpdate, unit.State().m_animation.m_splitBone);
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        for (CPassenger* passenger = unit.State().m_vehicle->m_passengers.Head(); passenger; passenger = unit.State().m_vehicle->m_passengers.Next(passenger)) {
            Unit rider = Unit::Find(*passenger->m_ownerGuid);
            STORM_ASSERT(rider);
            rider->UpdateWorldObject(0);
        }
    }
}

BOOL Units::IsDeadOrAttachmentDying(Unit unit) {
    if (unit.Fields().unitFieldHealth > 0 && !(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) && Units::GetClientStandState(unit) != UNIT_DEAD) {
        for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
            if (effect->m_kitRec && IsDeadOrDyingAnim(effect->m_kitRec->m_animID)) {
                return TRUE;
            }
        }

        return FALSE;
    }

    return TRUE;
}

int32_t Units::DisplayInfoNeedsUpdate(Unit unit) {
    const int32_t displayId = Units::GetLookId(unit);
    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(displayId);

    if (!displayInfo) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "NOUNITDISPLAYID|%d|%s", displayId, Units::GetUnitName(unit, nullptr, 1));
        return 0;
    }

    if (displayInfo == unit.State().m_appearance->m_displayInfo) {
        return 0;
    }

    if (displayInfo->extendedDisplayInfoId == unit.State().m_appearance->m_displayInfo->extendedDisplayInfoId && Units::ModelOfLook(unit, *displayInfo) == unit.State().m_appearance->m_modelData) {
        const CreatureDisplayRow* stockDisplay = CreatureLooks::Stock(displayInfo);
        return g_creatureSoundDataDB.GetRecord(stockDisplay ? stockDisplay->soundId : 0) != unit.State().m_appearance->m_soundData;
    }

    return 1;
}

void UnitBase::UpdateDisplayInfo(CGObject_C& object, BOOL force) {
    Unit unit = Unit::Of(object);

    if (!force && !Units::DisplayInfoNeedsUpdate(unit)) {
        return;
    }

    int32_t deathAnim = ANIM_COUNT;
    unit.State().m_wheels.m_wheelMask = 0;

    if (Units::IsDeadOrAttachmentDying(unit)) {
        int32_t behavior = ANIM_COUNT;
        AnimationDataRec* animRec = g_animationDataDB.GetRecord(Units::GetCurrentTorsoAnimId(unit));

        if (animRec) {
            behavior = animRec->m_behaviorID;
        }

        if (IsDyingAnim(behavior) && Units::GetTorsoAnimProgress(unit) < 0.5f) {
            deathAnim = behavior;
        }
    }

    Units::KillCreatureLoopSound(unit);

    const CreatureModelRow* oldModelData = unit.State().m_appearance->m_modelData;
    Units::RefreshDataPointers(unit);
    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TORSO_BONES;
    unit.State().m_animation.m_splitBone = -1;

    const char* fileName;
    unit->GetModelFileName(&fileName);

    CM2Model* model = World::s_m2Scene->CreateModel(fileName, 0);
    STORM_ASSERT(model);

    if (!model) {
        return;
    }

    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_MODEL_UPDATE_IN_PROGRESS;

    if (unit->m_nameDesc) {
        PlayerNameDelete(unit->m_nameDesc);
    }

    unit->m_nameDesc = nullptr;

    uint32_t torsoAnim = Units::GetCurrentTorsoAnimId(unit);
    model->SetSequenceCallback(&Units::AnimEndCallback, unit->m_obj->m_guid.m_guid);
    model->SetEventCallback(&Units::AnimEventCallback, unit->m_obj->m_guid.m_guid);
    Units::SetCharacterModel(unit, model);
    model->Release();
    model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_FORCE_PROJECTED_TEXTURES) | ((unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::FORCE_PROJECTED_TEXTURES) ? M2_FLAGS::M2_FORCE_PROJECTED_TEXTURES : M2_FLAGS::M2_NONE);
    Units::UpdateModelScale(unit, oldModelData);
    unit->Animate(0.0f);
    model->ForceAnimate();
    Units::RecreateNamePlate(unit);
    CCharacterComponent::ApplyMonsterGeosets(unit->m_worldModel, unit.State().m_appearance->m_displayInfo);
    CCharacterComponent::ReplaceMonsterSkin(unit->m_worldModel, unit.State().m_appearance->m_displayInfo, unit.State().m_appearance->m_modelData);

    const CreatureModelRow* modelData = unit.State().m_appearance->m_modelData;
    const CreatureModelRow* stockModel = CreatureLooks::Stock(unit.State().m_appearance->m_displayInfo, modelData);
    unit.State().m_steps.m_footprintTextureId = stockModel ? stockModel->footprintTextureId : 0;
    unit.State().m_steps.m_footprintLength = modelData->footprintTextureWidth * 0.027777778f;
    unit.State().m_steps.m_footprintWidth = 0.027777778f * modelData->footprintTextureLength;
    unit.State().m_steps.m_footprintParticleScale = modelData->footprintParticleScale;
    Units::CheckLoopSound(unit);

    if (unit->m_obj->m_guid == CGWorldFrame::GetActiveCamera()->m_targetGUID) {
        CGGameUI::ResetCamera(unit->m_obj->m_guid);
    }

    unit->RefreshInteractIcon();

    if (unit.State().m_appearance->m_characterComponent) {
        CCharacterComponent::FreeComponent(unit.State().m_appearance->m_characterComponent);
        unit.State().m_appearance->m_characterComponent = nullptr;
        unit.State().m_clientFlags = (unit.State().m_clientFlags & ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MIRROR_IMAGE_DATA_PENDING) | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING;
    }

    unit.State().m_clientFlags = (unit.State().m_clientFlags & ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MIRROR_IMAGE_DATA_PENDING) | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING;
    Units::ApplyModelFade(unit);
    Units::ScanAuraSpellsOnDisplayUpdate(unit);
    Units::UpdateChannelEffects(unit);
    unit.State().m_clientFlags2 &= ~UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SWIM_SMOOTHING;
    unit.State().m_facing->m_smoothSwimPitch = 0.0f;

    float facing = unit.State().m_movement->GetFacing(unit.State().m_facing->m_renderFacing);
    unit.State().m_facing->m_smoothFacing = facing;
    unit.State().m_facing->m_smoothFacingTarget = facing;
    unit.State().m_facing->m_smoothSwimRoll = 0.0f;

    if (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::NO_TORSO_SPLIT) {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_NO_TORSO_SPLIT;
    } else {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_NO_TORSO_SPLIT;
    }

    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESET_ON_DISPLAY_CHANGE;
    unit.State().m_animation.m_specialIdleAnim = INVALID_ANIMATION;

    if (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::DISABLE_HIGHLIGHT) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HIGHLIGHT_SUPPRESSED;
    } else {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HIGHLIGHT_SUPPRESSED;
    }

    if (deathAnim != ANIM_COUNT) {
        Units::PlayBaseAnimation(unit, deathAnim, ANIM_PLAY_FLAGS::PLAY_NONE);
    } else {
        uint32_t currentAnim = Units::GetCurrentTorsoAnimId(unit);

        if (!currentAnim && torsoAnim != ANIM_COUNT && torsoAnim != INVALID_ANIMATION && unit.State().m_movement->IsFalling()) {
            Units::PlayBaseAnimation(unit, torsoAnim, ANIM_PLAY_FLAGS::PLAY_NONE);
        } else {
            bool dying = false;
            uint32_t playbackFlags = ANIM_PLAY_FLAGS::PLAY_NONE;

            for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
                const SpellVisualKitRec* kit = effect->m_kitRec;

                if (kit && IsDeadOrDyingAnim(kit->m_animID)) {
                    if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::FORCE_SPECIFIC_ANIMATION) {
                        playbackFlags |= ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION;
                    }

                    if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::BYPASS_ANIMATION_TIERS) {
                        playbackFlags |= ANIM_PLAY_FLAGS::PLAY_BYPASS_ANIMATION_TIERS;
                    }

                    if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL) {
                        playbackFlags |= ANIM_PLAY_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL;
                    }

                    if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::DO_NOT_SHEATHE_WEAPON) {
                        playbackFlags |= ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON;
                    }

                    if (playbackFlags & ANIM_PLAY_FLAGS::PLAY_RAW_ANIMATION_ID_MASK) {
                        dying = true;
                        break;
                    }
                }
            }

            Units::PlayBaseAnimation(unit, currentAnim, dying ? playbackFlags : ANIM_PLAY_FLAGS::PLAY_NONE);
        }
    }

    if (Units::Mount(unit).m_model) {
        model->AttachToParent(Units::Mount(unit).m_model, MODEL_ATTACHMENT_ID::ATTACH_SHIELD, nullptr, 0);
    }

    Units::CreateOrDestroyObjectEffectManager(unit);
    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_MODEL_UPDATE_IN_PROGRESS;
}

int32_t UnitBase::Animate(CGObject_C& object, float elapsed) {
    Unit unit = Unit::Of(object);

    if (unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger->UpdateModel();
        Units::UpdateMountTransitionModel(unit);
        return 1;
    }

    CMovement_C* movement = unit.State().m_movement;

    if ((movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && ((movement->m_flags & MOVEMENTFLAG_MOVE_MASK) || (unit.State().m_clientFlags2 & UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SWIM_SMOOTHING))) {
        C44Matrix matrix;

        if (unit->m_obj->m_guid == Units::s_activeMover) {
            Units::ComputeSmoothedSwimMatrix(unit, &matrix, elapsed, movement->m_flags & MOVEMENTFLAG_FLYING);

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK) {
                unit.State().m_clientFlags2 |= UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_PITCH;
            }
        } else {
            Units::GetSwimMatrix(unit, matrix);
        }

        CM2Model* model = unit->GetObjectModel();
        model->SetWorldTransform(matrix);
        Units::UpdateMountTransitionModel(unit);
        return 1;
    }

    Units::ResetSmoothFacing(unit);

    if (Units::Mount(unit).m_transitionObject && Units::Effects(unit).m_mountTransitionEffect) {
        Units::MountTransitionSetCharacterTransform(unit, elapsed);
    } else {
        Units::UpdateWorldTransform(unit, elapsed);
    }

    Units::UpdateMountTransitionModel(unit);
    return 1;
}

void UnitBase::ShouldRender(CGObject_C& object, uint32_t flags, int32_t& culled, int32_t& hidden) {
    Unit unit = Unit::Of(object);

    ObjectBase::ShouldRender(object, flags, culled, hidden);

    if ((unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING) && !Units::InitializeComponent(unit)) {
        hidden = 1;
    } else if (culled || hidden) {
        if (unit.State().m_appearance->m_characterComponent) {
            unit.State().m_appearance->m_characterComponent->Prep();
        }
    } else if (unit.State().m_appearance->m_characterComponent && !unit.State().m_appearance->m_characterComponent->RenderPrep(0)) {
        hidden = 1;
    } else {
        CM2Model* model = unit->m_worldModel;
        CM2Model* child = nullptr;

        if (model && (model->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_4000)) {
            for (child = model->m_attachList; child; child = child->m_attachNext) {
                if (((child->m_attachParent ? child->m_runtimeFlags >> M2_BITS::M2_BIT_ATTACHED_DRAW_ENABLED : child->m_runtimeFlags >> M2_BITS::M2_BIT_DRAW_ENABLED) & 0x1)) {
                    break;
                }
            }
        }

        if (model && (model->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_4000) && !child) {
            hidden = 1;
        } else if (unit.State().m_vehiclePassenger
            && unit.State().m_vehiclePassenger->m_state
            && (unit.State().m_vehiclePassenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_HIDDEN_BY_SEAT)) {
            hidden = 1;
        }
    }

    if (Units::Mount(unit).m_model) {
        uint32_t visible = (!culled && !hidden) & 0x1;
        CM2Model* model = unit->m_worldModel;

        if (model->m_attachParent) {
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED) | (visible << M2_BITS::M2_BIT_ATTACHED_DRAW_ENABLED);
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED) | (visible << M2_BITS::M2_BIT_ATTACHED_PARTICLES_ENABLED);
        } else {
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_DRAW_ENABLED) | (visible << M2_BITS::M2_BIT_DRAW_ENABLED);
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_PARTICLES_ENABLED) | (visible << M2_BITS::M2_BIT_PARTICLES_ENABLED);
        }

        hidden = 0;
    }
}

void UnitBase::ModelLoaded(CGObject_C& object, CM2Model* model) {
    Unit unit = Unit::Of(object);

    ObjectBase::ModelLoaded(object, model);

    if (unit->GetTransportGUID()) {
        C44Matrix matrix;
        MovementGetTransportMtxX(WOWGUID{ unit->GetTransportGUID() }, &matrix, unit->m_obj->m_guid, __FILE__, __LINE__);

        if (model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) {
            model->m_frameOfReferenceMatrix = matrix;
            model->ChangeFrameOfReference(&model->m_frameOfReferenceMatrix);
        }
    }

    if (model == unit->m_worldModel) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TORSO_BONES;

        if (model->HasBone(KEY_BONE_SPINE_LOW)) {
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_HAS_SPINE_LOW_BONE;
        }

        if (model->HasBone(KEY_BONE_HEAD)) {
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_HAS_HEAD_BONE;
        }

        if (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_HAS_SPINE_LOW_BONE) {
            unit.State().m_animation.m_splitBone = KEY_BONE_SPINE_LOW;
        } else {
            unit.State().m_animation.m_splitBone = (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_HAS_HEAD_BONE) ? KEY_BONE_HEAD : -1;
        }

        unit->UpdateInteractIconAttach();
    } else if (model == Units::Mount(unit).m_model && !Units::Mount(unit).m_model->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_SHIELD)) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_MODELS, "MOUNTDISPLAYIDNOMOUNTATTACHMENT|%d", Units::Mount(unit).m_displayId);
    }

    if (unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_INITED) {
        Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NO_BLEND, ANIM_SELECTION_FLAGS::ALL);

        AnimationDataRec* animRec = g_animationDataDB.GetRecord(Units::GetCurrentTorsoAnimId(unit));

        if (animRec && animRec->m_behaviorID == ANIM_BIRTH) {
            unit->m_fade->m_fadeDuration = 0;
            unit->m_fade->m_alpha = unit->m_fade->m_fadeEndAlpha;
        }

        Units::UpdateObjectEffectAnimationStates(unit);
    }

    if (model == unit->GetObjectModel()) {
        Units::InitWheels(unit);
    }

    if (Units::IsSeatedInVehicle(unit)) {
        Unit vehicle = Unit::Find(WOWGUID{ unit->GetTransportGUID() });

        if (vehicle) {
            if (vehicle.State().m_vehicle && vehicle.State().m_vehicle->m_vehicleRec) {
                vehicle.State().m_vehicle->UpdateLargestPassengerBoundsRadius();
            }

            vehicle->UpdateWorldObject(0);
        }
    }

    if (unit.State().m_spells.m_pendingModelAuraSpellId) {
        if (Units::HasAuraBySpellId(unit, unit.State().m_spells.m_pendingModelAuraSpellId)) {
            SpellRec spellRec;

            if (g_spellDB.GetRecord(unit.State().m_spells.m_pendingModelAuraSpellId, &spellRec)) {
                const SpellVisualRec* visual = GetSpellVisual(&spellRec);

                if (visual) {
                    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_stateKit);

                    if (kit) {
                        PlaySpellVisuaKitData data(&spellRec, kit, SPELL_VISUAL_KIT_STATE);
                        unit->PlaySpellVisualKit(data);
                    }
                }
            }
        }

        unit.State().m_spells.m_pendingModelAuraSpellId = 0;
    }

    if (model == unit->GetObjectModel()) {
        if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->IsMirroringAnimsToPassengers()) {
            unit.State().m_vehicle->StartMirroringAnimsToPassengers();
        }

        if (unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->OverridesModelAnimation()) {
            unit.State().m_vehiclePassenger->StartMirroringVehicleAnims();
        }
    }
}

void UnitBase::PreAnimate(CGObject_C& object, CGWorldFrame* worldFrame) {
    Unit unit = Unit::Of(object);

    uint32_t time = FrameTime::s_curTimeMs;

    if (unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger->CheckForVehicleTransitionAnimTimeout();
    }

    if (static_cast<int32_t>(time - unit.State().m_water.m_nextBreathCheckTime) >= 0) {
        Units::UpdateBreathState(unit, time);
    }

    if (CGGameUI::m_lockedTarget == unit->m_obj->m_guid) {
        CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

        if (player && ((player->m_combatModeFlags & CGPlayer_C::COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_COMBAT) || player->State().m_fight.m_combat.m_attacking.m_guid) && Units::CanAttack(player, unit)) {
            uint32_t flashTime = s_attackFlashTime;
            unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT;

            if (static_cast<int32_t>(time - flashTime - 500) >= 0) {
                s_attackFlashToggle = s_attackFlashToggle == 0;
                flashTime = time;
                s_attackFlashTime = time;
            }

            float t = static_cast<int32_t>(flashTime - time + 500) * 0.002f;

            if (s_attackFlashToggle) {
                t = 1.0f - t;
            }

            s_attackTargetColor[1] = static_cast<uint8_t>(static_cast<int32_t>(t * 128.0f));
            PlayerNameTriggerColorUpdate(unit->m_nameDesc);
        } else if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT) {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT;
            PlayerNameTriggerColorUpdate(unit->m_nameDesc);
        }
    } else if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT) {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT;
        PlayerNameTriggerColorUpdate(unit->m_nameDesc);
    }

    PlayerNameUpdateDrawCallback(unit->m_nameDesc);
    Units::UpdateModelTint(unit, time);

    if (unit->m_fade->m_proceduralFadeStart && static_cast<int32_t>(time - unit->m_fade->m_proceduralFadeDuration - unit->m_fade->m_proceduralFadeStart) >= 0) {
        unit->DoFade(unit->GetBaseAlpha(), unit->m_fade->m_proceduralFadeEndAlpha);
        unit->m_fade->m_proceduralFadeStart = 0;
    }

    ObjectBase::PreAnimate(object, worldFrame);

#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature: DebugTargetPath (0.5.3 checked it in CGObject_C::PreAnimate, after the target selection circle).
    Units::DebugPathingPreAnimate(unit);
#endif

    while (Units::Effects(unit).m_pendingMissiles && static_cast<int32_t>(time - Units::Effects(unit).m_pendingMissiles->m_destroyTime) >= 0) {
        Units::Effects(unit).m_pendingMissiles->DeleteSelf();
    }

    for (CMissile* missile = Units::Effects(unit).m_pendingMissiles; missile; missile = missile->m_next) {
        float t = static_cast<float>(missile->m_destroyTime - time) * 0.0005f;
        float alpha;

        if (t < 0.0f) {
            alpha = 0.0f;
        } else if (t <= 1.0f) {
            alpha = t * t * t;
        } else {
            alpha = 1.0f;
        }

        if (missile->m_model) {
            missile->m_model->SetFadeAlpha(alpha);
        }
    }

    Units::ProcessEmoteQueue(unit);
    Units::CreateRipple(unit, RIPPLE_TRIGGER_UPDATE);

    const VehicleRec* vehicleRec = unit.State().m_vehicle ? unit.State().m_vehicle->m_vehicleRec : nullptr;
    uint32_t pitchBone;
    BOOL fixedFacing;

    if (vehicleRec) {
        pitchBone = vehicleRec->m_flags & VehicleRec::FLAGS::USE_PITCH_BONE;
        fixedFacing = (pitchBone || (vehicleRec->m_flags & VehicleRec::FLAGS::FIXED_FACING)) ? TRUE : FALSE;
    } else {
        pitchBone = 0;
        fixedFacing = FALSE;
    }

    uint32_t moveFlags;

    if (unit.Fields().unitFieldHealth <= 0 ||
      (unit.State().m_vehiclePassenger && (unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_ENTERING ||
        unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_EXITING)) ||
      ((moveFlags = unit.State().m_movement->m_flags) & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) ||
      fixedFacing ||
      !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TORSO_BONES)) {
        unit.State().m_facing->m_renderFacing = unit.State().m_facing->m_smoothTarget.m_value;
        unit.State().m_facing->m_facingVelocity = 0.0f;
        unit.State().m_facing->m_facingBlend = 0.0f;
    } else if (moveFlags & MOVEMENTFLAG_STRAFE_MASK) {
        float offset = (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK) ? 0.7853982f : HALF_PI;
        uint32_t direction = unit.State().m_movement->m_flags & (MOVEMENTFLAG_BACKWARD | MOVEMENTFLAG_STRAFE_LEFT);

        if (direction == (MOVEMENTFLAG_BACKWARD | MOVEMENTFLAG_STRAFE_LEFT) || !direction) {
            offset = -offset;
        }

        unit.State().m_facing->m_facingBlend = 1.0f;
        Units::SmoothFacingAngle(unit, CMath::normalizeAnglePi(CMath::normalizeAnglePi(offset + (unit.State().m_facing->m_smoothTarget.m_value - unit.State().m_facing->m_renderFacing)) + unit.State().m_facing->m_renderFacing));
    } else if (moveFlags & (MOVEMENTFLAG_MOVE_MASK | MOVEMENTFLAG_FALLING)) {
        if (0.0f < unit.State().m_facing->m_facingBlend) {
            unit.State().m_facing->m_facingBlend = unit.State().m_facing->m_facingBlend - CGWorldFrame::GetActive()->m_elapsedSec * 2.5f;

            if (1.0f < unit.State().m_facing->m_facingBlend) {
                unit.State().m_facing->m_facingBlend = 1.0f;
            }

            Units::SmoothFacingAngle(unit, unit.State().m_facing->m_smoothTarget.m_value);
        } else {
            unit.State().m_facing->m_renderFacing = unit.State().m_facing->m_smoothTarget.m_value;
            unit.State().m_facing->m_facingVelocity = 0.0f;
        }
    } else if (unit.State().m_facing->m_facingBlend < 1.0f) {
        unit.State().m_facing->m_facingBlend = CGWorldFrame::GetActive()->m_elapsedSec * 2.5f + unit.State().m_facing->m_facingBlend;
    }

    float delta = CMath::normalizeAnglePi(unit.State().m_facing->m_smoothTarget.m_value - unit.State().m_facing->m_renderFacing);
    float absDelta = fabsf(delta);
    float turn = 0.0f;
    bool clearTwist = absDelta < 0.001f;

    if (!clearTwist) {
        if (HALF_PI < absDelta) {
            turn = delta < 0.0f ? -(absDelta - HALF_PI) : absDelta - HALF_PI;
        }

        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_MASK) && !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_OR_CAMERA_CONTROL)) {
            float maxTurn = static_cast<float>(OsGetAsyncTimeMs() - unit.State().m_facing->m_lastTurnTimeMs) * 0.001f * unit.State().m_movement->m_turnRate * 8.0f;
            float step = absDelta < maxTurn ? absDelta : maxTurn;
            turn = (delta < 0.0f ? -step : step) + turn;
        }

        unit.State().m_facing->m_renderFacing = CMath::normalizeAnglePi(turn + unit.State().m_facing->m_renderFacing);
        float remaining = fabsf(CMath::normalizeAnglePi(unit.State().m_facing->m_smoothTarget.m_value - unit.State().m_facing->m_renderFacing));

        if (remaining < 0.00001f) {
            clearTwist = true;
        } else {
            if (!Units::Mount(unit).m_model && (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_HAS_SPINE_LOW_BONE)) {
                float twist = remaining;

                if (unit->m_obj->m_guid != Units::s_activeMover || Units::s_trackingType == TRACKTYPE_NONE) {
                    twist = twist * 0.5f;
                }

                if (0.7853982f < twist) {
                    twist = 0.7853982f;
                }

                float angle = delta < 0.0f ? -twist : twist;
                unit->m_worldModel->SetBoneFlags(KEY_BONE_SPINE_LOW, ModelBones::F_PROCEDURAL, ModelBones::F_PROCEDURAL);
                CM2Model* model = unit->m_worldModel;
                C3Vector axis(0.0f, 0.0f, 1.0f);
                model->SetBoneProceduralTransform(KEY_BONE_SPINE_LOW, C44Matrix::Rotation(angle, axis, true));
                remaining = remaining - twist;
            }

            if (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_HAS_HEAD_BONE) {
                float twist = 0.7853982f <= remaining ? 0.7853982f : remaining;
                float angle = delta < 0.0f ? -twist : twist;
                unit->m_worldModel->SetBoneFlags(KEY_BONE_HEAD, ModelBones::F_PROCEDURAL, ModelBones::F_PROCEDURAL);
                CM2Model* model = unit->m_worldModel;
                C3Vector axis(0.0f, 0.0f, 1.0f);
                model->SetBoneProceduralTransform(KEY_BONE_HEAD, C44Matrix::Rotation(angle, axis, true));
            }
        }
    }

    if (clearTwist) {
        unit->m_worldModel->SetBoneFlags(KEY_BONE_SPINE_LOW, 0, ModelBones::F_PROCEDURAL);
        unit->m_worldModel->SetBoneFlags(KEY_BONE_HEAD, 0, ModelBones::F_PROCEDURAL);
    }

    if (pitchBone) {
        unit->m_worldModel->SetBoneFlags(KEY_BONE_SPINE_LOW, ModelBones::F_PROCEDURAL, ModelBones::F_PROCEDURAL);
        C3Vector axis(0.0f, 1.0f, 0.0f);
        CM2Model* model = unit->m_worldModel;
        model->SetBoneProceduralTransform(KEY_BONE_SPINE_LOW, C44Matrix::Rotation(-Units::GetPitch(unit), axis, true));
    }

    Units::RotateWheels(unit);
    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING;

    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_LOCOMOTION_MASK) && (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !static_cast<CGPlayer_C*>(unit.Object())->m_lootTarget.m_guid) && (Units::GetClientStandState(unit) == UNIT_STANDING)) {
        if (turn > 0.00001f) {
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_LEFT;
        } else if (turn < -0.00001f) {
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_RIGHT;
        }

        uint32_t sequence = unit->GetObjectModel()->GetBoneSequenceId(M2_KEY_BONE_NONE);
        uint32_t flags = unit.State().m_movement->m_flags;
        uint32_t wanted = sequence;

        if ((flags & MOVEMENTFLAG_TURN_LEFT) || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_LEFT)) {
            wanted = 11;
        } else if ((flags & MOVEMENTFLAG_TURN_RIGHT) || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_RIGHT)) {
            wanted = 12;
        } else if (sequence == 11 || sequence == 12) {
            wanted = 0;
        }

        // WoWFix335 npc-turn-attack-anim: original calls UpdateBaseAnimation(0, -1) when CanPlayTurnAnim() is nonzero
        if (sequence != wanted) {
            Units::CanPlayTurnAnim(unit);
        }
    }

    CM2Model* worldModel = unit->m_worldModel;

    if (worldModel) {
        if (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_HIDE_BODY) {
            worldModel->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_4000;
        } else {
            worldModel->m_runtimeFlags &= ~M2_FLAGS::M2_UNKNOWN_4000;
        }
    }

    Units::UpdateDelayedSpellVisualKits(unit);
}

BOOL IsEmoteAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_EMOTE_TALK:
        case ANIM_EMOTE_EAT:
        case ANIM_EMOTE_WORK:
        case ANIM_EMOTE_USE_STANDING:
        case ANIM_EMOTE_TALK_EXCLAMATION:
        case ANIM_EMOTE_TALK_QUESTION:
        case ANIM_EMOTE_BOW:
        case ANIM_EMOTE_WAVE:
        case ANIM_EMOTE_CHEER:
        case ANIM_EMOTE_DANCE:
        case ANIM_EMOTE_LAUGH:
        case ANIM_EMOTE_SLEEP:
        case ANIM_EMOTE_SIT_GROUND:
        case ANIM_EMOTE_RUDE:
        case ANIM_EMOTE_ROAR:
        case ANIM_EMOTE_KISS:
        case ANIM_EMOTE_CRY:
        case ANIM_EMOTE_CHICKEN:
        case ANIM_EMOTE_APPLAUD:
        case ANIM_EMOTE_SHOUT:
        case ANIM_EMOTE_FLEX:
        case ANIM_EMOTE_SHY:
        case ANIM_EMOTE_POINT:
        case ANIM_EMOTE_SALUTE:
        case ANIM_EMOTE_WORK_NO_SHEATHE:
        case ANIM_EMOTE_STUN_NO_SHEATHE:
        case ANIM_EMOTE_USE_STANDING_NO_SHEATHE:
        case ANIM_DRUID_BEAR_MAUL:
        case ANIM_EMOTE_YES:
        case ANIM_EMOTE_NO:
        case ANIM_EMOTE_TRAIN:
            return TRUE;
        default:
            return FALSE;
    }
}

BOOL IsSpellCastAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_SPELL:
        case ANIM_SPELL_CAST:
        case ANIM_SPELL_CAST_AREA:
        case ANIM_SPELL_CAST_DIRECTED:
        case ANIM_SPELL_CAST_OMNI:
            return TRUE;
        default:
            return FALSE;
    }
}

BOOL IsThrownWeaponAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior == ANIM_ATTACK_THROWN || (behavior > ANIM_HOLD_RIFLE && behavior <= ANIM_LOAD_THROWN)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsBowAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior == ANIM_ATTACK_BOW || behavior == ANIM_LOAD_BOW || behavior == ANIM_HOLD_BOW) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsRifleAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior == ANIM_ATTACK_RIFLE || behavior == ANIM_LOAD_RIFLE || behavior == ANIM_HOLD_RIFLE) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL Units::CanPlayTurnAnim(Unit unit) {
    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) && !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING)) {
        return FALSE;
    }

    if (unit.State().m_movement->IsSplineFlyerOrHoveringFlyingOrSwimming()) {
        return FALSE;
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->HasHighPriorityAnim()) {
        return FALSE;
    }

    uint32_t animId = Units::GetCurrentTorsoAnimId(unit);

    if (IsEmoteAnim(animId) || IsSpellCastAnim(animId) || IsThrownWeaponAnim(animId) || IsBowAnim(animId) || IsRifleAnim(animId) || (unit.State().m_animation.m_animFlags & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_LANDING | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_BIRTH | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_SUBMERGE))) {
        return FALSE;
    }

    return TRUE;
}

void Units::UpdateBreathState(Unit unit, uint32_t time) {
    int32_t liquidType;
    float height;
    int32_t unknown4;
    unit.State().m_clientFlags &= ~(UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_UNDERWATER_BREATH_PARTICLES | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COLD_BREATH_PARTICLES);

    if (World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &height, &unknown4)) {
        float headHeight = unit->m_height * unit->m_scale;

        if (headHeight + UNDERWATER_BUBBLE_THRESHOLD < height - unit->GetPosition().z) {
            unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_UNDERWATER_BREATH_PARTICLES;
            unit.State().m_water.m_nextBreathCheckTime = time + 10000;
            return;
        }
    }

    if (AreaListZoneHasBreathParticles(unit->m_worldObject)) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COLD_BREATH_PARTICLES;
    }

    unit.State().m_water.m_nextBreathCheckTime = time + 10000;
}

void Units::UpdateModelTint(Unit unit, uint32_t time) {
    CImVector color;
    color.b = 0xFF;
    color.g = 0xFF;
    color.r = 0xFF;
    color.a = 0xFF;

    if (!Units::GetFlashColor(unit, time, color) && Units::Effects(unit).m_procEffects) {
        color = Units::Effects(unit).m_procEffects->m_color;
    }

    float r = color.r * ONE_OVER_255;
    float g = color.g * ONE_OVER_255;
    float b = ONE_OVER_255 * color.b;
    CM2Model* model = unit->GetObjectModel();
    model->SetDiffuseTint(C3Vector(r, g, b));
}

void Units::ProcessEmoteQueue(Unit unit) {
    if (unit.State().m_animation.m_emoteQueue[0].emoteID == -1) {
        return;
    }

    uint32_t index;

    for (index = 0; index < 4; index++) {
        if (unit.State().m_animation.m_emoteQueue[index].emoteID) {
            break;
        }
    }

    if (index == 4) {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESTORE_SHEATHE_ON_ANIM_END;
        unit.State().m_animation.m_emoteQueue[0].emoteID = -1;
        return;
    }

    if (unit.State().m_animation.m_emoteQueue[index].delay > OsGetAsyncTimeMs()) {
        return;
    }

    EmotesRec* emote = g_emotesDB.GetRecord(unit.State().m_animation.m_emoteQueue[index].emoteID);
    Units::PlayBaseAnimation(unit, emote->m_animID, ANIM_PLAY_FLAGS::PLAY_NONE);
    unit.State().m_animation.m_emoteQueue[index].emoteID = 0;

    if (index < 3 && unit.State().m_animation.m_emoteQueue[index + 1].emoteID) {
        M2SequenceInfo info;
        info.Clear();
        unit->m_worldModel->GetSequenceInfo(emote->m_animID, 0, info);
        unit.State().m_animation.m_emoteQueue[index + 1].delay += OsGetAsyncTimeMs() + info.m_duration + 500;
    } else {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESTORE_SHEATHE_ON_ANIM_END;
        unit.State().m_animation.m_emoteQueue[0].emoteID = -1;
    }
}

void Units::SmoothFacingAngle(Unit unit, float facing) {
    float target = unit.State().m_facing->m_smoothTarget.m_value;

    if (target + PI < unit.State().m_facing->m_renderFacing) {
        target = target + TWO_PI;
    } else if (target - PI > unit.State().m_facing->m_renderFacing) {
        target = target - TWO_PI;
    }

    if (unit.State().m_facing->m_renderFacing + 1.5704823f < target) {
        unit.State().m_facing->m_renderFacing = target - 1.5704823f;
    } else if (unit.State().m_facing->m_renderFacing - 1.5704823f > target) {
        unit.State().m_facing->m_renderFacing = target + 1.5704823f;
    }

    float render = CMath::normalizeAnglePi(unit.State().m_facing->m_renderFacing);
    unit.State().m_facing->m_renderFacing = render;

    if (facing + PI < render) {
        facing = facing + TWO_PI;
    } else if (facing - PI > render) {
        facing = facing - TWO_PI;
    }

    float elapsed = CGWorldFrame::GetActive()->m_elapsedSec;
    float k = elapsed * 20.0f;
    float damping = 1.0f / (k + (k * k * k * 0.235f + k * k * 0.48f) + 1.0f);
    float offset = unit.State().m_facing->m_renderFacing - facing;
    float change = elapsed * (offset * 20.0f + unit.State().m_facing->m_facingVelocity);
    unit.State().m_facing->m_renderFacing = (offset + change) * damping + facing;
    unit.State().m_facing->m_facingVelocity = damping * (unit.State().m_facing->m_facingVelocity - 20.0f * change);
    unit.State().m_facing->m_renderFacing = facing * (1.0f - unit.State().m_facing->m_facingBlend) + unit.State().m_facing->m_renderFacing * unit.State().m_facing->m_facingBlend;
}

void Units::RotateWheels(Unit unit) {
    if (!unit.State().m_wheels.m_wheelMask) {
        return;
    }

    CM2Model* model = unit->GetObjectModel();
    STORM_ASSERT(model->IsLoaded());
    int32_t elapsedMs = FrameTime::s_curTimeMs - unit.State().m_wheels.m_lastWheelUpdateTime;

    if (elapsedMs <= 1) {
        elapsedMs = 1;
    } else if (elapsedMs >= 500) {
        elapsedMs = 500;
    }

    CMovement_C* movement = unit.State().m_movement;
    unit.State().m_wheels.m_lastWheelUpdateTime = FrameTime::s_curTimeMs;
    uint32_t flags = movement->m_flags;
    float elapsed = elapsedMs * 0.001f;
    float distance;

    if (flags & (MOVEMENTFLAG_STRAFE_MASK | MOVEMENTFLAG_FORWARD)) {
        distance = movement->m_currentSpeed * elapsed;
    } else if (flags & MOVEMENTFLAG_BACKWARD) {
        distance = -(movement->m_currentSpeed * elapsed);
    } else {
        distance = 0.0f;
    }

    float turn;

    if (flags & MOVEMENTFLAG_TURN_LEFT) {
        turn = (-movement->m_turnRate - unit.State().m_facing->m_smoothTarget.m_velocity) * elapsed;
    } else if (flags & MOVEMENTFLAG_TURN_RIGHT) {
        turn = (movement->m_turnRate - unit.State().m_facing->m_smoothTarget.m_velocity) * elapsed;
    } else {
        turn = -(elapsed * unit.State().m_facing->m_smoothTarget.m_velocity);
    }

    CMoveSpline* spline = movement->m_spline;

    if ((spline && !(spline->flags & SPLINEFLAG_NO_SPLINE) && (spline->flags & SPLINEFLAG_FLYING)) || (flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK)) {
        for (int32_t i = 0; i < NUM_WHEEL_KEY_BONES; i++) {
            if ((1 << i) & unit.State().m_wheels.m_wheelMask) {
                model->SetBoneFlags(KEY_BONE_WHEEL1 + i, ModelBones::F_PROCEDURAL, ModelBones::F_PROCEDURAL);
                C3Vector axis(0.0f, 1.0f, 0.0f);
                model->SetBoneProceduralTransform(KEY_BONE_WHEEL1 + i, C44Matrix::Rotation(unit.State().m_wheels.m_wheelAngles[i], axis, true));
            }
        }
    } else {
        for (int32_t i = 0; i < NUM_WHEEL_KEY_BONES; i++) {
            if ((1 << i) & unit.State().m_wheels.m_wheelMask) {
                C3Vector pivot = model->GetBonePivot(KEY_BONE_WHEEL1 + i);

                if (fabsf(pivot.z) > 0.001f) {
                    C44Matrix transform = model->m_worldTransform;
                    float scale = CMath::sqrt_(transform.a1 * transform.a1 + transform.a0 * transform.a0 + transform.a2 * transform.a2);
                    pivot.x = pivot.x * scale;
                    pivot.y = pivot.y * scale;
                    pivot.z = pivot.z * scale;
                    unit.State().m_wheels.m_wheelAngles[i] = (pivot.y * turn + distance) / pivot.z + unit.State().m_wheels.m_wheelAngles[i];

                    while (unit.State().m_wheels.m_wheelAngles[i] < -PI) {
                        unit.State().m_wheels.m_wheelAngles[i] = unit.State().m_wheels.m_wheelAngles[i] + TWO_PI;
                    }

                    while (unit.State().m_wheels.m_wheelAngles[i] > PI) {
                        unit.State().m_wheels.m_wheelAngles[i] = unit.State().m_wheels.m_wheelAngles[i] - TWO_PI;
                    }
                }

                model->SetBoneFlags(KEY_BONE_WHEEL1 + i, ModelBones::F_PROCEDURAL, ModelBones::F_PROCEDURAL);
                C3Vector axis(0.0f, 1.0f, 0.0f);
                model->SetBoneProceduralTransform(KEY_BONE_WHEEL1 + i, C44Matrix::Rotation(unit.State().m_wheels.m_wheelAngles[i], axis, true));
            }
        }
    }
}

void Units::CreateRipple(Unit unit, uint32_t trigger) {
    int32_t liquidType;
    float liquidHeight;
    int32_t unknown4;

    if (!World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &liquidHeight, &unknown4)) {
        return;
    }

    int32_t flag8;
    int32_t flag9;
    World::QueryObjectLiquidFlags(unit->m_worldObject, &flag8, &flag9);

    if (!flag8) {
        return;
    }

    uint32_t type = RIPPLE_IDLE;

    if (trigger != RIPPLE_TRIGGER_UPDATE) {
        unit.State().m_water.m_nextRippleTime = 0;

        if (trigger == RIPPLE_TRIGGER_UNKNOWN_201) {
            type = RIPPLE_SPLASH;
        }
    } else {
        uint32_t flags = unit.State().m_movement->m_flags;

        if (flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK) {
            type = RIPPLE_MOVE;
        } else if (flags & MOVEMENTFLAG_TURN_MASK) {
            type = RIPPLE_TURN;
        }
    }

    float maxDepth = unit.State().m_movement->m_collisionHeight + unit.State().m_movement->m_collisionHeight;

    if (maxDepth <= 1.0f) {
        maxDepth = 1.0f;
    }

    float halfDepth = maxDepth * 0.5f;
    float depth = liquidHeight - unit->GetPosition().z;

    if (!(depth < maxDepth)) {
        return;
    }

    uint32_t time = FrameTime::s_curTimeMs;

    if (unit.State().m_water.m_nextRippleTime && static_cast<int32_t>(time - unit.State().m_water.m_nextRippleTime) < 0) {
        return;
    }

    C3Vector position = unit->GetPosition();
    position.z = liquidHeight;
    float speedFactor = 1.0f;
    float speed = unit.State().m_movement->m_currentSpeed;

    if (s_rippleDirectional[type] && speed > 0.0001f) {
        if (speed >= 20.0f) {
            speedFactor = 2.5f / 20.0f;
        } else {
            speedFactor = 2.5f / speed;
        }
    }

    float invSpeed = 1.0f / speedFactor;
    float facing = unit->GetFacing();
    float scale = unit->GetScale() * 0.33333334f;
    float size = (CRandom::ufloat_(g_rndSeed) * 0.2f - 0.1f + 1.0f) * scale;

    if (size < 0.33333334f) {
        size = 0.33333334f;
    } else if (size >= 1.6666666f) {
        size = 1.6666666f;
    }

    float alpha = CRandom::ufloat_(g_rndSeed) * 0.1f - 0.05f + 0.65f;
    float rippleSpeed = (CRandom::ufloat_(g_rndSeed) * 1.5f - 0.75f + 3.75f) * 12.0f * 0.027777778f * invSpeed;
    float width = 0.16666667f;
    float depthFactor = 1.0f;

    if (depth > halfDepth) {
        depthFactor = (maxDepth - depth) / (maxDepth - halfDepth) * 0.5f + 0.5f;
        width = 0.16666667f * depthFactor;
        alpha = depthFactor * alpha;
        size = depthFactor * size;
    }

    if (type == RIPPLE_IDLE) {
        width = width * 0.8f;
        rippleSpeed = rippleSpeed * 0.25f;
        size = size * 0.6f;
    }

    uint8_t directional = s_rippleDirectional[type];
    float angle;

    if (directional) {
        angle = facing;
        uint32_t flags = unit.State().m_movement->m_flags;

        if (flags & MOVEMENTFLAG_STRAFE_LEFT) {
            if (flags & MOVEMENTFLAG_FORWARD) {
                angle = angle + 0.7853982f;
            } else if (flags & MOVEMENTFLAG_BACKWARD) {
                angle = angle + 2.3561945f;
            } else {
                angle = angle + HALF_PI;
            }
        } else if (flags & MOVEMENTFLAG_STRAFE_RIGHT) {
            if (flags & MOVEMENTFLAG_FORWARD) {
                angle = angle - 0.7853982f;
            } else if (flags & MOVEMENTFLAG_BACKWARD) {
                angle = angle - 2.3561945f;
            } else {
                angle = angle - HALF_PI;
            }
        } else if (flags & MOVEMENTFLAG_BACKWARD) {
            angle = angle + PI;
        }
    } else {
        angle = CRandom::ufloat_(g_rndSeed) * TWO_PI;
    }

    World::CreateWaterRipple(position, angle, size, alpha, width, rippleSpeed, directional, unit->m_obj->m_guid == Units::s_activeMover);

    if (s_rippleDirectional[type]) {
        unit.State().m_water.m_nextRippleTime = time - static_cast<int32_t>(depthFactor * speedFactor * 0.25f * -1000.0f);
    } else {
        unit.State().m_water.m_nextRippleTime = CRandom::dice_(50, g_rndSeed) + time + 400;
    }
}

void Units::UpdateDelayedSpellVisualKits(Unit unit) {
    uint32_t count = Units::Effects(unit).m_delayedSpellVisualKits.m_count;
    int32_t pending = 0;

    if (!count) {
        return;
    }

    for (uint32_t i = 0; i < count; i++) {
        DelayedSpellVisualKit* delayed = &Units::Effects(unit).m_delayedSpellVisualKits.m_data[i];

        if (!(delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::IN_USE)) {
            continue;
        }

        if (static_cast<int32_t>(FrameTime::s_curTimeMs - delayed->m_activationTime) < 0) {
            pending++;
            continue;
        }

        if (delayed->m_activationType == DelayedSpellVisualKit::ACTIVATION_TYPE::SCHEDULED) {
            SpellRec spellRec;

            if (g_spellDB.GetRecord(delayed->m_spellId, &spellRec)) {
                SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(delayed->m_kitId);

                if (kit) {
                    PlaySpellVisuaKitData data(&spellRec, kit, delayed->m_kitType);

                    if (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::HAS_POSITION) {
                        data.m_position = &delayed->m_position;
                        data.m_transportGUID = delayed->m_targetGuid;
                    }

                    data.m_playAnim = (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::PLAY_ANIM) != 0;
                    data.m_harmful = (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::HARMFUL) != 0;
                    data.m_skipBeamWait = TRUE;
                    data.m_lightningAttachment = delayed->m_lightningAttachment;
                    unit->PlaySpellVisualKit(data);
                }
            }
        }

        delayed->m_flags &= ~DelayedSpellVisualKit::DELAY_FLAGS::IN_USE;
    }

    if (!pending && count) {
        unit.State().m_effects->m_delayedSpellVisualKits.SetCount(0);
    }
}

void UnitBase::RefreshInteractIcon(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return;
    }

    if (Units::UnitReaction(unit, player) < UNIT_REACTION_NEUTRAL) {
        unit->m_questStatus = QUEST_GIVER_STATUS::QUEST_GIVER_NONE;
        unit->m_interactIconType = CGObject_C::INTERACT_ICON_NONE;
        unit->RemoveInteractIcon();
        return;
    }

    if (unit->IsQuestGiver()) {
        player->UpdateQuestStatus(unit.Object());
    } else {
        unit->m_questStatus = QUEST_GIVER_STATUS::QUEST_GIVER_NONE;
    }

    if (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER) {
        player->UpdateTaxiStatus(unit);
    } else {
        unit->m_interactIconType = CGObject_C::INTERACT_ICON_NONE;
    }

    if (!unit->IsQuestGiver() && !(unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER)) {
        unit->RemoveInteractIcon();
    }
}

void Units::OnPvPFlagChanged(Unit unit, uint8_t oldFlags) {
    if (oldFlags == unit.Fields().pvpFlags) {
        return;
    }

    Units::UpdateReaction(unit, false);

    if (Units::IsActivePlayer(unit) && (unit.Fields().pvpFlags & UNIT_PVP_FLAG_PVP)) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_PVP);
    }
}

void UnitBase::ScaleChangeUpdate(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    Units::UpdateSelectionRadius(unit);
    unit->UpdateEffectAttachments();
    unit->UpdateInteractIconScale();

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        unit.State().m_vehicle->UpdateLargestPassengerBoundsRadius();
    }
}

void UnitBase::ScaleChangeFinished(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (unit->m_nameDesc) {
        PlayerNameTriggerNameRegenerate(unit->m_nameDesc);
    }

    Units::UpdateSelectionRadius(unit);
    unit->UpdateEffectAttachments();
    unit->UpdateInteractIconScale();

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        unit.State().m_vehicle->UpdateLargestPassengerBoundsRadius();
    }
}

void Units::RenderAutoTrackCursor(Unit unit) {
    if (unit->m_obj->m_guid != Units::s_activeMover || Units::s_trackingType == TRACKTYPE_NONE || (Units::s_trackingType != TRACKTYPE_MOVE && Units::s_trackingType != TRACKTYPE_ATTACK)) {
        return;
    }

    int32_t phase = OsGetAsyncTimeMs() % s_trackCursorPeriod;
    float size = (sinf(phase * TWO_PI / static_cast<int32_t>(s_trackCursorPeriod)) + 1.0f) * 0.5f * (s_trackCursorMaxSize - s_trackCursorMinSize) + s_trackCursorMinSize;
    C3Vector position = unit.State().m_movement->GetPosition(Units::s_trackingPosition);
    CAaBox box(C3Vector(position.x - size, position.y - size, position.z - size), C3Vector(position.x + size, position.y + size, position.z + size));
    C44Matrix matrix;
    unit->BuildSelectionRotMatrix(&matrix, &Units::s_trackingPosition);
    g_theGxDevicePtr->RsPush();

    if (unit->SetCircleRenderStates()) {
        CImVector color;
        color.b = 0x7F;
        color.g = 0xFF;
        color.r = 0xFF;
        color.a = 0xFF;
        ProjectTex::Render2d(box, color, &matrix, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_DOODADS, 0.4f);
    }

    g_theGxDevicePtr->RsPop();
}

void UnitBase::Render(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    Units::RenderAutoTrackCursor(unit);
}

void Units::PlayFallLandAnimation(Unit unit, uint32_t oldFlags, int32_t jumping) {
    uint32_t landing = unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_FALL_LAND_PENDING;
    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_FALL_LAND_PENDING;

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->HasHighPriorityAnim()) {
        return;
    }

    if (unit.State().m_vehiclePassenger && (unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_EXIT_DELAY || unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_EXITING)) {
        return;
    }

    if (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_AIRBORNE_DEATH) {
        Units::PlayBaseAnimation(unit, ANIM_DEATH_END, ANIM_PLAY_FLAGS::PLAY_NONE);
        return;
    }

    if (jumping || (oldFlags & MOVEMENTFLAG_FALLING_FAR) || landing) {
        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK)) {
            uint32_t flags = unit.State().m_movement->m_flags;

            if (!(flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
                Units::PlayUnitSound(unit, UNITSOUNDTYPE_JUMPEND, 1);
                Units::PlayBaseAnimation(unit, ANIM_JUMP_END, ANIM_PLAY_FLAGS::PLAY_NONE);
                return;
            }

            if (!(flags & MOVEMENTFLAG_BACKWARD) && !(flags & MOVEMENTFLAG_WALKING) && !Units::IsRunning(unit)) {
                Units::PlayUnitSound(unit, UNITSOUNDTYPE_JUMPEND, 1);
                Units::PlayBaseAnimation(unit, ANIM_JUMP_LAND_RUN, ANIM_PLAY_FLAGS::PLAY_NONE);
                return;
            }
        }
    } else if (!((unit.State().m_movement->m_flags ^ oldFlags) & (MOVEMENTFLAG_HORIZONTAL_MOVE_MASK | MOVEMENTFLAG_DISABLE_GRAVITY))) {
        return;
    }

    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
}

// Fall distances that play the injury sound and fall damage visual: past 13 yards for a
// living unit, from 70 yards for a dead one. Names inferred.
static const float FALL_INJURY_DISTANCE = 13.0f;
static const float FALL_INJURY_DISTANCE_DEAD = 70.0f;

void Units::OnCollideFallLand(Unit unit, uint32_t oldFlags, int32_t jumping) {
    Units::PlayFallLandAnimation(unit, oldFlags, jumping);

    if (!Units::IsClientControlled(unit) || unit.State().m_movement->IsSplineFlyerOrSwimmingOrSafeFalling()) {
        return;
    }

    float distance = unit.State().m_movement->GetDistanceFallen();

    if (distance >= FALL_INJURY_DISTANCE_DEAD || (distance > FALL_INJURY_DISTANCE && !Units::IsDeadOrGhost(unit))) {
        if (!(unit->m_obj->m_type & TYPE_PLAYER) || (!(static_cast<CGPlayer_C*>(unit.Object())->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_OUT_OF_BOUNDS) && unit.Fields().unitFieldHealth > 0)) {
            Units::PlayUnitSound(unit, UNITSOUNDTYPE_INJURY_FALL, 1);
        }

        Units::HandleEnvironmentDamage(unit, ENVIRONMENTAL_DAMAGE_FALLING, 0, 0, 0);
    }
}

int32_t Units::OnCollideFallLandNotify(Unit unit, uint32_t time, uint32_t oldFlags, uint32_t oldFlags2, int32_t jumping) {
    Units::OnCollideFallLand(unit, oldFlags, jumping);
    int32_t sent = 0;

    if (((unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FALL_UPDATE_PENDING) || unit.State().m_movement->GetDistanceFallen() > 0.027777778f) && Units::SendMovementUpdate(unit, time, MSG_MOVE_FALL_LAND, 0.0f, 0, 0, 0xFF)) {
        sent = 1;
    }

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_REPOP_ON_LANDING_PENDING) {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_REPOP_ON_LANDING_PENDING;
        STORM_ASSERT(unit->IsA(TYPE_PLAYER));
        static_cast<CGPlayer_C*>(unit.Object())->HandleRepopRequest(true);
    }

    return sent;
}

void Units::OnCollideFallReset(Unit unit, uint32_t time) {
    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FALL_UPDATE_PENDING) {
        Units::SendMovementUpdate(unit, time, CMSG_MOVE_FALL_RESET, 0.0f, 0, 0, 0xFF);
    }
}

void Units::SendSplineDone(Unit unit, uint32_t time, uint32_t splineId) {
    STORM_ASSERT(!Units::IsSplineMover(unit));
    STORM_ASSERT(Units::IsActiveMover(unit));

    CDataStore msg;
    [[maybe_unused]] int32_t allowedToSendMsg = Units::BuildMovementUpdate(unit, time, CMSG_MOVE_SPLINE_DONE, &msg, 0.0f, 0);
    STORM_ASSERT(allowedToSendMsg);
    msg.Put(splineId);
    msg.Finalize();
    ClientServices::Send2(&msg);
    unit.State().m_movement->UpdateHeartbeatTimerA(time);
    CGInputControl* input = CGInputControl::GetActive();
    input->UpdateHalted();
    input->UpdatePlayer(time, 1);
}

BOOL IsMeleeAttackAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_COMBAT_CRITICAL:
        case ANIM_ATTACK_UNARMED:
        case ANIM_ATTACK_1H:
        case ANIM_ATTACK_2H:
        case ANIM_ATTACK_2HL:
        case ANIM_PARRY_UNARMED:
        case ANIM_PARRY_1H:
        case ANIM_PARRY_2H:
        case ANIM_PARRY_2HL:
        case ANIM_SHIELD_BLOCK:
        case ANIM_DODGE:
        case ANIM_BLOCK:
        case ANIM_SPECIAL_1H:
        case ANIM_SPECIAL_2H:
        case ANIM_SHIELD_BASH:
        case ANIM_ATTACK_1H_PIERCE:
        case ANIM_ATTACK_2H_LOOSE_PIERCE:
        case ANIM_ATTACK_OFF:
        case ANIM_ATTACK_OFF_PIERCE:
        case ANIM_KICK:
        case ANIM_ATTACK_UNARMED_OFF:
        case ANIM_SPECIAL_UNARMED:
        case ANIM_DRUID_CAT_POUNCE:
        case ANIM_DRUID_CAT_RIP:
        case ANIM_DRUID_CAT_RAKE:
        case ANIM_DRUID_CAT_RAVAGE:
        case ANIM_DRUID_CAT_CLAW:
        case ANIM_DRUID_CAT_COWER:
        case ANIM_DRUID_BEAR_SWIPE:
        case ANIM_DRUID_BEAR_BITE:
        case ANIM_DRUID_BEAR_MAUL:
        case ANIM_DRUID_BEAR_BASH:
        case ANIM_MUTILATE:
            return TRUE;
        default:
            return FALSE;
    }
}

void ApplyKitAnimFlags(SpellVisualKitRec::KIT_FLAGS kitFlags, uint32_t* playbackFlags) {
    if (!playbackFlags) {
        return;
    }

    if (kitFlags & SpellVisualKitRec::KIT_FLAGS::FORCE_SPECIFIC_ANIMATION) {
        *playbackFlags |= ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION;
    }

    if (kitFlags & SpellVisualKitRec::KIT_FLAGS::BYPASS_ANIMATION_TIERS) {
        *playbackFlags |= ANIM_PLAY_FLAGS::PLAY_BYPASS_ANIMATION_TIERS;
    }

    if (kitFlags & SpellVisualKitRec::KIT_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL) {
        *playbackFlags |= ANIM_PLAY_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL;
    }

    if (kitFlags & SpellVisualKitRec::KIT_FLAGS::DO_NOT_SHEATHE_WEAPON) {
        *playbackFlags |= ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON;
    }
}

BOOL Units::HasAnim466(Unit unit) {
    uint32_t animId = Units::ResolveAnimForModel(unit, ANIM_DEATH_START, nullptr);
    return unit->m_worldModel && unit->m_worldModel->HasSequence(animId);
}

BOOL Units::ChooseDeathAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags) {
    if (!Units::IsDeadOrAttachmentDying(unit)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::DEATH) == 0;
    }

    if (Units::IsSeatedInVehicle(unit) && !(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_PLAY_DEATH_ANIMATION)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::DEATH) == 0;
    }

    uint32_t kitPlaybackFlags = ANIM_PLAY_FLAGS::PLAY_NONE;

    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        const SpellVisualKitRec* kit = effect->m_kitRec;

        if (kit && IsDeadOrDyingAnim(kit->m_animID)) {
            if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::FORCE_SPECIFIC_ANIMATION) {
                kitPlaybackFlags |= ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION;
            }

            if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::BYPASS_ANIMATION_TIERS) {
                kitPlaybackFlags |= ANIM_PLAY_FLAGS::PLAY_BYPASS_ANIMATION_TIERS;
            }

            if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL) {
                kitPlaybackFlags |= ANIM_PLAY_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL;
            }

            if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::DO_NOT_SHEATHE_WEAPON) {
                kitPlaybackFlags |= ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON;
            }

            if (kitPlaybackFlags & ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION) {
                *anim = effect->m_kitRec->m_animID;

                if (playbackFlags) {
                    *playbackFlags |= ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION;
                }

                return TRUE;
            }
        }
    }

    uint32_t torsoAnim = Units::GetCurrentTorsoAnimId(unit);

    if ((unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_AIRBORNE_DEATH) && IsDeadOrDyingAnim(torsoAnim)) {
        return TRUE;
    }

    if (Units::HasAnim466(unit)) {
        if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING) || unit.State().m_movement->IsOnFallingSpline() || unit.State().m_movement->IsOnParabolicSpline()) {
            *anim = ANIM_DEATH_START;
        } else {
            *anim = ANIM_DEATH_END_HOLD;
        }

        return TRUE;
    }

    uint32_t moveFlags = unit.State().m_movement->m_flags;

    if ((!(moveFlags & MOVEMENTFLAG_FALLING) || !(moveFlags & MOVEMENTFLAG_FALLING_FAR)) && !IsDyingAnim(torsoAnim) && (selectionMask & ANIM_SELECTION_FLAGS::DEATH)) {
        *anim = (moveFlags & MOVEMENTFLAG_SWIMMING) ? ANIM_DROWNED : ANIM_DEAD;
    }

    return TRUE;
}

int32_t Units::GetSpellVisualKitAnim(Unit unit, uint32_t* anim, SpellVisualKitRec::KIT_FLAGS* kitFlags) {
    if (unit.State().m_animation.m_specialIdleAnim != INVALID_ANIMATION) {
        return 0;
    }

    bool casting = true;
    SpellRec spellRec;

    if (!g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spellRec)) {
        casting = false;

        if (!g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spellRec)) {
            return 0;
        }
    }

    const SpellVisualRec* visual = GetSpellVisual(&spellRec);

    if (!visual) {
        return NewerVisuals::CastingAnim(&spellRec, casting, anim) ? 1 : 0;
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(casting ? visual->m_precastKit : visual->m_channelKit);

    if (!kit) {
        return 0;
    }

    int32_t kitAnim;

    if (!casting || !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_PRECAST_START) || (kitAnim = kit->m_startAnimID) <= 0) {
        kitAnim = kit->m_animID;

        if (kitAnim <= 0) {
            return 0;
        }
    }

    if (kitFlags) {
        *kitFlags = kit->m_flags;
    }

    *anim = kitAnim;
    return 1;
}

BOOL Units::ChooseSpellVisualKitAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags) {
    if ((!unit.Fields().unitChannelSpell && !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING)) || !(unit.State().m_animation.m_animFlags & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE)) || Units::Mount(unit).m_model) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SPELL_VISUAL_KIT) == 0;
    }

    uint32_t kitAnim;
    SpellVisualKitRec::KIT_FLAGS kitFlags = SpellVisualKitRec::KIT_FLAGS::NONE;

    if (!Units::GetSpellVisualKitAnim(unit, &kitAnim, &kitFlags)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SPELL_VISUAL_KIT) == 0;
    }

    ApplyKitAnimFlags(kitFlags, playbackFlags);

    if (kitAnim == Units::GetCurrentTorsoAnimId(unit) && Units::GetCurrentTorsoAnimId(unit) != Units::GetCurrentBaseAnimId(unit)) {
        *anim = kitAnim;
        return TRUE;
    }

    if (kitAnim != Units::GetCurrentTorsoAnimId(unit)) {
        if (selectionMask & ANIM_SELECTION_FLAGS::SPELL_VISUAL_KIT) {
            *anim = kitAnim;
        }

        return TRUE;
    }

    if ((*playbackFlags & ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED) && (kitFlags & SpellVisualKitRec::KIT_FLAGS::REPEAT_CHANNEL_ANIMATION)) {
        *anim = kitAnim;
    }

    return TRUE;
}

BOOL Units::ChooseCombatAnim(Unit unit, uint32_t selectionMask, uint32_t* anim, uint32_t* playbackFlags) {
    if (!(unit.State().m_animation.m_animFlags & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE)) || !unit.State().m_fight.m_combat.m_attacking.m_guid) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_COMBAT) == 0;
    }

    if (!(selectionMask & ANIM_SELECTION_FLAGS::COMBAT)) {
        return TRUE;
    }

    if (playbackFlags && (*playbackFlags & ANIM_PLAY_FLAGS::PLAY_KEEP_CURRENT_MELEE_ATTACK)) {
        uint32_t torsoAnim = Units::GetCurrentTorsoAnimId(unit);

        if (IsMeleeAttackAnim(torsoAnim)) {
            *anim = torsoAnim;
            return TRUE;
        }
    }

    int32_t meleeAnim = unit.State().m_animation.m_meleeAttackAnimId;

    if (meleeAnim == INVALID_ANIMATION) {
        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) {
            *anim = ANIM_SWIM_IDLE;
            return TRUE;
        }

        meleeAnim = Units::GetCombatReadyAnim(unit);
    }

    *anim = meleeAnim;
    return TRUE;
}

BOOL Units::ChooseShuffleAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    if (!Units::CanPlayTurnAnim(unit)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SHUFFLE) == 0;
    }

    if ((unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_ALL) && (selectionMask & ANIM_SELECTION_FLAGS::SHUFFLE)) {
        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_LEFT) && !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_LEFT)) {
            *anim = ANIM_SHUFFLE_RIGHT;
            return TRUE;
        }

        *anim = ANIM_SHUFFLE_LEFT;
    }

    return TRUE;
}

BOOL Units::ChooseStandStateAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    if (!(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) || Units::Mount(unit).m_model) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_STAND_STATE) == 0;
    }

    uint32_t standAnim;

    switch (Units::GetClientStandState(unit)) {
        case UNIT_STANDING:
            switch (unit.State().m_animation.m_animStandState) {
                case UNIT_SITTING:
                    standAnim = ANIM_SIT_GROUND_UP;
                    break;
                case UNIT_SLEEPING:
                    standAnim = ANIM_SLEEP_UP;
                    break;
                case UNIT_KNEEL:
                    standAnim = ANIM_KNEEL_END;
                    break;
                default:
                    return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_STAND_STATE) == 0;
            }

            break;
        case UNIT_SITTING:
            standAnim = ((unit.State().m_animation.m_animStandState == UNIT_STANDING) || Units::GetCurrentTorsoAnimId(unit) == ANIM_SIT_GROUND_DOWN) ? ANIM_SIT_GROUND_DOWN : ANIM_SIT_GROUND;
            break;
        case UNIT_SLEEPING:
            standAnim = (unit.State().m_animation.m_animStandState != UNIT_STANDING) + ANIM_SLEEP_DOWN;

            if (standAnim == ANIM_COUNT) {
                return TRUE;
            }

            break;
        case UNIT_SITTINGCHAIRLOW:
            standAnim = ANIM_SIT_CHAIR_LOW;
            break;
        case UNIT_SITTINGCHAIRMEDIUM:
            standAnim = ANIM_SIT_CHAIR_MED;
            break;
        case UNIT_SITTINGCHAIRHIGH:
            standAnim = ANIM_SIT_CHAIR_HIGH;
            break;
        case UNIT_DEAD:
            if (unit.State().m_animation.m_animStandState == UNIT_DEAD) {
                return TRUE;
            }

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING) {
                standAnim = ANIM_DROWNED;
            } else {
                standAnim = Units::HasAnim466(unit) ? ANIM_DEATH_END_HOLD : ANIM_DEAD;
            }

            break;
        case UNIT_KNEEL:
            standAnim = (unit.State().m_animation.m_animStandState != UNIT_STANDING) + ANIM_KNEEL_START;

            if (standAnim == ANIM_COUNT) {
                return TRUE;
            }

            break;
        default:
            return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_STAND_STATE) == 0;
    }

    if (selectionMask & ANIM_SELECTION_FLAGS::STAND_STATE) {
        *anim = standAnim;
    }

    return TRUE;
}

uint32_t Units::ChooseAnimation(Unit unit, uint32_t selectionMask, uint32_t* playbackFlags, BOOL* usedDefault) {
    uint32_t anim = ANIM_COUNT;

    if (Units::ChooseDeathAnim(unit, selectionMask, &anim, playbackFlags) || Units::ChooseSpecialIdleAnim(unit, selectionMask, &anim) || (unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->PickHighPriorityAnimation(selectionMask, &anim))) {
        return anim;
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->HasHighPriorityCastingAnim()) {
        Units::ChooseSpellVisualKitAnim(unit, selectionMask, &anim, playbackFlags);
        return anim;
    }

    if (Units::ChooseSubmergeAnim(unit, selectionMask, &anim) || Units::ChooseFallAnim(unit, &anim) || Units::ChooseMovementAnim(unit, selectionMask, &anim) || Units::ChooseLootAnim(unit, selectionMask, &anim) || Units::ChooseSpellVisualKitAnim(unit, selectionMask, &anim, playbackFlags) || Units::ChooseCombatAnim(unit, selectionMask, &anim, playbackFlags) || Units::ChooseShuffleAnim(unit, selectionMask, &anim) || Units::ChooseRangedLoadAnim(unit, selectionMask, &anim) || Units::ChooseStandStateAnim(unit, selectionMask, &anim) || Units::ChooseEmoteAnim(unit, selectionMask, &anim) || (unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->ChooseSeatExitAnim(selectionMask, &anim))) {
        return anim;
    }

    if (unit.State().m_animation.m_pendingAnimId != INVALID_ANIMATION) {
        return unit.State().m_animation.m_pendingAnimId;
    }

    if (usedDefault) {
        *usedDefault = TRUE;
    }

    if (unit.State().m_animation.m_awaitingEndAnimId == INVALID_ANIMATION) {
        Units::ChooseDefaultAnim(unit, anim, 0);
    }

    return anim;
}

void Units::UpdateBaseAnimation(Unit unit, uint32_t playbackFlags, int32_t flags) {
    if (unit->m_worldModel && !unit->m_worldModel->IsLoaded(0, 0)) {
        return;
    }

    uint32_t anim = Units::ChooseAnimation(unit, flags, &playbackFlags, nullptr);

    if (anim == ANIM_COUNT) {
        if (Units::IsInVehicle(unit)) {
            Units::PlayBaseAnimation(unit, ANIM_STAND, playbackFlags);
        }
    } else {
        if (static_cast<int32_t>(anim) == unit.State().m_animation.m_pendingAnimId) {
            unit.State().m_animation.m_awaitingEndAnimId = anim;
        }

        Units::PlayBaseAnimation(unit, anim, playbackFlags);
    }

    if (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) {
        if (Units::GetCurrentTorsoAnimId(unit) == ANIM_FLY && unit->m_obj->m_guid == CGWorldFrame::GetActiveCamera()->m_targetGUID) {
            CGGameUI::ResetCamera(unit->m_obj->m_guid);
        }

        unit.State().m_animation.m_animStandState = Units::GetClientStandState(unit);
    }
}

void Units::ClearLockedTarget(Unit unit) {
    if (unit->m_obj->m_guid != CGGameUI::m_lockedTarget) {
        return;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player && player->State().m_fight.m_combat.m_attacking.m_guid) {
        player->SetCombatMode();
    }

    Spell_C_CancelAutoRepeat(true);

    if (!(unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD)) {
        CGGameUI::Target(WOWGUID{ 0 });
        return;
    }

    WOWGUID guid = unit->m_obj->m_guid;

    if (!CGGameUI::IsRaidMemberOrPet(guid)) {
        CGGameUI::Target(WOWGUID{ 0 });
    }
}

void Units::PlayDeathAnimation(Unit unit, BOOL force) {
    if (!force && IsDeadOrDyingAnim(Units::GetCurrentTorsoAnimId(unit))) {
        return;
    }

    CMovement_C* movement = unit.State().m_movement;
    uint32_t anim = ANIM_DEATH_START;

    if (movement->m_flags & MOVEMENTFLAG_SWIMMING) {
        anim = ANIM_DROWN;
    } else if (movement->m_spline && movement->IsSplineFlyerOrHovering()) {
        C3Vector position(0.0f, 0.0f, 0.0f);
        position = unit.State().m_movement->GetDestination();
        float standHeight = Units::GetStandHeight(unit);
        int32_t liquidType;
        float liquidHeight;

        if (World::QueryLiquidStatus(&position, &liquidType, &liquidHeight) && !(liquidHeight - standHeight * 0.5f + 0.1f < position.z)) {
            anim = ANIM_DROWN;
        }
    }

    Units::PlayBaseAnimation(unit, anim, ANIM_PLAY_FLAGS::PLAY_NONE);
}

void Units::UpdateClientStandState(Unit unit, UNITSTANDSTATE standState) {
    if (Units::IsActivePlayer(unit)) {
        static_cast<CGPlayer_C*>(unit.Object())->SetClientStandState(standState);
    }

    if (unit.State().m_appearance->m_sheatheState && (Units::GetClientStandState(unit) != UNIT_STANDING) && Units::GetClientStandState(unit) != UNIT_SITTINGCHAIR) {
        Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
    }

    if (Units::GetClientStandState(unit) != unit.State().m_animation.m_animStandState) {
        switch (Units::GetClientStandState(unit)) {
            case UNIT_STANDING:
                if (unit.State().m_animation.m_animStandState == UNIT_SUBMERGED) {
                    if (!unit.State().m_vehicle || !unit.State().m_vehicle->m_vehicleRec || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                        CM2Model* model = unit->GetObjectModel();

                        if (model && model->IsLoaded(0, 0)) {
                            if (model->HasSequence(ANIM_BIRTH)) {
                                Units::PlayBaseAnimation(unit, ANIM_BIRTH, ANIM_PLAY_FLAGS::PLAY_NONE);
                            } else {
                                Units::PlayBaseAnimation(unit, ANIM_EMERGE, ANIM_PLAY_FLAGS::PLAY_NONE);
                            }
                        }
                    }

                    break;
                }

                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE;
                Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
                break;
            case UNIT_DEAD:
                Units::ClearLockedTarget(unit);
                Units::PlayDeathAnimation(unit, 0);
                break;
            case UNIT_SUBMERGED:
                if (!unit.State().m_vehicle || !unit.State().m_vehicle->m_vehicleRec || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                    Units::PlayBaseAnimation(unit, ANIM_SUBMERGE, ANIM_PLAY_FLAGS::PLAY_NONE);
                }

                break;
            default:
                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE;
                Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
                break;
        }

        unit.State().m_animation.m_animStandState = Units::GetClientStandState(unit);
    }

    if (unit->m_obj->m_guid == CGWorldFrame::GetActiveCamera()->m_targetGUID) {
        CGGameUI::ResetCamera(unit->m_obj->m_guid);
    }
}

UNIT_REACTION Units::UnitReaction(int32_t factionTemplate, Unit unit) {
    FactionTemplateRec* faction = g_factionTemplateDB.GetRecord(factionTemplate);
    CGUnitData* data = &unit.Fields();
    FactionTemplateRec* other = g_factionTemplateDB.GetRecord(data->unitFieldFactiontemplate);

    if (!faction || !other) {
        return UNIT_REACTION_NEUTRAL;
    }

    if (data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) {
        Unit controller = Units::GetControllingPlayer(unit);

        if (controller && Units::IsActivePlayer(controller)) {
            if ((faction->m_flags & FACTION_TEMPLATE_FLAG_ATTACK_PVP_ACTIVE_PLAYERS) && (static_cast<CGPlayer_C*>(controller.Object())->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_CONTESTED_PVP)) {
                return UNIT_REACTION_HOSTILE;
            }

            UNIT_REACTION forcedReaction;

            if (CGReputationInfo::GetForcedReaction(faction->m_faction, &forcedReaction)) {
                return forcedReaction;
            }

            if (!(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_IGNORE_REPUTATION)) {
                int32_t factionId = faction->m_faction;

                if (Units::FactionHasReputation(factionId)) {
                    return CGReputationInfo::GetFactionStandingReaction(factionId);
                }
            }
        }
    }

    return FactionTemplateReaction(faction, other);
}

UNIT_REACTION Units::UnitReaction(Unit unit, Unit other) {
    if (other == unit) {
        return UNIT_REACTION_FRIENDLY;
    }

    CGUnitData* data = &unit.Fields();

    if ((data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        Unit controller = Units::GetControllingPlayer(unit);
        Unit otherController = Units::GetControllingPlayer(other);

        if (controller && otherController) {
            CGPlayerLocalData* player = static_cast<CGPlayer_C*>(controller.Object())->m_player;

            if (player->playerDuelTeam) {
                CGPlayerLocalData* otherPlayer = static_cast<CGPlayer_C*>(otherController.Object())->m_player;

                if (otherPlayer->playerDuelTeam && player->playerDuelArbiter == otherPlayer->playerDuelArbiter) {
                    return player->playerDuelTeam != otherPlayer->playerDuelTeam ? UNIT_REACTION_HOSTILE : UNIT_REACTION_FRIENDLY;
                }
            }

            if (controller == otherController) {
                return UNIT_REACTION_FRIENDLY;
            }

            if (Units::IsActivePlayer(controller)) {
                WOWGUID guid = otherController->m_obj->m_guid;

                if (CGGameUI::IsInParty(guid)) {
                    return Units::UnitReaction(unit.Fields().unitFieldFactiontemplate, other);
                }

                guid = otherController->m_obj->m_guid;

                if (CGGameUI::IsPartyMember(guid)) {
                    return Units::UnitReaction(unit.Fields().unitFieldFactiontemplate, other);
                }
            }

            if (Units::IsActivePlayer(otherController)) {
                WOWGUID guid = controller->m_obj->m_guid;

                if (CGGameUI::IsInParty(guid)) {
                    return Units::UnitReaction(unit.Fields().unitFieldFactiontemplate, other);
                }

                guid = controller->m_obj->m_guid;

                if (CGGameUI::IsPartyMember(guid)) {
                    return Units::UnitReaction(unit.Fields().unitFieldFactiontemplate, other);
                }
            }
        } else if (Units::IsActivePlayer(unit) && !otherController) {
            if (Units::IsDuelingWith(unit, other)) {
                return UNIT_REACTION_HOSTILE;
            }
        } else if (Units::IsActivePlayer(other) && !controller) {
            if (Units::IsDuelingWith(other, unit)) {
                return UNIT_REACTION_HOSTILE;
            }
        }

        data = &unit.Fields();

        if ((data->pvpFlags & UNIT_PVP_FLAG_FFA) && (other.Fields().pvpFlags & UNIT_PVP_FLAG_FFA)) {
            return UNIT_REACTION_HOSTILE;
        }
    }

    if (data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) {
        Unit controller = Units::GetControllingPlayer(unit);

        if (controller && Units::IsActivePlayer(controller)) {
            FactionTemplateRec* faction = g_factionTemplateDB.GetRecord(other.Fields().unitFieldFactiontemplate);

            if (faction) {
                UNIT_REACTION reaction;

                if (CGReputationInfo::GetForcedReaction(faction->m_faction, &reaction)) {
                    return reaction;
                }

                if (!(controller.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_IGNORE_REPUTATION) && Units::FactionHasReputation(faction->m_faction)) {
                    if ((faction->m_flags & FACTION_TEMPLATE_FLAG_ATTACK_PVP_ACTIVE_PLAYERS) && (static_cast<CGPlayer_C*>(controller.Object())->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_CONTESTED_PVP)) {
                        return UNIT_REACTION_HOSTILE;
                    }

                    return CGReputationInfo::IsAtWar(faction->m_faction) ? UNIT_REACTION_HOSTILE : UNIT_REACTION_FRIENDLY;
                }
            }
        }
    }

    UNIT_REACTION reaction = Units::UnitReaction(unit.Fields().unitFieldFactiontemplate, other);

    if (reaction >= UNIT_REACTION_EXALTED) {
        return UNIT_REACTION_EXALTED;
    }

    return reaction;
}

float Units::GetPlayerDiscount(Unit unit, Unit other) {
    FactionTemplateRec* factionTemplate = g_factionTemplateDB.GetRecord(unit.Fields().unitFieldFactiontemplate);

    if (!factionTemplate) {
        return 0.0f;
    }

    FactionRec* faction = g_factionDB.GetRecord(factionTemplate->m_faction);

    if (!faction || faction->m_reputationIndex < 0) {
        return 0.0f;
    }

    switch (Units::UnitReaction(unit, other)) {
        case UNIT_REACTION_FRIENDLY:
            return 0.05f;

        case UNIT_REACTION_HONORED:
            return 0.1f;

        case UNIT_REACTION_REVERED:
            return 0.15f;

        case UNIT_REACTION_EXALTED:
            return 0.2f;

        default:
            return 0.0f;
    }
}

const char* Units::GetVisibleUnitName(Unit unit, const char** realm, int32_t followOverride) {
    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE)) {
        return Units::GetUnitName(unit, realm, followOverride);
    }


    if ((unit->m_obj->m_type & TYPE_PLAYER) || (unit->m_obj->m_guid.IsVehicle() && Units::GetControllingPlayer(unit))) {
        return Units::GetUnitName(unit, realm, followOverride);
    }

    return nullptr;
}

bool Units::IsFriendly(Unit unit, Unit other) {
    return Units::UnitReaction(unit, other) >= UNIT_REACTION_FRIENDLY || Units::IsTreatAsRaidUnit(unit);
}

bool Units::IsHatedTowards(Unit unit, Unit other) {
    return Units::UnitReaction(unit, other) <= UNIT_REACTION_HOSTILE;
}

bool Units::CanAttack(Unit unit, Unit otherUnit) {
    if ((unit->m_obj->m_type & TYPE_PLAYER) && (static_cast<const CGPlayer_C*>(unit.Object())->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_COMMENTATOR)) {
        return false;
    }

    if ((otherUnit->m_obj->m_type & TYPE_PLAYER) && (static_cast<const CGPlayer_C*>(otherUnit.Object())->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) {
        if (!unit.State().m_stats || !(unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_VISIBLE_TO_GHOSTS)) {
            return false;
        }
    }

    uint32_t targetFlags = otherUnit.Fields().unitFieldFlags;

    if ((targetFlags & UNIT_FLAGS::UNIT_FLAG_SPAWNING) || (targetFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) || (targetFlags & UNIT_FLAGS::UNIT_FLAG_NON_ATTACKABLE_1) || (targetFlags & UNIT_FLAGS::UNIT_FLAG_NON_ATTACKABLE_2) || (targetFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE)) {
        return false;
    }

    uint32_t flags = unit.Fields().unitFieldFlags;

    if ((flags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_PC)) {
        return false;
    }

    if (!(flags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_NPC)) {
        return false;
    }

    if ((otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (flags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_PC)) {
        return false;
    }

    if (!(otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (flags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_NPC)) {
        return false;
    }

    Unit self = unit;
    Unit other = otherUnit;

    if ((unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_RESTRICT_VEHICLE_ATTACKS) || (otherUnit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_RESTRICT_VEHICLE_ATTACKS)) {
        const VehicleRec* vehicleRec = unit.State().m_vehicle ? unit.State().m_vehicle->m_vehicleRec : nullptr;
        const VehicleRec* otherVehicleRec = otherUnit.State().m_vehicle ? otherUnit.State().m_vehicle->m_vehicleRec : nullptr;

        if (vehicleRec && (vehicleRec->m_flags & VehicleRec::FLAGS::PREVENT_ATTACKS_WITH_PASSENGERS) && Units::FindRootVehicle(other, self) == self) {
            return false;
        }

        if (otherVehicleRec && (otherVehicleRec->m_flags & VehicleRec::FLAGS::PREVENT_ATTACKS_WITH_PASSENGERS) && Units::FindRootVehicle(self, other) == other) {
            return false;
        }
    }

    CGUnitData* data = &unit.Fields();

    if (!(data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && !(otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        return Units::IsHatedTowards(unit, otherUnit) || Units::IsHatedTowards(otherUnit, unit);
    }

    if ((data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        bool result = false;

        if (!Units::IsFriendly(unit, otherUnit)) {
            Unit controller = Units::GetControllingPlayer(self);
            Unit otherController = Units::GetControllingPlayer(other);

            if (controller && otherController) {
                CGPlayer_C* player1 = static_cast<CGPlayer_C*>(controller.Object());
                CGPlayer_C* player2 = static_cast<CGPlayer_C*>(otherController.Object());

                if (player1->GetDuelTeam() && player2->GetDuelTeam() && player1->m_player->playerDuelArbiter == player2->m_player->playerDuelArbiter) {
                    STORM_ASSERT(player1->GetDuelTeam() != player2->GetDuelTeam());
                    result = true;
                } else {
                    uint8_t otherPvp = otherUnit.Fields().pvpFlags;

                    if (otherPvp & UNIT_PVP_FLAG_PVP) {
                        if (!(unit.Fields().pvpFlags & UNIT_PVP_FLAG_SANCTUARY)) {
                            result = !(otherPvp & UNIT_PVP_FLAG_SANCTUARY);
                        }
                    } else {
                        uint8_t pvp = unit.Fields().pvpFlags;

                        if ((pvp & UNIT_PVP_FLAG_FFA) && (otherPvp & UNIT_PVP_FLAG_FFA)) {
                            result = true;
                        } else if (((pvp & UNIT_PVP_FLAG_UNKNOWN_1) || (otherPvp & UNIT_PVP_FLAG_UNKNOWN_1)) && !(pvp & UNIT_PVP_FLAG_SANCTUARY)) {
                            result = !(otherPvp & UNIT_PVP_FLAG_SANCTUARY);
                        }
                    }
                }
            } else if (!(unit.Fields().pvpFlags & UNIT_PVP_FLAG_SANCTUARY)) {
                result = !(otherUnit.Fields().pvpFlags & UNIT_PVP_FLAG_SANCTUARY);
            }
        }

        return result;
    }

    if ((data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (otherUnit.Fields().pvpFlags & UNIT_PVP_FLAG_SANCTUARY)) {
        return false;
    }

    if ((otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (data->pvpFlags & UNIT_PVP_FLAG_SANCTUARY)) {
        return false;
    }

    return !Units::IsFriendly(unit, otherUnit);
}

const char* UnitBase::GetObjectName(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return Units::GetUnitName(unit, nullptr, 1);
}

int32_t UnitBase::UpdateObjectNameString(CGObject_C& object, int32_t flags, char* buffer, uint32_t size) {
    Unit unit = Unit::Of(object);

    return Units::UpdateObjectNameStringForUnit(unit, flags, buffer, size, 1);
}

void UnitBase::ObjectNameVisibilityChanged(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (!unit->m_interactIcon) {
        return;
    }

    if (PlayerNameShowing(unit->m_nameDesc) || unit.State().m_namePlate) {
        unit->m_interactIcon->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_STAND_HIGH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    } else {
        unit->m_interactIcon->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }
}

BOOL UnitBase::CanHighlight(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    CGUnitData* data = &unit.Fields();

    if (data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) {
        if (data->unitFieldCreatedby != ClntObjMgrGetActivePlayer()) {
            return FALSE;
        }

        if (unit->m_obj->m_guid != CGPetInfo::GetPet(0)) {
            return FALSE;
        }
    }

    return TRUE;
}

int32_t UnitBase::GetSelectionHighlightColor(const CGObject_C& object, CImVector* color) {
    Unit unit = Unit::Of(object);

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT) {
        *color = *reinterpret_cast<const CImVector*>(s_attackTargetColor);
    } else {
        WOWGUID guid = unit->m_obj->m_guid;
        CGGameUI::GetSelectionHighlightColor(guid, color, 1);
    }

    return 1;
}

float CalculateFacingTo(const C3Vector* from, const C3Vector* to) {
    float dx = to->x - from->x;
    float dy = to->y - from->y;

    if (2.3841858e-7f <= fabsf(dx)) {
        if (fabsf(dy) < 2.3841858e-7f) {
            return from->x <= to->x ? 0.0f : PI;
        }

        return static_cast<float>(atan2(dy, dx));
    }

    return 0.0f <= dy ? HALF_PI : 1.5f * PI;
}

uint64_t Units::GetComboPointTarget(Unit unit) {
    if (Units::IsActivePlayer(unit)) {
        return static_cast<const CGPlayer_C*>(unit.Object())->m_lootTarget.m_guid;
    }

    return 0;
}

void Units::PropagateSmoothFacing(Unit unit, float facing) {
    STORM_ASSERT(Units::IsVehicle(unit));

    for (CPassenger* passenger = unit.State().m_vehicle->m_passengers.Head(); passenger; passenger = unit.State().m_vehicle->m_passengers.Next(passenger)) {
        Unit passengerUnit = Unit::Find(*passenger->m_ownerGuid);
        STORM_ASSERT(passengerUnit);
        Units::UpdateSmoothFacing(passengerUnit, &facing);
    }
}

bool Units::IsDuelingWith(Unit unit, Unit other) {
    if (!other || !(other->m_obj->m_type & TYPE_UNIT)) {
        return false;
    }

    bool dueling = false;

    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) || !(other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        return dueling;
    }

    Unit controller = (unit->m_obj->m_type & TYPE_PLAYER) ? unit : Units::GetControllingPlayer(unit);
    Unit otherController = (other->m_obj->m_type & TYPE_PLAYER) ? other : Units::GetControllingPlayer(other);

    if (controller && otherController) {
        CGPlayerLocalData* player = static_cast<CGPlayer_C*>(controller.Object())->m_player;
        uint32_t team = player->playerDuelTeam;

        if (team) {
            CGPlayerLocalData* otherPlayer = static_cast<CGPlayer_C*>(otherController.Object())->m_player;
            uint32_t otherTeam = otherPlayer->playerDuelTeam;

            if (otherTeam && player->playerDuelArbiter == otherPlayer->playerDuelArbiter && team != otherTeam) {
                dueling = true;
            }
        }

        return dueling;
    }

    if (Units::IsActivePlayer(unit) && !otherController) {
        if (Units::GetOwnerGUID(other)->m_guid && *Units::GetOwnerGUID(other) == CGDuelInfo::m_dueler) {
            dueling = true;
        }
    } else if (Units::IsActivePlayer(other) && !controller) {
        if (Units::GetOwnerGUID(unit)->m_guid && *Units::GetOwnerGUID(unit) == CGDuelInfo::m_dueler) {
            dueling = true;
        }
    }

    return dueling;
}

void CSmoothAngle::Chase(const float* target, float rate, float elapsed) {
    float k = rate * elapsed;
    float damping = 1.0f / (k + (k * k * k * 0.235f + k * k * 0.48f) + 1.0f);
    float offset = this->m_value - *target;
    float change = elapsed * (offset * rate + this->m_velocity);
    this->m_value = (offset + change) * damping + *target;
    this->m_velocity = (this->m_velocity - rate * change) * damping;
}

void Units::UpdateSmoothFacing(Unit unit, float* facingOffset) {
    float facing = unit.State().m_movement->GetRawFacing();

    if (unit->m_obj->m_guid == Units::s_activeMover) {
        unit.State().m_facing->m_smoothTarget.m_value = facing;
        unit.State().m_facing->m_smoothTarget.m_velocity = 0.0f;

        if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) || CGInputControl::GetActive()->CameraCanTurnPlayer()) {
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_OR_CAMERA_CONTROL;
        } else {
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_OR_CAMERA_CONTROL;
            unit.State().m_facing->m_lastTurnTimeMs = OsGetAsyncTimeMs();
        }

        if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) || CGInputControl::GetActive()->IsMouseDragMoving()) {
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_OR_MOUSE_DRAG;
        } else {
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_OR_MOUSE_DRAG;
        }

        if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
            if (facingOffset) {
                Units::PropagateSmoothFacing(unit, unit.State().m_facing->m_smoothTarget.m_value + *facingOffset);
            } else {
                Units::PropagateSmoothFacing(unit, Units::GetSmoothFacing(unit));
            }
        }

        return;
    }

    bool emoteFacing = false;
    uint32_t emoteState = unit.Fields().unitNpcEmotestate;

    if (emoteState) {
        EmotesRec* emote = g_emotesDB.GetRecord(emoteState);

        if (emote && !(emote->m_EmoteFlags & EMOTE_FLAGS::EMOTE_FLAG_SUPPRESS_STATE_ON_INTERACTION)) {
            emoteFacing = true;
        }
    }

    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
        CGUnitData* data = &unit.Fields();

        if ((Units::GetClientStandState(unit) == UNIT_STANDING) && !emoteFacing && !(data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) && !(data->unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_CANNOT_TURN)) {
            if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SCRIPTED_FACING) {
                facing = unit.State().m_facing->m_scriptedFacing;
            } else if (!(data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED) && !(unit->m_obj->m_type & TYPE_PLAYER) && Units::CanTurnWhileCasting(unit)) {
                bool seatAllows = true;

                if (Units::HasVehicleTransport(unit)) {
                    Unit transport = Unit::Find(WOWGUID{ unit->GetTransportGUID() });

                    if (transport) {
                        VehicleSeatRec* seat = Units::GetVehicleSeatRec(transport, unit.State().m_movement->m_transportSeat);

                        if (seat && !(seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_ALLOW_TURNING)) {
                            seatAllows = false;
                        }
                    }
                }

                if (seatAllows) {
                    WOWGUID target;

                    if (Units::GetVehicleRec(unit) && unit.State().m_vehicle->m_forceFacingGuid.m_guid) {
                        target = unit.State().m_vehicle->m_forceFacingGuid;
                    } else {
                        if (unit.Fields().unitChannelSpell && (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_TRACK_CHANNEL_TARGET) && !Units::IsClientControlled(unit)) {
                            target = unit.Fields().unitFieldChannelObject;
                        } else {
                            target = unit.Fields().unitFieldTarget;
                        }

                        if (!target.m_guid) {
                            target = WOWGUID{ Units::GetComboPointTarget(unit) };
                        }
                    }

                    bool haveTarget = true;

                    if (!target.m_guid) {
                        if (CGGameUI::m_interactTarget != unit->m_obj->m_guid) {
                            haveTarget = false;
                        } else {
                            target = ClntObjMgrGetActivePlayer();

                            if (!target.m_guid) {
                                haveTarget = false;
                            }
                        }
                    }

                    Unit targetUnit = haveTarget ? Unit::Find(target) : nullptr;

                    if (targetUnit) {
                        C3Vector targetPosition = targetUnit->GetPosition();
                        C3Vector position = unit->GetPosition();
                        float angle = CalculateFacingTo(&position, &targetPosition);

                        if (facingOffset) {
                            facing = CMath::normalizeangle0to2pi_(angle - *facingOffset);
                        } else if (Units::HasVehicleTransport(unit)) {
                            Unit transport = Unit::Find(WOWGUID{ unit->GetTransportGUID() });

                            if (transport) {
                                facing = CMath::normalizeangle0to2pi_(angle - Units::GetSmoothFacing(transport));
                            } else {
                                facing = CMath::normalizeangle0to2pi_(facing);
                            }
                        } else if (unit->GetTransportGUID()) {
                            facing = CMath::normalizeangle0to2pi_(angle - MovementGetTransportFacing(WOWGUID{ unit->GetTransportGUID() }));
                        } else {
                            facing = CMath::normalizeangle0to2pi_(angle);
                        }
                    }
                }
            }
        }
    }

    CreatureMovementInfoRec* movementInfo = g_creatureMovementInfoDB.GetRecord(unit.State().m_stats ? unit.State().m_stats->m_movementId : 0);

    if (movementInfo && 0.00001f < movementInfo->m_smoothFacingChaseRate) {
        if (facing + PI < unit.State().m_facing->m_smoothTarget.m_value) {
            facing = facing + TWO_PI;
        } else if (facing - PI > unit.State().m_facing->m_smoothTarget.m_value) {
            facing = facing - TWO_PI;
        }

        unit.State().m_facing->m_smoothTarget.Chase(&facing, movementInfo->m_smoothFacingChaseRate, CGWorldFrame::GetActive()->m_elapsedSec);
        unit.State().m_facing->m_smoothTarget.m_value = CMath::normalizeangle0to2pi_(unit.State().m_facing->m_smoothTarget.m_value);
    } else if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && !(unit->m_obj->m_type & TYPE_PLAYER)) {
        if (facing + PI < unit.State().m_facing->m_smoothTarget.m_value) {
            facing = facing + TWO_PI;
        } else if (facing - PI > unit.State().m_facing->m_smoothTarget.m_value) {
            facing = facing - TWO_PI;
        }

        unit.State().m_facing->m_smoothTarget.Chase(&facing, Units::IsInCombat(unit) ? 30.0f : 20.0f, CGWorldFrame::GetActive()->m_elapsedSec);
        unit.State().m_facing->m_smoothTarget.m_value = CMath::normalizeangle0to2pi_(unit.State().m_facing->m_smoothTarget.m_value);
    } else {
        float diff = facing - unit.State().m_facing->m_smoothTarget.m_value;

        if (PI < diff) {
            diff = diff - TWO_PI;
        } else if (diff < -PI) {
            diff = diff + TWO_PI;
        }

        if (fabsf(diff) <= 0.01f) {
            unit.State().m_facing->m_turnDelta[0] = 0.0f;
            unit.State().m_facing->m_smoothTarget.m_value = facing;

            if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
                if (facingOffset) {
                    Units::PropagateSmoothFacing(unit, facing + *facingOffset);
                } else {
                    Units::PropagateSmoothFacing(unit, Units::GetSmoothFacing(unit));
                }
            }

            return;
        }

        float step = diff;

        if (diff >= 0.0f) {
            if (unit.State().m_facing->m_turnDelta[0] < 0.0f) {
                unit.State().m_facing->m_turnDelta[0] = 0.0f;
            }
        } else if (unit.State().m_facing->m_turnDelta[0] > 0.0f) {
            unit.State().m_facing->m_turnDelta[0] = 0.0f;
        }

        if (unit.State().m_facing->m_turnDelta[0] == 0.0f) {
            for (uint32_t i = 0; i < NUM_SAVED_FACING_DELTAS; i++) {
                unit.State().m_facing->m_turnDelta[i] = diff;
            }
        } else {
            memmove(&unit.State().m_facing->m_turnDelta[1], &unit.State().m_facing->m_turnDelta[0], sizeof(float) * (NUM_SAVED_FACING_DELTAS - 1));
            unit.State().m_facing->m_turnDelta[0] = diff;
            float average = (unit.State().m_facing->m_turnDelta[0] + unit.State().m_facing->m_turnDelta[1] + unit.State().m_facing->m_turnDelta[2] + unit.State().m_facing->m_turnDelta[3]) * 0.25f;

            if (diff <= 0.0f) {
                if (average >= diff) {
                    step = average;
                }
            } else if (average <= diff) {
                step = average;
            }
        }

        unit.State().m_facing->m_smoothTarget.m_value = CMath::normalizeangle0to2pi_(step * 0.5f + unit.State().m_facing->m_smoothTarget.m_value);
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        if (facingOffset) {
            Units::PropagateSmoothFacing(unit, unit.State().m_facing->m_smoothTarget.m_value + *facingOffset);
        } else {
            Units::PropagateSmoothFacing(unit, Units::GetSmoothFacing(unit));
        }
    }
}

BOOL IsFullBodyAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    switch (rec->m_behaviorID) {
        case ANIM_STAND:
        case ANIM_DEATH:
        case ANIM_STOP:
        case ANIM_WALK:
        case ANIM_RUN:
        case ANIM_DEAD:
        case ANIM_STAND_WOUND:
        case ANIM_COMBAT_WOUND:
        case ANIM_COMBAT_CRITICAL:
        case ANIM_SHUFFLE_LEFT:
        case ANIM_SHUFFLE_RIGHT:
        case ANIM_WALKBACKWARDS:
        case ANIM_JUMP_START:
        case ANIM_JUMP:
        case ANIM_JUMP_END:
        case ANIM_FALL:
        case ANIM_SWIM_IDLE:
        case ANIM_SWIM:
        case ANIM_SWIM_LEFT:
        case ANIM_SWIM_RIGHT:
        case ANIM_SWIM_BACKWARDS:
        case ANIM_RUN_RIGHT:
        case ANIM_RUN_LEFT:
        case ANIM_MOUNT_SPECIAL:
        case ANIM_KICK:
        case ANIM_STEALTH_WALK:
        case ANIM_STEALTH_STAND:
        case ANIM_BIRTH:
        case ANIM_DROWN:
        case ANIM_DROWNED:
        case ANIM_FLY:
        case ANIM_SPRINT:
        case ANIM_JUMP_LAND_RUN:
        case ANIM_HOVER:
            return TRUE;
        default:
            return FALSE;
    }
}

BOOL IsLocomotionAnimId(uint32_t animId) {
    switch (animId) {
        case ANIM_WALK:
        case ANIM_RUN:
        case ANIM_SHUFFLE_LEFT:
        case ANIM_SHUFFLE_RIGHT:
        case ANIM_WALKBACKWARDS:
        case ANIM_JUMP_START:
        case ANIM_JUMP:
        case ANIM_JUMP_END:
        case ANIM_SWIM:
        case ANIM_SWIM_LEFT:
        case ANIM_SWIM_RIGHT:
        case ANIM_SWIM_BACKWARDS:
        case ANIM_STEALTH_WALK:
        case ANIM_FLY:
        case ANIM_SPRINT:
        case ANIM_JUMP_LAND_RUN:
        case ANIM_STEALTH_RUN:
            return TRUE;
        default:
            return FALSE;
    }
}

BOOL IsMeleeOrReadyAnim(uint32_t animId) {
    if (IsMeleeAttackAnim(animId)) {
        return TRUE;
    }

    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    int32_t behavior = rec->m_behaviorID;

    if (behavior < ANIM_READY_UNARMED || behavior > ANIM_READY_BOW) {
        return FALSE;
    }

    return TRUE;
}

BOOL IsSpellCastOrPrecastAnim(uint32_t animId) {
    if (IsSpellCastAnim(animId)) {
        return TRUE;
    }

    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    int32_t behavior = rec->m_behaviorID;

    if (behavior < ANIM_READY_SPELL_DIRECTED || behavior > ANIM_READY_SPELL_OMNI) {
        return FALSE;
    }

    return TRUE;
}

BOOL IsSpellPrecastAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_READY_SPELL_DIRECTED && behavior <= ANIM_READY_SPELL_OMNI) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsUpperBodyAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_SPELL:
        case ANIM_STAND_WOUND:
        case ANIM_COMBAT_WOUND:
        case ANIM_COMBAT_CRITICAL:
        case ANIM_STUN:
        case ANIM_HANDS_CLOSED:
        case ANIM_ATTACK_UNARMED:
        case ANIM_ATTACK_1H:
        case ANIM_ATTACK_2H:
        case ANIM_ATTACK_2HL:
        case ANIM_PARRY_UNARMED:
        case ANIM_PARRY_1H:
        case ANIM_PARRY_2H:
        case ANIM_PARRY_2HL:
        case ANIM_SHIELD_BLOCK:
        case ANIM_READY_UNARMED:
        case ANIM_READY_1H:
        case ANIM_READY_2H:
        case ANIM_READY_2HL:
        case ANIM_READY_BOW:
        case ANIM_DODGE:
        case ANIM_SPELL_PRECAST:
        case ANIM_SPELL_CAST:
        case ANIM_SPELL_CAST_AREA:
        case ANIM_NPC_WELCOME:
        case ANIM_NPC_GOODBYE:
        case ANIM_BLOCK:
        case ANIM_ATTACK_BOW:
        case ANIM_FIRE_BOW:
        case ANIM_READY_RIFLE:
        case ANIM_ATTACK_RIFLE:
        case ANIM_READY_SPELL_DIRECTED:
        case ANIM_READY_SPELL_OMNI:
        case ANIM_SPELL_CAST_DIRECTED:
        case ANIM_SPELL_CAST_OMNI:
        case ANIM_BATTLE_ROAR:
        case ANIM_READY_ABILITY:
        case ANIM_SPECIAL_1H:
        case ANIM_SPECIAL_2H:
        case ANIM_SHIELD_BASH:
        case ANIM_EMOTE_TALK:
        case ANIM_EMOTE_EAT:
        case ANIM_EMOTE_WORK:
        case ANIM_EMOTE_USE_STANDING:
        case ANIM_EMOTE_TALK_EXCLAMATION:
        case ANIM_EMOTE_TALK_QUESTION:
        case ANIM_EMOTE_BOW:
        case ANIM_EMOTE_WAVE:
        case ANIM_EMOTE_CHEER:
        case ANIM_EMOTE_DANCE:
        case ANIM_EMOTE_LAUGH:
        case ANIM_EMOTE_SLEEP:
        case ANIM_EMOTE_SIT_GROUND:
        case ANIM_EMOTE_RUDE:
        case ANIM_EMOTE_ROAR:
        case ANIM_EMOTE_KISS:
        case ANIM_EMOTE_CRY:
        case ANIM_EMOTE_CHICKEN:
        case ANIM_EMOTE_APPLAUD:
        case ANIM_EMOTE_SHOUT:
        case ANIM_EMOTE_FLEX:
        case ANIM_EMOTE_SHY:
        case ANIM_EMOTE_POINT:
        case ANIM_ATTACK_1H_PIERCE:
        case ANIM_ATTACK_2H_LOOSE_PIERCE:
        case ANIM_ATTACK_OFF:
        case ANIM_ATTACK_OFF_PIERCE:
        case ANIM_SHEATH:
        case ANIM_HIP_SHEATH:
        case ANIM_LOAD_BOW:
        case ANIM_LOAD_RIFLE:
        case ANIM_ATTACK_THROWN:
        case ANIM_READY_THROWN:
        case ANIM_HOLD_BOW:
        case ANIM_HOLD_RIFLE:
        case ANIM_HOLD_THROWN:
        case ANIM_LOAD_THROWN:
        case ANIM_EMOTE_SALUTE:
        case ANIM_ATTACK_UNARMED_OFF:
        case ANIM_SPECIAL_UNARMED:
        case ANIM_EATING_LOOP:
        case ANIM_USE_STANDING_LOOP:
        case ANIM_CHANNEL_CAST_DIRECTED:
        case ANIM_CHANNEL_CAST_OMNI:
        case ANIM_USE_STANDING_START:
        case ANIM_USE_STANDING_END:
        case ANIM_CREATURE_SPECIAL:
        case ANIM_FISHING_CAST:
        case ANIM_FISHING_LOOP:
        case ANIM_EMOTE_WORK_NO_SHEATHE:
        case ANIM_EMOTE_STUN_NO_SHEATHE:
        case ANIM_EMOTE_USE_STANDING_NO_SHEATHE:
        case ANIM_CUSTOM_0:
        case ANIM_CUSTOM_1:
        case ANIM_CUSTOM_2:
        case ANIM_CUSTOM_3:
        case ANIM_EMOTE_YES:
        case ANIM_EMOTE_NO:
        case ANIM_EMOTE_TRAIN:
        case ANIM_CUSTOM_SPELL_01:
        case ANIM_CUSTOM_SPELL_02:
        case ANIM_CUSTOM_SPELL_03:
        case ANIM_CUSTOM_SPELL_04:
        case ANIM_CUSTOM_SPELL_05:
        case ANIM_CUSTOM_SPELL_06:
        case ANIM_CUSTOM_SPELL_07:
        case ANIM_CUSTOM_SPELL_08:
        case ANIM_CUSTOM_SPELL_09:
        case ANIM_CUSTOM_SPELL_10:
        case ANIM_COWER:
            return TRUE;
        default:
            return FALSE;
    }
}

BOOL IsWeaponReadyAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_READY_UNARMED && behavior <= ANIM_READY_BOW) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsWeaponSpecialAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_SPECIAL_1H && (behavior <= ANIM_SPECIAL_2H || behavior == ANIM_SPECIAL_UNARMED)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsJumpAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_JUMP_START && (behavior <= ANIM_JUMP_END || behavior == ANIM_JUMP_LAND_RUN)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsJumpLandAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior == ANIM_JUMP_END || behavior == ANIM_JUMP_LAND_RUN) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsFishingAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_FISHING_CAST && behavior <= ANIM_FISHING_LOOP) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsRangedWeaponAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_ATTACK_BOW:
        case ANIM_ATTACK_RIFLE:
        case ANIM_LOAD_BOW:
        case ANIM_LOAD_RIFLE:
        case ANIM_ATTACK_THROWN:
        case ANIM_READY_THROWN:
        case ANIM_HOLD_BOW:
        case ANIM_HOLD_RIFLE:
        case ANIM_HOLD_THROWN:
        case ANIM_LOAD_THROWN:
            return TRUE;
        default:
            return FALSE;
    }
}

int32_t AnimationData::FindIdByBehaviorAndTier(uint32_t behavior, int32_t tier, uint32_t* anim) {
    int32_t count = g_animationDataDB.GetNumRecords();

    if (static_cast<int32_t>(behavior) >= count) {
        return 0;
    }

    AnimationDataRec* records = g_animationDataDB.m_records;

    if (!tier && static_cast<int32_t>(behavior) >= 0) {
        AnimationDataRec* rec = &records[behavior];

        if (rec && rec->m_behaviorID == static_cast<int32_t>(behavior) && !rec->m_behaviorTier) {
            *anim = rec->m_id;
            return 1;
        }
    }

    AnimationDataRec* rec = g_animationDataDB.GetRecord(behavior);

    if (rec && rec->m_behaviorTier) {
        *anim = behavior;
        return 1;
    }

    for (int32_t i = 0; i < count; i++) {
        AnimationDataRec* candidate = (i < 0 || i >= count) ? nullptr : &records[i];

        if (candidate->m_behaviorID == static_cast<int32_t>(behavior) && candidate->m_behaviorTier == tier) {
            *anim = candidate->m_id;
            return 1;
        }
    }

    return 0;
}

uint32_t Units::ResolveAnimForModel(Unit unit, uint32_t animId, CM2Model* model) {
    int32_t currentTier = unit.State().m_animation.m_animTier;

    if (!(unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_INITED)
        || (unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_REENABLE_PENDING)
        || !unit->GetObjectModel()
        || !unit->GetObjectModel()->IsLoaded(0, 0)) {
        return animId;
    }

    if (model) {
        if (!model->IsLoaded(0, 0)) {
            return animId;
        }
    } else {
        model = unit->GetObjectModel();
    }

    uint32_t result = static_cast<uint16_t>(animId);
    int32_t visited[ANIM_COUNT];
    memset(visited, 0, sizeof(visited));
    uint32_t current = animId;

    while (!AnimationData::FindIdByBehaviorAndTier(current, currentTier, &result) || !model->IsSequenceLoaded(result)) {
        AnimationDataRec* rec = g_animationDataDB.GetRecord(current);

        if (current >= ANIM_COUNT || visited[current] || !rec || static_cast<int32_t>(current) == rec->m_fallback) {
            if (Units::FindDefaultAnimForTier(unit, currentTier, &result)) {
                return result;
            }

            STORM_ASSERT(currentTier != s_animCategoryFallbacks[currentTier]);
            currentTier = s_animCategoryFallbacks[currentTier];
            memset(visited, 0, sizeof(visited));
            current = animId;
            continue;
        }

        visited[current] = 1;
        current = rec->m_fallback;
    }

    return result;
}

bool Units::IsVehiclePassengerSeated(Unit unit) {
    return Units::IsSeatedInVehicle(unit);
}

const VehicleSeatRec* Units::GetPassengerSeatRec(Unit unit) {
    if (unit.State().m_vehiclePassenger) {
        return unit.State().m_vehiclePassenger->m_seatRec;
    }

    return nullptr;
}

void Units::UpdateWeaponTrails(Unit unit, const uint32_t* color, uint32_t duration) {
    if (unit.State().m_appearance->m_sheatheState != WEAPONMODE_NORMALMODE) {
        return;
    }

    for (int32_t i = 0; i < 2; i++) {
        if (unit.State().m_weapons.m_weaponTrails[i]) {
            WeaponTrailSetDrawTrail(unit.State().m_weapons.m_weaponTrails[i], color, duration);
        }
    }
}

int32_t Units::ApplyAttachmentAnimOverride(Unit unit, const M2BoneSequenceInfo* mount, const M2BoneSequenceInfo* base, const M2BoneSequenceInfo* torso, BOOL hasTorso, M2BoneSequenceInfo* mountOut, M2BoneSequenceInfo* baseOut, M2BoneSequenceInfo* torsoOut, int32_t* keepBase, int32_t* keepTorso) {
    CEffect* effect = unit->m_effectList;

    while (true) {
        if (!effect) {
            return 0;
        }

        CEffect* next = effect->m_next;

        if (!(effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_MOUNT_AURA) && effect->m_kitRec && effect->m_kitRec->m_animID > 0 && (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_AURA_ANIMATION)) {
            break;
        }

        effect = next;
    }

    if (mount && mountOut) {
        *mountOut = *mount;

        if (mountOut->m_sequenceId != static_cast<uint32_t>(effect->m_kitRec->m_animID)) {
            mountOut->m_time = 0;
        }

        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_RAW_ANIMATION_ID) {
            mountOut->m_sequenceId = effect->m_kitRec->m_animID;
        } else {
            mountOut->m_sequenceId = Units::ResolveAnimForModel(unit, effect->m_kitRec->m_animID, Units::Mount(unit).m_model);
        }

        mountOut->m_variationIndex = 0xFFFFFFFF;
    }

    if (base && baseOut) {
        *baseOut = *base;

        if (baseOut->m_sequenceId != static_cast<uint32_t>(effect->m_kitRec->m_animID)) {
            baseOut->m_time = 0;
        }

        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_RAW_ANIMATION_ID) {
            baseOut->m_sequenceId = effect->m_kitRec->m_animID;
        } else {
            baseOut->m_sequenceId = Units::ResolveAnimForModel(unit, effect->m_kitRec->m_animID, unit->m_worldModel);
        }

        baseOut->m_variationIndex = 0xFFFFFFFF;

        if (keepBase) {
            *keepBase = 0;
        }
    }

    if (hasTorso && torso && torsoOut) {
        *torsoOut = *torso;

        if (torsoOut->m_sequenceId != static_cast<uint32_t>(effect->m_kitRec->m_animID)) {
            torsoOut->m_time = 0;
        }

        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_RAW_ANIMATION_ID) {
            torsoOut->m_sequenceId = effect->m_kitRec->m_animID;
        } else {
            torsoOut->m_sequenceId = Units::ResolveAnimForModel(unit, effect->m_kitRec->m_animID, unit->m_worldModel);
        }

        torsoOut->m_variationIndex = 0xFFFFFFFF;

        if (keepTorso) {
            *keepTorso = 0;
        }
    }

    return 1;
}

void Units::ProcessAnimationEvent(Unit unit, M2BoneSequenceInfo* slot, uint32_t currentAnim, int32_t torso, uint32_t previousAnim, int32_t blend, BOOL keepVariation) {
    uint32_t anim = slot->m_sequenceId;
    uint32_t playing = anim;
    bool casting = unit.Fields().unitChannelSpell || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING);

    if (unit.State().m_fight.m_combat.m_attacking.m_guid || casting || IsSpellCastOrPrecastAnim(previousAnim) || IsMeleeOrReadyAnim(previousAnim)) {
        AnimationDataRec* rec = g_animationDataDB.GetRecord(anim);

        if ((rec && rec->m_behaviorID >= ANIM_READY_UNARMED && rec->m_behaviorID <= ANIM_READY_BOW) || !anim) {
            slot->m_variationIndex = 0;
        }
    }

    if (IsDeadOrDyingAnim(anim)) {
        slot->m_speed = 1.0f;
    }

    if (!(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_POST_INIT_COMPLETE)) {
        blend = 0;
    }

    if (!keepVariation && anim != INVALID_ANIMATION && slot->m_variationIndex != M2_RANDOM_VARIATION) {
        M2SequenceInfo info;
        info.Clear();
        unit->m_worldModel->GetSequenceInfo(anim, 0, info);
        playing = slot->m_sequenceId;

        if (info.m_animId != slot->m_sequenceId) {
            slot->m_variationIndex = 0;
        }
    }

    uint32_t bone = torso ? unit.State().m_animation.m_splitBone : M2_KEY_BONE_NONE;

    if (currentAnim == playing) {
        if (!(fabsf(unit->m_worldModel->GetBoneSequenceSpeed(bone) - slot->m_speed) < 2.3841858e-7f)) {
            Units::SetKeyBoneSequenceSpeed(unit, unit->m_worldModel, bone, slot->m_speed, 0);
        }

        return;
    }

    if (playing == INVALID_ANIMATION || (torso && unit.State().m_animation.m_splitBone == -1)) {
        return;
    }

    Units::SetKeyBoneSequence(unit, unit->m_worldModel, bone, playing, slot->m_variationIndex, slot->m_time, slot->m_speed, blend, 1, 0);

    switch (GetAnimBehaviorId(anim)) {
        case ANIM_JUMP_END:
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_LANDING;
            break;
        case ANIM_KNOCKDOWN:
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_KNOCKDOWN;
            break;
        case ANIM_BIRTH:
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_BIRTH;
            break;
        case ANIM_LIFT_OFF:
        case ANIM_LAND:
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_LIFT_OFF_OR_LAND;
            break;
        case ANIM_SUBMERGE:
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_SUBMERGE;
            break;
        case ANIM_TO_FLY:
        case ANIM_TO_HOVER:
        case ANIM_TO_GROUND:
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_ANIM_TIER_TRANSITION;
            break;
        default:
            break;
    }

    if (IsSubmergedDeathAnim(anim) && unit.State().m_animation.m_animTier == ANIM_TIER_FLY && (unit.State().m_movement->m_flags & (MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK | MOVEMENTFLAG_FALLING))) {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_AIRBORNE_DEATH;
    } else {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_AIRBORNE_DEATH;
    }

    if ((unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_NO_TORSO_SPLIT) && (IsMeleeAttackAnim(anim) || IsSpellCastAnim(anim))) {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_FULL_BODY_ACTION;
    }
}

BOOL Units::ShouldSplitTorsoAnimation(Unit unit, uint32_t animId, uint32_t currentAnim) {
    if (currentAnim == INVALID_ANIMATION) {
        return FALSE;
    }

    if (Units::IsSeatedInVehicle(unit) && unit.State().m_vehiclePassenger->GetLowerAnim(unit.State().m_vehiclePassenger->m_seatRec) != ANIM_COUNT) {
        return TRUE;
    }

    if (unit.State().m_animation.m_splitBone != -1 && unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->IsBoneAnimPlaying(unit.State().m_animation.m_splitBone)) {
        return FALSE;
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->HasHighPriorityCastingAnim()) {
        return FALSE;
    }

    if (IsDeadOrDyingAnim(animId)) {
        return FALSE;
    }

    uint32_t moveFlags = unit.State().m_movement->m_flags;
    BOOL turning = ((moveFlags & MOVEMENTFLAG_TURN_MASK) || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING));
    BOOL casting = (!unit.Fields().unitChannelSpell && (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING));
    BOOL split = FALSE;

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        split = static_cast<CGPlayer_C*>(unit.Object())->m_dance != nullptr;
    }

    if (IsUpperBodyAnim(animId) && ((unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING) || (moveFlags & (MOVEMENTFLAG_MOTION_MASK | MOVEMENTFLAG_ASCEND_DESCEND_MASK | MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK)) || unit.State().m_movement->IsFalling() || (Units::GetClientStandState(unit) != UNIT_STANDING) || (IsWeaponReadyAnim(animId) && static_cast<int32_t>(unit.Fields().unitFieldMountdisplayid) > 0) || split)) {
        split = TRUE;
    } else if ((IsJumpAnim(animId) && IsMeleeOrReadyAnim(currentAnim)) || (IsMeleeAttackAnim(animId) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING)) || (casting && (unit.State().m_movement->m_flags & (MOVEMENTFLAG_TRANSLATION_MASK | MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK)))) {
        split = TRUE;
    } else {
        split = FALSE;
    }

    if (IsJumpLandAnim(animId)) {
        split = FALSE;
    }

    if (IsFishingAnim(animId) && !Units::IsStandStateSplitBody(unit)) {
        split = FALSE;
    }

    if ((casting || unit.Fields().unitChannelSpell || unit.State().m_fight.m_combat.m_attacking.m_guid) && turning && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_MASK)) {
        split = FALSE;
    }

    return split;
}

void Units::UpdateHandItemAnimEffects(Unit unit, bool force) {
    uint32_t sequence;

    if (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        if (unit.State().m_animation.m_splitBone == -1 || (sequence = unit->m_worldModel->GetBoneSequenceId(unit.State().m_animation.m_splitBone)) == INVALID_ANIMATION) {
            sequence = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
        }
    } else {
        sequence = INVALID_ANIMATION;
    }

    AnimationDataRec* rec = g_animationDataDB.GetRecord(sequence);

    if (rec && (rec->m_weaponflags & AnimationDataRec::ANIM_WEAPON_FLAG_UNKNOWN_2) && !force) {
        Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);

        if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE) {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE;
            Units::ShowHandItemSpellEffects(unit, FALSE, FALSE);
        }

        return;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
            Units::SetSheatheState(unit, WEAPONMODE_RANGEDMODE, TRUE, FALSE);
        }

        if (sequence != ANIM_LOAD_BOW && sequence != ANIM_LOAD_RIFLE && sequence != ANIM_LOAD_THROWN && !IsRangedWeaponAnim(sequence) && rec) {
            if (rec->m_weaponflags & AnimationDataRec::ANIM_WEAPON_FLAG_SHEATHE) {
                Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
            } else if (rec->m_weaponflags & AnimationDataRec::ANIM_WEAPON_FLAG_UNSHEATHE) {
                Units::SetSheatheState(unit, WEAPONMODE_NORMALMODE, TRUE, FALSE);
            }
        }

        return;
    }

    if (unit.State().m_spells.m_castSpellId) {
        SpellRec spellRec;

        if (g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spellRec) && !(spellRec.m_attributes & SPELL_ATTR0::SPELL_ATTR0_DO_NOT_SHEATH)) {
            Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
        }

        if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE) {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE;
            Units::ShowHandItemSpellEffects(unit, FALSE, FALSE);
        }

        return;
    }

    if (unit.State().m_fight.m_combat.m_attacking.m_guid && IsMeleeAttackAnim(sequence)) {
        Units::SetSheatheState(unit, WEAPONMODE_NORMALMODE, TRUE, FALSE);

        if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE) {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE;
            Units::ShowHandItemSpellEffects(unit, FALSE, FALSE);
        }

        return;
    }

    if (rec) {
        int32_t weaponFlags = rec->m_weaponflags;

        if ((weaponFlags & AnimationDataRec::ANIM_WEAPON_FLAG_SHEATHE) && !force) {
            Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
            return;
        }

        if (weaponFlags & AnimationDataRec::ANIM_WEAPON_FLAG_UNSHEATHE) {
            Units::SetSheatheState(unit, WEAPONMODE_NORMALMODE, TRUE, FALSE);
            return;
        }
    }

    if (unit.State().m_fight.m_combat.m_attacking.m_guid) {
        Units::SetSheatheState(unit, WEAPONMODE_NORMALMODE, TRUE, FALSE);
        return;
    }

    if (Units::IsActivePlayer(unit) || unit.State().m_appearance->m_sheatheState == unit.Fields().sheatheState) {
        Units::SetHandItemSpellEffectsVisible(unit, TRUE);
    } else {
        Units::SetSheatheState(unit, static_cast<WEAPONMODE>(unit.Fields().sheatheState), TRUE, FALSE);
    }
}

void Units::PlayBaseAnimation(Unit unit, uint32_t animId, int32_t playbackFlags) {
    if (!(unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_INITED)
        || (unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_REENABLE_PENDING)
        || !unit->GetObjectModel()
        || !unit->m_worldModel) {
        return;
    }

    if (!unit->GetObjectModel()->IsLoaded(0, 0) || !unit->m_worldModel->IsLoaded(0, 0)) {
        if (animId != INVALID_ANIMATION) {
            unit.State().m_animation.m_pendingAnimId = animId;
        }

        return;
    }

    unit.State().m_animation.m_pendingAnimId = INVALID_ANIMATION;

    if (Units::IsDeadOrAttachmentDying(unit) && !IsDeadOrDyingAnim(animId)) {
        return;
    }

    if (unit->GetObjectModel()->m_lastAnimTime || (Units::GetVehicleRec(unit) && unit.State().m_vehicle->IsRootBoneAnimPlaying())) {
        return;
    }

    uint32_t state = unit.State().m_animation.m_animFlags;

    if ((state & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_LIFT_OFF_OR_LAND | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_KNOCKDOWN)) && !IsDeadOrDyingAnim(animId) && !IsBirthAnim(animId)) {
        return;
    }

    if (state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_ANIM_TIER_TRANSITION) {
        return;
    }

    if ((state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_FULL_BODY_ACTION) && !IsDeadOrDyingAnim(animId) && !IsBirthAnim(animId)) {
        return;
    }

    uint32_t anim;

    if (playbackFlags & ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION) {
        anim = animId;
    } else {
        if (!(playbackFlags & ANIM_PLAY_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL) && (animId == ANIM_SPECIAL_1H || animId == ANIM_SPECIAL_2H)) {
            const CGUnitVirtualItem* mainHand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
            const CGUnitVirtualItem* offHand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

            if (!mainHand && !offHand) {
                animId = ANIM_SPECIAL_UNARMED;
            } else if (Units::IsTwoHanded(mainHand) && !offHand) {
                animId = ANIM_SPECIAL_2H;
            } else {
                animId = ANIM_SPECIAL_1H;
            }
        }

        anim = (playbackFlags & ANIM_PLAY_FLAGS::PLAY_BYPASS_ANIMATION_TIERS) ? animId : Units::ResolveAnimForModel(unit, animId, nullptr);
    }

    M2BoneSequenceInfo mount;
    M2BoneSequenceInfo base;
    M2BoneSequenceInfo torso;
    Units::GetCurrentAnimationInfo(unit, &mount, &base, &torso, 0);

    uint32_t previousAnim;
    BOOL hasTorso;

    if (torso.m_sequenceId != INVALID_ANIMATION) {
        previousAnim = torso.m_sequenceId;
        hasTorso = TRUE;
    } else {
        previousAnim = base.m_sequenceId;
        hasTorso = FALSE;
    }

    if ((unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO) && IsMeleeAttackAnim(previousAnim) && IsMeleeAttackAnim(anim)) {
        Units::SetKeyBoneSequenceSpeed(unit, unit->m_worldModel, hasTorso ? unit.State().m_animation.m_splitBone : M2_KEY_BONE_NONE, 2.0f, 0);
        unit.State().m_animation.m_meleeAttackAnimId = anim;
        return;
    }

    uint32_t trail = unit.State().m_weapons.m_pendingWeaponTrailDuration;
    unit.State().m_animation.m_meleeAttackAnimId = INVALID_ANIMATION;

    if (trail) {
        Units::UpdateWeaponTrails(unit, &unit.State().m_weapons.m_pendingWeaponTrailColor, trail);
        unit.State().m_weapons.m_pendingWeaponTrailDuration = 0;
    }

    float speed = 1.0f;
    uint32_t time = 0;
    uint32_t variation = 0xFFFFFFFF;

    if (IsCorpseAnim(animId) && IsDeadOrDyingAnim(Units::GetCurrentTorsoAnimId(unit))) {
        unit->GetObjectModel()->GetBoneSequenceAnimId(M2_KEY_BONE_NONE, &variation);
    }

    M2SequenceInfo info;
    info.Clear();
    unit->GetObjectModel()->GetSequenceInfo(anim, 0, info);

    if (0.0f != info.m_moveSpeed && IsLocomotionAnimId(anim) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_TRANSLATION_MASK)) {
        speed = unit.State().m_movement->GetBaseSpeed(0) / fabsf(info.m_moveSpeed);

        if (info.m_duration) {
            M2BoneSequenceInfo current;
            unit->GetObjectModel()->GetBoneSequenceInfo(M2_KEY_BONE_NONE, current);
            M2SequenceInfo currentInfo;
            currentInfo.Clear();
            unit->GetObjectModel()->GetSequenceInfo(current.m_sequenceId, current.m_variationIndex, currentInfo);

            if (0.0f != currentInfo.m_moveSpeed && currentInfo.m_duration) {
                time = current.m_time * info.m_duration / currentInfo.m_duration % info.m_duration;
            }
        }
    }

    BOOL blend = !(playbackFlags & ANIM_PLAY_FLAGS::PLAY_NO_BLEND);
    BOOL blendMount = blend;
    BOOL blendTorso = blend;
    BOOL blendBase = blend;
    state = unit.State().m_animation.m_animFlags;
    uint32_t updateMount = state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_MOUNT;
    M2BoneSequenceInfo mountSlot = mount;
    uint32_t updateBase = state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE;
    M2BoneSequenceInfo baseSlot = base;
    uint32_t updateTorso = state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO;
    M2BoneSequenceInfo torsoSlot = torso;
    M2BoneSequenceInfo newSlot = {};
    newSlot.m_sequenceId = anim;
    newSlot.m_variationIndex = variation;
    newSlot.m_time = time;
    newSlot.m_speed = speed;
    BOOL keepBase = TRUE;
    BOOL keepTorso = TRUE;
    BOOL casting = (!unit.Fields().unitChannelSpell && (state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING));
    BOOL split = Units::ShouldSplitTorsoAnimation(unit, anim, previousAnim);

    if (split && !updateTorso) {
        split = FALSE;
    }

    BOOL vehicleBoneAnim = (unit.State().m_animation.m_splitBone != -1 && Units::GetVehicleRec(unit) && unit.State().m_vehicle->IsBoneAnimPlaying(unit.State().m_animation.m_splitBone));

    if (IsWeaponSpecialAnim(anim) || IsDeadOrDyingAnim(anim) || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_NO_TORSO_SPLIT)) {
        split = FALSE;
        updateTorso = 0;
        updateBase = 1;
    }

    if (Units::Mount(unit).m_model) {
        if (IsFullBodyAnim(anim)) {
            mountSlot = newSlot;
            mountSlot.m_sequenceId = Units::ResolveAnimForModel(unit, anim, Units::Mount(unit).m_model);
        }

        if (!IsFullBodyAnim(anim) && IsUpperBodyAnim(anim)) {
            torsoSlot = newSlot;
            keepTorso = FALSE;
        }

        if (Units::Mount(unit).m_animBehaviorId != GetAnimBehaviorId(base.m_sequenceId)) {
            baseSlot.m_sequenceId = Units::ResolveAnimForModel(unit, Units::Mount(unit).m_animBehaviorId, unit->m_worldModel);
            baseSlot.m_speed = 1.0f;
            baseSlot.m_variationIndex = 0xFFFFFFFF;
            baseSlot.m_time = 0;
            blendBase = FALSE;
            keepBase = FALSE;
        }
    } else if (anim == ANIM_EMOTE_EAT) {
        keepTorso = FALSE;
        updateTorso = 1;
        torsoSlot = newSlot;
    } else if (anim == ANIM_EMOTE_WORK && (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK)) {
        keepTorso = FALSE;
        updateTorso = 1;
        updateBase = 0;
        torsoSlot = newSlot;
    } else if (split) {
        if ((IsEmoteAnim(anim) && anim != ANIM_EMOTE_DANCE) || (!casting && !IsMeleeOrReadyAnim(previousAnim) && !IsSpellCastOrPrecastAnim(previousAnim) && unit.State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE)) {
            keepTorso = FALSE;
            updateTorso = 1;
            torsoSlot = newSlot;
        } else if (!IsLocomotionAnimId(anim) && !IsWeaponReadyAnim(anim) && anim) {
            keepTorso = FALSE;
            torsoSlot = newSlot;
            updateTorso = 1;

            if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
                baseSlot.m_sequenceId = Units::ResolveAnimForModel(unit, ANIM_SWIM_IDLE, nullptr);
                baseSlot.m_speed = 1.0f;
                baseSlot.m_variationIndex = 0xFFFFFFFF;
                baseSlot.m_time = 0;
                keepBase = FALSE;
            }
        } else {
            if (!hasTorso) {
                updateTorso = 1;
                torsoSlot = base;
                keepTorso = TRUE;
            }

            keepBase = FALSE;
            baseSlot = newSlot;
        }
    } else if (IsLocomotionAnimId(anim) && (IsMeleeAttackAnim(base.m_sequenceId) || IsSpellCastAnim(base.m_sequenceId))) {
        updateTorso = 1;
        torsoSlot = base;
        keepTorso = TRUE;
        keepBase = FALSE;
        baseSlot = newSlot;
    } else if (((IsMeleeOrReadyAnim(previousAnim) && (IsWeaponReadyAnim(anim) || !anim)) || (IsSpellCastOrPrecastAnim(previousAnim) && (IsSpellPrecastAnim(anim) || IsWeaponReadyAnim(anim) || !anim))) && hasTorso && !vehicleBoneAnim) {
        updateTorso = 1;
        keepBase = TRUE;
        torsoSlot.m_sequenceId = INVALID_ANIMATION;
        keepTorso = FALSE;
        baseSlot = torso;
    } else {
        keepBase = FALSE;
        baseSlot = newSlot;
    }

    if (unit.State().m_movement->IsSplineFlyerOrHovering() && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK)) {
        if (Units::OverrideAnimForFlying(unit, &baseSlot.m_sequenceId)) {
            keepBase = FALSE;
        }

        if (Units::OverrideAnimForFlying(unit, &torsoSlot.m_sequenceId)) {
            keepTorso = FALSE;
        }
    }

    if (IsWeaponSpecialAnim(anim) || IsDeadOrDyingAnim(anim) || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_NO_TORSO_SPLIT)) {
        updateTorso = 0;
        updateBase = 1;
        baseSlot = newSlot;
        keepBase = (IsCorpseAnim(anim) && IsDeadOrDyingAnim(Units::GetCurrentTorsoAnimId(unit))) ? TRUE : FALSE;
    }

    if (!IsDeadOrDyingAnim(anim) && Units::ApplyAttachmentAnimOverride(unit, &mount, &base, &torso, hasTorso, &mountSlot, &baseSlot, &torsoSlot, &keepBase, &keepTorso)) {
        updateBase = 1;

        if (hasTorso) {
            updateTorso = 1;
        }

        if (Units::Mount(unit).m_model) {
            uint32_t baseAnim = baseSlot.m_sequenceId;

            if (!IsFullBodyAnim(baseAnim) && IsUpperBodyAnim(baseAnim)) {
                torsoSlot = baseSlot;
                baseAnim = baseSlot.m_sequenceId;
                keepTorso = keepBase;
                updateTorso = 1;
            }

            if (GetAnimBehaviorId(baseAnim) != Units::Mount(unit).m_animBehaviorId) {
                baseSlot.m_sequenceId = Units::ResolveAnimForModel(unit, Units::Mount(unit).m_animBehaviorId, unit->m_worldModel);
                baseSlot.m_speed = 1.0f;
                baseSlot.m_variationIndex = 0xFFFFFFFF;
                baseSlot.m_time = 0;
                keepBase = FALSE;
                blendBase = FALSE;
            }
        }
    }

    if (Units::IsVehiclePassengerSeated(unit) && unit.Fields().unitFieldHealth > 0) {
        const VehicleSeatRec* seat = Units::GetPassengerSeatRec(unit);
        int32_t lowerAnim = unit.State().m_vehiclePassenger->GetLowerAnim(seat);

        if (lowerAnim != ANIM_COUNT) {
            bool moveBaseToTorso = true;

            if (updateTorso) {
                if (GetAnimBehaviorId(torsoSlot.m_sequenceId) || !unit.State().m_vehiclePassenger->GetUpperAnim(seat)) {
                    moveBaseToTorso = false;
                } else {
                    updateTorso = 0;
                }
            }

            if (moveBaseToTorso && GetAnimBehaviorId(baseSlot.m_sequenceId)) {
                torsoSlot = baseSlot;
                keepTorso = keepBase;
                updateTorso = 1;
            }

            baseSlot.m_sequenceId = lowerAnim;
            baseSlot.m_speed = 1.0f;
            baseSlot.m_variationIndex = 0xFFFFFFFF;
            baseSlot.m_time = 0;
            keepBase = FALSE;
        }
    }

    if (vehicleBoneAnim) {
        updateTorso = 0;
        previousAnim = INVALID_ANIMATION;
    }

    if (Units::Mount(unit).m_model && torsoSlot.m_sequenceId == static_cast<uint32_t>(Units::Mount(unit).m_animBehaviorId) && baseSlot.m_sequenceId == static_cast<uint32_t>(Units::Mount(unit).m_animBehaviorId)) {
        updateTorso = 0;
        previousAnim = INVALID_ANIMATION;
        Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, unit.State().m_animation.m_splitBone, TRUE, FALSE, FALSE);
    }

    if (updateMount && Units::Mount(unit).m_model && mountSlot.m_sequenceId != INVALID_ANIMATION && (mount.m_sequenceId != mountSlot.m_sequenceId || fabsf(mount.m_speed - mountSlot.m_speed) > 0.01f)) {
        Units::SetKeyBoneSequence(unit, Units::Mount(unit).m_model, M2_KEY_BONE_NONE, mountSlot.m_sequenceId, mountSlot.m_variationIndex, mountSlot.m_time, mountSlot.m_speed, blendMount, 1, 0);
    }

    if (IsDeadOrDyingAnim(anim)) {
        updateTorso = 0;

        if (unit.State().m_animation.m_splitBone != -1) {
            Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, unit.State().m_animation.m_splitBone, TRUE, FALSE, FALSE);
            Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, unit.State().m_animation.m_splitBone, TRUE, TRUE, FALSE);
        }

        Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, M2_KEY_BONE_NONE, TRUE, FALSE, FALSE);
    }

    if ((!updateBase || torsoSlot.m_sequenceId != INVALID_ANIMATION || baseSlot.m_sequenceId != torso.m_sequenceId) && updateTorso) {
        BOOL torsoBlend;

        if (torso.m_sequenceId == INVALID_ANIMATION && torsoSlot.m_sequenceId == base.m_sequenceId) {
            torsoBlend = FALSE;
            blendBase = TRUE;
        } else {
            torsoBlend = blendTorso;
        }

        Units::ProcessAnimationEvent(unit, &torsoSlot, torso.m_sequenceId, 1, previousAnim, torsoBlend, keepTorso);
    }

    if (updateBase) {
        Units::ProcessAnimationEvent(unit, &baseSlot, base.m_sequenceId, 0, previousAnim, blendBase, keepBase);
    }

    Units::UpdateHandItemAnimEffects(unit, (playbackFlags & ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON) != 0);
    Units::UpdateObjectEffectAnimationStates(unit);
}

BOOL UnitBase::ShouldRenderObjectName(const CGObject_C& object, uint32_t flags) {
    Unit unit = Unit::Of(object);

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));
    const WOWGUID* controllerGuid = unit.Fields().unitFieldCharmedby.m_guid ? &unit.Fields().unitFieldCharmedby : &unit.Fields().unitFieldCreatedby;
    Unit controller = nullptr;

    if (controllerGuid->m_guid) {
        controller = Unit::Find(*controllerGuid);
    }

    if (!unit->CanBeTargetted() || (CGGameUI::m_visible && (unit.State().m_namePlate || unit.State().m_chatBubble))) {
        return FALSE;
    }

    if (Units::IsControlledByViewer(unit)) {
        return (flags & OBJECT_NAME_OWN) != 0;
    }

    if (unit->m_obj->m_guid == CGGameUI::m_lockedTarget) {
        return TRUE;
    }

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        if (Units::CanCooperate(player, unit)) {
            return (flags & OBJECT_NAME_FRIENDLY_PLAYER) != 0;
        }

        if ((flags & OBJECT_NAME_ENEMY_PLAYER) && !(unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP)) {
            return TRUE;
        }

        return FALSE;
    }

    if (controller && (controller->m_obj->m_type & TYPE_PLAYER)) {
        bool friendly = !Units::CanAttack(player, unit);

        if (!friendly && (unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP)) {
            return FALSE;
        }

        if ((Units::HasCreator(unit) && !Units::HasSummoner(unit) && (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_NPC)) || Units::GetCreatureType(unit) == CREATURE_TYPE_CRITTER || Units::GetCreatureType(unit) == CREATURE_TYPE_NON_COMBAT_PET) {
            return (flags & OBJECT_NAME_NON_COMBAT_CREATURE) != 0;
        }

        if (Units::GetCreatureType(unit) == CREATURE_TYPE_TOTEM) {
            return friendly ? (flags & OBJECT_NAME_FRIENDLY_TOTEM) != 0 : (flags & OBJECT_NAME_ENEMY_TOTEM) != 0;
        }

        if (Units::GetCreatorGuid(unit)) {
            return (flags & OBJECT_NAME_ENEMY_GUARDIAN) != 0;
        }

        Unit charmer = Unit::Find(unit.Fields().unitFieldCharmedby);

        if (Units::CanCooperate(player, unit)) {
            return (flags & OBJECT_NAME_FRIENDLY_PET) != 0;
        }

        if (charmer && charmer->GetTransportGUID() == unit->m_obj->m_guid.m_guid && (player == charmer || Units::CanCooperate(player, charmer))) {
            return (flags & OBJECT_NAME_FRIENDLY_PET) != 0;
        }

        return (flags & OBJECT_NAME_ENEMY_PET) != 0;
    }

    if ((unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP) && Units::CanAttack(player, unit)) {
        return FALSE;
    }

    if (Units::GetCreatureType(unit) == CREATURE_TYPE_CRITTER || Units::GetCreatureType(unit) == CREATURE_TYPE_NON_COMBAT_PET) {
        return (flags & OBJECT_NAME_NON_COMBAT_CREATURE) != 0;
    }

    return (flags & OBJECT_NAME_NPC) != 0;
}

bool Units::CanAutoStand(Unit unit) {
    return Units::IsActivePlayer(unit) && g_autoStandCVar->m_intValue;
}

bool Units::CanAutoInteract(Unit unit) {
    return unit.Fields().unitFieldHealth > 0 && unit->m_obj->m_guid == Units::s_activeMover && g_cvAutoInteract->m_intValue;
}

BOOL Units::IsLowPrioritySelection(Unit unit, uint32_t time) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) {
        return TRUE;
    }

    if (unit->m_obj->m_type != HEIR_TYPE_UNIT || unit.Fields().unitFieldHealth > 0) {
        return FALSE;
    }

    if (Units::CanBeLooted(unit, time) && ClntObjMgrGetActivePlayerObj()->CanLoot(unit.Object())) {
        return FALSE;
    }

    if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SKINNABLE) && CGSpellBook::GetSkinningSpell(unit.Object())) {
        return FALSE;
    }

    return TRUE;
}

int32_t Units::GetCursorOverride(Unit unit, int32_t unable) {
    int32_t mode = unit->GetQuestGiverCursor(unable);

    if (mode) {
        return mode;
    }

    const CreatureStats_C* stats = unit.State().m_stats;

    if (!stats || !stats->m_iconName || !*stats->m_iconName) {
        return NO_CURSOR;
    }

    char name[40];

    if (unable) {
        SStrPrintf(name, sizeof(name), "Unable%s", stats->m_iconName);
    } else {
        SStrCopy(name, stats->m_iconName, sizeof(name));
    }

    mode = CursorGetModeFromName(name);
    return mode ? mode : NUM_CURSOR_MODES;
}

bool Units::CanAutoUnshift(Unit unit) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) {
        return false;
    }

    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !g_autoUnshiftCVar->m_intValue) {
        return false;
    }

    if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) && !g_autoDismountFlyingCVar->m_intValue) {
        return false;
    }

    SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(unit));
    return !form || !(form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_NO_AUTO_UNSHIFT);
}

BOOL Units::IsInPartyOrRaid(Unit unit) {
    if (!(unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_SPELL_CLICK) || (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_PREVENT_SPELL_CLICK)) {
        return FALSE;
    }

    if (!(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_RESTRICT_PARTY_INTERACTION)) {
        return TRUE;
    }

    WOWGUID guid = unit->m_obj->m_guid;

    if (CGPartyInfo::IsPlayerOrPetInParty(guid)) {
        return TRUE;
    }

    WOWGUID raidGuid = unit->m_obj->m_guid;
    return CGRaidInfo::IsPlayerOrPetInRaid(raidGuid) ? 1 : 0;
}

bool Units::CanBeSpellClickedByLocalPlayer(Unit unit, const CGPlayer_C* player) {
    if (!(unit->m_obj->m_type & TYPE_PLAYER)) {
        return false;
    }

    if (!unit.State().m_vehicle || !unit.State().m_vehicle->m_vehicleRec || !unit.State().m_vehicle->m_freeSeatMask) {
        return false;
    }

    if (player->GetTransportGUID() == unit->m_obj->m_guid.m_guid) {
        return false;
    }

    WOWGUID guid = unit->m_obj->m_guid;

    if (CGPartyInfo::IsPlayerOrPetInParty(guid)) {
        return true;
    }

    WOWGUID raidGuid = unit->m_obj->m_guid;
    return CGRaidInfo::IsPlayerOrPetInRaid(raidGuid) != 0;
}

bool Units::CanInteractNow(Unit unit, Unit other) {
    CGUnitData* data = &unit.Fields();

    if ((data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) || data->unitFieldCharmedby || data->unitFieldHealth <= 0) {
        return false;
    }

    if (Units::IsShapeShifted(unit)) {
        SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(unit));

        if (!(form && (form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_CAN_INTERACT)) && !Units::CanAutoUnshift(unit)) {
            return false;
        }
    }

    CGUnitData* target = &other.Fields();

    if (target->unitFieldHealth <= 0 && !Units::CanInteractWhileDead(other)) {
        return false;
    }

    if (target->unitFieldCharmedby && !(other.State().m_vehicle && other.State().m_vehicle->m_vehicleRec)) {
        return false;
    }

    const CreatureStats_C* stats = other.State().m_stats;

    if (Units::IsInCombat(other) && !(stats && (stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_ALLOW_INTERACTION_WHILE_IN_COMBAT)) && !(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_ALLOW_ENEMY_INTERACTION)) {
        return false;
    }

    if ((target->unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_SPELL_CLICK) && !Units::IsInPartyOrRaid(other)) {
        return false;
    }

    return static_cast<const CGPlayer_C*>(unit.Object())->CanInteract(other);
}

void UnitBase::OnRightClick(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player || (player->Fields().unitFieldHealth <= 0 && !player->GetPossessedUnit())) {
        return;
    }

    if (!(player->m_combatModeFlags & CGPlayer_C::COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT) || player->GetTransportGUID() == player->GetFarSightGuid()) {
        bool vehicleAllows = player->VehicleAllowsInteraction();

        if (vehicleAllows) {
            CGUnitData* data = &unit.Fields();

            if (data->unitFieldHealth <= 0 && !(data->unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) && Units::IsActiveMover(player)) {
                if (Units::CanBeLooted(unit, FrameTime::s_curTimeMs)) {
                    if ((Units::GetClientStandState(player) != UNIT_STANDING)) {
                        if (!Units::CanAutoStand(player)) {
                            CGGameUI::DisplayError(ERR_LOOT_NOTSTANDING);
                            return;
                        }

                        player->ChangeStandState(UNIT_STANDING);
                    }

                    player->SetAutoLoot(CGGameUI::IsAutoLooting());
                    player->LootUnit(unit, Units::CanAutoInteract(player));
                    return;
                }

                if (!(data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SKINNABLE) || !CGSpellBook::GetSkinningSpell(unit.Object())) {
                    return;
                }

                if (unit->m_obj->m_type & TYPE_PLAYER) {
                    if (!Units::CanAssist(player, unit, false)) {
                        player->HandleSkinning(unit.Object(), Units::CanAutoInteract(player), true);
                    }

                    return;
                }

                STORM_ASSERT(g_spellDB.RecordExists(CGSpellBook::GetSkinningSpell(unit.Object())));

                SpellRec spell;
                int32_t minPoints = 0;
                int32_t maxPoints;
                g_spellDB.GetRecord(CGSpellBook::GetSkinningSpell(unit.Object()), &spell);

                for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
                    if (spell.m_effect[i] == SPELL_EFFECT_SKINNING) {
                        Spell_C_GetMinMaxPoints(&spell, i, &minPoints, &maxPoints, 0, 0, 0, 0);
                        break;
                    }
                }

                int32_t level = static_cast<int32_t>(unit.Fields().unitFieldLevel);
                int32_t required;

                if (level <= 10) {
                    required = 1;
                } else if (level < 20) {
                    required = (level * 5 - 50) * 2;
                } else {
                    required = level * 5;
                }

                if (minPoints < required) {
                    CGGameUI::DisplayError(ERR_USE_LOCKED_WITH_SPELL_KNOWN_SI, spell.m_name_lang, required);
                    return;
                }

                player->HandleSkinning(unit.Object(), Units::CanAutoInteract(player), true);
                return;
            }

            if (player->CanInteract(unit)) {
                player->HandleOnRightClick(unit, Units::CanAutoInteract(player));
                return;
            }
        }

        WOWGUID target = unit->m_obj->m_guid;

        if (!Units::CanAttackNow(player, unit) || !Units::VerifyAttackIconPressed(player, &target, 1, 0, false, true)) {
            if (vehicleAllows) {
                Units::HandleNPCFeedback(unit);
            }

            return;
        }

        target = unit->m_obj->m_guid;
        player->CombatModeEnter(target, 0, Units::CanAutoInteract(player));
        CGPlayer_C* mover = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(Units::s_activeMover, TYPE_UNIT, __FILE__, __LINE__));

        if (mover && mover->m_obj->m_guid == player->m_obj->m_guid && !Units::IsInVehicle(mover)) {
            mover->CTMAttackUnit(unit);
        }
    }

    Unit possessed = player->GetPossessedUnit();

    if (unit.Fields().unitFieldHealth > 0 && possessed && Units::CanAttackNow(possessed, unit)) {
        CGPetInfo::PetAttackTarget(unit->m_obj->m_guid, 1);
    }
}

static void CacheEmoteRecords() {
    int32_t index = g_emotesDB.GetNumRecords();

    while (index--) {
        EmotesRec* rec = g_emotesDB.GetRecordByIndex(index);
        STORM_ASSERT(rec);

        if (rec->m_EmoteFlags & EMOTE_FLAGS::EMOTE_FLAG_TALK) {
            s_talkEmotes[TALKANIM_TALK] = rec;
        } else if (rec->m_EmoteFlags & EMOTE_FLAGS::EMOTE_FLAG_QUESTION) {
            s_talkEmotes[TALKANIM_QUESTION] = rec;
        } else if (rec->m_EmoteFlags & EMOTE_FLAGS::EMOTE_FLAG_EXCLAMATION) {
            s_talkEmotes[TALKANIM_EXCLAMATION] = rec;
        } else if (rec->m_EmoteFlags & EMOTE_FLAGS::EMOTE_FLAG_SHOUT) {
            s_talkEmotes[TALKANIM_SHOUT] = rec;
        } else if (rec->m_EmoteFlags & EMOTE_FLAGS::EMOTE_FLAG_LAUGH) {
            s_talkEmotes[TALKANIM_LAUGH] = rec;
        }
    }
}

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
    CacheEmoteRecords();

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
    s_pendingAttackTarget = WOWGUID();
    s_pendingLootTarget = WOWGUID();
    s_pendingUseObject = WOWGUID();
    s_pendingSkinTarget = WOWGUID();
    s_pendingInteractTarget = WOWGUID();
    Units::s_activeMover = WOWGUID();
    CMissile::Initialize();
    CVehicle_C::InitSystem();
    CVehiclePassenger_C::InitSystem();
    CVehicleCamera_C::InitSystem();
    Units::InitMissileTrajectorySystem();
    Units::VehiclePassengerInitWorldCameraState();
    s_unitThreatPool = new (__FILE__, __LINE__) UnitThreatHeap{ ObjectAllocAddHeap(sizeof(UnitThreat), 16, "Unit Threat", true) };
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

    if (s_unitThreatPool) {
        delete s_unitThreatPool;
        s_unitThreatPool = nullptr;
    }
}

const char* Units::GetDisplayRaceNameFromRecord(const ChrRacesRec* rec, int32_t sex, int32_t* displaySex) {
    if (displaySex) {
        *displaySex = sex;
    }

    if (!rec) {
        return nullptr;
    }

    if (sex == UNITSEX_MALE) {
        if (*rec->m_nameMale) {
            return rec->m_nameMale;
        }

        if (*rec->m_nameFemale) {
            if (displaySex) {
                *displaySex = 1;
            }

            return rec->m_nameFemale;
        }
    } else if (sex == UNITSEX_FEMALE) {
        if (*rec->m_nameFemale) {
            return rec->m_nameFemale;
        }

        if (*rec->m_nameMale) {
            if (displaySex) {
                *displaySex = 0;
            }

            return rec->m_nameMale;
        }
    }

    return rec->m_name_lang;
}

const char* Units::GetDisplayClassNameFromRecord(const ChrClassesRec* rec, int32_t sex, int32_t* displaySex) {
    if (displaySex) {
        *displaySex = sex;
    }

    if (!rec) {
        return nullptr;
    }

    if (sex == UNITSEX_MALE) {
        if (*rec->m_nameMale) {
            return rec->m_nameMale;
        }

        if (*rec->m_nameFemale) {
            if (displaySex) {
                *displaySex = 1;
            }

            return rec->m_nameFemale;
        }
    } else if (sex == UNITSEX_FEMALE) {
        if (*rec->m_nameFemale) {
            return rec->m_nameFemale;
        }

        if (*rec->m_nameMale) {
            if (displaySex) {
                *displaySex = 0;
            }

            return rec->m_nameMale;
        }
    }

    return rec->m_name_lang;
}

BOOL Units::IsActiveMover(Unit unit) {
    return unit->m_obj->m_guid == Units::s_activeMover;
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

uint32_t Units::GetAuraCount(Unit unit) {
    return unit.State().m_auras ? unit.State().m_auras->m_data.Count() : 0;
}

// Port: a unit that never had a slot has no array to read; what is asked of it is an empty slot.
const AuraData& Units::AuraAt(Unit unit, uint32_t index) {
    static const AuraData s_empty = {};
    return unit.State().m_auras ? unit.State().m_auras->m_data[index] : s_empty;
}

int32_t Units::GetAuraSpellId(Unit unit, uint32_t index) {
    return Units::AuraAt(unit, index).m_spellId;
}

BOOL Units::IsMounted(Unit unit) {
    return Units::Mount(unit).m_displayId > 0 && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING);
}

AuraData* Units::GetAura(Unit unit, uint32_t index) {
    if (index >= Units::GetAuraCount(unit)) {
        return nullptr;
    }

    return &unit.State().m_auras->m_data[index];
}

uint8_t Units::GetAuraFlags(Unit unit, uint32_t index) {
    return Units::AuraAt(unit, index).m_flags;
}

BOOL Units::IsControllable(Unit unit) {
    uint32_t flags = unit.Fields().unitFieldFlags;
    return !(flags & UNIT_FLAGS::UNIT_FLAG_STUNNED) && !(flags & UNIT_FLAGS::UNIT_FLAG_FLEEING) && !(flags & UNIT_FLAGS::UNIT_FLAG_CONFUSED);
}

VehicleSeatRec* Units::GetVehicleSeatRec(Unit unit, uint8_t seat) {
    if (unit.State().m_vehicle) {
        return unit.State().m_vehicle->GetVehicleSeatRec(seat);
    }

    return nullptr;
}

BOOL Units::UnitCanGossip(Unit unit) {
    return unit->IsQuestGiver() && unit->m_questStatus >= QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_2;
}

BOOL UnitBase::CanBeTargetted(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return unit->CanHighlight();
}

BOOL UnitBase::IsHighlightSuppressed(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HIGHLIGHT_SUPPRESSED) != 0;
}




CM2Model* UnitBase::GetObjectModel(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (Units::Mount(unit).m_model) {
        return Units::Mount(unit).m_model;
    }

    return unit->m_worldModel;
}

float Units::GetPitch(Unit unit) {
    return unit.State().m_movement->GetPitch();
}

void Units::PreStartUpdatingMissileTrajectory(Unit unit, int32_t spellId, uint32_t castId) {
    unit.State().m_trajectory.m_missileTrajectorySpell = spellId;
    unit.State().m_trajectory.m_missileTrajectoryCastId = castId;
}

void Units::StartUpdatingMissileTrajectory(Unit unit, int32_t spellId, uint32_t start, uint32_t end) {
    if (spellId == unit.State().m_trajectory.m_missileTrajectorySpell) {
        unit.State().m_trajectory.m_missileTrajectoryStart = start;
        unit.State().m_trajectory.m_missileTrajectoryEnd = end;
    }
}

void Units::StopUpdatingMissileTrajectory(Unit unit, int32_t spellId) {
    if (spellId == unit.State().m_trajectory.m_missileTrajectorySpell) {
        unit.State().m_trajectory.m_missileTrajectorySpell = 0;
        unit.State().m_trajectory.m_missileTrajectoryCastId = 0;
        unit.State().m_trajectory.m_missileTrajectoryStart = 0;
        unit.State().m_trajectory.m_missileTrajectoryReleased = 0;
    }
}

BOOL Units::IsUpdatingMissileTrajectory(Unit unit) {
    return unit.State().m_trajectory.m_missileTrajectoryCastId && unit.State().m_trajectory.m_missileTrajectoryStart;
}

BOOL Units::IsMissileTrajectoryUpdateWaitingForMissileRelease(Unit unit) {
    return unit.State().m_trajectory.m_missileTrajectoryCastId && unit.State().m_trajectory.m_missileTrajectoryStart && unit.State().m_trajectory.m_missileTrajectoryReleased;
}

bool Units::IsLocalClientControlled(Unit unit) {
    return unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOCAL_CLIENT_CONTROLLED;
}

void Units::FreeComponent(Unit unit) {
    if (unit.State().m_appearance->m_characterComponent) {
        CCharacterComponent::FreeComponent(unit.State().m_appearance->m_characterComponent);
        unit.State().m_appearance->m_characterComponent = nullptr;
        unit.State().m_clientFlags = (unit.State().m_clientFlags & ~(UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MIRROR_IMAGE_DATA_PENDING | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING)) | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING;
    }
}

BOOL UnitBase::ShouldFadeout(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    int32_t render = 0;
    int32_t fade = 0;
    unit->ShouldRender(1, render, fade);
    return fade == 0;
}

BOOL Units::IsTwoHanded(const CGUnitVirtualItem* item) {
    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        return FALSE;
    }

    switch (item->m_subclassID) {
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_POLEARM:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_STAFF:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SPEAR:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FISHING_POLE:
            return TRUE;

        default:
            return FALSE;
    }
}

uint32_t Units::GetCombatReadyAnim(Unit unit) {
    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);

    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);
    }

    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        return ANIM_READY_UNARMED;
    }

    uint32_t anim = ANIM_READY_2H - (Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false) != nullptr);

    switch (item->m_subclassID) {
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FIST_WEAPON:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MISCELLANEOUS:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_DAGGER:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FISHING_POLE:
            return ANIM_READY_1H;

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC2:
            return anim;

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_POLEARM:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_STAFF:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SPEAR:
            return ANIM_READY_2HL;

        default:
            return ANIM_READY_UNARMED;
    }
}

BOOL Units::ChooseRangedLoadAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    if (unit.State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE || !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_RANGED_LOAD) == 0;
    }

    if (!(selectionMask & ANIM_SELECTION_FLAGS::RANGED_LOAD) || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED)) {
        return TRUE;
    }

    *anim = ANIM_READY_UNARMED;
    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        return TRUE;
    }

    switch (item->m_subclassID) {
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_BOW: {
            *anim = ANIM_LOAD_BOW;
            return TRUE;
        }

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_GUN:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW: {
            *anim = ANIM_LOAD_RIFLE;
            return TRUE;
        }

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_THROWN: {
            *anim = ANIM_LOAD_THROWN;
            return TRUE;
        }

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_WAND: {
            *anim = ANIM_HOLD_THROWN;
            return TRUE;
        }

        default: {
            return TRUE;
        }
    }
}

void Units::RemoveMountModel(Unit unit) {
    if (Units::Mount(unit).m_model) {
        Units::Mount(unit).m_model->SetLoadedCallback(nullptr, nullptr);
        Units::Mount(unit).m_model->SetSequenceCallback(nullptr, 0);
        Units::Mount(unit).m_model->SetEventCallback(nullptr, 0);
        Units::Mount(unit).m_model->Release();
        unit.State().m_mount->m_model = nullptr;
        Units::ReleaseMountIfOnFoot(unit);
    }
}

void Units::SetMountModel(Unit unit, CM2Model* model) {
    if (model == Units::Mount(unit).m_model) {
        return;
    }

    unit->CleanUpVehicleBoneAnimsBeforeObjectModelChange();

    if (model) {
        model->m_refCount++;
    }

    if (Units::Mount(unit).m_model) {
        if (Units::Mount(unit).m_model->m_attachParent) {
            Units::Mount(unit).m_model->DetachFromParent();
        }

        Units::Mount(unit).m_model->SetLoadedCallback(nullptr, nullptr);
        Units::Mount(unit).m_model->Release();
    }

    if (model) {
        Units::MakeMount(unit).m_model = model;
    } else {
        unit.State().m_mount->m_model = nullptr;
        Units::ReleaseMountIfOnFoot(unit);
    }

    if (model) {
        model->SetLoadedCallback(CGObject_C::ModelLoadedCallback, unit.Object());
    } else if (unit->GetObjectModel()->IsLoaded(0, 0)) {
        unit->ModelChanged();
    } else {
        unit->SetBoundsDirty();
    }

    if (unit->m_worldObject) {
        World::ObjectSetModel(unit->m_worldObject, unit->GetObjectModel());
    }
}

void Units::RotateFacing(Unit unit, float delta) {
    unit.State().m_facing->m_smoothTarget.m_value = CMath::normalizeangle0to2pi_(delta + unit.State().m_facing->m_smoothTarget.m_value);
    unit.State().m_facing->m_renderFacing = CMath::normalizeangle0to2pi_(delta + unit.State().m_facing->m_renderFacing);
}

void Units::NamePlateSetResortAll(bool enable) {
    if (enable) {
        Units::s_namePlateFlags |= NAMEPLATE_FLAG_RESORT_ALL;
    } else {
        Units::s_namePlateFlags &= ~NAMEPLATE_FLAG_RESORT_ALL;
    }
}

void Units::NamePlateUpdateLevels(bool enable) {
    if (enable) {
        Units::s_namePlateFlags |= NAMEPLATE_FLAG_UPDATE_LEVELS;
    } else {
        Units::s_namePlateFlags &= ~NAMEPLATE_FLAG_UPDATE_LEVELS;
    }
}

void Units::NamePlateUpdateColor(bool enable) {
    if (enable) {
        Units::s_namePlateFlags |= NAMEPLATE_FLAG_UPDATE_COLOR;
    } else {
        Units::s_namePlateFlags &= ~NAMEPLATE_FLAG_UPDATE_COLOR;
    }
}

uint32_t Units::GetCreatureFamily(Unit unit) {
    if (unit.State().m_stats) {
        return unit.State().m_stats->m_family;
    }

    return 0;
}

void Units::SaveChainSpellLocation(Unit unit, const C3Vector* location) {
    if (location) {
        unit.State().m_spells.m_chainSpellLocation = *location;
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_CHAIN_SPELL_LOCATION;
    } else {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_CHAIN_SPELL_LOCATION;
    }
}

UNIT_REACTION FactionTemplateReaction(const FactionTemplateRec* faction, const FactionTemplateRec* other) {
    int32_t otherGroup = other->m_factionGroup;

    if (otherGroup & faction->m_enemyGroup) {
        return UNIT_REACTION_HOSTILE;
    }

    for (uint32_t i = 0; i < 4 && faction->m_enemies[i]; i++) {
        if (faction->m_enemies[i] == other->m_faction) {
            return UNIT_REACTION_HOSTILE;
        }
    }

    if (otherGroup & faction->m_friendGroup) {
        return UNIT_REACTION_FRIENDLY;
    }

    for (uint32_t i = 0; i < 4 && faction->m_friend[i]; i++) {
        if (faction->m_friend[i] == other->m_faction) {
            return UNIT_REACTION_FRIENDLY;
        }
    }

    if (faction->m_factionGroup & other->m_friendGroup) {
        return UNIT_REACTION_FRIENDLY;
    }

    for (uint32_t i = 0; i < 4 && other->m_friend[i]; i++) {
        if (other->m_friend[i] == faction->m_faction) {
            return UNIT_REACTION_FRIENDLY;
        }
    }

    return static_cast<UNIT_REACTION>((~(static_cast<uint32_t>(faction->m_flags) >> 12) & 2) | 1);
}

void Units::StartMountTransition(Unit unit, const MountTransitionObject* transition, CEffect* effect) {
    STORM_ASSERT(!Units::Mount(unit).m_transitionObject);

    Units::MakeMount(unit).m_transitionObject = transition;
    Units::MakeEffects(unit).m_mountTransitionEffect = effect;
}

void Units::StopMountTransition(Unit unit) {
    if (unit.State().m_mount) {
        unit.State().m_mount->m_transitionObject = nullptr;
        Units::ReleaseMountIfOnFoot(unit);
    }

    if (unit.State().m_effects) {
        unit.State().m_effects->m_mountTransitionEffect = nullptr;
    }
}

bool Units::IsStandStateSplitBody(Unit unit) {
    bool result = false;

    switch (Units::GetClientStandState(unit)) {
        case UNIT_STANDING:
        case UNIT_SITTING:
        case UNIT_SITTINGCHAIRLOW:
        case UNIT_SITTINGCHAIRMEDIUM:
        case UNIT_SITTINGCHAIRHIGH:
            result = true;
            break;
    }

    return result;
}

const char* Units::GetPortraitTextureName(Unit unit) {
    if (unit.State().m_appearance->m_displayInfo) {
        return unit.State().m_appearance->m_displayInfo->portraitTextureName;
    }

    return nullptr;
}

void Units::SetAnimEventPosition(Unit unit, const C3Vector* position) {
    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_ANIM_EVENT_POSITION;
    unit.State().m_animation.m_animEventPosition = *position;
}

void Units::SetCastingSpell(Unit unit, uint8_t castCount, int32_t spellId) {
    unit.State().m_spells.m_castCount = castCount;
    unit.State().m_spells.m_castSpellId = spellId;
}

void Units::SetCastSchoolImmunities(Unit unit, int32_t immunities) {
    unit.State().m_spells.m_castSchoolImmunities = immunities;
}

void Units::SetCastImmunities(Unit unit, int32_t immunities) {
    unit.State().m_spells.m_castImmunities = immunities;
}

void Units::SetCastingAutoRepeat(Unit unit, bool enable) {
    if (enable) {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT;
    } else {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT;
    }
}

void Units::SetCastingAnim(Unit unit, bool enable) {
    if (enable) {
        unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING;
    } else {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING;
    }
}

float UnitBase::GetBaseAlpha(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (unit.State().m_appearance->m_displayInfo) {
        return unit.State().m_appearance->m_displayInfo->modelAlpha * (1.0f / 255.0f);
    }

    return 1.0f;
}

uint32_t Units::GetTrackingType() {
    return Units::s_trackingType;
}

float Units::GetTrackingTurn() {
    return Units::s_trackingFacing;
}

bool Units::IsBossMob(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_BOSS_MOB) != 0;
    }

    return false;
}

bool Units::IsLinkAll(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_LINK_ALL) != 0;
    }

    return false;
}

bool Units::HasNoShadowBlob(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_HAS_NO_SHADOW_BLOB) != 0;
    }

    return false;
}

bool Units::ShowFactionTooltip(Unit unit) {
    return !unit.State().m_stats || !(unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_FACTION_TOOLTIP);
}

bool Units::IsTreatAsRaidUnit(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_TREAT_AS_RAID_UNIT) != 0;
    }

    return false;
}

bool Units::IsForceGossip(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_FORCE_GOSSIP) != 0;
    }

    return false;
}

bool Units::CanInteractWhileDead(Unit unit) {
    return unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_INTERACT_WHILE_DEAD);
}

uint32_t Units::GetSkinningType(Unit unit) {
    if (!unit.State().m_stats) {
        return SKINNING_TYPE_LEATHER;
    }

    if (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_SKIN_WITH_HERBALISM) {
        return SKINNING_TYPE_HERB;
    }

    if (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_SKIN_WITH_MINING) {
        return SKINNING_TYPE_ROCK;
    }

    if (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_SKIN_WITH_ENGINEERING) {
        return SKINNING_TYPE_BOLTS;
    }

    return SKINNING_TYPE_LEATHER;
}

void Units::GetCursorFile(Unit unit, int32_t unable, char* buffer, uint32_t size) {
    STORM_ASSERT(unit.State().m_stats);

    if (unable) {
        SStrPrintf(buffer, size, "Interface\\Cursor\\Unable%s.blp", unit.State().m_stats->m_iconName);
    } else {
        SStrPrintf(buffer, size, "Interface\\Cursor\\%s.blp", unit.State().m_stats->m_iconName);
    }
}

bool Units::MountedCombatAllowed(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_ALLOW_MOUNTED_COMBAT) != 0;
    }

    return false;
}

bool Units::CanAidPlayers(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_CAN_ASSIST) != 0;
    }

    return false;
}

uint64_t Units::GetLooter(Unit unit) {
    return unit.State().m_loot.m_looter.m_guid;
}

uint64_t Units::GetMasterLooter(Unit unit) {
    return unit.State().m_loot.m_masterLooter.m_guid;
}

void Units::InitWheels(Unit unit) {
    unit.State().m_wheels.m_wheelMask = 0;
    CM2Model* model = unit->GetObjectModel();
    STORM_ASSERT(model->IsLoaded());

    for (uint32_t bone = KEY_BONE_WHEEL1; bone <= KEY_BONE_WHEEL8; bone++) {
        if (model->HasBone(bone)) {
            unit.State().m_wheels.m_wheelMask |= 1 << (bone - KEY_BONE_WHEEL1);
            unit.State().m_wheels.m_wheelAngles[bone - KEY_BONE_WHEEL1] = 0.0f;
        }
    }
}

void Units::SetPredictedHealth(Unit unit, int32_t health) {
    unit.State().m_power.m_predictedHealth = health;
}

float Units::GetMaxCameraHeight(Unit unit) {
    float height = unit.State().m_movement->m_collisionHeight;

    if ((unit->m_obj->m_type & TYPE_PLAYER) || height <= 2.0277777f) {
        return height - 0.16666667f;
    }

    return 2.0277777f - 0.16666667f;
}

CREATURE_CLASSIFICATION Units::GetCreatureClassification(Unit unit) {
    if (!unit.State().m_stats || unit.Fields().unitFieldPetnumber) {
        return CREATURE_CLASSIFICATION_NORMAL;
    }

    return unit.State().m_stats->m_rank;
}

BOOL Units::IsDeepInLiquid(Unit unit) {
    float depth = 0.0f;
    int32_t liquidType;
    float height;
    int32_t flags;

    if (World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &height, &flags)) {
        depth = height - unit->GetPosition().z;
    }

    return unit.State().m_movement->m_collisionHeight * 0.5f < depth;
}

bool Units::DoNotLogDeath(Unit unit) {
    if (unit->m_obj->m_type & TYPE_PLAYER) {
        return false;
    }

    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_DEATH_MESSAGE) != 0;
    }

    return true;
}

uint32_t UnitBase::GetVirtualItemDisplayID(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot) {
    Unit unit = Unit::Of(object);

    return unit.State().m_weapons.m_virtualItemDisplayId[slot];
}

bool Units::FactionHasReputation(int32_t factionId) {
    FactionRec* rec = g_factionDB.GetRecord(factionId);
    if (!rec) {
        return false;
    }

    STORM_ASSERT(rec->m_reputationIndex < MAX_REPUTATION_FACTIONS);
    return rec->m_reputationIndex >= 0;
}

Unit Units::GetControllingPlayer(Unit unit) {
    Unit other = unit;
    const WOWGUID* controller = Units::GetOwnerGUID(unit);

    if (*controller) {
        controller = Units::GetOwnerGUID(unit);
        other = Unit::Find(*controller);
    }

    if (!other) {
        return nullptr;
    }

    if (!(other->m_obj->m_type & TYPE_PLAYER)) {
        controller = Units::GetOwnerGUID(other);
        other = Unit::Find(*controller);

        if (!other || !(other->m_obj->m_type & TYPE_PLAYER)) {
            return nullptr;
        }
    }

    return other;
}

BOOL Units::IsDisarmed(Unit unit, int32_t hand) {
    if (hand == 2) {
        return FALSE;
    }

    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

        if (!hand) {
            return item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON;
        }

        if (!Units::IsDisarmed(unit, 0)) {
            const CGUnitVirtualItem* offhand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true);

            if (offhand && offhand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
                return TRUE;
            }
        }
    }

    return hand == 1 && (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND);
}

BOOL UnitBase::IsQuestGiver(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_QUEST_GIVER) != 0;
}

void UnitBase::UpdateInteractIcon(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (unit.Fields().unitFieldHealth > 0 || Units::CanInteractWhileDead(unit)) {
        ObjectBase::UpdateInteractIcon(object);
    }
}

void UnitBase::UpdateInteractIconAttach(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (!unit->m_interactIcon || !unit->m_worldModel || !unit->m_worldModel->IsLoaded(0, 0)) {
        return;
    }

    if (unit->m_interactIcon->m_attachParent) {
        unit->m_interactIcon->DetachFromParent();
    }

    uint32_t attachment;

    if (Units::Mount(unit).m_model && unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAMEMOUNTED)) {
        attachment = MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAMEMOUNTED;
    } else {
        if (!unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME)) {
            return;
        }

        attachment = MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME;
    }

    unit->m_interactIcon->AttachToParent(unit->m_worldModel, attachment, nullptr, 0);
    unit->UpdateInteractIconScale();
    unit->ObjectNameVisibilityChanged();
}

void UnitBase::UpdateInteractIconScale(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (!Units::Mount(unit).m_model || Units::Mount(unit).m_model->IsLoaded(0, 0)) {
        ObjectBase::UpdateInteractIconScale(object);
    }
}

const CreatureSoundDataRec* Units::GetMountSoundDataRec(Unit unit) {
    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(Units::Mount(unit).m_displayId);

    if (!displayInfo) {
        return nullptr;
    }

    // The sounds are those the 3.3.5 files give the look: the newer files name rows of a table the client does not read.
    const CreatureDisplayRow* stockDisplay = CreatureLooks::Stock(displayInfo);
    CreatureSoundDataRec* soundData = stockDisplay ? g_creatureSoundDataDB.GetRecord(stockDisplay->soundId) : nullptr;

    if (soundData) {
        return soundData;
    }

    const CreatureModelRow* stockModel = CreatureLooks::Stock(displayInfo, CreatureLooks::ModelOf(*displayInfo));
    return stockModel ? g_creatureSoundDataDB.GetRecord(stockModel->soundId) : nullptr;
}

int32_t Units::GetRecordForTitle(int32_t maskId) {
    for (int32_t i = 0; i < g_charTitlesDB.GetNumRecords(); i++) {
        CharTitlesRec* rec = g_charTitlesDB.GetRecordByIndex(i);

        if (rec && rec->m_maskID == maskId) {
            return rec->m_id;
        }
    }

    return 0;
}

const char* Units::GetUnitTitle(Unit unit) {
    if (!unit.State().m_stats) {
        return nullptr;
    }

    const char* title = unit.State().m_stats->m_subName;

    if (!*title || unit.Fields().unitFieldPetnumber) {
        return nullptr;
    }

    return title;
}

BOOL Units::IsSplashing(Unit unit, const C3Vector& position) {
    int32_t liquidType;
    float height;
    int32_t flags;

    if (World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &height, &flags)) {
        int32_t flag8;
        int32_t flag9;
        World::QueryObjectLiquidFlags(unit->m_worldObject, &flag8, &flag9);

        if (flag9 && height + 0.01f > position.z && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING)) {
            return TRUE;
        }
    }

    return FALSE;
}

UNITSTANDSTATE UnitBase::GetClientStandState(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return static_cast<UNITSTANDSTATE>(unit.Fields().standState);
}

BOOL Units::HasBakedNpcTexture(Unit unit) {
    if ((unit->m_obj->m_type & TYPE_PLAYER) && unit.State().m_appearance->m_modelData && (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL) && unit.State().m_appearance->m_displayInfoExtra && (unit.State().m_appearance->m_displayInfoExtra->flags & CreatureExtraRow::FLAGS::HAS_BAKED_TEXTURE)) {
        return TRUE;
    }

    return FALSE;
}

uint32_t Units::GetDisplayRace(Unit unit) {
    if (unit.State().m_appearance->m_displayInfoExtra) {
        return unit.State().m_appearance->m_displayInfoExtra->raceId;
    }

    return unit.Fields().raceID;
}

UNIT_SEX Units::GetDisplaySex(Unit unit) {
    if (unit.State().m_appearance->m_displayInfoExtra) {
        return static_cast<UNIT_SEX>(unit.State().m_appearance->m_displayInfoExtra->sexId);
    }

    return static_cast<UNIT_SEX>(unit.Fields().sex);
}

int32_t UnitBase::GetSpellRank(const CGObject_C& object, const SpellRec* spell) {
    Unit unit = Unit::Of(object);

    STORM_ASSERT(!unit->IsA(TYPE_PLAYER));

    int32_t rank = SPELL_RANK_POINTS_PER_LEVEL * unit.Fields().unitFieldLevel;

    if (spell->m_maxLevel > 0 && rank >= SPELL_RANK_POINTS_PER_LEVEL * spell->m_maxLevel) {
        rank = SPELL_RANK_POINTS_PER_LEVEL * spell->m_maxLevel;
    }

    if (rank < 0) {
        return 0;
    }

    return rank;
}

void UnitBase::ApplyAlpha(CGObject_C& object, uint32_t time) {
    Unit unit = Unit::Of(object);

    CM2Model* model = unit->GetObjectModel();

    if (unit->m_fade->m_skipMountAlpha) {
        model = unit->m_worldModel;
    }

    if (!model) {
        return;
    }

    if (unit->m_fade->m_fadeDuration) {
        if (static_cast<int32_t>(time - unit->m_fade->m_fadeStartTime - unit->m_fade->m_fadeDuration) < 0) {
            unit->m_fade->m_alpha = unit->m_fade->m_fadeStartAlpha + static_cast<int32_t>((time - unit->m_fade->m_fadeStartTime) * (unit->m_fade->m_fadeEndAlpha - unit->m_fade->m_fadeStartAlpha)) / static_cast<int32_t>(unit->m_fade->m_fadeDuration);
        } else {
            unit->m_fade->m_alpha = unit->m_fade->m_fadeEndAlpha;
            unit->m_fade->m_fadeDuration = 0;
        }
    }

    model->SetFadeAlpha(static_cast<float>(unit->m_fade->m_alphaScale) * unit->m_fade->m_alpha * (1.0f / 65025.0f));
}

int32_t UnitBase::GetSpellCastingTime(const CGObject_C& object, const SpellRec* spell) {
    Unit unit = Unit::Of(object);

    if (!spell) {
        return 0;
    }

    SpellCastTimesRec* castTime = g_spellCastTimesDB.GetRecord(spell->m_castingTimeIndex);

    if (!castTime) {
        return 0;
    }

    int32_t time = castTime->m_base + castTime->m_perLevel * static_cast<int32_t>(static_cast<uint32_t>(Units::GetSpellRank(unit, spell)) / SPELL_RANK_POINTS_PER_LEVEL - spell->m_baseLevel);

    if (time < castTime->m_minimum) {
        time = castTime->m_minimum;
    }

    if (!(spell->m_attributes & (SPELL_ATTR0::SPELL_ATTR0_IS_ABILITY | SPELL_ATTR0::SPELL_ATTR0_IS_TRADESKILL)) && !(spell->m_attributesExC & SPELL_ATTR3::SPELL_ATTR3_IGNORE_CASTER_MODIFIERS) && time > 0) {
        const CGUnitData* fields = &unit.Fields();

        if (fnotequal(fields->unitModCastSpeed, 1.0f)) {
            time = static_cast<int32_t>(time * fields->unitModCastSpeed);
        }
    }

    if (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        time = 0x7FFFFFFF;
    }

    return time <= 0 ? 0 : time;
}

uint32_t Units::GetShapeshiftForm(Unit unit) {
    if (unit.State().m_appearance->m_shapeshiftSuppressed) {
        return 0;
    }

    return unit.Fields().shapeshiftForm;
}

BOOL Units::IsInMelee(Unit unit) {
    return static_cast<bool>(unit.State().m_fight.m_combat.m_attacking);
}

BOOL Units::IsInCombat(Unit unit) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PET_IN_COMBAT) {
        return TRUE;
    }

    return static_cast<bool>(unit.State().m_fight.m_combat.m_attacking);
}

void Units::UnRootEffects(Unit unit) {
    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        effect->m_flags &= ~CEffect::EFFECT_FLAGS::EFFECT_FOLLOW_SOURCE_POSITION;
    }
}

uint64_t Units::GetCreatorGuid(Unit unit) {
    CGUnitData* other = &unit.Fields();

    if (other->unitFieldCharmedby || other->unitFieldSummonedby) {
        return 0;
    }

    return other->unitFieldCreatedby.m_guid;
}

bool Units::CanGainXP(Unit unit) {
    CGUnitData* other = &unit.Fields();

    if (!other->unitFieldPetnumber) {
        return false;
    }

    Unit owner = Unit::From(ClntObjMgrObjectPtr(other->unitFieldCreatedby, TYPE_PLAYER, __FILE__, __LINE__));
    return owner && owner.Fields().classId == CLASS_HUNTER;
}

BOOL Units::IsPVPLeader(Unit unit) {
    if (!(unit.Fields().pvpFlags & UNIT_PVP_FLAG_PVP)) {
        return FALSE;
    }

    if (!unit.State().m_stats || !unit.State().m_stats->m_racialLeader) {
        return FALSE;
    }

    return TRUE;
}

void Units::GetRangedAttackSkillRank(Unit unit, int32_t& rank, int32_t& bonus) {
    if (unit->m_obj->m_type & TYPE_PLAYER) {
        static_cast<CGPlayer_C*>(unit.Object())->GetRangedAttackSkillRank(rank, bonus);
        return;
    }

    rank = 0;
    bonus = 0;
}

uint32_t Units::GetBasePowerForType(Unit unit, POWER_TYPE powerType) {
    switch (powerType) {
        case POWER_TYPE_HEALTH:
            return unit.Fields().unitFieldBaseHealth;

        case POWER_TYPE_MANA:
            return unit.Fields().unitFieldBaseMana;

        case POWER_TYPE_RAGE:
        case POWER_TYPE_RUNIC_POWER:
            return 1000;

        case POWER_TYPE_FOCUS:
        case POWER_TYPE_ENERGY:
            return 100;

        case POWER_TYPE_RUNES:
            return 1;

        default:
            return 0;
    }
}

uint32_t Units::GetCanFly(Unit unit) {
    return unit.State().m_movement->m_flags & MOVEMENTFLAG_CAN_FLY;
}

BOOL Units::IsInMeleeRange(Unit unit, Unit target) {
    STORM_ASSERT(target);

    Unit targetUnit = target;
    float range = unit.Fields().unitFieldCombatreach + targetUnit.Fields().unitFieldCombatreach + MELEE_COMBAT_REACH_OFFSET;

    if (range < MELEE_RANGE_MIN) {
        range = MELEE_RANGE_MIN;
    }

    C3Vector targetPosition = target->GetPosition();
    C3Vector position = unit->GetPosition();
    float dx = targetPosition.x - position.x;
    float dy = targetPosition.y - position.y;
    float dz = targetPosition.z - position.z;
    return range * range > dx * dx + dz * dz + dy * dy;
}

bool Units::IsClientControlled(Unit unit) {
    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SPAWNING) && (unit.Fields().unitFieldFlags & (UNIT_FLAGS::UNIT_FLAG_REMOVE_CLIENT_CONTROL | UNIT_FLAGS::UNIT_FLAG_CONFUSED | UNIT_FLAGS::UNIT_FLAG_FLEEING))) {
        return false;
    }

    CGUnitData* other = &unit.Fields();
    uint32_t flags = other->unitFieldFlags;

    if (flags & UNIT_FLAGS::UNIT_FLAG_POSSESSED) {
        const WOWGUID* controller = Units::GetOwnerGUID(unit);
        STORM_ASSERT(*controller != unit->m_obj->m_guid);
        Unit owner = Unit::Find(*controller);

        if (!owner || !(owner->m_obj->m_type & TYPE_PLAYER)) {
            return false;
        }

        return !(owner.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SERVER_CONTROLLED);
    }

    if (!(unit->m_obj->m_type & TYPE_PLAYER) || other->unitFieldCharmedby) {
        return false;
    }

    return !(flags & UNIT_FLAGS::UNIT_FLAG_SERVER_CONTROLLED);
}

void Units::RequestMirrorImageData(Unit unit) {
    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MIRROR_IMAGE_DATA_PENDING;

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GET_MIRROR_IMAGE_DATA));
    msg.Put(unit->m_obj->m_guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

BOOL Units::ChooseSpecialIdleAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    if (!(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) || Units::Mount(unit).m_model || unit.State().m_animation.m_animStandState != UNIT_STANDSTATE_UNINITIALIZED) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::SPECIAL_IDLE_GUARD) == 0;
    }

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SUPPRESS_SPECIAL_IDLE_ANIM) {
        return FALSE;
    }

    if (!unit->m_worldModel->HasSequence(ANIM_BIRTH)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SUBMERGE) == 0;
    }

    *anim = ANIM_BIRTH;
    return TRUE;
}

BOOL Units::ChooseEmoteAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    uint32_t state = unit.State().m_animation.m_animFlags;

    if ((!(state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) || Units::Mount(unit).m_model) && !(state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO)) {
        return (selectionMask & ANIM_SELECTION_FLAGS::EMOTE) == 0;
    }

    int32_t emoteState = unit.Fields().unitNpcEmotestate;

    if (!emoteState) {
        return (selectionMask & ANIM_SELECTION_FLAGS::EMOTE) == 0;
    }

    EmotesRec* emote = g_emotesDB.GetRecord(emoteState);

    if (!emote || (CGGameUI::m_interactTarget == unit->m_obj->m_guid && (emote->m_EmoteFlags & EMOTE_FLAGS::EMOTE_FLAG_SUPPRESS_STATE_ON_INTERACTION))) {
        return (selectionMask & ANIM_SELECTION_FLAGS::EMOTE) == 0;
    }

    if (selectionMask & ANIM_SELECTION_FLAGS::EMOTE) {
        *anim = emote->m_animID;
    }

    return TRUE;
}

uint32_t Units::GetCurrentTorsoAnimId(Unit unit) {
    if (!unit->m_worldModel || !unit->m_worldModel->IsLoaded(0, 0)) {
        return INVALID_ANIMATION;
    }

    if (unit.State().m_animation.m_splitBone == -1) {
        return unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
    }

    uint32_t anim = unit->m_worldModel->GetBoneSequenceId(unit.State().m_animation.m_splitBone);

    if (anim == INVALID_ANIMATION) {
        return unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
    }

    return anim;
}

uint32_t Units::GetCurrentBaseAnimId(Unit unit) {
    if (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        return unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
    }

    return INVALID_ANIMATION;
}

uint32_t Units::GetCurrentMountAnimId(Unit unit) {
    if (Units::Mount(unit).m_model && Units::Mount(unit).m_model->IsLoaded(0, 0)) {
        return Units::Mount(unit).m_model->GetBoneSequenceId(M2_KEY_BONE_NONE);
    }

    return INVALID_ANIMATION;
}

void Units::GetCurrentAnimationInfo(Unit unit, M2BoneSequenceInfo* mount, M2BoneSequenceInfo* base, M2BoneSequenceInfo* torso, BOOL keepFinished) {
    mount->m_sequenceId = ANIM_STAND;
    mount->m_variationIndex = 0;
    mount->m_time = 0;
    mount->m_speed = 0.0f;
    mount->m_startTime = 0;
    mount->m_endTime = 0;
    mount->m_finished = 0;
    mount->m_complete = 0;

    if (Units::Mount(unit).m_model && Units::Mount(unit).m_model->IsLoaded(0, 0)) {
        Units::Mount(unit).m_model->GetBoneSequenceInfo(M2_KEY_BONE_NONE, *mount);
    } else {
        mount->m_finished = 1;
    }

    if (mount->m_complete) {
        mount->m_finished = 1;
    }

    if (mount->m_finished) {
        mount->m_sequenceId = INVALID_ANIMATION;
        mount->m_speed = 1.0f;
        mount->m_variationIndex = 0xFFFFFFFF;
        mount->m_time = 0;
    }

    base->m_sequenceId = ANIM_STAND;
    base->m_variationIndex = 0;
    base->m_time = 0;
    base->m_speed = 0.0f;
    base->m_startTime = 0;
    base->m_endTime = 0;
    base->m_finished = 0;
    base->m_complete = 0;
    unit->m_worldModel->GetBoneSequenceInfo(M2_KEY_BONE_NONE, *base);

    if (base->m_complete) {
        base->m_finished = 1;
    }

    if (base->m_finished && !keepFinished) {
        base->m_sequenceId = INVALID_ANIMATION;
        base->m_speed = 1.0f;
        base->m_variationIndex = 0xFFFFFFFF;
        base->m_time = 0;
    }

    torso->m_sequenceId = ANIM_STAND;
    torso->m_variationIndex = 0;
    torso->m_time = 0;
    torso->m_speed = 0.0f;
    torso->m_startTime = 0;
    torso->m_endTime = 0;
    torso->m_finished = 0;
    torso->m_complete = 0;

    if (unit.State().m_animation.m_splitBone == -1) {
        torso->m_finished = 1;
    } else {
        unit->m_worldModel->GetBoneSequenceInfo(unit.State().m_animation.m_splitBone, *torso);
    }

    if (torso->m_complete) {
        torso->m_finished = 1;
    }

    if (torso->m_finished && !keepFinished) {
        torso->m_sequenceId = INVALID_ANIMATION;
        torso->m_speed = 1.0f;
        torso->m_variationIndex = 0xFFFFFFFF;
        torso->m_time = 0;
    }
}

int32_t Units::FindDefaultAnimForTier(Unit unit, int32_t tier, uint32_t* anim) {
    if (g_animationDataDB.GetNumRecords() <= 0) {
        return 0;
    }

    AnimationDataRec* rec = g_animationDataDB.m_records;
    uint32_t id;

    if (!tier && rec && !rec->m_behaviorID && !rec->m_behaviorTier) {
        id = rec->m_id;
    } else {
        AnimationDataRec* stand = g_animationDataDB.GetRecord(ANIM_STAND);

        if (stand && stand->m_behaviorTier) {
            id = ANIM_STAND;
        } else {
            int32_t i = 0;

            while (true) {
                AnimationDataRec* candidate = (i < 0 || i >= g_animationDataDB.GetNumRecords()) ? nullptr : rec;

                if (!candidate->m_behaviorID && candidate->m_behaviorTier == tier) {
                    id = candidate->m_id;
                    break;
                }

                i++;
                rec++;

                if (i >= g_animationDataDB.GetNumRecords()) {
                    return 0;
                }
            }
        }
    }

    if (!unit->m_worldModel->HasSequence(id)) {
        return 0;
    }

    *anim = id;
    return 1;
}

const CreatureModelRow* Units::GetModelData(Unit unit) {
    int32_t displayId = unit.State().m_appearance->m_displayId;

    if (!displayId || unit.Fields().unitFieldNativedisplayid != unit.Fields().unitFieldDisplayid) {
        displayId = unit.Fields().unitFieldDisplayid;
    }

    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(displayId);

    if (!displayInfo) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "NOCREATUREDISPLAYIDFOUND|%d", displayId);
        return nullptr;
    }

    const CreatureModelRow* modelData = Units::ModelOfLook(unit, *displayInfo);

    if (!modelData) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_MODELS, "INVALIDDISPLAYMODELRECORD|%d|%d", displayInfo->modelId, displayInfo->id);
        return nullptr;
    }

    return modelData;
}

BOOL Units::CanBeLooted(Unit unit, uint32_t time) {
    CGUnitData* other = &unit.Fields();
    return other->unitFieldHealth <= 0 && (!unit.State().m_loot.m_lootableTime || static_cast<int32_t>(time - unit.State().m_loot.m_lootableTime) >= 0) && (other->unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE);
}

float UnitBase::GetTrueScale(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    float scale = unit.State().m_appearance->m_modelScale * unit->m_scaleModifier * unit->m_scale;

    if (Units::Mount(unit).m_model) {
        return scale * unit.State().m_mountScale;
    }

    return scale;
}

void Units::ModifyPredictedHealth(Unit unit, int32_t delta) {
    if (delta < 0 && (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISABLE_PREDICTED_STATS)) {
        return;
    }

    int32_t health = delta + unit.State().m_power.m_predictedHealth;

    if (health < 1) {
        unit.State().m_power.m_predictedHealth = 1;
    } else {
        if (health > static_cast<int32_t>(unit.Fields().unitFieldMaxhealth)) {
            health = unit.Fields().unitFieldMaxhealth;
        }

        unit.State().m_power.m_predictedHealth = health;
    }
}

void Units::InitPredictedPower(Unit unit) {
    for (uint32_t i = 0; i < NUM_POWER_TYPES; i++) {
        unit.State().m_power.m_predictedPower[i] = unit.Fields().unitFieldPower[i];
    }
}

void Units::SetManaRegenInterrupt(Unit unit) {
    unit.State().m_power.m_manaRegenInterruptTime = FrameTime::s_curTimeMs + 5000;
}

BOOL Units::UsesNpcBakedTexture(Unit unit) {
    if (Units::IsActivePlayer(unit)) {
        return FALSE;
    }

    if ((unit->m_obj->m_type & TYPE_PLAYER) && unit.State().m_appearance->m_modelData && (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL) && unit.State().m_appearance->m_displayInfoExtra && (unit.State().m_appearance->m_displayInfoExtra->flags & CreatureExtraRow::FLAGS::HAS_BAKED_TEXTURE)) {
        return TRUE;
    }

    if (!unit.State().m_appearance->m_displayInfoExtra && (unit->m_obj->m_type & TYPE_PLAYER) && (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL)) {
        return TRUE;
    }

    return FALSE;
}

BOOL Units::MaybeDeferTeleport(const WOWGUID* transport) {
    return *transport && !ClntObjMgrObjectPtr(*transport, TYPE_OBJECT, __FILE__, __LINE__);
}

int32_t Units::OverrideAnimForFlying(Unit unit, uint32_t* anim) {
    if (anim[0] == INVALID_ANIMATION) {
        return 0;
    }

    M2SequenceInfo info = {};
    unit->m_worldModel->GetSequenceInfo(anim[0], anim[1], info);

    if (info.m_animId && info.m_animId != ANIM_STAND_WOUND && info.m_animId != ANIM_READY_UNARMED) {
        return 0;
    }

    anim[0] = ANIM_HOVER;
    anim[1] = 0xFFFFFFFF;
    return 1;
}

int32_t Units::GetCreatureType(Unit unit) {
    uint32_t form = unit.State().m_appearance->m_shapeshiftSuppressed ? 0 : unit.Fields().shapeshiftForm;
    SpellShapeshiftFormRec* shapeshift = g_spellShapeshiftFormDB.GetRecord(form);

    if (shapeshift && shapeshift->m_creatureType > 0) {
        return shapeshift->m_creatureType;
    }

    if (unit.State().m_stats) {
        return unit.State().m_stats->m_type;
    }

    ChrRacesRec* race = g_chrRacesDB.GetRecord(unit.Fields().raceID);

    if (!race || race->m_creatureType <= 0) {
        return 0;
    }

    return race->m_creatureType;
}

PetPersonalityRec* Units::GetPetPersonality(Unit unit) {
    CGUnitData* other = &unit.Fields();

    if (!other->unitFieldPetnumber) {
        return nullptr;
    }

    Unit owner = Unit::From(ClntObjMgrObjectPtr(other->unitFieldCreatedby, TYPE_PLAYER, __FILE__, __LINE__));

    if (!owner || owner.Fields().classId != CLASS_HUNTER) {
        return nullptr;
    }

    PetPersonalityRec* prec = g_petPersonalityDB.GetRecord(PET_PERSONALITY_ID_STANDARD);
    STORM_ASSERT(prec);
    return prec;
}

void Units::GetFootprintInfo(Unit unit, int32_t* id, float* size) {
    STORM_ASSERT(id);
    STORM_ASSERT(size);

    float length;
    float width;

    if (Units::Mount(unit).m_displayId <= 0 || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING) || !Units::Mount(unit).m_model) {
        *id = unit.State().m_steps.m_footprintTextureId;
        float scale = unit->GetTrueScale();
        length = unit.State().m_steps.m_footprintLength * scale;
        width = scale * unit.State().m_steps.m_footprintWidth;
    } else {
        *id = Units::Mount(unit).m_footprintTextureId;
        float scale = unit->GetTrueScale();
        length = Units::Mount(unit).m_footprintLength * scale;
        width = scale * Units::Mount(unit).m_footprintWidth;
    }

    size[1] = width;
    size[0] = length;
}

BOOL Units::IsControlledByViewer(Unit unit) {
    return Units::IsActivePlayer(unit) || unit->m_obj->m_guid == Units::s_activeMover || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_CONTROLLED_BY_VIEWER);
}

BOOL Units::CanEquipItemsInThisForm(Unit unit) {
    if ((unit->m_obj->m_type & TYPE_PLAYER) && unit.State().m_appearance->m_modelData && (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL) && unit.State().m_appearance->m_displayInfoExtra && (unit.State().m_appearance->m_displayInfoExtra->flags & CreatureExtraRow::FLAGS::HAS_BAKED_TEXTURE)) {
        return TRUE;
    }

    if (unit.State().m_appearance->m_shapeshiftSuppressed) {
        return TRUE;
    }

    CGUnitData* other = &unit.Fields();

    if (unit.State().m_appearance->m_displayId) {
        return unit.State().m_appearance->m_displayId == other->unitFieldNativedisplayid;
    }

    return other->unitFieldNativedisplayid == other->unitFieldDisplayid;
}

uint32_t Units::GetVoiceSex(Unit unit) {
    if (unit.State().m_appearance->m_displayInfoExtra) {
        return unit.State().m_appearance->m_displayInfoExtra->sexId;
    }

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        return static_cast<const CGPlayer_C*>(unit.Object())->m_player->sex;
    }

    return unit.Fields().sex;
}

bool Units::IsShapeShifted(Unit unit) {
    if (unit.State().m_appearance->m_shapeshiftSuppressed) {
        return false;
    }

    uint32_t form = unit.Fields().shapeshiftForm;

    if (!form) {
        return false;
    }

    const SpellShapeshiftFormRec* shape = g_spellShapeshiftFormDB.GetRecord(form);
    STORM_ASSERT(shape);
    return !(shape->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_STANCE);
}

void Units::PreemptivelyCancelShapeshift(Unit unit) {
    if (!(unit->m_obj->m_type & TYPE_PLAYER)) {
        return;
    }

    uint32_t form = unit.State().m_appearance->m_shapeshiftSuppressed ? 0 : unit.Fields().shapeshiftForm;
    SpellShapeshiftFormRec* shapeshift = g_spellShapeshiftFormDB.GetRecord(form);

    if (shapeshift) {
        CGUnitData* other = &unit.Fields();

        for (uint32_t i = 0; i < NUM_SHAPESHIFT_DISPLAY_IDS; i++) {
            if (other->unitFieldDisplayid == shapeshift->m_creatureDisplayID[i]) {
                unit.State().m_appearance->m_displayId = other->unitFieldNativedisplayid;
                unit->UpdateDisplayInfo(0);
                break;
            }
        }
    }

    unit.State().m_appearance->m_shapeshiftSuppressed = 1;
    FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_SHAPESHIFT_FORM, nullptr);
}

bool Units::IsCancelShapeshiftAtFlightMaster(Unit unit) {
    if (unit.State().m_appearance->m_shapeshiftSuppressed) {
        return false;
    }

    uint32_t form = unit.Fields().shapeshiftForm;

    if (!form) {
        return false;
    }

    const SpellShapeshiftFormRec* shape = g_spellShapeshiftFormDB.GetRecord(form);
    STORM_ASSERT(shape);
    int32_t flags = shape->m_flags;
    return !(flags & SPELL_SHAPESHIFT_FORM_FLAG_STANCE) || (flags & SPELL_SHAPESHIFT_FORM_FLAG_CANCEL_STANCE_AT_FLIGHT_MASTER);
}

BOOL Units::IsAutoTracking(Unit unit) {
    return unit->m_obj->m_guid == Units::s_activeMover && Units::s_trackingType != TRACKTYPE_NONE;
}

bool Units::IsActiveMoverTracking(Unit unit, uint32_t typeMask) {
    if (Units::s_trackingType == TRACKTYPE_NONE) {
        return false;
    }

    return unit->m_obj->m_guid == Units::s_activeMover && ((1 << Units::s_trackingType) & typeMask);
}

void Units::TrackingMakeRelativeTo(Unit unit, const C44Matrix* transform, float facing) {
    if (unit->m_obj->m_guid != Units::s_activeMover) {
        return;
    }

    uint32_t type = Units::s_trackingType;

    if (type == TRACKTYPE_NONE) {
        return;
    }

    if (type == TRACKTYPE_MOVE) {
        Units::s_trackingPosition *= *transform;
        type = Units::s_trackingType;
    }

    if (type == TRACKTYPE_FACE || type == TRACKTYPE_MOVE_DIRECTION) {
        Units::s_trackingDirection = CMath::normalizeangle0to2pi_(Units::s_trackingDirection + facing);
    }
}

const char* Units::GetFrameScriptText(Unit unit, const char* token, int32_t count) {
    UNIT_SEX sex;

    if (Units::IsActivePlayer(unit)) {
        sex = static_cast<UNIT_SEX>(static_cast<const CGPlayer_C*>(unit.Object())->m_player->sex);
    } else {
        sex = static_cast<UNIT_SEX>(unit.Fields().sex);
    }

    return FrameScript_GetText(token, count, sex == UNITSEX_FEMALE ? GENDER_FEMALE : GENDER_MALE);
}

// The same text for a caller that formats it.
const char* Units::GetFrameScriptFormat(Unit unit, const char* token, int32_t count) {
    bool female = Units::IsActivePlayer(unit) ? static_cast<const CGPlayer_C*>(unit.Object())->m_player->sex == UNITSEX_FEMALE : unit.Fields().sex == UNITSEX_FEMALE;
    return FrameScript_GetFormat(token, count, female ? GENDER_FEMALE : GENDER_MALE);
}

C44Matrix UnitBase::GetMatrix(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        return unit.State().m_vehicle->m_worldMatrix;
    }

    C44Matrix matrix;
    C3Vector position = unit->GetRawPosition();
    matrix.d0 = position.x;
    matrix.d1 = position.y;
    matrix.d2 = position.z;
    matrix.RotateAroundZ(unit->GetRawFacing());

    if (unit->GetTransportGUID()) {
        CGObject_C* transport = ClntObjMgrObjectPtr(WOWGUID{ unit->GetTransportGUID() }, TYPE_OBJECT, __FILE__, __LINE__);
        STORM_ASSERT(transport);
        matrix *= transport->GetMatrix();
    }

    return matrix;
}

uint64_t Units::GetAuraCaster(Unit unit, uint32_t index) {
    const WOWGUID& creator = Units::AuraAt(unit, index).m_creator;
    return creator.m_guid;
}

bool Units::IsInVehicle(Unit unit) {
    return unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->m_state;
}

BOOL Packet_SMSG_MULTIPLE_PACKETS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    // A packet of packets may hold another one, a few levels deep, not without end.
    MessageNesting nesting;

    if (!nesting.Allowed()) {
        msg->m_read = msg->m_size;
        return TRUE;
    }

    while (!msg->IsRead() && msg->m_read <= msg->m_size) {
        ClientServices::Connection()->ProcessMessage(time, msg, 1);
    }

    return TRUE;
}

BOOL Packet_SMSG_UNKNOWN_1240(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    char text[512];
    msg->Get(guid.m_guid);
    msg->GetString(text, sizeof(text));
    return TRUE;
}

float CopySign(float value, float sign) {
    uint32_t bits = (*reinterpret_cast<uint32_t*>(&sign) ^ *reinterpret_cast<uint32_t*>(&value)) & 0x7FFFFFFF;
    bits ^= *reinterpret_cast<uint32_t*>(&sign);
    return *reinterpret_cast<float*>(&bits);
}

int32_t AnimTierChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        int32_t tier = unitPtr.Fields().animTier;

        if (tier != unitPtr.State().m_animation.m_animTier) {
            unitPtr.State().m_animation.m_animTier = tier;
        }
    }

    return 1;
}

int32_t TargetChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        unit.State().m_fight.m_targetChangeTime = OsGetAsyncTimeMs();
    }

    return 1;
}

BOOL Packet_SMSG_PET_DISMISS_SOUND(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_PET_DISMISS_SOUND);

    uint32_t modelId;
    msg->Get(modelId);

    C3Vector position;
    msg->Get(position.x);
    msg->Get(position.y);
    msg->Get(position.z);

    const CreatureModelRow* modelData = CreatureLooks::Stock(nullptr, CreatureLooks::FindModel(static_cast<int32_t>(modelId)));

    if (modelData) {
        CreatureSoundDataRec* soundData = g_creatureSoundDataDB.GetRecord(modelData->soundId);

        if (soundData && soundData->m_soundPetDismissID) {
            position.z = position.z + 1.0f;
            SI2::PlaySoundKit(soundData->m_soundPetDismissID, &position, nullptr, nullptr, 0, nullptr, 1, 0);
        }
    }

    return TRUE;
}

float Units::GetTorsoAnimProgress(Unit unit) {
    if (!unit->m_worldModel || !unit->m_worldModel->IsLoaded(0, 0)) {
        return 0.0f;
    }

    M2BoneSequenceInfo info;
    info.m_sequenceId = ANIM_STAND;
    info.m_variationIndex = 0;
    info.m_time = 0;
    info.m_speed = 0.0f;
    info.m_startTime = 0;
    info.m_finished = 0;
    info.m_complete = 0;
    info.m_endTime = 0;

    if (unit.State().m_animation.m_splitBone != -1) {
        unit->m_worldModel->GetBoneSequenceInfo(unit.State().m_animation.m_splitBone, info);
    }

    if (info.m_sequenceId == INVALID_ANIMATION) {
        unit->m_worldModel->GetBoneSequenceInfo(M2_KEY_BONE_NONE, info);
    }

    float duration = static_cast<float>(static_cast<int32_t>(info.m_endTime - info.m_startTime));

    if (duration < 0.00000011920929f) {
        return 0.0f;
    }

    float progress = info.m_time / duration;

    if (progress < 0.0f) {
        return 0.0f;
    }

    if (progress >= 1.0f) {
        return 1.0f;
    }

    return progress;
}

void Units::BuildSmoothMatrix(Unit unit, C44Matrix& matrix) {
    matrix = C44Matrix::RotationAroundZ(unit.State().m_facing->m_smoothTarget.m_value);

    C3Vector position = unit->GetRawPosition();
    matrix.d0 = position.x;
    matrix.d1 = position.y;
    matrix.d2 = position.z;

    CGObject_C* transport = ClntObjMgrObjectPtr(WOWGUID{ unit->GetTransportGUID() }, TYPE_OBJECT, __FILE__, __LINE__);

    if (transport) {
        C44Matrix transportMatrix;

        if (transport->m_obj->m_type & TYPE_UNIT) {
            Units::BuildSmoothMatrix(Unit::From(transport), transportMatrix);
        } else {
            transportMatrix = transport->GetMatrix();
        }

        matrix *= transportMatrix;
    }
}

bool Units::IsSpellAllowedInArena(const SpellRec* spell) {
    MapRec* map = g_mapDB.GetRecord(CGGameUI::m_iCurrentMapID);

    if (map && map->m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD) {
        SPELL_ATTR4 attributes = spell->m_attributesExD;

        if (!(attributes & SPELL_ATTR4::SPELL_ATTR4_IGNORE_DEFAULT_ARENA_RESTRICTIONS) && (spell->m_recoveryTime > 900000 || spell->m_categoryRecoveryTime > 900000 || (attributes & SPELL_ATTR4::SPELL_ATTR4_NOT_USABLE_IN_ARENA))) {
            return false;
        }
    }

    return true;
}

void Units::GetSwimMatrix(Unit unit, C44Matrix& matrix) {
    C33Matrix rotation(1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    rotation.FromEulerAnglesZYX(-(TWO_PI - unit->GetRenderFacing()), TWO_PI - unit.State().m_movement->GetPitch(), 0.0f);

    matrix.a0 = rotation.a0;
    matrix.a1 = rotation.a1;
    matrix.a2 = rotation.a2;
    matrix.a3 = 0.0f;
    matrix.b0 = rotation.b0;
    matrix.b1 = rotation.b1;
    matrix.b2 = rotation.b2;
    matrix.b3 = 0.0f;
    matrix.c0 = rotation.c0;
    matrix.c1 = rotation.c1;
    matrix.c2 = rotation.c2;
    matrix.c3 = 0.0f;
    matrix.d0 = 0.0f;
    matrix.d1 = 0.0f;
    matrix.d2 = 0.0f;
    matrix.d3 = 1.0f;
    matrix.Scale(unit->GetTrueScale());

    C3Vector position = unit->GetPosition();
    matrix.d0 = position.x;
    matrix.d1 = position.y;
    matrix.d2 = position.z;
}

BOOL Units::IsLooting(Unit unit) {
    if (Units::IsActivePlayer(unit)) {
        const WOWGUID& target = static_cast<const CGPlayer_C*>(unit.Object())->m_lootTarget;
        return static_cast<bool>(target);
    }

    return (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_LOOTING) != 0;
}

void Units::ClearPrecastMissileModel(Unit unit, uint8_t castCount) {
    if (castCount && castCount != unit.State().m_spells.m_precastCastCount) {
        return;
    }

    CM2Model* model = unit.State().m_spells.m_precastMissileModel;

    if (model) {
        if (model->m_attachParent) {
            model->DetachFromParent();
        }

        unit.State().m_spells.m_precastMissileModel->Release();
        unit.State().m_spells.m_precastMissileModel = nullptr;
        unit.State().m_spells.m_precastCastCount = 0;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
}

inline void Units::DeleteMissiles(Unit unit) {
    while (Units::Effects(unit).m_missileList) {
        STORM_ASSERT(Units::Effects(unit).m_missileList->m_caster == unit->m_obj->m_guid);
        Units::Effects(unit).m_missileList->DeleteSelf();
    }
}

uint64_t Units::GetCameraRelativeTo(Unit unit) {
    if (unit.State().m_vehicleCamera && unit.State().m_vehicleCamera->m_state) {
        return unit.State().m_vehicleCamera->GetRelativeTo();
    }

    return unit->GetTransportGUID();
}

int32_t HoverHeightChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        unit.State().m_movement->m_hoverHeight = unit.Fields().unitFieldHoverheight;
    }

    return 1;
}

BOOL IsBirthAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior == ANIM_BIRTH || (behavior > ANIM_LAND && behavior <= ANIM_SUBMERGED)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsSubmergedDeathAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_DEATH_START && (behavior <= ANIM_DEATH_END || behavior == ANIM_DEATH_END_HOLD)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsCorpseAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    int32_t behavior = rec->m_behaviorID;

    if (behavior > ANIM_DEATH_END) {
        return behavior == ANIM_DEATH_END_HOLD;
    }

    if (behavior >= ANIM_DEATH_LOOP) {
        return TRUE;
    }

    return behavior == ANIM_DEAD || behavior == ANIM_DROWNED;
}

BOOL IsAirborneAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        int32_t behavior = rec->m_behaviorID;

        if (behavior >= ANIM_JUMP_START && (behavior <= ANIM_FALL || behavior == ANIM_DEATH_LOOP)) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL IsDyingAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    int32_t behavior = rec->m_behaviorID;

    if (behavior > ANIM_DROWN) {
        if (behavior < ANIM_DEATH_START || behavior > ANIM_DEATH_LOOP) {
            return FALSE;
        }
    } else if (behavior != ANIM_DROWN && behavior != ANIM_DEATH) {
        return FALSE;
    }

    return TRUE;
}

BOOL IsDeadOrDyingAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (!rec) {
        return FALSE;
    }

    int32_t behavior = rec->m_behaviorID;

    if (behavior > ANIM_DROWNED) {
        if (behavior < ANIM_DEATH_START || (behavior > ANIM_DEATH_END && behavior != ANIM_DEATH_END_HOLD)) {
            return FALSE;
        }
    } else if (behavior < ANIM_DROWN && behavior != ANIM_DEATH && behavior != ANIM_DEAD) {
        return FALSE;
    }

    return TRUE;
}

int32_t GetAnimBehaviorId(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec) {
        return rec->m_behaviorID;
    }

    return ANIM_COUNT;
}

void UnitBase::GetDefenseSkillRank(const CGObject_C& object, int32_t& rank, int32_t& bonus) {
    Unit unit = Unit::Of(object);

    rank = 5 * unit.Fields().unitFieldLevel;
    bonus = 0;
}

void UnitBase::GetAttackSkillRank(const CGObject_C& object, int32_t hand, int32_t& rank, int32_t& bonus) {
    Unit unit = Unit::Of(object);

    rank = 5 * unit.Fields().unitFieldLevel;
    bonus = 0;
}

void Units::SetMaxAlpha(Unit unit, float alpha) {
    Unit transport;

    if (Units::IsSeatedInVehicle(unit) && (transport = Unit::Find(WOWGUID{ unit->GetTransportGUID() }))) {
        CM2Model* model = unit->GetObjectModel();

        if (model && model->m_attachParent == transport->GetObjectModel()) {
            unit->m_fade->m_alphaScale = static_cast<uint8_t>(CMath::fint_(255.0f));
        } else {
            unit->m_fade->m_alphaScale = static_cast<uint8_t>(CMath::ftol_round_0_255_(alpha * 255.0f));
        }
    } else {
        unit->m_fade->m_alphaScale = static_cast<uint8_t>(CMath::ftol_round_0_255_(alpha * 255.0f));
    }

    CVehicle_C* vehicle = unit.State().m_vehicle;

    if (vehicle && vehicle->m_vehicleRec) {
        for (CPassenger* passenger = vehicle->m_passengers.Head(); passenger; passenger = vehicle->m_passengers.Next(passenger)) {
            Unit other = Unit::Find(*passenger->m_ownerGuid);

            if (other) {
                Units::SetMaxAlpha(other, alpha);
            }
        }
    }
}

BOOL UnitBase::ShouldFadeIn(const CGObject_C& object) {
    Unit unit = Unit::Of(object);
    const CGUnitData* fields = &unit.Fields();

    if ((fields->unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DO_NOT_FADE_IN) || (fields->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SPAWNING) || (fields->visFlags & UNIT_VIS_FLAG_CREEP)) {
        return FALSE;
    }

    if (!Units::HasVehicleTransport(unit)) {
        return TRUE;
    }

    Unit transport = Unit::Find(WOWGUID{ unit->GetTransportGUID() });

    if (!transport) {
        return FALSE;
    }

    VehicleSeatRec* seat = Units::GetVehicleSeatRec(transport, static_cast<uint8_t>(unit.State().m_movement->m_transportSeat));
    return (seat && seat->m_attachmentID < 0) || transport->m_fade->m_fadeDuration == 0;
}

BOOL Units::IsRunning(Unit unit) {
    return unit.State().m_movement->m_walkSpeed + unit.State().m_movement->m_walkSpeed >= unit.State().m_movement->GetBaseSpeed(0);
}

BOOL Units::ChooseMovementAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    uint32_t moveFlags = unit.State().m_movement->m_flags;

    if (!(moveFlags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_MOVEMENT) == 0;
    }

    uint32_t state = unit.State().m_animation.m_animFlags;

    if (!(state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_ALL) || !(selectionMask & ANIM_SELECTION_FLAGS::MOVEMENT) || (state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START) || (state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_ANIM_TIER_TRANSITION)) {
        return TRUE;
    }

    if (moveFlags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) {
        if (moveFlags & MOVEMENTFLAG_STRAFE_MASK) {
            *anim = ANIM_SWIM_RIGHT - ((moveFlags & MOVEMENTFLAG_STRAFE_LEFT) != 0);
            return TRUE;
        }

        *anim = (moveFlags & MOVEMENTFLAG_BACKWARD) ? ANIM_SWIM_BACKWARDS : ANIM_SWIM;
        return TRUE;
    }

    if (Units::IsOnFlyingSpline(unit)) {
        *anim = ANIM_FLY;
        return TRUE;
    }

    if (moveFlags & MOVEMENTFLAG_BACKWARD) {
        *anim = ANIM_WALKBACKWARDS;
        return TRUE;
    }

    if (unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP) {
        *anim = ANIM_STEALTH_WALK;
        return TRUE;
    }

    float speed = unit.State().m_movement->GetBaseSpeed(0);

    if (speed >= 11.0f) {
        *anim = ANIM_SPRINT;
        return TRUE;
    }

    if (unit.State().m_movement->m_walkSpeed + unit.State().m_movement->m_walkSpeed < speed) {
        *anim = ANIM_RUN;
        return TRUE;
    }

    *anim = ANIM_WALK;
    return TRUE;
}

float Units::GetStandHeight(Unit unit) {
    const CreatureModelRow* modelData = unit.State().m_appearance->m_modelData;

    if (!modelData) {
        modelData = Units::GetModelData(unit);

        if (!modelData) {
            return 0.0f;
        }
    }

    float height = modelData->geoBox[5] - modelData->geoBox[2];
    return unit->GetTrueScale() * height;
}

int32_t UnitBase::GetModelFileName(const CGObject_C& object, const char** name) {
    Unit unit = Unit::Of(object);

    const CreatureModelRow* modelData = Units::GetModelData(unit);

    if (modelData) {
        *name = modelData->modelName;
        return *name != nullptr;
    }

    *name = "Spells\\ErrorCube.mdx";
    return 1;
}

C3Vector Units::BuildSmoothPosition(Unit unit) {
    C3Vector position = unit->GetRawPosition();
    CGObject_C* transport = ClntObjMgrObjectPtr(WOWGUID{ unit->GetTransportGUID() }, TYPE_OBJECT, __FILE__, __LINE__);

    if (transport) {
        C44Matrix transportMatrix;

        if (transport->m_obj->m_type & TYPE_UNIT) {
            Units::BuildSmoothMatrix(Unit::From(transport), transportMatrix);
        } else {
            transportMatrix = transport->GetMatrix();
        }

        position *= transportMatrix;
    }

    return position;
}

C3Vector Units::GetMissileFirePosition(Unit unit) {
    CM2Model* model = unit->m_worldModel;

    if (model && model->IsLoaded(0, 0)) {
        if (model->HasEvent(M2_EVENT_ID::MissileReleaseLeft_CSL)) {
            return model->GetEventPosition(M2_EVENT_ID::MissileReleaseLeft_CSL);
        }

        if (model->HasEvent(M2_EVENT_ID::MissileReleaseRight_CSR)) {
            return model->GetEventPosition(M2_EVENT_ID::MissileReleaseRight_CSR);
        }

        if (model->HasEvent(M2_EVENT_ID::MissileRelease_CST)) {
            return model->GetEventPosition(M2_EVENT_ID::MissileRelease_CST);
        }

        if (unit.State().m_vehiclePassenger) {
            return unit->GetModelPosition();
        }
    }

    return unit->GetPosition();
}

void Units::StartProceduralFade(Unit unit, uint8_t alpha, uint32_t type, uint32_t time, uint32_t hold, uint32_t endAlpha) {
    if (type < 12) {
        unit->m_fade->m_proceduralFadeAlpha = alpha;
        unit->m_fade->m_proceduralFadeType = type;
        unit->m_fade->m_proceduralFadeStart = FrameTime::s_curTimeMs;
        unit->m_fade->m_proceduralFadeDuration = time + hold;
        unit->m_fade->m_proceduralFadeEndAlpha = endAlpha;
        unit->DoFade(alpha, time);
    }
}

bool Units::AnimSuppressesMovement(Unit unit) {
    CM2Model* model = unit->m_worldModel;

    if (!model || !model->IsLoaded(0, 0)) {
        return false;
    }

    uint32_t anim;

    if (unit.State().m_animation.m_splitBone == -1 || (anim = unit->m_worldModel->GetBoneSequenceId(unit.State().m_animation.m_splitBone)) == INVALID_ANIMATION) {
        anim = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
    }

    if (anim > (ANIM_COUNT - 1)) {
        return false;
    }

    return (g_animationDataDB.GetRecord(Units::GetCurrentTorsoAnimId(unit))->m_bodyflags & AnimationDataRec::ANIM_BODY_FLAG_SUPPRESS_MOVEMENT) != 0;
}

BOOL Packet_SMSG_MOUNTSPECIAL_ANIM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    WOWGUID guid;
    msg->Get(guid.m_guid);
    Unit unit = Unit::Find(guid);

    if (unit && !Units::IsDeepInLiquid(unit) && guid != ClntObjMgrGetActivePlayer()) {
        unit->OnSpecialMountAnim();
    }

    return TRUE;
}

BOOL Units::ChooseSubmergeAnim(Unit unit, uint32_t selectionMask, uint32_t* anim) {
    uint32_t state = unit.State().m_animation.m_animFlags;

    if (state & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_BIRTH | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_SUBMERGE)) {
        return TRUE;
    }

    if (!(state & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) || Units::Mount(unit).m_model) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SUBMERGE) == 0;
    }

    uint32_t submerge;

    if (Units::GetClientStandState(unit) == UNIT_SUBMERGED) {
        submerge = (unit.State().m_animation.m_animStandState == UNIT_SUBMERGED) + ANIM_SUBMERGE;
    } else {
        if (unit.State().m_animation.m_animStandState != UNIT_SUBMERGED) {
            return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SUBMERGE) == 0;
        }

        submerge = ANIM_EMERGE;

        if (!unit->m_worldModel->HasSequence(ANIM_EMERGE)) {
            submerge = ANIM_BIRTH;
        }
    }

    if (!unit->m_worldModel->HasSequence(submerge)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_SUBMERGE) == 0;
    }

    if (Units::GetCurrentTorsoAnimId(unit) != submerge && (selectionMask & ANIM_SELECTION_FLAGS::SUBMERGE)) {
        *anim = submerge;
    }

    return TRUE;
}

CAaBox Units::GetStandBox(Unit unit) {
    CAaBox box;
    box.b.x = 0.0f;
    box.b.y = 0.0f;
    box.b.z = 0.0f;
    box.t.x = 0.0f;
    box.t.y = 0.0f;
    box.t.z = 0.0f;

    const CreatureModelRow* modelData = unit.State().m_appearance->m_modelData;

    if (modelData || (modelData = Units::GetModelData(unit))) {
        box = CAaBox(C3Vector(modelData->geoBox[0], modelData->geoBox[1], modelData->geoBox[2]), C3Vector(modelData->geoBox[3], modelData->geoBox[4], modelData->geoBox[5]));
    }

    if (unit.Fields().unitFieldMountdisplayid > 0) {
        const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(Units::Mount(unit).m_displayId);

        if (displayInfo) {
            const CreatureModelRow* mountModel = CreatureLooks::ModelOf(*displayInfo);

            if (mountModel) {
                float offset = mountModel->mountHeight - (box.t.z - box.b.z) * 0.5f;
                box.b.z = box.b.z + offset;
                box.t.z = offset + box.t.z;
                box |= CAaBox(C3Vector(mountModel->geoBox[0], mountModel->geoBox[1], mountModel->geoBox[2]), C3Vector(mountModel->geoBox[3], mountModel->geoBox[4], mountModel->geoBox[5]));
            }
        }
    }

    return box;
}

uint32_t Units::GetHappinessIndex(Unit unit) {
    PetPersonalityRec* personality = Units::GetPetPersonality(unit);

    if (!personality) {
        return 0;
    }

    uint32_t index = 1;

    while (unit.Fields().unitFieldPower[4] >= static_cast<uint32_t>(personality->m_happinessThreshold[index])) {
        if (++index >= 3) {
            break;
        }
    }

    return index - 1;
}

const CGUnitVirtualItem* UnitBase::GetVirtualItem(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, bool ignoreDisarm) {
    Unit unit = Unit::Of(object);

    STORM_ASSERT(!unit->IsA(TYPE_PLAYER));

    if (!Units::GetVirtualItemDisplayID(unit, slot)) {
        return nullptr;
    }

    if (ignoreDisarm) {
        return &unit.State().m_weapons.m_virtualItem[slot];
    }

    if (slot == VIRTUAL_MONSTER_SLOT_MAINHAND) {
        if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) {
            const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

            if (item) {
                if (item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
                    return &unit.State().m_weapons.m_virtualItem[VIRTUAL_MONSTER_SLOT_MAINHAND];
                }

                return nullptr;
            }
        }
    } else if (slot == VIRTUAL_MONSTER_SLOT_OFFHAND) {
        if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) {
            Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

            if (!Units::IsDisarmed(unit, 0)) {
                const CGUnitVirtualItem* offhand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true);

                if (offhand && offhand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
                    return nullptr;
                }
            }
        }

        if (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND) {
            return nullptr;
        }
    } else if (slot == VIRTUAL_MONSTER_SLOT_RANGED) {
        if (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_RANGED) {
            return nullptr;
        }
    }

    return &unit.State().m_weapons.m_virtualItem[slot];
}

C3Vector UnitBase::GetNamePosition(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (unit->m_worldModel->IsLoaded(0, 0)) {
        if (Units::IsMounted(unit) && unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAMEMOUNTED)) {
            return unit->m_worldModel->GetAttachmentPosition(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAMEMOUNTED);
        }

        if (unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME)) {
            return unit->m_worldModel->GetAttachmentPosition(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME);
        }
    }

    C3Vector position = unit.State().m_vehiclePassenger ? unit->GetModelPosition() : unit->GetPosition();
    position.z = unit->m_height * unit->m_scale * 1.25f + position.z;
    return position;
}

bool Units::DoNotPlayWoundAnim(Unit unit) {
    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->HasHighPriorityAnim()) {
        return true;
    }

    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_DO_NOT_PLAY_WOUND_ANIM) != 0;
    }

    return Units::GetCurrentTorsoAnimId(unit) == ANIM_KNOCKDOWN;
}

void Units::CreateFishingLineEffect(Unit unit) {
    GameObject bobber = GameObject::Find(unit.Fields().unitFieldChannelObject);

    if (!bobber || !unit.Fields().unitChannelSpell || bobber.Fields().m_typeID != TYPE_FISHINGNODE) {
        return;
    }

    for (CM2Model* attached = unit->m_worldModel->m_attachList; attached; attached = attached->m_attachNext) {
        if (attached->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_HANDR) {
            if (!Units::Effects(unit).m_fishingLineEffect) {
                void* memory = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                Units::MakeEffects(unit).m_fishingLineEffect = memory ? new (memory) CEffect() : nullptr;
                WOWGUID target = unit.Fields().unitFieldChannelObject;
                Units::Effects(unit).m_fishingLineEffect->AddFishingLine(unit.Object(), target);
            }

            return;
        }
    }
}

BOOL Units::ChooseFallAnim(Unit unit, uint32_t* anim) {
    int32_t falling = unit.State().m_movement->IsFalling();

    if (!falling) {
        return falling;
    }

    uint32_t current = (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) ? unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE) : 0xFFFFFFFF;
    *anim = IsAirborneAnim(current) ? ANIM_COUNT : ANIM_FALL;
    return TRUE;
}

void Units::SaveChainSpellTargets(Unit unit, const TSStackArray<WOWGUID>& targets) {
    unit.State().m_spells.m_chainSpellTargets.m_count = 0;
    uint32_t i = targets.m_count;

    while (i) {
        i--;
        const WOWGUID& target = targets.m_data[i];

        if (target != unit->m_obj->m_guid) {
            unit.State().m_spells.m_chainSpellTargets.New(target);
        }
    }
}

bool Units::HasAuraBySpellId(Unit unit, int32_t spellId) {
    uint32_t count = Units::GetAuraCount(unit);

    for (uint32_t i = 0; i < count; i++) {
        if (unit.State().m_auras->m_data[i].m_spellId == spellId) {
            return true;
        }
    }

    return false;
}

bool Units::HasAuraActive(Unit unit, int32_t spellId) {
    uint32_t count = Units::GetAuraCount(unit);

    for (uint32_t i = 0; i < count; i++) {
        AuraData* aura = Units::GetAura(unit, i);

        if (aura->m_spellId == spellId) {
            for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
                if ((1 << effect) & aura->m_flags) {
                    return true;
                }
            }
        }
    }

    return false;
}

int32_t Units::GetAuraIndex(Unit unit, int32_t spellId) {
    uint32_t count = Units::GetAuraCount(unit);

    for (uint32_t i = 0; i < count; i++) {
        if (unit.State().m_auras->m_data[i].m_spellId == spellId) {
            return i;
        }
    }

    return -1;
}

bool Units::IsPetBarUsed(Unit unit) {
    if (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_PET_BAR)) {
        return false;
    }

    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player || player->GetTransportGUID() != unit->m_obj->m_guid.m_guid || !unit.State().m_vehicle) {
        return true;
    }

    VehicleSeatRec* seat = unit.State().m_vehicle->GetVehicleSeatRec(player.State().m_movement->m_transportSeat);
    return !seat || seat->m_vehicleAbilityDisplay != 0;
}


float UnitBase::GetRenderFacing(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return unit.State().m_movement->GetFacing(unit.State().m_facing->m_renderFacing);
}

void Units::ResetSmoothFacing(Unit unit) {
    unit.State().m_facing->m_smoothSwimPitch = 0.0f;
    unit.State().m_clientFlags2 &= ~UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SWIM_SMOOTHING;

    float facing = unit.State().m_movement->GetFacing(unit.State().m_facing->m_renderFacing);
    unit.State().m_facing->m_smoothFacing = facing;
    unit.State().m_facing->m_smoothFacingTarget = facing;
    unit.State().m_facing->m_smoothSwimRoll = 0.0f;
}

float Units::GetSmoothFacing(Unit unit) {
    float facing = 0.0f;
    Unit other = unit;

    while (other) {
        facing += other.State().m_facing->m_smoothTarget.m_value;

        if (!Units::HasVehicleTransport(other)) {
            break;
        }

        other = Unit::Find(WOWGUID{ other->GetTransportGUID() });
    }

    return other.State().m_movement->GetFacing(facing);
}

void Units::ChooseDefaultAnim(Unit unit, uint32_t& anim, BOOL force) {
    CVehiclePassenger_C* passenger = unit.State().m_vehiclePassenger;

    if (passenger && passenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING && passenger->GetLowerAnim(passenger->m_seatRec) != ANIM_COUNT) {
        return;
    }

    if (unit.State().m_animation.m_animFlags & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_LANDING | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START)) {
        return;
    }

    uint32_t torso = Units::GetCurrentTorsoAnimId(unit);

    if (!force && GetAnimBehaviorId(torso) == ANIM_SETTLE) {
        anim = torso;
        return;
    }

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) {
        anim = ANIM_SWIM_IDLE;
        return;
    }

    if (unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP) {
        anim = ANIM_STEALTH_STAND;
        return;
    }

    anim = unit.State().m_movement->IsSplineFlyerOrHovering() ? ANIM_HOVER : ANIM_STAND;
}

void Units::UpdateSelectionRadius(Unit unit) {
    CAaBox box = Units::GetStandBox(unit);
    float dx = box.t.x - box.b.x;
    float dy = box.t.y - box.b.y;

    if (fabs(dx) < 0.00000023841858f && fabs(dy) < 0.00000023841858f) {
        unit.State().m_selectionRadius = 1.2f;
        return;
    }

    unit.State().m_selectionRadius = CMath::sqrt_(dx * dx + dy * dy) * 0.5f;
    float scaled = unit->GetTrueScale() * unit.State().m_selectionRadius;
    unit.State().m_selectionRadius = CMath::sqrt_(scaled);

    if (scaled > 5.0f) {
        unit.State().m_selectionRadius = unit.State().m_selectionRadius + (scaled - 5.0f) * (scaled - 5.0f) * 0.06f;
    }

    if (unit.State().m_selectionRadius > 10.0f) {
        unit.State().m_selectionRadius = 10.0f;
    }
}

bool UnitBase::IsTransport(const CGObject_C& object) {
    return true;
}

int32_t UnitBase::GetVirtualItemDisplayRec(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, ItemDisplayInfoRec& rec) {
    Unit unit = Unit::Of(object);

    return g_itemDisplayInfoDB.GetRecord(unit.State().m_weapons.m_virtualItemDisplayId[slot], &rec);
}

UNIT_REACTION Units::UnitReaction(Unit unit, Corpse corpse) {
    FactionTemplateRec* faction = g_factionTemplateDB.GetRecord(unit.Fields().unitFieldFactiontemplate);
    FactionTemplateRec* other = g_factionTemplateDB.GetRecord(Corpses::GetFactionTemplate(corpse));

    if (faction && other) {
        return FactionTemplateReaction(faction, other);
    }

    return UNIT_REACTION_NEUTRAL;
}

bool UnitBase::IsDeadOrGhost(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return unit.Fields().unitFieldHealth <= 0;
}

const CreatureSoundDataRec* Units::GetSoundData(Unit unit) {
    if (unit.State().m_appearance->m_soundDataOverride) {
        return unit.State().m_appearance->m_soundDataOverride;
    }

    const CreatureSoundDataRec* soundData = unit.State().m_appearance->m_soundData;

    if (soundData && unit.Fields().unitFieldPetnumber && soundData->m_creatureSoundDataIdpet > 0) {
        return g_creatureSoundDataDB.GetRecord(soundData->m_creatureSoundDataIdpet);
    }

    return soundData;
}

void Units::PlayNPCSound(Unit unit, bool greeting) {
    if (unit->m_obj->m_type & TYPE_PLAYER) {
        return;
    }

    Units::s_lastNPCSoundGUID = WOWGUID();

    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player || Units::IsDeadOrGhost(player) || (unit.State().m_sound && SI2::IsPlaying(&unit.State().m_sound->m_npcInteract))) {
        return;
    }

    if (unit.Fields().unitFieldHealth <= 0 || (unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) || !unit.State().m_appearance->m_displayInfo) {
        return;
    }

    const CreatureDisplayRow* stockDisplay = CreatureLooks::Stock(unit.State().m_appearance->m_displayInfo);
    NPCSoundsRec* sounds = g_npcSoundsDB.GetRecord(stockDisplay ? stockDisplay->npcSoundId : 0);

    if (!sounds) {
        return;
    }

    C3Vector position = unit->GetPosition();
    SI2::PlaySoundKit(greeting ? sounds->m_SoundID[NPCSOUND_HELLO] : sounds->m_SoundID[NPCSOUND_GOODBYE], &position, &Units::MakeSound(unit).m_npcInteract, nullptr, 0, nullptr, 1, 0);
    Units::ReleaseSoundIfSilent(unit);
}

bool Units::CanCurrentFormMount(Unit unit) {
    if (Units::IsShapeShifted(unit)) {
        return false;
    }

    if (unit.Fields().unitFieldNativedisplayid == unit.Fields().unitFieldDisplayid) {
        return true;
    }

    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(unit.Fields().unitFieldDisplayid);
    const CreatureExtraRow* extra = CreatureLooks::ExtraOf(displayInfo);

    if (!extra) {
        return false;
    }

    if (displayInfo) {
        const CreatureModelRow* modelData = CreatureLooks::ModelOf(*displayInfo);

        if (modelData && (modelData->flags & CreatureModelDataRec::MODEL_FLAGS::CAN_MOUNT_WHILE_TRANSFORMED)) {
            return true;
        }
    }

    ChrRacesRec* race = g_chrRacesDB.GetRecord(extra->raceId);
    return race && (race->m_flags & ChrRacesRec::RACE_FLAGS::CAN_MOUNT);
}

SummonPropertiesRec* Units::GetSummonProperties(Unit unit) {
    SpellRec spell;

    if (g_spellDB.GetRecord(unit.Fields().unitCreatedBySpell, &spell)) {
        for (int32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            if (spell.m_effect[i] == SPELL_EFFECT_SUMMON) {
                return g_summonPropertiesDB.GetRecord(spell.m_effectMiscValueB[i]);
            }
        }
    }

    return nullptr;
}

bool Units::CanTurnWhileCasting(Unit unit) {
    if (unit.State().m_spells.m_castSpellId) {
        SpellRec spell;

        if (g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spell) && (spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_AI_DOESNT_FACE_TARGET)) {
            return false;
        }
    }

    return true;
}

void Units::UpdateAmmoModel(Unit unit, uint32_t displayId, uint32_t invType) {
    if (unit.State().m_appearance->m_ammoDisplayId == displayId && unit.State().m_appearance->m_ammoModel) {
        return;
    }

    int32_t noAttach = 0;

    if (unit.State().m_appearance->m_ammoModel) {
        if (unit.State().m_appearance->m_ammoModel->m_attachParent) {
            unit.State().m_appearance->m_ammoModel->DetachFromParent();
        }

        unit.State().m_appearance->m_ammoModel->Release();
        unit.State().m_appearance->m_ammoModel = nullptr;
    }

    unit.State().m_appearance->m_ammoDisplayId = displayId;

    if (!displayId) {
        return;
    }

    uint32_t ammoType = INVTYPE_AMMO;
    const CGUnitVirtualItem* ranged = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

    if (invType == Units::AUTO_AMMO_INVENTORY_TYPE) {
        if (ranged) {
            ammoType = (ranged->m_inventoryType == INVTYPE_THROWN) + INVTYPE_AMMO;
        }
    } else {
        ammoType = invType;
    }

    if (ranged && ranged->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && (ranged->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_GUN || ranged->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW)) {
        noAttach = 1;
    }

    ItemDisplayInfoRec rec;

    if (g_itemDisplayInfoDB.GetRecord(unit.State().m_appearance->m_ammoDisplayId, &rec)) {
        unit.State().m_appearance->m_ammoModel = CCharacterComponent::MakeAmmoModel(unit->m_worldModel, &rec, ammoType);
    }

    if (unit.State().m_appearance->m_ammoModel && !noAttach && (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED) && ammoType == INVTYPE_AMMO) {
        unit.State().m_appearance->m_ammoModel->AttachToParent(unit->m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_HANDARROW, nullptr, 0);
    }
}


void Units::OnFlightLocal(Unit unit, uint32_t eventTime, int32_t flying) {
    unit.State().m_movement->OnFlightLocal(eventTime, flying);

    if (flying) {
        Units::s_flightStatusTime = eventTime;
    }
}

void Units::ToggleRunModeLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnSetRunModeLocal(eventTime, unit.State().m_movement->m_flags & MOVEMENTFLAG_WALKING);
}

bool Units::CanAssist(Unit unit, Corpse corpse) {
    return Units::UnitReaction(unit, corpse) >= UNIT_REACTION_FRIENDLY;
}

void Units::UpdateAuraEffectMask(Unit unit) {
    memset(unit.State().m_auraEffectMask, 0, sizeof(unit.State().m_auraEffectMask));

    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        AuraData* aura = Units::GetAura(unit, i);

        if (!g_spellDB.GetRecord(aura->m_spellId, &spell)) {
            continue;
        }

        for (int32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
            if (aura->m_flags & (1 << effect)) {
                unit.State().m_auraEffectMask[spell.m_effectAura[effect] / 8] |= 1 << (spell.m_effectAura[effect] % 8);
            }
        }
    }
}

void Units::ApplyGuildTabard(int32_t guildId, const WOWGUID& guid, void* param, bool apply) {
    if (!guildId || !apply) {
        return;
    }

    WOWGUID cacheGuid = WOWGUID();

    if (!g_guildInfoCache.GetRecord(guildId, cacheGuid, nullptr, nullptr, false)) {
        return;
    }

    Unit unit = Unit::Find(guid);

    if (!unit) {
        return;
    }

    int32_t emblemStyle;
    int32_t emblemColor;
    int32_t borderStyle;
    int32_t borderColor;
    int32_t background;

    if (GuildGetGuildTabard(guid, guildId, nullptr, nullptr, emblemStyle, emblemColor, borderStyle, borderColor, background) && unit.State().m_appearance->m_characterComponent) {
        unit.State().m_appearance->m_characterComponent->ApplyGuildColor(emblemStyle, emblemColor, borderStyle, borderColor, background);
    }
}

void Units::UpdateObjectEffectAnimationStates(Unit unit) {
    if (!unit->m_effectManager) {
        return;
    }

    M2BoneSequenceInfo sequences[3];
    Units::GetCurrentAnimationInfo(unit, &sequences[0], &sequences[1], &sequences[2], 1);

    if (Units::Mount(unit).m_model) {
        if (!Units::Mount(unit).m_model->IsLoaded(0, 0)) {
            return;
        }

        if (sequences[0].m_sequenceId < ANIM_COUNT) {
            sequences[0].m_sequenceId = Units::Mount(unit).m_model->ResolveSequenceFallback(sequences[0].m_sequenceId);
        }
    }

    if (unit->m_worldModel) {
        if (!unit->m_worldModel->IsLoaded(0, 0)) {
            return;
        }

        if (sequences[1].m_sequenceId < ANIM_COUNT) {
            sequences[1].m_sequenceId = unit->m_worldModel->ResolveSequenceFallback(sequences[1].m_sequenceId);
        }

        if (sequences[2].m_sequenceId < ANIM_COUNT) {
            sequences[2].m_sequenceId = unit->m_worldModel->ResolveSequenceFallback(sequences[2].m_sequenceId);
        }
    }

    struct {
        OBJECT_EFFECT_STATE m_state;
        int32_t m_slot;
    } states[3];

    int32_t count = 0;

    for (int32_t slot = 0; slot < 3; slot++) {
        if (sequences[slot].m_sequenceId != INVALID_ANIMATION) {
            states[count].m_state = FindObjectEffectStateFromAnimID(sequences[slot].m_sequenceId, sequences[slot].m_variationIndex);
            states[count].m_slot = slot;
            count++;
        }
    }

    OBJECT_EFFECT_STATE previous[3];
    previous[0] = unit.State().m_animation.m_animEffectStates[0];
    previous[1] = unit.State().m_animation.m_animEffectStates[1];
    previous[2] = unit.State().m_animation.m_animEffectStates[2];

    for (int32_t i = 0; i < 3; i++) {
        if (unit.State().m_animation.m_animEffectStates[i]) {
            int32_t j;

            for (j = 0; j < count; j++) {
                if (unit.State().m_animation.m_animEffectStates[i] == states[j].m_state) {
                    break;
                }
            }

            if (j == count) {
                unit.State().m_animation.m_animEffectStates[i] = OBJECT_EFFECT_STATE_INVALID;
            }
        }
    }

    for (int32_t i = 0; i < count; i++) {
        OBJECT_EFFECT_STATE state = states[i].m_state;
        int32_t j;

        for (j = 0; j < 3; j++) {
            if (unit.State().m_animation.m_animEffectStates[j] == state) {
                break;
            }
        }

        if (j != 3) {
            continue;
        }

        if (state) {
            unit->m_effectManager->EnterState(state, 1, 0);

            if (state == OBJECT_EFFECT_STATE_ANIM_DEATH || state == OBJECT_EFFECT_STATE_ANIM_DEAD) {
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_MOVING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_NOT_MOVING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_ASCENDING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_DESCENDING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_TURNING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_NOT_TURNING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_SIDEWAYS, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_SIDEWAYS, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT, 1);
                unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_SIDEWAYS, 1);
            }
        }

        unit.State().m_animation.m_animEffectStates[states[i].m_slot] = state;
    }

    for (int32_t i = 0; i < 3; i++) {
        if (previous[i]) {
            int32_t j;

            for (j = 0; j < count; j++) {
                if (previous[i] == states[j].m_state) {
                    break;
                }
            }

            if (j == count) {
                unit->m_effectManager->ExitState(previous[i], 1);
            }
        }
    }
}

bool Units::HasAuraEffect(Unit unit, SPELL_AURA auraType) {
    return (unit.State().m_auraEffectMask[auraType / 8] & (1 << (auraType % 8))) != 0;
}

WEAPONMODE Units::ResolveSheathState(WEAPONMODE weaponMode, const CGUnitVirtualItem* mainHand, const CGUnitVirtualItem* offHand) {
    if (weaponMode == WEAPONMODE::WEAPONMODE_NORMALMODE) {
        if (!mainHand && (!offHand || offHand->m_inventoryType == INVTYPE_HOLDABLE)) {
            return WEAPONMODE::WEAPONMODE_SHEATHEDMODE;
        }
    } else if (weaponMode == WEAPONMODE::WEAPONMODE_SHEATHEDMODE) {
        if ((offHand && offHand->m_inventoryType == INVTYPE_SHIELD) || (mainHand && mainHand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) || (offHand && offHand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON)) {
            return WEAPONMODE::WEAPONMODE_NORMALMODE;
        }
    }

    return weaponMode;
}

void Units::RequestRepopOnLanding(Unit unit) {
    STORM_ASSERT(unit->IsA(TYPE_PLAYER));

    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_REPOP_ON_LANDING_PENDING;
}

C3Spline_CatmullRom* Units::GetSpline(Unit unit) {
    CMoveSpline* spline = unit.State().m_movement->m_spline;
    return spline ? &spline->spline : nullptr;
}

float Units::GetSplineElapsedTime(Unit unit) {
    CMoveSpline* spline = unit.State().m_movement->m_spline;
    return spline ? static_cast<float>(static_cast<int32_t>(spline->start)) : 0.0f;
}

float Units::GetSplineDuration(Unit unit) {
    CMoveSpline* spline = unit.State().m_movement->m_spline;
    return spline ? static_cast<float>(spline->duration) : 0.0f;
}

bool Units::IsAreaInAreaGroup(int32_t areaId, int32_t areaGroupId, int32_t* checked) {
    if (checked) {
        *checked = 0;
    }

    AreaTableRec* area = g_areaTableDB.GetRecord(areaId);

    if (!area) {
        return false;
    }

    while (areaGroupId) {
        AreaGroupRec* group = g_areaGroupDB.GetRecord(areaGroupId);

        if (!group) {
            return false;
        }

        for (uint32_t i = 0; i < NUM_AREA_GROUP_AREAS; i++) {
            if (!group->m_areaID[i]) {
                break;
            }

            if (checked) {
                (*checked)++;
            }

            if (area->m_ID == group->m_areaID[i] || area->m_parentAreaID == group->m_areaID[i]) {
                return true;
            }
        }

        areaGroupId = group->m_nextAreaID;
    }

    return false;
}

BOOL Units::HasAttachmentForEffect(Unit unit, uint32_t id, int32_t raw) {
    CM2Model* model = unit->m_worldModel;

    if (!model || !model->IsLoaded(0, 0)) {
        return FALSE;
    }

    if (raw) {
        return model->HasAttachment(id);
    }

    if (id == 13) {
        return model->HasAttachment(s_effectAttachmentIds[4]);
    }

    return model->HasAttachment(s_effectAttachmentIds[id]);
}

C3Vector Units::GetAttachmentPositionForEffect(Unit unit, uint32_t id, const C3Vector& offset, int32_t raw) {
    if (raw) {
        return Units::GetAttachmentPosition(unit, id, &offset);
    }

    if (id != 13) {
        return Units::GetAttachmentPosition(unit, s_effectAttachmentIds[id], &offset);
    }

    for (CM2Model* model = unit->m_worldModel->m_attachList; model; model = model->m_attachNext) {
        if (model->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_HANDR) {
            for (int32_t attach = 4; attach >= 0; attach--) {
                if (model->HasAttachment(attach)) {
                    return offset * model->GetAttachmentWorldTransform(attach);
                }
            }

            break;
        }
    }

    return Units::GetAttachmentPosition(unit, s_effectAttachmentIds[4], &offset);
}

// Port: the colour a unit flashes with is in a box that exists only from the start of a flash to the first frame the
// unit is drawn after its end. The entity of the unit owns the box when there is one; a unit without entity frees it
// itself.
UnitTint& Units::MakeTint(Unit unit) {
    if (!unit.State().m_tint) {
        unit.State().m_tint = new UnitTint();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_TINT, unit.State().m_tint);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return *unit.State().m_tint;
}

void Units::ReleaseTint(Unit unit) {
    if (!unit.State().m_tint) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_TINT);
    } else {
        delete unit.State().m_tint;
    }

    unit.State().m_tint = nullptr;
}

bool Units::GetFlashColor(Unit unit, uint32_t time, CImVector& color) {
    const UnitTint* tint = unit.State().m_tint;

    if (!tint) {
        return false;
    }

    uint32_t start = tint->m_flashStartTime + tint->m_flashDelay;
    uint32_t elapsed = time - start;

    if (static_cast<int32_t>(elapsed) < 0) {
        color = tint->m_flashColor;
        return true;
    }

    uint32_t duration = tint->m_flashDuration;

    if (static_cast<int32_t>(time - duration - start) >= 0) {
        Units::ReleaseTint(unit);
        return false;
    }

    int32_t t = static_cast<int32_t>((1.0f - static_cast<float>(elapsed) / static_cast<float>(duration)) * 255.0f);
    CImVector flash = tint->m_flashColor;

    if (t) {
        color.InterpColor(t, &flash);
    }

    return true;
}

BOOL Units::IsFacingUnchangedSinceSent(Unit unit) {
    if (fabs(unit->GetRawFacing() - unit.State().m_sentMoves.m_lastSentFacing) < MOUSE_LOOK_SEND_FACING_DELTA) {
        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && !(unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_ALWAYS_ALLOW_PITCHING)) {
            return TRUE;
        }

        if (fabs(Units::GetPitch(unit) - unit.State().m_sentMoves.m_lastSentPitch) < MOUSE_LOOK_SEND_FACING_DELTA) {
            return TRUE;
        }
    }

    return FALSE;
}

float Units::ComputeTrackingElevationAngle(const C3Vector& position, const C3Vector& target) {
    float dx = position.x - target.x;
    float dy = position.y - target.y;
    float dz = position.z - target.z;
    float scale = 1.0f / CMath::sqrt_(dz * dz + dy * dy + dx * dx);
    dx *= scale;
    dy *= scale;
    dz *= scale;

    if (fabs(dx) < 0.001f && fabs(dy) < 0.001f) {
        return target.z >= position.z ? -HALF_PI : HALF_PI;
    }

    return asin(dz);
}

bool Units::ShouldKneelForLoot(Unit unit) {
    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return !(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DONT_PLAY_LOOT_ANIM);
    }

    const WOWGUID& lootTarget = static_cast<const CGPlayer_C*>(unit.Object())->m_lootTarget;
    CGObject_C* target = ClntObjMgrObjectPtr(lootTarget, TYPE_OBJECT, __FILE__, __LINE__);

    if (!target) {
        return false;
    }

    if ((target->m_obj->m_type & TYPE_GAMEOBJECT) && GameObject::From(target).Fields().m_typeID == TYPE_FISHINGNODE) {
        return false;
    }

    if ((target->m_obj->m_type & TYPE_UNIT) && Unit::From(target).Fields().unitFieldHealth > 0) {
        return false;
    }

    return !(target->m_obj->m_type & TYPE_ITEM);
}

void Units::SetEmoteQueue(Unit unit, const QUESTGIVEREMOTENODE* list, uint32_t num) {
    unit.State().m_animation.m_emoteQueue[0].emoteID = -1;

    if (!num) {
        return;
    }

    uint32_t queued = 0;

    if (num > std::size(unit.State().m_animation.m_emoteQueue)) {
        num = static_cast<uint32_t>(std::size(unit.State().m_animation.m_emoteQueue));
    }

    for (uint32_t i = 0; i < num; i++) {
        if (list[i].emoteID) {
            EmotesRec* emote = g_emotesDB.GetRecord(list[i].emoteID);

            if (emote && emote->m_EmoteSpecProc == EMOTESPECPROC_NONE) {
                unit.State().m_animation.m_emoteQueue[queued].delay = list[i].delay;
                unit.State().m_animation.m_emoteQueue[queued].emoteID = list[i].emoteID;
                queued++;
            }
        }

        EmotesRec* current = g_emotesDB.GetRecord(unit.State().m_animation.m_emoteQueue[i].emoteID);

        if (current && current->m_animID) {
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESTORE_SHEATHE_ON_ANIM_END;
            unit.State().m_appearance->m_previousSheatheState = unit.State().m_appearance->m_sheatheState;
        }
    }

    if (queued < 4) {
        unit.State().m_animation.m_emoteQueue[queued].emoteID = 0;
    }

    unit.State().m_animation.m_emoteQueue[0].delay += OsGetAsyncTimeMs();
}

DelayedSpellVisualKit* Units::DelaySpellVisualKit(Unit unit, int32_t spellId, int32_t kitId, SPELL_VISUAL_KIT_TYPE kitType, const C3Vector* position, WOWGUID targetGuid, BOOL playAnim, BOOL harmful, int32_t lightningAttachment, DelayedSpellVisualKit::ACTIVATION_TYPE activationType, int32_t activationTime) {
    uint32_t index;

    for (index = 0; index < Units::Effects(unit).m_delayedSpellVisualKits.m_count; index++) {
        if (!(Units::Effects(unit).m_delayedSpellVisualKits.m_data[index].m_flags & DelayedSpellVisualKit::DELAY_FLAGS::IN_USE)) {
            break;
        }
    }

    if (index == Units::Effects(unit).m_delayedSpellVisualKits.m_count) {
        Units::MakeEffects(unit).m_delayedSpellVisualKits.SetCount(Units::Effects(unit).m_delayedSpellVisualKits.m_count + 1);
    }

    DelayedSpellVisualKit* kit = &unit.State().m_effects->m_delayedSpellVisualKits.m_data[index];
    kit->m_spellId = spellId;
    kit->m_kitType = kitType;
    kit->m_kitId = kitId;

    if (position) {
        kit->m_position = *position;
        kit->m_flags |= DelayedSpellVisualKit::DELAY_FLAGS::HAS_POSITION;
        kit->m_targetGuid = targetGuid;
    } else {
        kit->m_position.x = 0.0f;
        kit->m_position.y = 0.0f;
        kit->m_position.z = 0.0f;
        kit->m_flags &= ~DelayedSpellVisualKit::DELAY_FLAGS::HAS_POSITION;
        kit->m_targetGuid = WOWGUID();
    }

    kit->m_lightningAttachment = lightningAttachment;
    kit->m_flags = (kit->m_flags & ~DelayedSpellVisualKit::DELAY_FLAGS::PLAY_ANIM_OR_HARMFUL) |
        DelayedSpellVisualKit::DELAY_FLAGS::IN_USE |
        (playAnim ? DelayedSpellVisualKit::DELAY_FLAGS::PLAY_ANIM : 0) |
        (harmful ? DelayedSpellVisualKit::DELAY_FLAGS::HARMFUL : 0);
    kit->m_activationType = activationType;
    kit->m_activationTime = activationTime;
    return kit;
}

C3Vector Units::GetGroundNormal(Unit unit) {
    return unit.State().m_movement->GetGroundNormal();
}

bool Units::IsMovingToward(Unit unit, CGObject_C* unitptr) {
    STORM_ASSERT(unitptr);

    C3Vector position = unit->GetPosition();
    C3Vector targetPosition = unitptr->GetPosition();
    C3Vector delta(targetPosition.x - position.x, targetPosition.y - position.y, targetPosition.z - position.z);
    C3Vector direction = unit.State().m_movement->GetDirection();
    return direction.x * delta.x + direction.y * delta.y + direction.z * delta.z >= 0.0f;
}

BOOL Units::ChooseLootAnim(Unit unit, uint32_t selectionMask, uint32_t* animId) {
    if (Units::Mount(unit).m_model || !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE) || !Units::ShouldKneelForLoot(unit)) {
        return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_LOOT) == 0;
    }

    uint32_t torso = Units::GetCurrentTorsoAnimId(unit);

    if (!Units::IsLooting(unit)) {
        if (torso != 188) {
            return (selectionMask & ~ANIM_SELECTION_FLAGS::THROUGH_LOOT) == 0;
        }

        if (selectionMask & ANIM_SELECTION_FLAGS::LOOT) {
            *animId = ANIM_LOOT_UP;
        }

        return TRUE;
    }

    if (!(selectionMask & ANIM_SELECTION_FLAGS::LOOT) || torso == 188 || torso == 50) {
        return TRUE;
    }

    *animId = ANIM_LOOT;
    return TRUE;
}

BOOL Units::IsInFrontOfTargetWithGuid(Unit unit, const WOWGUID& guid) {
    CGObject_C* target = ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__);
    return target && Units::IsMovingToward(unit, target);
}

void Units::UpdateWorldTransform(Unit unit, float elapsed) {
    C3Vector normal = unit.State().m_movement->GetGroundNormal();

    if (normal.z >= 0.35721236f) {
        C3Vector delta(unit.State().m_steps.m_groundNormal.x - normal.x, unit.State().m_steps.m_groundNormal.y - normal.y, unit.State().m_steps.m_groundNormal.z - normal.z);
        float decay = pow(0.0018f, elapsed);
        unit.State().m_steps.m_groundNormal.x = delta.x * decay + normal.x;
        unit.State().m_steps.m_groundNormal.y = delta.y * decay + normal.y;
        unit.State().m_steps.m_groundNormal.z = delta.z * decay + normal.z;
    }

    CM2Model* model = unit->GetObjectModel();

    if (model) {
        float scale = unit->GetTrueScale();
        float facing = unit->GetRenderFacing();
        model->SetWorldTransform(unit->GetPosition(), facing, scale, unit.State().m_steps.m_groundNormal, CM2Model::USE_MODEL_ALIGNMENT);
    }
}

void Units::SetKeyBoneSequenceSpeed(Unit unit, CM2Model* model, uint32_t boneId, float speed, BOOL force) {
    if (!model) {
        return;
    }

    if (!force && unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->OverridesModelAnimation()) {
        return;
    }

    model->SetBoneSequenceSpeed(boneId, speed);

    CVehicle_C* vehicle = unit.State().m_vehicle;

    if (!vehicle || !vehicle->m_vehicleRec || !vehicle->IsMirroringAnimsToPassengers() || model != unit->GetObjectModel()) {
        return;
    }

    for (CPassenger* passenger = vehicle->m_passengers.Head(); passenger; passenger = vehicle->m_passengers.Next(passenger)) {
        Unit other = Unit::Find(*passenger->m_ownerGuid);

        if (other && other.State().m_vehiclePassenger && other.State().m_vehiclePassenger->OverridesModelAnimation()) {
            Units::SetKeyBoneSequenceSpeed(other, other->GetObjectModel(), boneId, speed, 1);
        }
    }
}

void Units::ReleaseEffectsBySpell(Unit unit, int32_t spellId) {
    CEffect* effect = Units::Effects(unit).m_procEffects;

    while (effect) {
        CEffect* next = effect->m_next;

        if (effect->m_spellId == spellId) {
            effect->Release();
        }

        effect = next;
    }
}

void Units::SetKeyBoneSequence(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId, uint32_t variation, uint32_t time, float speed, int32_t blend, int32_t primary, BOOL force) {
    if (!model) {
        return;
    }

    if (!force && unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->OverridesModelAnimation()) {
        return;
    }

    if (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_MODEL_UPDATE_IN_PROGRESS) {
        blend = 0;
    }

    model->SetBoneSequence(boneId, sequenceId, variation, time, speed, blend, primary);

    M2BoneSequenceInfo info;

    if (model->IsLoaded(0, 0) && model->HasBone(boneId) && (model->GetBoneSequenceInfo(boneId, info), info.m_sequenceId == sequenceId) && time && fabs(speed) > 0.001f && info.m_finished) {
        if (boneId == M2_KEY_BONE_NONE || boneId == KEY_BONE_ROOT) {
            model->SetBoneSequence(boneId, ANIM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
        } else {
            model->UnsetBoneSequence(boneId, blend, primary);
        }

        return;
    }

    CVehicle_C* vehicle = unit.State().m_vehicle;

    if (!vehicle || !vehicle->m_vehicleRec || !vehicle->IsMirroringAnimsToPassengers() || model != unit->GetObjectModel()) {
        return;
    }

    uint32_t mirrorVariation;

    if (model->IsLoaded(0, 0) && model->HasBone(boneId)) {
        model->GetBoneSequenceInfo(boneId, info);
        mirrorVariation = info.m_variationIndex;
    } else {
        mirrorVariation = 0;
    }

    for (CPassenger* passenger = unit.State().m_vehicle->m_passengers.Head(); passenger; passenger = unit.State().m_vehicle->m_passengers.Next(passenger)) {
        Unit other = Unit::Find(*passenger->m_ownerGuid);

        if (other && other.State().m_vehiclePassenger && other.State().m_vehiclePassenger->OverridesModelAnimation()) {
            CM2Model* unitModel = other->GetObjectModel();

            if (unitModel) {
                uint32_t unitVariation = unitModel->IsLoaded(0, 0) && mirrorVariation < unitModel->GetSequenceVariationCount(sequenceId) ? mirrorVariation : 0xFFFFFFFF;
                Units::SetKeyBoneSequence(other, unitModel, boneId, sequenceId, unitVariation, time, speed, blend, primary, 1);
            }
        }
    }
}

BOOL Units::UnsetKeyBoneSequence(Unit unit, CM2Model* model, uint32_t boneId, BOOL blend, BOOL primary, BOOL force) {
    if (!model) {
        return FALSE;
    }

    if (!force && unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->OverridesModelAnimation()) {
        return FALSE;
    }

    BOOL result;

    if (model->IsLoaded(0, 0) && model->BoneHasParent(boneId)) {
        result = TRUE;
        model->UnsetBoneSequence(boneId, blend, primary);
    } else {
        result = FALSE;
    }

    CVehicle_C* vehicle = unit.State().m_vehicle;

    if (vehicle && vehicle->m_vehicleRec && vehicle->IsMirroringAnimsToPassengers() && model == unit->GetObjectModel()) {
        for (CPassenger* passenger = unit.State().m_vehicle->m_passengers.Head(); passenger; passenger = unit.State().m_vehicle->m_passengers.Next(passenger)) {
            Unit other = Unit::Find(*passenger->m_ownerGuid);

            if (other && other.State().m_vehiclePassenger && other.State().m_vehiclePassenger->OverridesModelAnimation()) {
                Units::UnsetKeyBoneSequence(other, other->GetObjectModel(), boneId, blend, primary, TRUE);
            }
        }
    }

    return result;
}

void Units::SetBoneSequenceTimeRecursive(Unit unit, CM2Model* model, uint32_t boneId, uint32_t time, BOOL force) {
    if (!model) {
        return;
    }

    if (!force && unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->OverridesModelAnimation()) {
        return;
    }

    model->SetBoneSequenceTime(boneId, time);

    CVehicle_C* vehicle = unit.State().m_vehicle;

    if (!vehicle || !vehicle->m_vehicleRec || !vehicle->IsMirroringAnimsToPassengers() || model != unit->GetObjectModel()) {
        return;
    }

    for (CPassenger* passenger = unit.State().m_vehicle->m_passengers.Head(); passenger; passenger = unit.State().m_vehicle->m_passengers.Next(passenger)) {
        Unit other = Unit::Find(*passenger->m_ownerGuid);

        if (other && other.State().m_vehiclePassenger && other.State().m_vehiclePassenger->OverridesModelAnimation()) {
            Units::SetBoneSequenceTimeRecursive(other, other->GetObjectModel(), boneId, time, TRUE);
        }
    }
}

void Units::UpdateBoneSequenceFlags(Unit unit, CM2Model* model, BOOL freeze, BOOL force) {
    if (!model) {
        return;
    }

    if (!force && unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->OverridesModelAnimation()) {
        return;
    }

    if (freeze) {
        uint32_t time = model->m_scene->m_time;
        model->m_lastAnimTime = time ? time : 1;
    } else {
        model->m_lastAnimTime = 0;
    }

    CVehicle_C* vehicle = unit.State().m_vehicle;

    if (!vehicle || !vehicle->m_vehicleRec || !vehicle->IsMirroringAnimsToPassengers() || model != unit->GetObjectModel()) {
        return;
    }

    for (CPassenger* passenger = unit.State().m_vehicle->m_passengers.Head(); passenger; passenger = unit.State().m_vehicle->m_passengers.Next(passenger)) {
        Unit other = Unit::Find(*passenger->m_ownerGuid);

        if (other && other.State().m_vehiclePassenger && other.State().m_vehiclePassenger->OverridesModelAnimation()) {
            Units::UpdateBoneSequenceFlags(other, other->GetObjectModel(), freeze, TRUE);
        }
    }
}

void Units::ResetKeyBoneSequences(Unit unit) {
    CM2Model* model = unit->m_worldModel;

    if (model) {
        if (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_HAS_SPINE_LOW_BONE) {
            STORM_ASSERT(unit.State().m_animation.m_splitBone != -1);
            uint32_t torsoBone = unit.State().m_animation.m_splitBone;

            if (!unit.State().m_vehiclePassenger || !unit.State().m_vehiclePassenger->OverridesModelAnimation()) {
                if (model->IsLoaded(0, 0) && model->BoneHasParent(torsoBone)) {
                    model->UnsetBoneSequence(torsoBone, 1, 1);
                }

                CVehicle_C* vehicle = unit.State().m_vehicle;

                if (vehicle && vehicle->m_vehicleRec && vehicle->IsMirroringAnimsToPassengers() && model == unit->GetObjectModel()) {
                    for (CPassenger* passenger = unit.State().m_vehicle->m_passengers.Head(); passenger; passenger = unit.State().m_vehicle->m_passengers.Next(passenger)) {
                        Unit other = Unit::Find(*passenger->m_ownerGuid);

                        if (other && other.State().m_vehiclePassenger && other.State().m_vehiclePassenger->OverridesModelAnimation()) {
                            Units::UnsetKeyBoneSequence(other, other->GetObjectModel(), torsoBone, TRUE, TRUE, TRUE);
                        }
                    }
                }
            }
        }

        Units::SetKeyBoneSequence(unit, model, M2_KEY_BONE_NONE, ANIM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
    }

    if (Units::Mount(unit).m_model) {
        Units::SetKeyBoneSequence(unit, Units::Mount(unit).m_model, M2_KEY_BONE_NONE, ANIM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
    }
}

uint8_t Units::GetAuraLevel(Unit unit, uint32_t index) {
    return Units::AuraAt(unit, index).m_level;
}

uint8_t Units::GetAuraStackCount(Unit unit, uint32_t index) {
    return Units::AuraAt(unit, index).m_stackCount;
}

void UnitBase::GetAFKText(const CGObject_C& object, char* buffer, uint32_t size) {
}

void UnitBase::GetDNDText(const CGObject_C& object, char* buffer, uint32_t size) {
}

void UnitBase::GetGMText(const CGObject_C& object, char* buffer, uint32_t size) {
}

void UnitBase::GetDevText(const CGObject_C& object, char* buffer, uint32_t size) {
}

const CGUnitVirtualItem* UnitBase::GetDefendingItem(const CGObject_C& object) {
    return nullptr;
}

ATTACKROUNDINFO::ATTACKROUNDINFO() {
    uint32_t* words = reinterpret_cast<uint32_t*>(this);

    for (int32_t i = 0; i < 21; i++) {
        words[i] = 0;
    }

    for (int32_t i = 0; i < 6; i++) {
        words[21 + i] = 0;
    }

    for (int32_t i = 0; i < 8; i++) {
        this->unknownDebugFloats[i] = 0.0f;
    }

    this->sinceLastSwing = 0;

    for (int32_t i = 0; i < 4; i++) {
        this->unk_0090[i] = 0;
    }
}

constinit const UnitBehaviour g_unitBehaviour;

Unit Unit::Find(WOWGUID guid) {
    return Unit::From(ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__));
}

void Units::Born(CGObject_C* object, const CClientObjCreate& create) {
    Unit unit = Unit::Of(*object);
    unit->m_behaviour = &g_unitBehaviour;

    // What the client keeps of the unit lives in boxes of its entity, which frees them once the destructor of the object
    // is done. Their addresses never change. A unit without entity frees them itself.
    UnitState* state = new UnitState();
    state->m_power.m_predictedHealth = unit.Fields().unitFieldHealth;
    unit->m_state = state;
    AttachObjectBox(*unit, Ecs::BOX_UNIT, state);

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

void Units::OnCollideFalling(Unit unit) {
    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING_FAR) || unit.Fields().unitFieldHealth <= 0) {
        return;
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->HasHighPriorityAnim()) {
        return;
    }

    if (Units::IsInVehicle(unit)) {
        return;
    }

    Units::PlayBaseAnimation(unit, ANIM_FALL, ANIM_PLAY_FLAGS::PLAY_NONE);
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

    // The race and the sex of a 3.3.5 row are indexes into the tables of the looks of characters: a row that names a
    // race the client has no row for, or a sex it does not know, is taken as no row. Those of a newer row have a model.
    if (unit.State().m_appearance->m_displayInfoExtra && !CreatureLooks::IsNewer(*unit.State().m_appearance->m_displayInfoExtra) && (!g_chrRacesDB.GetRecord(unit.State().m_appearance->m_displayInfoExtra->raceId) || unit.State().m_appearance->m_displayInfoExtra->sexId >= UNITSEX_NONE)) {
        unit.State().m_appearance->m_displayInfoExtra = nullptr;
    }

    const CreatureModelRow* modelData = Units::ModelOfLook(unit, *displayInfo);
    unit.State().m_appearance->m_modelData = modelData;
    STORM_ASSERT(unit.State().m_appearance->m_modelData);

    // The sounds and the blood are those the 3.3.5 files give the look: the newer files name rows of tables the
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
            unit.State().m_appearance->m_bloodRec = g_unitBloodLevelsDB.GetNumRecords() > 0 ? g_unitBloodLevelsDB.m_records : nullptr;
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

static CharacterSubject SubjectOf(Unit player);

void Units::InitializeActivePlayerComponent(Unit unit) {
    CCharacterComponent* component = CCharacterComponent::m_activePlayerComponent;

    if (!component) {
        return;
    }

    if (unit.State().m_appearance->m_modelData && (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL) && CGPlayer_C::s_displayId == unit.Fields().unitFieldDisplayid) {
        Units::SetCharacterModel(unit, CCharacterComponent::m_activePlayerComponent->m_data.model2);
        unit.State().m_appearance->m_characterComponent = component;
        CCharacterComponent::m_activePlayerComponent = nullptr;
        component->Follow(SubjectOf(unit));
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

    if ((create.updateFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_SELF) && unit.State().m_appearance->m_modelData && (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL) && CGPlayer_C::s_displayId == unit.Fields().unitFieldDisplayid && unit.State().m_appearance->m_characterComponent) {
        unit.State().m_clientFlags &= ~(UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MIRROR_IMAGE_DATA_PENDING | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING);
        unit.State().m_appearance->m_characterComponent->Follow(SubjectOf(unit));
        static_cast<CGPlayer_C*>(unit.Object())->RefreshVisibleItems();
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

    AnimationDataRec* anim = g_animationDataDB.GetRecord(sequenceId);

    if (anim && anim->m_behaviorID == ANIM_BIRTH) {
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

float Units::GetModelScale(Unit unit, uint32_t displayId) {
    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(displayId);

    if (!displayInfo) {
        return 1.0f;
    }

    const CreatureModelRow* modelData = CreatureLooks::ModelOf(*displayInfo);

    if (!modelData) {
        return 1.0f;
    }

    return Units::GetModelScale(unit, displayInfo, modelData);
}

void Units::OnMoveUpdate(Unit unit, uint32_t time, int32_t spline, BOOL postInit) {
    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        unit.State().m_vehicle->UpdateWorldMatrix();
    }

    unit->UpdateWorldObject(0);

    if (!unit->m_worldObject || !World::QueryGroundType(unit->m_worldObject, &unit.State().m_steps.m_terrainTypeId)) {
        unit.State().m_steps.m_terrainTypeId = -1;
    }

    Units::UpdateFlightStatus(unit, time);
    Units::UpdateSwimmingStatus(unit, time, spline);
}

void Units::VehiclePassengerInit(Unit unit) {
    if (unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger->Free();
        unit.State().m_vehiclePassenger = nullptr;
    }

    CVehiclePassenger_C::Init(unit);

    if (!unit.State().m_vehicleCamera) {
        Units::OnVehicleCameraPossiblyNeeded(unit);
        return;
    }

    unit.State().m_vehicleCamera->BeginTransition(FrameTime::s_curTimeMs);

    if (!unit.State().m_vehicleCamera->m_state) {
        Units::DestroyVehicleCamera(unit);
    }
}

void Units::SetCharacterModel(Unit unit, CM2Model* model) {
    if (unit->m_worldModel == model) {
        return;
    }

    if (!Units::Mount(unit).m_model) {
        unit->CleanUpVehicleBoneAnimsBeforeObjectModelChange();
    }

    CM2Model* oldModel = unit->SetModelStart(model);
    CMissile::UpdateAttachments(unit->m_obj->m_guid);
    unit->SetModelFinish(oldModel);
}

void Units::SetAttacking(Unit unit, WOWGUID guid) {
    unit.State().m_fight.m_combat.SetAttacking(guid);
    unit.State().m_fight.m_combat.m_attackSent = 0;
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

static void SettleLookLater(WOWGUID guid);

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
        SettleLookLater(unit->m_obj->m_guid);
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
        static_cast<CGPlayer_C*>(unit.Object())->OnDeath();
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

void Units::ClearTrackingTarget(Unit unit, bool faceTarget, bool stopMovement) {
    if (unit->m_obj->m_guid != Units::s_activeMover || Units::s_trackingType == TRACKTYPE_NONE) {
        return;
    }

    if (Units::s_trackingType == TRACKTYPE_FOLLOW) {
        FrameScript_SignalEvent(SCRIPT_EVENT_AUTOFOLLOW_END, nullptr);
    }

    uint32_t time = OsGetAsyncTimeMs();

    if (faceTarget) {
        CGObject_C* target = ClntObjMgrObjectPtr(Units::s_trackingGUID, TYPE_OBJECT, __FILE__, __LINE__);

        if (target) {
            C3Vector targetPosition = target->GetPosition();
            C3Vector position = unit->GetPosition();
            Units::s_trackingFacing = CalculateFacingTo(&position, &targetPosition);
            CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_TURN, 1, time, 0);
        }
    }

    if (stopMovement) {
        if (s_clickToMoveActions[Units::s_trackingType].m_enabled) {
            Units::TrackingStopMove(unit, time);
        }

        CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_TURN, 0, time, 0);
        CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_PITCH, 0, time, 0);
    }

    Units::s_trackingGUID = WOWGUID();
    Units::s_unknown_CA11D0 = 0.0f;
    Units::s_trackingFlags = Units::TRACKING_FLAG_NONE;
    Units::s_trackingStuckCount = 0;
    Units::s_trackingType = TRACKTYPE_NONE;
}

void Units::ClearWeaponTrailHandles(Unit unit) {
    for (int32_t i = 0; i < 2; i++) {
        Units::ClearWeaponTrail(unit, i);
    }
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

        CGPlayer_C::s_displayId = unit.Fields().unitFieldDisplayid;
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
        delete state;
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
        // Port: a unit that shows neither cast nor channel has no times to move.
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

void WeaponTrailsInitialize() {
}

void Units::OnSetRawFacingLocal(Unit unit, uint32_t eventTime, float facing) {
    Units::OnMovementInitiated(unit, true, true);

    unit.State().m_movement->OnSetRawFacingLocal(eventTime, facing);

    if (Units::GetClientStandState(unit) == UNIT_SLEEPING && (unit->m_obj->m_type & TYPE_PLAYER)) {
        static_cast<CGPlayer_C*>(unit.Object())->ChangeStandState(UNIT_STANDING);
    }
}

void Units::OnSetPitchLocal(Unit unit, uint32_t eventTime, float pitch) {
    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnSetPitchLocal(eventTime, pitch);
}

int32_t Units::ClampRawAngleToLegalFacingRange(Unit unit, float& angle) {
    float min;
    float max;

    if (!unit.State().m_movement->ComputeLegalRawFacingRange(min, max)) {
        return 0;
    }

    float wrapped = angle;
    CMovement_C::WrapFacingToRange(wrapped, min, max);

    if (wrapped < min) {
        angle = min;
        return 1;
    }

    if (max < wrapped) {
        angle = max;
        return 1;
    }

    return 0;
}

void Units::OnTurnToAngleLocal(Unit unit, uint32_t eventTime, float facing) {
    Units::OnMovementInitiated(unit, true, true);

    unit.State().m_movement->OnTurnToAngleLocal(eventTime, facing);

    if (Units::GetClientStandState(unit) == UNIT_SLEEPING && (unit->m_obj->m_type & TYPE_PLAYER)) {
        static_cast<CGPlayer_C*>(unit.Object())->ChangeStandState(UNIT_STANDING);
    }
}

void Units::OnPitchToAngleLocal(Unit unit, uint32_t eventTime, float pitch) {
    Units::OnMovementInitiated(unit, true, true);

    unit.State().m_movement->OnPitchToAngleLocal(eventTime, pitch);

    if (Units::GetClientStandState(unit) == UNIT_SLEEPING && (unit->m_obj->m_type & TYPE_PLAYER)) {
        static_cast<CGPlayer_C*>(unit.Object())->ChangeStandState(UNIT_STANDING);
    }
}

void Units::OnFallLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnFallLocal(eventTime);
}

void Units::ChangeStandState(Unit unit, UNITSTANDSTATE standState) {
    if (unit->m_obj->m_type & TYPE_PLAYER) {
        static_cast<CGPlayer_C*>(unit.Object())->ChangeStandState(standState);
    }
}

void Units::OnMoveStopLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnMoveStopLocal(eventTime);
}

void Units::OnStrafeStopLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnStrafeStopLocal(eventTime);
}

void Units::OnAscendDescendStopLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnAscendDescendStopLocal(eventTime);
}

void Units::OnTurnStopLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnTurnStopLocal(eventTime);
}

void Units::OnMoveStartLocal(Unit unit, uint32_t eventTime, int32_t forward) {
    STORM_ASSERT(Units::CanMove(unit));

    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnMoveStartLocal(eventTime, forward);
}

void Units::OnStrafeStartLocal(Unit unit, uint32_t eventTime, int32_t left) {
    STORM_ASSERT(Units::CanMove(unit));

    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnStrafeStartLocal(eventTime, left);
}

void Units::OnAscendDescendStartLocal(Unit unit, uint32_t eventTime, int32_t ascend) {
    STORM_ASSERT(Units::CanMove(unit));

    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnAscendDescendStartLocal(eventTime, ascend);
}

void Units::OnTurnStartLocal(Unit unit, uint32_t eventTime, int32_t left) {
    SpellRec spell;

    if (g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell) && (spell.m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_INTERRUPT_ON_TURN) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL) && Units::IsAutoTracking(unit)) {
        Spell_C_CancelChannelSpell(unit.Fields().unitChannelSpell);
    }

    STORM_ASSERT(!Units::IsStunned(unit));

    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnTurnStartLocal(eventTime, left);
}

void Units::OnPitchStartLocal(Unit unit, uint32_t eventTime, int32_t up) {
    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnPitchStartLocal(eventTime, up);
}

void Units::OnPitchStopLocal(Unit unit, uint32_t eventTime) {
    Units::OnMovementInitiated(unit, true, false);

    unit.State().m_movement->OnPitchStopLocal(eventTime);
}

void Units::TryJumpOrAscend(Unit unit, uint32_t eventTime) {
    STORM_ASSERT(Units::CanMove(unit));

    Units::OnMovementInitiated(unit, false, false);

    const CreatureDisplayRow* displayRec = CreatureLooks::FindDisplay(Units::Mount(unit).m_displayId);
    const CreatureModelRow* modelRec = displayRec ? CreatureLooks::ModelOf(*displayRec) : nullptr;

    if ((modelRec && (modelRec->flags & CreatureModelDataRec::MODEL_FLAGS::CAN_JUMP_IN_PLACE_AS_MOUNT)) || Units::Mount(unit).m_displayId <= 0 || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING) || (Units::GetCanFly(unit)) || ((unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK) && !unit.State().m_movement->IsGravityDisabled())) {
        unit.State().m_movement->OnJumpLocal(eventTime);
        return;
    }

    if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) || Units::IsDeepInLiquid(unit)) {
        return;
    }

    if (Units::IsActivePlayer(unit)) {
        unit->OnSpecialMountAnim();
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_MOUNT_SPECIAL_ANIM));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

static int32_t AckMessageHasValue(uint32_t msgId) {
    return msgId == CMSG_FORCE_RUN_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_RUN_BACK_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_SWIM_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_SWIM_BACK_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_FLIGHT_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_FLIGHT_BACK_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_WALK_SPEED_CHANGE_ACK
        || msgId == CMSG_FORCE_TURN_RATE_CHANGE_ACK
        || msgId == CMSG_FORCE_PITCH_RATE_CHANGE_ACK
        || msgId == CMSG_MOVE_HOVER_ACK
        || msgId == CMSG_MOVE_SET_CAN_FLY_ACK
        || msgId == CMSG_MOVE_FEATHER_FALL_ACK
        || msgId == CMSG_MOVE_WATER_WALK_ACK
        || msgId == CMSG_MOVE_SET_CAN_TRANSITION_BETWEEN_SWIM_AND_FLY_ACK
        || msgId == CMSG_MOVE_SET_COLLISION_HGT_ACK;
}

void Units::SendTimeSkip(Unit unit, uint32_t skip) {
    STORM_ASSERT(Units::IsActiveMover(unit));

    if (unit.State().m_movement->IsSplineMover() || (unit.State().m_movement->m_flags & MOVEMENTFLAG_ONTRANSPORT)) {
        return;
    }

    CDataStore msg;
    SmartGUID guid;
    guid.m_guid = unit->m_obj->m_guid.m_guid;
    (msg.Put(static_cast<uint32_t>(CMSG_MOVE_TIME_SKIPPED)) << guid).Put(skip);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

BOOL Units::IsAllowedToSendMessage(Unit unit, uint32_t msgId) {
    if (unit->m_obj->m_guid != Units::s_activeMover) {
        return FALSE;
    }

    if (!unit.State().m_movement->IsSplineMover() || IsMessageAllowedWhileOnSpline(msgId)) {
        return TRUE;
    }

    return FALSE;
}

int32_t Units::BuildMovementUpdate(Unit unit, uint32_t time, uint32_t msgId, CDataStore* msg, float value, uint32_t index) {
    msg->Put(msgId);
    SmartGUID guid;
    guid.m_guid = unit->m_obj->m_guid.m_guid;
    *msg << guid;

    if (AckMessageNeedsIndex(msgId)) {
        msg->Put(index);
    }

    if (!IsAckMessage(msgId) && !Units::IsAllowedToSendMessage(unit, msgId)) {
        return 0;
    }

    unit.State().m_movement->WriteMovementStatusToPacket(msgId, time, msg);

    if (AckMessageHasValue(msgId)) {
        msg->Put(value);
    }

    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_ONTRANSPORT)) {
        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING) {
            unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FALL_UPDATE_PENDING;
        } else {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FALL_UPDATE_PENDING;
        }
    }

    return 1;
}

int32_t Units::SendMovementUpdate(Unit unit, uint32_t time, uint32_t messageId, float value, uint32_t index, uint64_t transport, uint8_t seat) {
    STORM_ASSERT(messageId < NUM_MSG_TYPES);

    CDataStore msg;
    unit.State().m_sentMoves.m_lastSentFacing = unit->GetRawFacing();

    if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) || (unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_ALWAYS_ALLOW_PITCHING)) {
        unit.State().m_sentMoves.m_lastSentPitch = Units::GetPitch(unit);
    }

    if (!Units::BuildMovementUpdate(unit, time, messageId, &msg, value, index)) {
        return 0;
    }

    if (messageId == CMSG_CHANGE_SEATS_ON_CONTROLLED_VEHICLE) {
        SmartGUID transportGuid;
        transportGuid.m_guid = transport;
        msg << transportGuid;
        msg.Put(seat);
    }

    CMovement_C* movement = unit.State().m_movement;

    if (movement->m_flags & MOVEMENTFLAG_TURN_MASK) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_TURN;
    }

    if (movement->m_flags & MOVEMENTFLAG_PITCH_MASK) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_PITCH;
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
    unit.State().m_movement->UpdateHeartbeatTimerA(time);
    return 1;
}

int32_t Units::HandleFloodsafeTurnEvent(Unit unit, uint32_t time, uint32_t msgId) {
    if (msgId != MSG_MOVE_STOP_TURN) {
        unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = msgId;
        unit.State().m_sentMoves.m_floodsafeTurnPitch[0] = time;
        return 0;
    }

    if (!unit.State().m_sentMoves.m_floodsafeTurnPitch[2] || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_TURN)) {
        Units::SendMovementUpdate(unit, time, MSG_MOVE_STOP_TURN, 0.0f, 0, 0, 255);
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_TURN;
        unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = 0;
        return 1;
    }

    if (Units::IsFacingUnchangedSinceSent(unit)) {
        unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = 0;
        return 0;
    }

    Units::SendMovementUpdate(unit, time, MSG_MOVE_SET_FACING, 0.0f, 0, 0, 255);
    unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = 0;
    return 1;
}

int32_t Units::HandleFloodsafePitchEvent(Unit unit, uint32_t time, uint32_t msgId) {
    if (msgId != MSG_MOVE_STOP_PITCH) {
        unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = msgId;
        unit.State().m_sentMoves.m_floodsafeTurnPitch[1] = time;
        return 0;
    }

    if (!unit.State().m_sentMoves.m_floodsafeTurnPitch[3] || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_PITCH)) {
        Units::SendMovementUpdate(unit, time, MSG_MOVE_STOP_PITCH, 0.0f, 0, 0, 255);
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_PITCH;
        unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = 0;
        return 1;
    }

    if (Units::IsFacingUnchangedSinceSent(unit)) {
        unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = 0;
        return 0;
    }

    Units::SendMovementUpdate(unit, time, MSG_MOVE_SET_PITCH, 0.0f, 0, 0, 255);
    unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = 0;
    return 1;
}

void Units::UpdateFloodsafeMoveEvents(Unit unit, uint32_t time) {
    if (unit.State().m_sentMoves.m_floodsafeTurnPitch[2] && time - unit.State().m_sentMoves.m_floodsafeTurnPitch[0] > 100) {
        Units::SendMovementUpdate(unit, time, unit.State().m_sentMoves.m_floodsafeTurnPitch[2], 0.0f, 0, 0, 255);
        unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = 0;
    }

    if (unit.State().m_sentMoves.m_floodsafeTurnPitch[3] && time - unit.State().m_sentMoves.m_floodsafeTurnPitch[1] > 100) {
        Units::SendMovementUpdate(unit, time, unit.State().m_sentMoves.m_floodsafeTurnPitch[3], 0.0f, 0, 0, 255);
        unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = 0;
    }
}

int32_t Units::FlushFloodsafeMoveEvents(Unit unit, uint32_t time) {
    int32_t sent = 0;

    if (unit.State().m_sentMoves.m_floodsafeTurnPitch[2]) {
        if (Units::SendMovementUpdate(unit, time, unit.State().m_sentMoves.m_floodsafeTurnPitch[2], 0.0f, 0, 0, 255)) {
            sent = 1;
        }

        unit.State().m_sentMoves.m_floodsafeTurnPitch[2] = 0;
    }

    if (unit.State().m_sentMoves.m_floodsafeTurnPitch[3]) {
        if (Units::SendMovementUpdate(unit, time, unit.State().m_sentMoves.m_floodsafeTurnPitch[3], 0.0f, 0, 0, 255)) {
            sent = 1;
        }

        unit.State().m_sentMoves.m_floodsafeTurnPitch[3] = 0;
    }

    return sent;
}

BOOL Units::IsBelowHalfBaseSpeed(Unit unit) {
    return unit.State().m_movement->m_walkSpeed + unit.State().m_movement->m_walkSpeed < unit.State().m_movement->GetBaseSpeed(0);
}

void Units::UpdateObjectEffectMovementStates(Unit unit) {
    if (!unit->m_effectManager) {
        return;
    }

    unit->m_effectManager->EnterState((unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK) ? OBJECT_EFFECT_STATE_MOVEMENT_MOVING : OBJECT_EFFECT_STATE_MOVEMENT_NOT_MOVING, 1, 0);

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_ASCENDING) {
        unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_ASCENDING, 1, 0);
    } else if (unit.State().m_movement->m_flags & MOVEMENTFLAG_DESCENDING) {
        unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_DESCENDING, 1, 0);
    }

    unit->m_effectManager->EnterState((unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) ? OBJECT_EFFECT_STATE_MOVEMENT_TURNING : OBJECT_EFFECT_STATE_MOVEMENT_NOT_TURNING, 1, 0);

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) {
        unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING, 1, 0);

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_BACKWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_MASK) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_SIDEWAYS, 1, 0);

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1, 0);
            }

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_RIGHT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT, 1, 0);
            }
        }
    } else if (Units::IsBelowHalfBaseSpeed(unit)) {
        unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING, 1, 0);

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_BACKWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_MASK) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_SIDEWAYS, 1, 0);

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1, 0);
            }

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_RIGHT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT, 1, 0);
            }
        }
    } else if (Units::IsRunning(unit)) {
        unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING, 1, 0);

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_BACKWARD) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD, 1, 0);
        }

        if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_MASK) {
            unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_SIDEWAYS, 1, 0);

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1, 0);
            }

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_RIGHT) {
                unit->m_effectManager->EnterState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT, 1, 0);
            }
        }
    }

    uint32_t flags = unit.State().m_movement->m_flags;

    if (!(flags & MOVEMENTFLAG_MOVE_MASK)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD, 1);
    } else if (flags & MOVEMENTFLAG_FLYING) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) ? OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD : OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1);
    } else if (Units::IsBelowHalfBaseSpeed(unit)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) ? OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD : OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1);
    } else if (Units::IsRunning(unit)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_BACKWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_FORWARD, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_BACKWARD, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_FORWARD) ? OBJECT_EFFECT_STATE_MOVEMENT_WALKING_BACKWARD : OBJECT_EFFECT_STATE_MOVEMENT_WALKING_FORWARD, 1);
    }

    flags = unit.State().m_movement->m_flags;

    if (!(flags & MOVEMENTFLAG_STRAFE_MASK)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_SIDEWAYS, 1);
    } else if (flags & MOVEMENTFLAG_FLYING) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) ? OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT : OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1);
    } else if (Units::IsBelowHalfBaseSpeed(unit)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_WALKING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) ? OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT : OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1);
    } else if (Units::IsRunning(unit)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_RUNNING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_LEFT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_RIGHT, 1);
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_FLYING_SIDEWAYS, 1);
        unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_LEFT) ? OBJECT_EFFECT_STATE_MOVEMENT_WALKING_RIGHT : OBJECT_EFFECT_STATE_MOVEMENT_WALKING_LEFT, 1);
    }

    unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK) ? OBJECT_EFFECT_STATE_MOVEMENT_NOT_MOVING : OBJECT_EFFECT_STATE_MOVEMENT_MOVING, 1);
    unit->m_effectManager->ExitState((unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) ? OBJECT_EFFECT_STATE_MOVEMENT_NOT_TURNING : OBJECT_EFFECT_STATE_MOVEMENT_TURNING, 1);

    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_ASCENDING)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_ASCENDING, 1);
    }

    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_DESCENDING)) {
        unit->m_effectManager->ExitState(OBJECT_EFFECT_STATE_MOVEMENT_DESCENDING, 1);
    }
}

void Units::CancelRangedMode(Unit unit) {
    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED;

    if (!Units::s_trackingType) {
        Units::ClearTrackingTarget(unit, false, true);
    }

    CM2Model* ammoModel = unit.State().m_appearance->m_ammoModel;

    if (ammoModel && ammoModel->m_attachParent) {
        ammoModel->DetachFromParent();
    }

    CM2Model* model = unit.State().m_appearance->m_rangedWeaponModel;

    if (model && model->IsLoaded(0, 0) && model->GetBoneSequenceId(M2_KEY_BONE_NONE) != ANIM_ITEM_BOWRELEASE) {
        unit.State().m_appearance->m_rangedWeaponModel->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_ITEM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }
}

void Units::MoveEventHappened(Unit unit, uint32_t msgId) {
    switch (msgId) {
        case MSG_MOVE_START_FORWARD:
        case MSG_MOVE_START_BACKWARD:
        case MSG_MOVE_START_STRAFE_LEFT:
        case MSG_MOVE_START_STRAFE_RIGHT:
        case MSG_MOVE_START_SWIM:
        case MSG_MOVE_START_SWIM_CHEAT:
        case MSG_MOVE_START_ASCEND:
        case MSG_MOVE_START_DESCEND:
            Units::CancelRangedMode(unit);
            Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
            break;

        case MSG_MOVE_STOP:
        case MSG_MOVE_STOP_STRAFE:
        case MSG_MOVE_START_TURN_LEFT:
        case MSG_MOVE_START_TURN_RIGHT:
        case MSG_MOVE_STOP_TURN:
        case MSG_MOVE_TELEPORT:
        case MSG_MOVE_TELEPORT_ACK:
        case MSG_MOVE_STOP_SWIM:
        case MSG_MOVE_TOGGLE_COLLISION_CHEAT:
        case CMSG_FORCE_MOVE_ROOT_ACK:
        case MSG_MOVE_ROOT:
        case SMSG_MOVE_SPLINE_ROOT:
        case MSG_MOVE_STOP_SWIM_CHEAT:
        case MSG_MOVE_STOP_ASCEND:
        case MSG_MOVE_UPDATE_CAN_FLY:
        case CMSG_MOVE_GRAVITY_DISABLE_ACK:
        case CMSG_MOVE_GRAVITY_ENABLE_ACK:
        case SMSG_MOVE_SPLINE_DISABLE_GRAVITY:
        case SMSG_MOVE_SPLINE_ENABLE_GRAVITY:
            Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
            break;

        case MSG_MOVE_JUMP:
            Units::CancelRangedMode(unit);
            Units::PlayUnitSound(unit, UNITSOUNDTYPE_JUMPSTART, 1);

            if (!Units::GetVehicleRec(unit) || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                Units::PlayBaseAnimation(unit, ANIM_JUMP_START, ANIM_PLAY_FLAGS::PLAY_NONE);
            }

            break;

        case MSG_MOVE_SET_RUN_MODE:
        case MSG_MOVE_SET_WALK_MODE:
        case CMSG_FORCE_RUN_SPEED_CHANGE_ACK:
        case CMSG_FORCE_RUN_BACK_SPEED_CHANGE_ACK:
        case CMSG_FORCE_SWIM_SPEED_CHANGE_ACK:
        case CMSG_FORCE_WALK_SPEED_CHANGE_ACK:
        case CMSG_FORCE_SWIM_BACK_SPEED_CHANGE_ACK:
        case CMSG_FORCE_FLIGHT_SPEED_CHANGE_ACK:
        case CMSG_FORCE_FLIGHT_BACK_SPEED_CHANGE_ACK:
            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVING_MASK) {
                Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
            }

            break;

        case CMSG_MOVE_KNOCK_BACK_ACK:
            if (!Units::GetVehicleRec(unit) || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                Units::PlayBaseAnimation(unit, ANIM_FALL, ANIM_PLAY_FLAGS::PLAY_NONE);
            }

            break;

        case CMSG_MOVE_SET_CAN_FLY_ACK:
            if (!(Units::GetCanFly(unit))) {
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START;
            }

            break;

        case CMSG_MOVE_SET_FLY:
            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) {
                Units::ResetSmoothFacing(unit);

                if (Units::GetCurrentTorsoAnimId(unit) == ANIM_FALL || Units::GetCurrentMountAnimId(unit) == ANIM_FALL) {
                    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
                    break;
                }

                Units::PlayUnitSound(unit, UNITSOUNDTYPE_JUMPSTART, 1);

                if (!Units::GetVehicleRec(unit) || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                    Units::PlayBaseAnimation(unit, ANIM_JUMP_START, ANIM_PLAY_FLAGS::PLAY_NONE);
                }

                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START;
            } else {
                Units::PlayUnitSound(unit, UNITSOUNDTYPE_JUMPEND, 1);

                if (!Units::GetVehicleRec(unit) || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                    Units::PlayBaseAnimation(unit, ANIM_JUMP_LAND_RUN, ANIM_PLAY_FLAGS::PLAY_NONE);
                }

                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START;
            }

            break;
    }
}

int32_t Units::ProcessLocalMoveEvent(Unit unit, uint32_t eventTime, uint32_t msgId, bool send, float value, uint32_t index, uint64_t transport, uint8_t seat) {
    Units::UpdateObjectEffectMovementStates(unit);

    switch (msgId) {
        case MSG_MOVE_STOP:
        case MSG_MOVE_STOP_STRAFE:
        case MSG_MOVE_START_TURN_LEFT:
        case MSG_MOVE_START_TURN_RIGHT:
        case MSG_MOVE_STOP_TURN:
        case MSG_MOVE_SET_RUN_MODE:
        case MSG_MOVE_SET_WALK_MODE:
        case MSG_MOVE_SET_TURN_RATE_CHEAT:
        case MSG_MOVE_SET_TURN_RATE:
        case MSG_MOVE_TOGGLE_COLLISION_CHEAT:
        case MSG_MOVE_SET_FACING:
        case MSG_MOVE_SET_PITCH_RATE_CHEAT:
        case MSG_MOVE_SET_PITCH_RATE:
            break;

        case MSG_MOVE_START_PITCH_UP:
        case MSG_MOVE_START_PITCH_DOWN:
        case MSG_MOVE_STOP_PITCH:
        case MSG_MOVE_SET_PITCH:
            if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && !(unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_ALWAYS_ALLOW_PITCHING)) {
                return 0;
            }

            break;

        default:
            if (!IsAckMessage(msgId) && (Units::GetClientStandState(unit) != UNIT_STANDING)) {
                Units::ChangeStandState(unit, UNIT_STANDING);
            }

            break;
    }

    int32_t sent = 0;

    if (send) {
        STORM_ASSERT(msgId != MSG_NULL_ACTION);
        if (msgId >= MSG_MOVE_START_TURN_LEFT && msgId <= MSG_MOVE_STOP_TURN && (unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_FULL_SPEED_TURNING)) {
            sent = Units::HandleFloodsafeTurnEvent(unit, eventTime, msgId);
        } else if (msgId >= MSG_MOVE_START_PITCH_UP && msgId <= MSG_MOVE_STOP_PITCH && (unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_FULL_SPEED_PITCHING)) {
            sent = Units::HandleFloodsafePitchEvent(unit, eventTime, msgId);
        } else if ((msgId == MSG_MOVE_SET_FACING || msgId == MSG_MOVE_SET_PITCH) && Units::IsFacingUnchangedSinceSent(unit)) {
            sent = 0;
        } else {
            if (Units::SendMovementUpdate(unit, eventTime, msgId, value, index, transport, seat)) {
                sent = 1;
            }

            if (Units::FlushFloodsafeMoveEvents(unit, eventTime)) {
                sent = 1;
            }
        }
    }

    if (unit->m_obj->m_guid == Units::s_activeMover) {
        switch (msgId) {
            case MSG_MOVE_TELEPORT_ACK:
                CGInputControl::GetActive()->UpdateHalted();
                CGInputControl::GetActive()->UpdatePlayer(eventTime, 1);
                unit.State().m_water.m_nextBreathCheckTime = OsGetAsyncTimeMs();

                if (Units::IsAutoTracking(unit)) {
                    Units::ClearTrackingTarget(unit, false, true);
                }

                if (unit->m_obj->m_guid == CGWorldFrame::GetActiveCamera()->m_targetGUID) {
                    CGGameUI::ResetCamera(unit->m_obj->m_guid);
                }

                break;

            case CMSG_FORCE_MOVE_ROOT_ACK:
            case CMSG_FORCE_MOVE_UNROOT_ACK:
                CGInputControl::GetActive()->UpdatePlayer(eventTime, 1);

                if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_ACTIVE_MASK)) {
                    Units::HandlePendingTrackEvents(unit);
                }

                break;

            case MSG_MOVE_STOP:
            case MSG_MOVE_STOP_STRAFE:
                if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_ACTIVE_MASK)) {
                    Units::HandlePendingTrackEvents(unit);
                }

                break;

            case CMSG_MOVE_SET_FLY:
                CGInputControl::GetActive()->UpdatePlayer(eventTime, 1);
                break;
        }
    }

    Units::MoveEventHappened(unit, msgId);
    return sent;
}

void Units::SetAnimType(Unit unit, uint8_t animTier) {
    if ((unit.State().m_animation.m_animTier == ANIM_TIER_GROUND) && (animTier == ANIM_TIER_FLY || animTier == ANIM_TIER_HOVER)) {
        Units::PlayBaseAnimation(unit, ANIM_TO_FLY, ANIM_PLAY_FLAGS::PLAY_NONE);
    } else if ((unit.State().m_animation.m_animTier == ANIM_TIER_FLY || unit.State().m_animation.m_animTier == ANIM_TIER_HOVER) && (animTier == ANIM_TIER_GROUND)) {
        Units::PlayBaseAnimation(unit, ANIM_TO_GROUND, ANIM_PLAY_FLAGS::PLAY_NONE);
    }

    unit.State().m_animation.m_animTier = animTier;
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

void Units::StopNamePlateSpellbar(Unit unit) {
    if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
        namePlate->SetCastBarValues(0.0f, 0.0f, 0.0f, 0, false, false);
    }
}

bool Units::IsCastNotInterruptible(Unit unit) {
    if (!(unit.State().m_clientFlags2 & UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_CAST_NOT_INTERRUPTIBLE)) {
        return false;
    }

    bool isPlayer = (unit->m_obj->m_type & TYPE_PLAYER) != 0;
    uint32_t interruptSpecial = isPlayer ? 0 : CGSpellBook::m_interruptSpecialSchoolMask;
    uint32_t silenceSpecial = isPlayer ? 0 : CGSpellBook::m_silenceSpecialSchoolMask;

    return CGSpellBook::m_interruptSchoolMask || interruptSpecial || CGSpellBook::m_silenceSchoolMask || silenceSpecial;
}

bool Units::CanAutoDismount(Unit unit) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) {
        return false;
    }

    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !g_autoDismountCVar->m_intValue) {
        return false;
    }

    return !(unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) || g_autoDismountFlyingCVar->m_intValue;
}

void Units::UpdateSpellCastBars(Unit unit, uint32_t time) {
    CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit);

    if (!namePlate || unit->m_obj->m_guid != CGGameUI::m_lockedTarget) {
        return;
    }

    int32_t channelSpell = Units::Cast(unit).m_channelSpellId;

    if (channelSpell) {
        uint32_t end = Units::Cast(unit).m_channelEndTime;
        bool notInterruptible = Units::IsCastNotInterruptible(unit);
        namePlate->SetCastBarValues(0.0f, (end - Units::Cast(unit).m_channelStartTime) * 0.001f, (end - time) * 0.001f, channelSpell, true, notInterruptible);
        return;
    }

    int32_t castSpell = Units::Cast(unit).m_castingSpellId;

    if (castSpell) {
        uint32_t start = Units::Cast(unit).m_castStartTime;
        bool notInterruptible = Units::IsCastNotInterruptible(unit);
        namePlate->SetCastBarValues(0.0f, (Units::Cast(unit).m_castEndTime - start) * 0.001f, (time - start) * 0.001f, castSpell, false, notInterruptible);
        return;
    }

    Units::StopNamePlateSpellbar(unit);
}

void Units::OnChannelUpdate(Unit unit, int32_t remaining) {
    // Port: a unit that shows neither cast nor channel has no times to move.
    if (unit.State().m_cast) {
        uint32_t duration = unit.State().m_cast->m_channelEndTime - unit.State().m_cast->m_channelStartTime;
        uint32_t end = remaining + OsGetAsyncTimeMs();
        unit.State().m_cast->m_channelEndTime = end;
        unit.State().m_cast->m_channelStartTime = end - duration;
    }

    Units::ResetUICastingSpell(unit);
}

bool Units::ProcessCastNotInterruptible(Unit unit, const SpellRec* spell) {
    unit.State().m_clientFlags2 &= ~UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_CAST_NOT_INTERRUPTIBLE;

    if (spell->m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_NO_UI_NOT_INTERRUPTIBLE) {
        return false;
    }

    if (ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__) && spell->m_preventionType == SPELL_PREVENTION_TYPE_SILENCE) {
        bool isPlayer = (unit->m_obj->m_type & TYPE_PLAYER) != 0;
        uint32_t interrupt = CGSpellBook::m_interruptSchoolMask;
        uint32_t silence = CGSpellBook::m_silenceSchoolMask;
        uint32_t interruptSpecial = isPlayer ? 0 : CGSpellBook::m_interruptSpecialSchoolMask;
        uint32_t silenceSpecial = !isPlayer ? CGSpellBook::m_silenceSpecialSchoolMask : 0;

        if (!interrupt && !interruptSpecial && !silence && !silenceSpecial) {
            return true;
        }

        uint32_t immunities = unit.State().m_spells.m_castImmunities;
        uint32_t schoolImmunities = unit.State().m_spells.m_castSchoolImmunities;

        if (immunities & (1 << SPELL_MECHANIC_INTERRUPT)) {
            interrupt = 0;
            interruptSpecial = 0;
        } else if (schoolImmunities) {
            interrupt &= ~schoolImmunities;
            interruptSpecial &= ~schoolImmunities;
        }

        if (immunities & (1 << SPELL_MECHANIC_SILENCE)) {
            silence = 0;
            silenceSpecial = 0;
        } else if (schoolImmunities) {
            silence &= ~schoolImmunities;
            silenceSpecial &= ~schoolImmunities;
        }

        if (interrupt || interruptSpecial || silence || silenceSpecial) {
            if (Units::HasAuraEffect(unit, SPELL_AURA_SCHOOL_IMMUNITY) || Units::HasAuraEffect(unit, SPELL_AURA_MECHANIC_IMMUNITY) || Units::HasAuraEffect(unit, SPELL_AURA_EFFECT_IMMUNITY) || Units::HasAuraEffect(unit, SPELL_AURA_STATE_IMMUNITY)) {
                SpellRec auraSpell;

                for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
                    if (!interrupt && !interruptSpecial && !silence && !silenceSpecial) {
                        break;
                    }

                    AuraData* aura = Units::GetAura(unit, i);

                    if (!g_spellDB.GetRecord(aura->m_spellId, &auraSpell)) {
                        continue;
                    }

                    for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
                        switch (auraSpell.m_effectAura[j]) {
                            case SPELL_AURA_EFFECT_IMMUNITY:
                                if (auraSpell.m_effectMiscValue[j] == SPELL_EFFECT_INTERRUPT_CAST) {
                                    interrupt = 0;
                                    interruptSpecial = 0;
                                }

                                break;

                            case SPELL_AURA_STATE_IMMUNITY:
                                if (auraSpell.m_effectMiscValue[j] == SPELL_AURA_MOD_SILENCE) {
                                    silence = 0;
                                    silenceSpecial = 0;
                                }

                                break;

                            case SPELL_AURA_SCHOOL_IMMUNITY: {
                                uint32_t mask = auraSpell.m_effectMiscValue[j];

                                if (mask & interrupt) {
                                    interrupt &= ~mask;
                                }

                                if (mask & interruptSpecial) {
                                    interruptSpecial &= ~mask;
                                }

                                if (mask & silence) {
                                    silence &= ~mask;
                                }

                                if (mask & silenceSpecial) {
                                    silenceSpecial &= ~mask;
                                }

                                break;
                            }

                            case SPELL_AURA_MECHANIC_IMMUNITY:
                                if (auraSpell.m_effectMiscValue[j] == SPELL_MECHANIC_SILENCE) {
                                    silence = 0;
                                    silenceSpecial = 0;
                                } else if (auraSpell.m_effectMiscValue[j] == SPELL_MECHANIC_INTERRUPT) {
                                    interrupt = 0;
                                    interruptSpecial = 0;
                                }

                                break;

                            default:
                                break;
                        }
                    }
                }
            }

            if (interrupt || interruptSpecial || silence || silenceSpecial) {
                return false;
            }
        }
    }

    unit.State().m_clientFlags2 |= UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_CAST_NOT_INTERRUPTIBLE;
    return true;
}

bool Units::IsNotHostileTo(Unit unit, Unit other) {
    return Units::UnitReaction(unit, other) >= UNIT_REACTION_NEUTRAL;
}

bool Units::CanAssist(Unit unit, Unit other, bool ignoreFlags) {
    uint32_t flags = other.Fields().unitFieldFlags;

    if ((flags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) || (!ignoreFlags && (((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (flags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_PC)) || (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (flags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_NPC))))) {
        return false;
    }

    if (Units::UnitReaction(unit, other) < UNIT_REACTION_FRIENDLY && (!unit.State().m_stats || !(unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_TREAT_AS_RAID_UNIT))) {
        return false;
    }

    if (other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) {
        CGPlayer_C* mine = static_cast<CGPlayer_C*>(Units::GetControllingPlayer(unit).Object());
        CGPlayer_C* theirs = static_cast<CGPlayer_C*>(Units::GetControllingPlayer(other).Object());

        if (mine && theirs && theirs->m_player->playerDuelTeam) {
            if (mine->m_player->playerDuelArbiter != theirs->m_player->playerDuelArbiter || mine->m_player->playerDuelTeam != theirs->m_player->playerDuelTeam) {
                return false;
            }
        }

        uint8_t bytes = other.Fields().pvpFlags;

        if ((bytes & UNIT_PVP_FLAG_FFA) && !(unit.Fields().pvpFlags & UNIT_PVP_FLAG_FFA)) {
            return false;
        }

        return !(unit.Fields().pvpFlags & UNIT_PVP_FLAG_SANCTUARY) || (bytes & UNIT_PVP_FLAG_SANCTUARY) || !(bytes & UNIT_PVP_FLAG_PVP);
    }

    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        return true;
    }

    return ignoreFlags || (other.Fields().pvpFlags & UNIT_PVP_FLAG_PVP) || Units::CanAidPlayers(other) || Units::IsTreatAsRaidUnit(other);
}

bool Units::CanAttackNow(Unit unit, Unit other) {
    if (Units::IsDeadOrGhost(unit)) {
        if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
            return false;
        }

        CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

        if (!player || !player->GetPossessedUnit()) {
            return false;
        }
    }

    if (Units::IsMounted(unit) && !(unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_ALLOW_MOUNTED_COMBAT)) && !Units::CanAutoDismount(unit)) {
        return false;
    }

    if (other.Fields().unitFieldHealth <= 0 && !(other.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD)) {
        return false;
    }

    return Units::CanAttack(unit, other);
}

bool Units::CanCooperate(Unit unit, Unit other) {
    if (other == unit) {
        return false;
    }

    if (unit.Fields().unitFieldCharmedby || other.Fields().unitFieldCharmedby) {
        return false;
    }

    FactionTemplateRec* mine = g_factionTemplateDB.GetRecord(unit.Fields().unitFieldFactiontemplate);
    FactionTemplateRec* theirs = g_factionTemplateDB.GetRecord(other.Fields().unitFieldFactiontemplate);

    if (mine && theirs && mine->m_factionGroup != theirs->m_factionGroup) {
        return false;
    }

    return !Units::CanAttack(unit, other);
}

void Units::HandleNPCFeedback(Unit unit) {
    if (unit->m_obj->m_type & TYPE_PLAYER) {
        return;
    }

    if ((unit.State().m_sound && SI2::IsPlaying(&unit.State().m_sound->m_npcInteract)) || Units::IsDeadOrAttachmentDying(unit) || Units::GetClientStandState(unit) == UNIT_SLEEPING) {
        return;
    }

    Unit mover = Unit::Find(Units::s_activeMover);

    if (!mover || !Units::IsNotHostileTo(unit, mover) || !Units::IsNotHostileTo(mover, unit)) {
        return;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player || Units::IsDeadOrGhost(player)) {
        return;
    }

    if (unit->m_obj->m_guid != Units::s_lastNPCSoundGUID) {
        s_lastNPCSoundCount = 0;
    }

    Units::s_lastNPCSoundGUID = unit->m_obj->m_guid;

    int32_t soundKitId;
    int32_t fileIndex;
    int32_t count = Units::GetNewNPCSoundCount(unit, s_lastNPCSoundCount, &soundKitId, &fileIndex);

    if (count == -1) {
        return;
    }

    C3Vector position = unit->GetPosition();
    SE2SoundKitProperties properties;
    properties.ResetToDefaults();
    properties.m_fileIndex = fileIndex;
    UnitSound& sound = Units::MakeSound(unit);
    SI2::PlaySoundKit(soundKitId, &position, &sound.m_npcInteract, &properties, 0, nullptr, 1, 0);

    if (SI2::IsPlaying(&sound.m_npcInteract)) {
        s_lastNPCSoundCount = count;
    }

    Units::ReleaseSoundIfSilent(unit);
}

bool Units::IsOutdoors(Unit unit) {
    return World::QueryOutdoors(unit->m_worldObject) != 0;
}

int32_t Units::GetPredictedHealth(Unit unit) {
    if (g_predictedHealthCVar->m_intValue) {
        return unit.State().m_power.m_predictedHealth;
    }

    return unit.Fields().unitFieldHealth;
}

int32_t Units::GetPredictedPower(Unit unit, POWER_TYPE powerType) {
    if (g_predictedPowerCVar->m_intValue) {
        return unit.State().m_power.m_predictedPower[powerType];
    }

    if (powerType == POWER_TYPE_HEALTH) {
        return unit.Fields().unitFieldHealth;
    }

    return unit.Fields().unitFieldPower[powerType];
}

bool Units::IgnoresAuraState(Unit unit, const SpellRec* spell) {
    Unit other = unit;

    while (other.Fields().unitFieldCreatedby) {
        Unit creator = Unit::Find(other.Fields().unitFieldCreatedby);

        if (!creator) {
            break;
        }

        other = creator;
    }

    return Units::AffectedByAura(other, SPELL_AURA_ABILITY_IGNORE_AURASTATE, spell);
}

bool Units::CheckStealthRules(Unit unit, const SpellRec* spell, int32_t* reason) {
    if (!(spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_ONLY_STEALTHED) || (unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP) || Units::AffectedByAura(unit, SPELL_AURA_MOD_IGNORE_SHAPESHIFT, spell)) {
        return true;
    }

    *reason = 95;
    return false;
}

const char* Units::GetUnitName(Unit unit, const char** realm, int32_t followOverride) {
    if (followOverride && Units::HasAuraEffect(unit, SPELL_AURA_INITIALIZE_IMAGES)) {
        SpellRec spell;

        for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
            AuraData* aura = Units::GetAura(unit, i);

            if (!g_spellDB.GetRecord(aura->m_spellId, &spell)) {
                continue;
            }

            for (uint32_t j = 0; j < sizeof(spell.m_effectAura) / sizeof(spell.m_effectAura[0]); j++) {
                if (spell.m_effectAura[j] == SPELL_AURA_INITIALIZE_IMAGES && ((1 << j) & aura->m_flags)) {
                    Unit creator = Unit::Find(aura->m_creator);

                    if (creator) {
                        return Units::GetUnitName(creator, realm, 0);
                    }

                    return GetObjectNameFromGuid(aura->m_creator);
                }
            }
        }
    }

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        WOWGUID requester = unit->m_obj->m_guid;
        NameCache* name = g_nameDBCache.GetRecord(unit->m_obj->m_guid.m_guid, requester, NameQueryCallback, nullptr, true);

        if (name) {
            if (realm && name->m_realmName[0]) {
                *realm = name->m_realmName;
            }

            return name->m_name;
        }
    } else if (unit.Fields().unitFieldPetnumber) {
        WOWGUID requester = unit->m_obj->m_guid;
        PetNameCache* pet = g_petNameCache.GetRecord(unit.Fields().unitFieldPetnumber, requester, NameQueryCallback, nullptr, true);

        if (pet) {
            if (pet->m_timestamp == unit.Fields().unitFieldPetNameTimestamp) {
                return pet->m_name;
            }

            UnitCombatLogInvalidateName(pet->m_name);
            g_petNameCache.Invalidate(unit.Fields().unitFieldPetnumber);
            requester = unit->m_obj->m_guid;
            g_petNameCache.GetRecord(unit.Fields().unitFieldPetnumber, requester, NameQueryCallback, nullptr, true);
        }
    } else if (unit.State().m_stats) {
        return unit.State().m_stats->m_name[0];
    }

    const char* text = FrameScript_GetText("UNKNOWNOBJECT", -1, GENDER_NOT_APPLICABLE);

    if (!text || !*text) {
        return "Unknown Being";
    }

    return text;
}

char* Units::GetUnitChosenTitle(Unit unit, char* buffer, uint32_t size, BOOL showTitle, int32_t* lines) {
    if (lines) {
        *lines = 1;
    }

    if (!(unit->m_obj->m_type & TYPE_PLAYER) || !showTitle || static_cast<int32_t>(static_cast<CGPlayer_C*>(unit.Object())->m_player->playerChosenTitle) <= 0) {
        SStrCopy(buffer, Units::GetUnitName(unit, nullptr, 1), size);
        return buffer;
    }

    CharTitlesRec* title = g_charTitlesDB.GetRecord(Units::GetRecordForTitle(static_cast<CGPlayer_C*>(unit.Object())->m_player->playerChosenTitle));

    if (!title) {
        return buffer;
    }

    uint32_t sex = Units::IsActivePlayer(unit) ? static_cast<CGPlayer_C*>(unit.Object())->m_player->sex : unit.Fields().sex;
    char format[400];

    if (sex == UNITSEX_FEMALE) {
        strcpy(format, strcmp(title->m_name1, "") ? title->m_name1 : title->m_name);
    } else {
        strcpy(format, strcmp(title->m_name, "") ? title->m_name : title->m_name1);
    }

    SStrPrintf(buffer, size, format, Units::GetUnitName(unit, nullptr, 1));

    uint8_t medal = static_cast<CGPlayer_C*>(unit.Object())->m_player->pvpMedal;

    if (medal) {
        char token[32];
        SStrPrintf(token, sizeof(token), "PVP_MEDAL%d", medal);
        SStrPack(buffer, "\n", size);
        SStrPack(buffer, FrameScript_GetText(token, -1, GENDER_NOT_APPLICABLE), size);

        if (lines) {
            *lines = 2;
        }
    }

    return buffer;
}

void Units::ShowHandItemSpellEffects(Unit unit, BOOL show, BOOL force) {
    SpellRec spell;
    uint32_t flags = unit.State().m_clientFlags;
    BOOL visible = ((flags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE) != 0) & (unit.State().m_appearance->m_sheatheState == WEAPONMODE_SHEATHEDMODE) & (unit.State().m_spells.m_castSpellId == 0) & show;

    if (!force && (visible == static_cast<int32_t>((flags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_SHOWN) != 0) || !(flags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_HAND_ITEM_SPELL_EFFECTS))) {
        return;
    }

    flags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_HAND_ITEM_SPELL_EFFECTS;
    unit.State().m_clientFlags = flags;

    if (visible) {
        for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
            if (!unit.State().m_auras->m_handItemSpellIds[i] || !g_spellDB.GetRecord(unit.State().m_auras->m_handItemSpellIds[i], &spell)) {
                continue;
            }

            SpellVisualRec visualRec;
            const SpellVisualRec* visual = unit->GetAppropriateSpellVisual(&spell, visualRec, 0, 0);

            if (visual && visual->m_stateKit && (visual->m_flags & SPELL_VISUAL_FLAG_HAND_EFFECTS_ACT_LIKE_ITEMS)) {
                SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_stateKit);

                if (kit) {
                    if (!(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_SHOWN)) {
                        PlaySpellVisuaKitData data(&spell, kit, SPELL_VISUAL_KIT_STATE);
                        data.m_playAnim = FALSE;
                        unit->PlaySpellVisualKit(data);
                        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_SHOWN;
                    }

                    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_HAND_ITEM_SPELL_EFFECTS;
                }
            }
        }
    } else {
        unit.State().m_clientFlags = flags & ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_SHOWN;

        for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
            if (!unit.State().m_auras->m_handItemSpellIds[i] || !g_spellDB.GetRecord(unit.State().m_auras->m_handItemSpellIds[i], &spell)) {
                continue;
            }

            SpellVisualRec visualRec;
            const SpellVisualRec* visual = unit->GetAppropriateSpellVisual(&spell, visualRec, 0, 0);

            if (visual && visual->m_stateKit && (visual->m_flags & SPELL_VISUAL_FLAG_HAND_EFFECTS_ACT_LIKE_ITEMS) && g_spellVisualKitDB.GetRecord(visual->m_stateKit)) {
                unit->ClearSpellEffect(unit.State().m_auras->m_handItemSpellIds[i], 1);
                unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_HAND_ITEM_SPELL_EFFECTS;
            }
        }
    }
}

void Units::SetHandItemSpellEffectsVisible(Unit unit, BOOL visible) {
    uint32_t flags = unit.State().m_clientFlags;

    if (visible == static_cast<int32_t>((flags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE) != 0)) {
        return;
    }

    if (visible) {
        unit.State().m_clientFlags = flags | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE;
        Units::ShowHandItemSpellEffects(unit, visible, FALSE);
    } else {
        unit.State().m_clientFlags = flags & ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAND_ITEM_SPELL_EFFECTS_VISIBLE;
        Units::ShowHandItemSpellEffects(unit, visible, FALSE);
    }
}

BOOL Units::HandleMovementPacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        return Units::OnMoveEvent(unit, msgId, time, msg);
    }

    msg->m_read = msg->m_size;
    return FALSE;
}

BOOL Units::HandleSpeedChangePacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        return Units::OnSpeedChangeEvent(unit, msgId, time, msg);
    }

    msg->m_read = msg->m_size;
    return FALSE;
}

BOOL Packet_MoveMode(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        return Units::OnMoveModePacket(unit, time, msgId, msg);
    }

    return TRUE;
}

BOOL Packet_SplineMoveEffect(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        return Units::OnSplineMoveEffectPacket(unit, msgId);
    }

    msg->m_read = msg->m_size;
    return FALSE;
}

BOOL Packet_SplineSpeedChange(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    float value;
    msg->Get(value);
    Unit unit = Unit::Find(guid);

    if (unit) {
        return Units::OnSplineSpeedChange(unit, msgId, value);
    }

    msg->m_read = msg->m_size;
    return FALSE;
}

BOOL Packet_MSG_MOVE_TIME_SKIPPED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (!unit) {
        msg->m_read = msg->m_size;
        return FALSE;
    }

    uint32_t skipped = 0;
    msg->Get(skipped);
    unit.State().m_movement->OnSkipTime(skipped);
    return TRUE;
}

int32_t Units::OnTurnStart(Unit unit, uint32_t eventTime, const CMovementStatus& update, int32_t left) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) {
        return 0;
    }

    return unit.State().m_movement->OnTurnStart(eventTime, update, left);
}

int32_t Units::OnPitchStart(Unit unit, uint32_t eventTime, const CMovementStatus& update, int32_t up) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) {
        return 0;
    }

    return unit.State().m_movement->OnPitchStart(eventTime, update, up);
}

int32_t Units::OnMoveUnRoot(Unit unit, uint32_t time, const CMovementStatus& status) {
    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION;
    int32_t result = unit.State().m_movement->OnMoveUnRoot(time, status);
    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION;
    return result;
}

int32_t Units::OnUnitMoveEvent(Unit unit, uint32_t time, const CMovementStatus& status) {
    if (unit.State().m_vehiclePassenger && (status.moveExtraFlags & MOVEFLAG2_WAIT_FOR_VEHICLE_TRANSITION_ANIM)) {
        Units::VehiclePassengerStartWaitingForVehicleTransitionAnim(unit, status.transportGuid.m_guid, status.transportSeat);
    }

    return unit.State().m_movement->OnTeleport(time, status);
}

int32_t Units::OnKnockBack(Unit unit, uint32_t time, const CMovementStatus& status, CDataStore* msg) {
    C2Vector direction = { 0.0f, 0.0f };
    float speed;
    float verticalSpeed;
    msg->Get(direction.x);
    msg->Get(direction.y);
    msg->Get(speed);
    msg->Get(verticalSpeed);
    return unit.State().m_movement->OnLaunch(time, status, direction, speed, verticalSpeed);
}

int32_t Units::OnMoveEvent(Unit unit, NETMESSAGE msgId, uint32_t eventTime, CDataStore* msg) {
    CMovementStatus update;
    *msg >> update;
    uint32_t now = OsGetAsyncTimeMs();
    int32_t changed;

    switch (msgId) {
        case MSG_MOVE_START_FORWARD:
            changed = unit.State().m_movement->OnMoveStart(now, update, 1);
            break;
        case MSG_MOVE_START_BACKWARD:
            changed = unit.State().m_movement->OnMoveStart(now, update, 0);
            break;
        case MSG_MOVE_STOP:
            changed = unit.State().m_movement->OnMoveStop(now, update);
            break;
        case MSG_MOVE_START_STRAFE_LEFT:
            changed = unit.State().m_movement->OnStrafeStart(now, update, 1);
            break;
        case MSG_MOVE_START_STRAFE_RIGHT:
            changed = unit.State().m_movement->OnStrafeStart(now, update, 0);
            break;
        case MSG_MOVE_STOP_STRAFE:
            changed = unit.State().m_movement->OnStrafeStop(now, update);
            break;
        case MSG_MOVE_JUMP:
            changed = unit.State().m_movement->OnJump(now, update);
            break;
        case MSG_MOVE_START_TURN_LEFT:
            changed = Units::OnTurnStart(unit, now, update, 1);
            break;
        case MSG_MOVE_START_TURN_RIGHT:
            changed = Units::OnTurnStart(unit, now, update, 0);
            break;
        case MSG_MOVE_STOP_TURN:
            changed = unit.State().m_movement->OnTurnStop(now, update);
            break;
        case MSG_MOVE_START_PITCH_UP:
            changed = Units::OnPitchStart(unit, now, update, 1);
            break;
        case MSG_MOVE_START_PITCH_DOWN:
            changed = Units::OnPitchStart(unit, now, update, 0);
            break;
        case MSG_MOVE_STOP_PITCH:
            changed = unit.State().m_movement->OnPitchStop(now, update);
            break;
        case MSG_MOVE_SET_RUN_MODE:
            changed = unit.State().m_movement->OnSetRunMode(now, update, 1);
            break;
        case MSG_MOVE_SET_WALK_MODE:
            changed = unit.State().m_movement->OnSetRunMode(now, update, 0);
            break;
        case MSG_MOVE_TELEPORT:
            changed = Units::OnUnitMoveEvent(unit, now, update);
            break;
        case MSG_MOVE_FALL_LAND:
        case MSG_MOVE_HEARTBEAT:
            changed = unit.State().m_movement->OnHeartBeat(now, update);
            break;
        case MSG_MOVE_START_SWIM:
        case MSG_MOVE_START_SWIM_CHEAT:
            changed = unit.State().m_movement->OnStartSwim(now, update);
            break;
        case MSG_MOVE_STOP_SWIM:
        case MSG_MOVE_STOP_SWIM_CHEAT:
            changed = unit.State().m_movement->OnStopSwim(now, update);
            break;
        case MSG_MOVE_TOGGLE_COLLISION_CHEAT:
            return 1;
        case MSG_MOVE_SET_FACING:
            changed = unit.State().m_movement->OnSetFacing(now, update);
            break;
        case MSG_MOVE_SET_PITCH:
            changed = unit.State().m_movement->OnSetPitch(now, update);
            break;
        case MSG_MOVE_ROOT:
            changed = unit.State().m_movement->OnMoveRoot(now, update);
            break;
        case MSG_MOVE_UNROOT:
            changed = Units::OnMoveUnRoot(unit, now, update);
            break;
        case MSG_MOVE_KNOCK_BACK:
            changed = Units::OnKnockBack(unit, now, update, msg);
            break;
        case MSG_MOVE_HOVER:
            changed = unit.State().m_movement->OnMoveHover(now, update);
            break;
        case MSG_MOVE_FEATHER_FALL:
            changed = unit.State().m_movement->OnSetFeatherFall(now, update);
            break;
        case MSG_MOVE_WATER_WALK:
            changed = unit.State().m_movement->OnSetWaterWalk(now, update);
            break;
        case MSG_MOVE_UPDATE_CAN_TRANSITION_BETWEEN_SWIM_AND_FLY:
            changed = unit.State().m_movement->OnUpdateCanTransitionBetweenSwimAndFly(now, update);
            break;
        case MSG_MOVE_START_ASCEND:
            changed = unit.State().m_movement->OnStartAscendDescend(now, update, 1);
            break;
        case MSG_MOVE_STOP_ASCEND:
            changed = unit.State().m_movement->OnStopAscend(now, update);
            break;
        case MSG_MOVE_START_DESCEND:
            changed = unit.State().m_movement->OnStartAscendDescend(now, update, 0);
            break;
        case MSG_MOVE_UPDATE_CAN_FLY:
            changed = unit.State().m_movement->OnUpdateCanFly(now, update);
            break;
        case MSG_MOVE_GRAVITY_CHNG:
            changed = unit.State().m_movement->OnGravityChange(now, update);
            break;
        default:
            return 0;
    }

    if (changed) {
        Units::MoveEventHappened(unit, msgId);
        Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }

    return 1;
}

int32_t Units::OnSpeedChangeEvent(Unit unit, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CMovementStatus status;
    *msg >> status;
    uint32_t now = OsGetAsyncTimeMs();
    float value;
    msg->Get(value);

    if (unit->m_obj->m_guid == Units::s_activeMover) {
        switch (msgId) {
            case MSG_MOVE_SET_RUN_SPEED:
                unit.State().m_movement->OnRunSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_RUN_BACK_SPEED:
                unit.State().m_movement->OnRunBackSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_WALK_SPEED:
                unit.State().m_movement->OnWalkSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_SWIM_SPEED:
                unit.State().m_movement->OnSwimSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_SWIM_BACK_SPEED:
                unit.State().m_movement->OnSwimBackSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_TURN_RATE:
                unit.State().m_movement->OnTurnRateChange(now, value);
                return 1;
            case MSG_MOVE_SET_FLIGHT_SPEED:
                unit.State().m_movement->OnFlightSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_FLIGHT_BACK_SPEED:
                unit.State().m_movement->OnFlightBackSpeedChange(now, value);
                return 1;
            case MSG_MOVE_SET_PITCH_RATE:
                unit.State().m_movement->OnPitchRateChange(now, value);
                return 1;
            case MSG_MOVE_SET_COLLISION_HGT:
                unit.State().m_movement->OnSetCollisionHeight(now, value);
                return 1;
            default:
                return 0;
        }
    }

    int32_t changed;

    switch (msgId) {
        case MSG_MOVE_SET_RUN_SPEED:
            changed = unit.State().m_movement->OnRunSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_RUN_BACK_SPEED:
            changed = unit.State().m_movement->OnRunBackSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_WALK_SPEED:
            changed = unit.State().m_movement->OnWalkSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_SWIM_SPEED:
            changed = unit.State().m_movement->OnSwimSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_SWIM_BACK_SPEED:
            changed = unit.State().m_movement->OnSwimBackSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_TURN_RATE:
            changed = unit.State().m_movement->OnTurnRateChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_FLIGHT_SPEED:
            changed = unit.State().m_movement->OnFlightSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_FLIGHT_BACK_SPEED:
            changed = unit.State().m_movement->OnFlightBackSpeedChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_PITCH_RATE:
            changed = unit.State().m_movement->OnPitchRateChangeOther(now, status, value);
            break;
        case MSG_MOVE_SET_COLLISION_HGT:
            changed = unit.State().m_movement->OnSetCollisionHeightOther(now, status, value);
            break;
        default:
            return 0;
    }

    if (changed) {
        Units::MoveEventHappened(unit, msgId);
        Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }

    return 1;
}

int32_t Units::OnMoveModePacket(Unit unit, uint32_t time, NETMESSAGE msgId, CDataStore* msg) {
    uint32_t now = OsGetAsyncTimeMs();
    uint32_t ackCounter = 0;
    msg->Get(ackCounter);
    float value;

    switch (msgId) {
        case MSG_MOVE_TELEPORT_ACK:
            Units::OnTeleportAck(unit, now, ackCounter, msg);
            return 1;
        case SMSG_MOVE_SET_WATER_WALK:
            unit.State().m_movement->OnWaterWalkLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_SET_LAND_WALK:
            unit.State().m_movement->OnWaterWalkLocal(now, ackCounter, 0);
            return 1;
        case SMSG_FORCE_RUN_SPEED_CHANGE: {
            uint8_t forced;
            msg->Get(forced);
            msg->Get(value);

            if (forced) {
                s_forcedRunSpeed = value;
            }

            unit.State().m_movement->OnRunSpeedChangeLocal(now, ackCounter, value);
            return 1;
        }
        case SMSG_FORCE_RUN_BACK_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnRunBackSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_SWIM_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnSwimSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_MOVE_ROOT:
            unit.State().m_movement->OnRootLocal(now, ackCounter, 1);
            return 1;
        case SMSG_FORCE_MOVE_UNROOT:
            unit.State().m_movement->OnRootLocal(now, ackCounter, 0);
            return 1;
        case SMSG_MOVE_KNOCK_BACK:
            Units::OnKnockBackLocal(unit, now, ackCounter, msg);
            return 1;
        case SMSG_MOVE_SET_FEATHER_FALL:
            unit.State().m_movement->OnFeatherFallLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_SET_NORMAL_FALL:
            unit.State().m_movement->OnFeatherFallLocal(now, ackCounter, 0);
            return 1;
        case SMSG_MOVE_SET_HOVERING:
            unit.State().m_movement->OnHoverLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_UNSET_HOVERING:
            unit.State().m_movement->OnHoverLocal(now, ackCounter, 0);
            return 1;
        case SMSG_FORCE_WALK_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnWalkSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_SWIM_BACK_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnSwimBackSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_TURN_RATE_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnTurnRateChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_MOVE_ENABLE_TRANSITION_BETWEEN_SWIM_AND_FLY:
            unit.State().m_movement->OnCanTransitionBetweenSwimAndFlyLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_DISABLE_TRANSITION_BETWEEN_SWIM_AND_FLY:
            unit.State().m_movement->OnCanTransitionBetweenSwimAndFlyLocal(now, ackCounter, 0);
            return 1;
        case SMSG_MOVE_SET_CAN_FLY:
            unit.State().m_movement->OnCanFlyLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_UNSET_CAN_FLY:
            unit.State().m_movement->OnCanFlyLocal(now, ackCounter, 0);
            return 1;
        case SMSG_FORCE_FLIGHT_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnFlightSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_FLIGHT_BACK_SPEED_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnFlightBackSpeedChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_FORCE_PITCH_RATE_CHANGE:
            msg->Get(value);
            unit.State().m_movement->OnPitchRateChangeLocal(now, ackCounter, value);
            return 1;
        case SMSG_MOVE_DISABLE_GRAVITY:
            unit.State().m_movement->OnDisableGravityLocal(now, ackCounter, 1);
            return 1;
        case SMSG_MOVE_ENABLE_GRAVITY:
            unit.State().m_movement->OnDisableGravityLocal(now, ackCounter, 0);
            return 1;
        case SMSG_MOVE_SET_COLLISION_HGT:
            msg->Get(value);
            unit.State().m_movement->OnSetCollisionHeightLocal(now, ackCounter, value);
            return 1;
        default:
            return 1;
    }
}

int32_t Units::OnSplineMoveEffectPacket(Unit unit, NETMESSAGE msgId) {
    CMovement_C* movement = unit.State().m_movement;
    movement->FlushMoveQueue(0, 0);

    switch (msgId) {
        case SMSG_MOVE_SPLINE_ROOT:
            movement->OnSplineRoot();
            break;
        case SMSG_MOVE_SPLINE_UNROOT:
            movement->OnSplineUnRoot();
            break;
        case SMSG_MOVE_SPLINE_SET_FEATHER_FALL:
            movement->OnFeatherFall(1);
            break;
        case SMSG_MOVE_SPLINE_SET_NORMAL_FALL:
            movement->OnFeatherFall(0);
            break;
        case SMSG_MOVE_SPLINE_SET_HOVER:
            movement->OnSplineToggleHover(1);
            break;
        case SMSG_MOVE_SPLINE_UNSET_HOVER:
            movement->OnSplineToggleHover(0);
            break;
        case SMSG_MOVE_SPLINE_SET_WATER_WALK:
            movement->OnWaterWalk(1);
            break;
        case SMSG_MOVE_SPLINE_SET_LAND_WALK:
            movement->OnWaterWalk(0);
            break;
        case SMSG_MOVE_SPLINE_START_SWIM:
            movement->OnSplineStartSwim();
            break;
        case SMSG_MOVE_SPLINE_STOP_SWIM:
            movement->OnSplineStopSwim();
            break;
        case SMSG_MOVE_SPLINE_SET_RUN_MODE:
            movement->OnSetRunMode(1);
            break;
        case SMSG_MOVE_SPLINE_SET_WALK_MODE:
            movement->OnSetRunMode(0);
            break;
        case SMSG_MOVE_SPLINE_SET_FLYING:
            movement->SplineToggleEnableFlying(1);
            break;
        case SMSG_MOVE_SPLINE_UNSET_FLYING:
            movement->SplineToggleEnableFlying(0);
            break;
        case SMSG_MOVE_SPLINE_DISABLE_GRAVITY:
            movement->OnSplineEnableGravity(0);
            break;
        case SMSG_MOVE_SPLINE_ENABLE_GRAVITY:
            movement->OnSplineEnableGravity(1);
            break;
        default:
            return 0;
    }

    Units::MoveEventHappened(unit, msgId);
    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    return 1;
}

int32_t Units::OnSplineSpeedChange(Unit unit, NETMESSAGE msgId, float value) {
    switch (msgId) {
        case SMSG_MOVE_SPLINE_SET_RUN_SPEED:
            unit.State().m_movement->OnRunSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_RUN_BACK_SPEED:
            unit.State().m_movement->OnRunBackSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_SWIM_SPEED:
            unit.State().m_movement->OnSwimSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_WALK_BACK_SPEED:
            unit.State().m_movement->OnWalkSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_SWIM_BACK_SPEED:
            unit.State().m_movement->OnSwimBackSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_TURN_RATE:
            unit.State().m_movement->OnTurnRateChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_FLIGHT_SPEED:
            unit.State().m_movement->OnFlightSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_FLIGHT_BACK_SPEED:
            unit.State().m_movement->OnFlightBackSpeedChange(value);
            break;
        case SMSG_MOVE_SPLINE_SET_PITCH_RATE:
            unit.State().m_movement->OnPitchRateChange(value);
            break;
        default:
            return 0;
    }

    Units::MoveEventHappened(unit, msgId);
    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    return 1;
}

C3Vector* ReadPackedVector3(CDataStore* msg, const C3Vector& base, C3Vector* out) {
    uint32_t packed;
    msg->Get(packed);
    int32_t z = static_cast<int32_t>(packed) >> 22;
    float y = static_cast<float>(static_cast<int32_t>((packed >> 11) << 21) >> 21) * 0.25f;
    out->x = base.x - static_cast<float>(static_cast<int32_t>(packed << 21) >> 21) * 0.25f;
    out->y = base.y - y;
    out->z = base.z - 0.25f * static_cast<float>(z);
    return out;
}

C3Vector* ComputeTransportRelativeMovement(const C3Vector& position, C3Vector* points, uint32_t& count, WOWGUID transport) {
    C3Vector pos = position;

    if (transport.m_guid) {
        C44Matrix matrix;
        MovementGetTransportMtxX(transport, &matrix, WOWGUID{ 0 }, __FILE__, __LINE__);
        pos *= matrix.AffineInverse();
    }

    if (count == 1) {
        if ((points[0].x - pos.x) * (points[0].x - pos.x) + (points[0].y - pos.y) * (points[0].y - pos.y) + (points[0].z - pos.z) * (points[0].z - pos.z) >= 0.00077160494f) {
            points[-1] = pos;
            count++;
            return points - 1;
        }

        count = 0;
        return nullptr;
    }

    int32_t segments = count - 1;
    int32_t i = 0;
    int32_t behind = 0;
    int32_t ahead = 0;

    for (; i < segments; i++) {
        C3Vector dir = points[i + 1] - points[i];
        float d = -(dir.z * pos.z + dir.y * pos.y + dir.x * pos.x);
        float start = dir.z * points[i].z + dir.y * points[i].y + dir.x * points[i].x + d;
        float end = dir.z * points[i + 1].z + dir.y * points[i + 1].y + dir.x * points[i + 1].x + d;

        if (start >= 0.0f && end >= 0.0f) {
            ahead++;
        } else if (start <= 0.0f && end <= 0.0f) {
            behind++;
        } else {
            break;
        }
    }

    if (ahead == segments) {
        if ((points[0].x - pos.x) * (points[0].x - pos.x) + (points[0].y - pos.y) * (points[0].y - pos.y) >= 1.0f) {
            points[-1] = pos;
            count++;
            return points - 1;
        }

        return points;
    }

    if (behind == segments) {
        C3Vector& last = points[count - 1];

        if ((last.x - pos.x) * (last.x - pos.x) + (last.z - pos.z) * (last.z - pos.z) + (last.y - pos.y) * (last.y - pos.y) >= 0.00077160494f) {
            points[0] = pos;
            points[1] = points[count - 1];
            count = 2;
            return points;
        }

        count = 0;
        return nullptr;
    }

    if (segments <= 0) {
        return points;
    }

    for (i = 0; i < static_cast<int32_t>(count - 1); i++) {
        C3Vector dir = points[i + 1] - points[i];
        float scale = 1.0f / CMath::sqrt_(dir.z * dir.z + dir.y * dir.y + dir.x * dir.x);
        dir.x *= scale;
        dir.y *= scale;
        dir.z *= scale;
        float d = -(pos.z * dir.z + dir.y * pos.y + dir.x * pos.x);
        float start = dir.z * points[i].z + dir.y * points[i].y + dir.x * points[i].x + d;
        float end = dir.x * points[i + 1].x + (dir.y * points[i + 1].y + dir.z * points[i + 1].z) + d;

        if (start > 0.0f || end < 0.0f) {
            if (start >= 0.0f && end >= 0.0f) {
                count -= i;
                C3Vector* result = &points[i];

                if ((result->y - pos.y) * (result->y - pos.y) + (result->x - pos.x) * (result->x - pos.x) < 1.0f) {
                    return result;
                }

                result[-1] = pos;
                count++;
                return result - 1;
            }

            continue;
        }

        float t = start / (start - end);
        C3Vector projected = { (points[i + 1].x - points[i].x) * t + points[i].x, (points[i + 1].y - points[i].y) * t + points[i].y, (points[i + 1].z - points[i].z) * t + points[i].z };

        if ((points[i + 1].y - projected.y) * (points[i + 1].y - projected.y) + (points[i + 1].z - projected.z) * (points[i + 1].z - projected.z) + (points[i + 1].x - projected.x) * (points[i + 1].x - projected.x) >= 0.00077160494f) {
            points[i] = projected;
        } else if ((points[i + 1].x - pos.x) * (points[i + 1].x - pos.x) + (points[i + 1].y - pos.y) * (points[i + 1].y - pos.y) + (points[i + 1].z - pos.z) * (points[i + 1].z - pos.z) >= 0.00077160494f) {
            points[i] = pos;
            count -= i;
            return &points[i];
        } else if (++i == segments) {
            count = 0;
            return nullptr;
        }

        count -= i;
        return &points[i];
    }

    return points;
}

void Units::FaceTarget(Unit unit, const WOWGUID& target, int32_t flush) {
    CGObject_C* object = ClntObjMgrObjectPtr(target, TYPE_OBJECT, __FILE__, __LINE__);

    if (object) {
        C3Vector targetPosition = object->GetPosition();
        C3Vector position = unit->GetPosition();
        unit.State().m_movement->SetFacingAndFlush(CalculateFacingTo(&position, &targetPosition), flush);
    }
}

BOOL Units::HandleMonsterMovePacket(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (!unit) {
        msg->m_read = msg->m_size;
        return FALSE;
    }

    SmartGUID transport;
    uint8_t seat;

    if (msgId == SMSG_MONSTER_MOVE_TRANSPORT) {
        *msg >> transport;
        msg->Get(seat);
    } else {
        transport.m_guid = 0;
        seat = 0xFF;
    }

    uint8_t exitVoluntary = 0;
    msg->Get(exitVoluntary);
    Units::SetVehicleExitVoluntary(unit, exitVoluntary);

    if (!Units::DeferVehicleTransitionSpline(unit, msg, transport.m_guid, seat)) {
        Units::OnMonsterMove(unit, msg, msgId, transport.m_guid, seat, 1);
    }

    return TRUE;
}

// Monster move facing/stop selector read after the start position (inferred from its handlers).
enum MONSTER_MOVE_TYPE : uint8_t {
    MONSTER_MOVE_NORMAL = 0,
    MONSTER_MOVE_STOP = 1, // No path; snaps when already within s_cvPathingDistTolerance.
    MONSTER_MOVE_FACE_POINT = 2,
    MONSTER_MOVE_FACE_TARGET = 3,
    MONSTER_MOVE_FACE_ANGLE = 4,
};

// Assertion builds: 12213 checks every float OnMonsterMove reads or builds with CMath::checkfloats against
// +-9.9999996e24 (0xE9045951 / 0x69045951), named "OnMonsterMove_<value>"; 3.0.2 and 4.1 have the same checks.
// The 3.3.5a Windows release compiles them out.
#if defined(WOWDECOMP_ASSERTIONS)
#define MONSTER_MOVE_CHECK_FLOATS(values, count, name) CMath::checkfloats(reinterpret_cast<const float*>(values), count, name, -9.9999996e24f, 9.9999996e24f)
#else
#define MONSTER_MOVE_CHECK_FLOATS(values, count, name) ((void)0)
#endif

void Units::OnMonsterMove(Unit unit, CDataStore* msg, NETMESSAGE msgId, uint64_t transport, uint8_t seat, int32_t flush) {
    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION;

    if (flush) {
        unit.State().m_movement->FlushMoveQueue(0, 0);
    }

    unit.State().m_movement->ForceSetTransport(WOWGUID{ transport }, seat, 1);
    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION;

    if (unit.State().m_movement->GetTransportGUID().m_guid != transport) {
        STORM_ASSERT(!Units::IsActiveMover(unit));
        return;
    }

    unit.State().m_movement->SetAnimTierInTrans(0);
    C3Vector start = { 0.0f, 0.0f, 0.0f };
    msg->Get(start.x);
    msg->Get(start.y);
    msg->Get(start.z);
    MONSTER_MOVE_CHECK_FLOATS(&start, 3, "OnMonsterMove_serverLoc");
    uint32_t splineId;
    msg->Get(splineId);
    uint8_t faceType;
    msg->Get(faceType);
    C3Vector facePoint = { 0.0f, 0.0f, 0.0f };
    WOWGUID faceTarget = WOWGUID{ 0 };
    float faceAngle = 0.0f;

    switch (faceType) {
        case MONSTER_MOVE_STOP: {
            C3Vector position = unit->GetRawPosition();
            MONSTER_MOVE_CHECK_FLOATS(&position, 3, "OnMonsterMove_rawpos");
            float squaredDist = (start.x - position.x) * (start.x - position.x) + (start.y - position.y) * (start.y - position.y) + (start.z - position.z) * (start.z - position.z);
            MONSTER_MOVE_CHECK_FLOATS(&squaredDist, 1, "OnMonsterMove_squaredDist");

            if (Units::s_cvPathingDistTolerance->m_floatValue * Units::s_cvPathingDistTolerance->m_floatValue > squaredDist) {
                unit.State().m_movement->OnSplineSnap(splineId, start, 0, 1);
                Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
                return;
            }

            break;
        }
        case MONSTER_MOVE_FACE_POINT:
            *msg >> facePoint;
            MONSTER_MOVE_CHECK_FLOATS(&facePoint, 3, "OnMonsterMove_final_facingSpot");
            break;
        case MONSTER_MOVE_FACE_TARGET:
            msg->Get(faceTarget.m_guid);
            break;
        case MONSTER_MOVE_FACE_ANGLE:
            msg->Get(faceAngle);
            MONSTER_MOVE_CHECK_FLOATS(&faceAngle, 1, "OnMonsterMove_final_facingAngle");
            break;
    }

    float verticalAcceleration = 0.0f;
    uint32_t parabolicStart = 0;
    uint32_t animStart = 0;
    uint8_t animType = 0;
    uint32_t duration;
    uint32_t splineFlags;
    uint32_t numPoints;

    if (faceType == MONSTER_MOVE_STOP) {
        duration = 0;
        splineFlags = SPLINEFLAG_CAN_SWIM;
        numPoints = 1;
    } else {
        msg->Get(splineFlags);

        if (splineFlags & SPLINEFLAG_ANIMATION) {
            msg->Get(animType);
            msg->Get(animStart);
        }

        msg->Get(duration);

        if (splineFlags & SPLINEFLAG_PARABOLIC) {
            msg->Get(verticalAcceleration);
            msg->Get(parabolicStart);
        }

        msg->Get(numPoints);
    }

    STORM_ASSERT(numPoints > 0);

    // Every point but the first takes at least four bytes of the packet.
    if (!numPoints || numPoints > msg->clampCount(numPoints, 4) + 1) {
        return;
    }

    std::vector<C3Vector> pointStorage(numPoints + 4);
    C3Vector* points = pointStorage.data();
    C3Vector direction = { 0.0f, 0.0f, 0.0f };
    C3Vector end = { 0.0f, 0.0f, 0.0f };
    float facing = unit->GetRawFacing();
    direction.x = cosf(facing);
    direction.y = sinf(facing);
    uint32_t pointCount;

    if (faceType == MONSTER_MOVE_STOP) {
        C3Vector position = unit->GetRawPosition();
        points[0] = position - direction;
        MONSTER_MOVE_CHECK_FLOATS(&position, 3, "OnMonsterMove_position1");
        MONSTER_MOVE_CHECK_FLOATS(&points[0], 3, "OnMonsterMove_behind1");
        points[1] = position;
        points[2] = start;
        points[3] = start;
        end = start;
        pointCount = 4;
    } else if (!(splineFlags & (SPLINEFLAG_FLYING | SPLINEFLAG_CATMULLROM))) {
        *msg >> end;
        MONSTER_MOVE_CHECK_FLOATS(&end, 3, "OnMonsterMove_endPoint1");
        C3Vector* path = &points[2];
        path[0] = start;
        uint32_t count = 1;

        if (numPoints <= 1) {
            if ((end.x - start.x) * (end.x - start.x) + (end.y - start.y) * (end.y - start.y) + (end.z - start.z) * (end.z - start.z) > 0.00077160494f) {
                path[1] = end;
                count = 2;
            }
        } else {
            C3Vector middle = { (start.x + end.x) * 0.5f, (end.y + start.y) * 0.5f, 0.5f * (end.z + start.z) };

            for (uint32_t i = 0; i < numPoints - 1; i++) {
                C3Vector offset;
                ReadPackedVector3(msg, middle, &offset);
                path[count] = offset;
                MONSTER_MOVE_CHECK_FLOATS(&path[count], 3, "OnMonsterMove_pathPoints_compressed");
                count++;
            }

            path[count] = end;
            count++;
        }

        C3Vector position = unit->GetPosition();
        C3Vector* trimmed = ComputeTransportRelativeMovement(position, path, count, WOWGUID{ transport });
        C3Vector* spline = trimmed - 1;

        if (!spline || !count) {
            pointCount = 0;
        } else {
            spline[count + 1] = spline[count];
            MONSTER_MOVE_CHECK_FLOATS(&spline[count + 1], 3, "OnMonsterMove_pathPoints_n");
            pointCount = count + 2;
            points = spline;
#if defined(WOWDECOMP_ASSERTIONS)
            C3Vector behindDir = spline[2] - spline[1];
            MONSTER_MOVE_CHECK_FLOATS(&behindDir, 3, "OnMonsterMove_behindDir");
#endif
            spline[0] = spline[1] - (spline[2] - spline[1]);
            MONSTER_MOVE_CHECK_FLOATS(&spline[0], 3, "OnMonsterMove_pathPoints0");
        }
    } else {
        C3Vector position = unit->GetRawPosition();
        points[0] = position - direction;
        MONSTER_MOVE_CHECK_FLOATS(&position, 3, "OnMonsterMove_position2");
        MONSTER_MOVE_CHECK_FLOATS(&points[0], 3, "OnMonsterMove_behind2");
        points[1] = position;
        uint32_t count = 2;
        C3Vector point = { 0.0f, 0.0f, 0.0f };
        msg->Get(point.x);
        msg->Get(point.y);
        msg->Get(point.z);
        MONSTER_MOVE_CHECK_FLOATS(&point, 3, "OnMonsterMove_point1");

        if ((point.x - position.x) * (point.x - position.x) + (point.y - position.y) * (point.y - position.y) + (point.z - position.z) * (point.z - position.z) >= 0.00077160494f) {
            points[2] = point;
            count = 3;
        }

        for (uint32_t i = 1; i < numPoints; i++) {
            msg->Get(point.x);
            msg->Get(point.y);
            msg->Get(point.z);
            MONSTER_MOVE_CHECK_FLOATS(&point, 3, "OnMonsterMove_point2");
            points[count] = point;
            count++;
        }

        if (splineFlags & SPLINEFLAG_CYCLIC) {
            points[count] = points[2];
            count++;
            points[count] = points[3];
            end = points[2];
        } else {
            points[count] = point;
            end = point;
        }

        pointCount = count + 1;
    }

    // A message that ended before its points gave zeros for them: that is no path to follow.
    if (msg->failed()) {
        return;
    }

    bool started = false;

    if (pointCount > 3) {
        float length = 0.0f;

        for (uint32_t i = pointCount - 3; i > 0; i--) {
            MONSTER_MOVE_CHECK_FLOATS(&points[i + 1], 3, "msgPoints[i]");
            MONSTER_MOVE_CHECK_FLOATS(&points[i], 3, "msgPoints[i-1]");
            length += CMath::sqrt_((points[i + 1].x - points[i].x) * (points[i + 1].x - points[i].x) + (points[i + 1].y - points[i].y) * (points[i + 1].y - points[i].y) + (points[i + 1].z - points[i].z) * (points[i + 1].z - points[i].z));
        }

        if (length > 0.16666667f) {
            float speed = unit.State().m_movement->m_runSpeed * 4.0f;

            if (speed <= 28.0f) {
                speed = 28.0f;
            }

            if (splineFlags & (SPLINEFLAG_FLYING | SPLINEFLAG_CATMULLROM)) {
                speed = 50.0f;
            }

            if (duration) {
                float required = length / (static_cast<float>(duration) * 0.001f);

                if (required < speed) {
                    speed = required;
                }
            }

            if (speed > 0.00000095367432f) {
                float time = length / speed * 1000.0f;
                duration = CMath::fint_(time) > 1 ? CMath::fint_(time) : 1;

                if (unit.State().m_movement->OnSpline(points, pointCount, duration, splineFlags, splineId)) {
                    switch (faceType) {
                        case MONSTER_MOVE_FACE_POINT:
                            unit.State().m_movement->SetSplineFacePoint(facePoint);
                            break;
                        case MONSTER_MOVE_FACE_TARGET:
                            unit.State().m_movement->SetSplineFaceTarget(faceTarget);
                            break;
                        case MONSTER_MOVE_FACE_ANGLE:
                            unit.State().m_movement->SetSplineFaceAngle(faceAngle);
                            break;
                    }

                    if (splineFlags & SPLINEFLAG_PARABOLIC) {
                        unit.State().m_movement->SetSplineParabolic(verticalAcceleration, parabolicStart);
                    } else if (splineFlags & SPLINEFLAG_ANIMATION) {
                        if ((unit.State().m_animation.m_animTier == ANIM_TIER_FLY && (animType == 0 || animType == 2)) || (unit.State().m_animation.m_animTier == ANIM_TIER_HOVER && animType == 0)) {
                            M2SequenceInfo info;
                            info.Clear();
                            unit->GetObjectModel()->GetSequenceInfo(ANIM_FLY_TO_GROUND, 0, info);

                            if (duration > info.m_duration + animStart) {
                                animStart = duration - info.m_duration;
                            }
                        }

                        unit.State().m_movement->SetSplineAnimation(animType, animStart);
                    }

                    if (unit->m_obj->m_guid == Units::s_activeMover) {
                        CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
                    }

                    started = true;
                }
            }
        }
    }

    if (!started) {
        switch (faceType) {
            case MONSTER_MOVE_FACE_POINT: {
                C3Vector target = unit.State().m_movement->CPassenger::GetPosition(facePoint);
                C3Vector position = unit->GetPosition();
                unit.State().m_movement->SetFacingAndFlush(CalculateFacingTo(&position, &target), flush);
                break;
            }
            case MONSTER_MOVE_FACE_TARGET:
                Units::FaceTarget(unit, faceTarget, flush);
                break;
            case MONSTER_MOVE_FACE_ANGLE:
                unit.State().m_movement->SetFacingAndFlush(unit.State().m_movement->GetFacing(faceAngle), flush);
                break;
        }

        unit.State().m_movement->OnSplineSnap(splineId, end, splineFlags, flush);
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        unit.State().m_vehicle->UpdateWorldMatrix();
    }

    Units::ChangeStandState(unit, UNIT_STANDING);

    Units::CancelRangedMode(unit);

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
}

int32_t Units::SendMovementUpdate(Unit unit, uint32_t messageId) {
    return Units::SendMovementUpdate(unit, CMovement_C::GetCurrUpdateTime(), messageId, 0.0f, 0, 0, 0xFF);
}

void Units::SetActiveMover(uint64_t guid) {
    if (Units::s_activeMover.m_guid == guid) {
        return;
    }

    uint32_t now = OsGetAsyncTimeMs();
    Unit oldMover = Unit::Find(Units::s_activeMover);

    if (oldMover) {
        if (oldMover->m_obj->m_guid == Units::s_activeMover && Units::s_trackingType != TRACKTYPE_NONE) {
            Units::ClearTrackingTarget(oldMover, false, true);
        }

        oldMover.State().m_movement->m_flags &= ~MOVEMENTFLAG_STATUS_APPLIED;

        if (Units::s_activeMover != ClntObjMgrGetActivePlayer()) {
            oldMover.State().m_movement->m_flags &= ~MOVEMENTFLAG_ONTRANSPORT;
        }

        if (!oldMover.State().m_movement->m_spline || (oldMover.State().m_movement->m_spline->flags & SPLINEFLAG_NO_SPLINE)) {
            oldMover.State().m_movement->OnUnsetActiveMover();

            if (Units::IsActivePlayer(oldMover)) {
                Units::SendMovementUpdate(oldMover, CMSG_MOVE_NOT_ACTIVE_MOVER);
            }
        }
    }

    Units::s_activeMover = WOWGUID{ guid };

    if (guid) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SET_ACTIVE_MOVER));
        msg.Put(guid);
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    Unit mover = Unit::Find(Units::s_activeMover);

    if (mover) {
        if (Units::s_activeMover != ClntObjMgrGetActivePlayer()) {
            Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

            if (player.State().m_movement->m_flags & MOVEMENTFLAG_ONTRANSPORT) {
                mover.State().m_movement->m_flags |= MOVEMENTFLAG_ONTRANSPORT;
            }
        }

        mover.State().m_movement->OnSetActiveMover();
        CGInputControl::GetActive()->UpdatePlayer(now, 1);
    }

    CVehiclePassenger_C::OnSetActiveMover(mover);
}

void Units::OnMovementInitiated(Unit unit, bool clearTracking, bool keepLoot) {
    if (clearTracking && unit->m_obj->m_guid == Units::s_activeMover && Units::s_trackingType != TRACKTYPE_NONE && !(Units::s_trackingFlags & TRACKING_FLAG_SELF_MOVE)) {
        Units::ClearTrackingTarget(unit, false, true);
    }

    if (!keepLoot && unit->m_obj->m_guid == Units::s_activeMover) {
        Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

        if (player && Units::IsLooting(player)) {
            CGGameUI::CloseLoot(true, true, false);
        }
    }
}

void Units::OnKnockBackLocal(Unit unit, uint32_t time, uint32_t ackCounter, CDataStore* msg) {
    Units::OnMovementInitiated(unit, true, false);
    C2Vector direction = { 0.0f, 0.0f };
    float speed;
    float verticalSpeed;
    msg->Get(direction.x);
    msg->Get(direction.y);
    msg->Get(speed);
    msg->Get(verticalSpeed);

    if (unit->m_obj->m_guid != Units::s_activeMover) {
        Units::SetActiveMover(unit->m_obj->m_guid.m_guid);
    }

    unit.State().m_movement->OnLaunchLocal(time, ackCounter, direction, speed, verticalSpeed);
}

void Units::OnTeleportAck(Unit unit, uint32_t time, uint32_t ackCounter, CDataStore* msg) {
    CMovementStatus status;
    *msg >> status;

    if (ClntObjMgrGetPlayerType()) {
        CDataStore response;
        response.Put(static_cast<uint32_t>(MSG_MOVE_TELEPORT_ACK));
        response.Put(unit->m_obj->m_guid.m_guid);
        response.Put(ackCounter);
        response.Put(time);
        response.Finalize();
        ClientServices::Send2(&response);
        return;
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera) {
        camera->CameraTeleported(status.facing);
    }

    if (unit->m_obj->m_guid != Units::s_activeMover) {
        Units::SetActiveMover(unit->m_obj->m_guid.m_guid);
    }

    Units::OnMovementInitiated(unit, true, false);
    unit.State().m_movement->OnTeleportLocal(time, ackCounter, status);
}

void TargetAttacker(const WOWGUID& attacker) {
    if (!CGGameUI::m_lockedTarget.m_guid) {
        CGGameUI::Target(attacker);
    }
}

ATTACKROUNDINFO& ATTACKROUNDINFO::operator=(const ATTACKROUNDINFO& other) {
    memcpy(this, &other, sizeof(ATTACKROUNDINFO));
    return *this;
}

void Units::PlayAttackerRound(Unit unit, const ATTACKROUNDINFO& info) {
    if (unit.Fields().unitFieldHealth <= 0 || (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_SKIP_ATTACKER_ROUND)) {
        return;
    }

    bool skipAnimation = info.meleeSpellId != 0;
    uint32_t anim = ANIM_ATTACK_UNARMED;

    if (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_OFFHAND) {
        const CGUnitVirtualItem* offhand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

        if (offhand && offhand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            anim = (offhand->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_DAGGER) + ANIM_ATTACK_OFF;
        } else {
            anim = ANIM_ATTACK_UNARMED_OFF;
        }
    } else {
        const CGUnitVirtualItem* mainhand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);

        if (mainhand && mainhand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            uint32_t oneHanded = 18 - (Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false) != nullptr);

            switch (mainhand->m_subclassID) {
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MISCELLANEOUS:
                    anim = ANIM_ATTACK_1H;
                    break;
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE2:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE2:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD2:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC2:
                    anim = oneHanded;
                    break;
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_POLEARM:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_STAFF:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SPEAR:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FISHING_POLE:
                    anim = ANIM_ATTACK_2HL;
                    break;
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_DAGGER:
                    anim = ANIM_ATTACK_1H_PIERCE;
                    break;
            }
        }
    }

    if (!skipAnimation) {
        Units::PlayBaseAnimation(unit, anim, ANIM_PLAY_FLAGS::PLAY_NONE);
    }

    if (info.victimState) {
        Units::PlayUnitSound(unit, (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL) ? UNITSOUNDTYPE_EXERTIONCRITICAL : UNITSOUNDTYPE_EXERTION, 0);
    }
}

BOOL Packet_AuraUpdate(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (!unit) {
        msg->m_read = msg->m_size;
        return FALSE;
    }

    Units::OnAuraUpdate(unit, msg, msgId == SMSG_AURA_UPDATE_ALL);
    return TRUE;
}

SkillLineAbilityRec* Units::LookupAbility(Unit unit, int32_t spellId) {
    if (!unit.State().m_stats) {
        return SpellTableLookupAbility(unit.Fields().raceID, unit.Fields().classId, spellId);
    }

    SkillLineAbilityRec* ability = nullptr;
    CreatureFamilyRec* family = g_creatureFamilyDB.GetRecord(unit.State().m_stats->m_family);

    if (family) {
        for (uint32_t i = 0; i < NUM_CREATURE_FAMILY_SKILL_LINES; i++) {
            ability = SpellTableLookupPetAbility(family->m_skillLine[i], spellId);

            if (ability) {
                break;
            }
        }
    }

    return ability;
}

void Units::SpellInterrupted(Unit unit, uint8_t castCount, int32_t spellId) {
    if (!unit.State().m_spells.m_castSpellId || spellId != unit.State().m_spells.m_castSpellId || castCount != unit.State().m_spells.m_castCount) {
        return;
    }

    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING;

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        Units::CancelRangedMode(unit);
    }

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    Units::ReleaseMissiles(unit);

    if (unit->m_obj->m_guid == Units::s_activeMover && Units::IsActiveMoverTracking(unit, s_spellInterruptTrackingMask)) {
        Units::ClearTrackingTarget(unit, false, true);
    }
}

// Port: what a unit shows of its cast and of its channel is in a box that exists only while it shows one of them. All
// that reads the times or the object of a cast asks for the spell first, so a unit without box answers as one whose
// spells are both 0. The entity of the unit owns the box when there is one.
const UnitCast Units::s_noCast;
const UnitMount Units::s_noMount;

// Port: what a unit keeps of its mount is in a box that exists only while it is not plainly on foot. Each of the
// functions that takes something of a mount away ends by ReleaseMountIfOnFoot. The entity of the unit owns the box
// when there is one; a unit without entity frees it itself.
UnitMount& Units::MakeMount(Unit unit) {
    if (!unit.State().m_mount) {
        unit.State().m_mount = new UnitMount();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_MOUNT, unit.State().m_mount);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return *unit.State().m_mount;
}

void Units::ReleaseMountIfOnFoot(Unit unit) {
    if (!unit.State().m_mount || !unit.State().m_mount->OnFoot()) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_MOUNT);
    } else {
        delete unit.State().m_mount;
    }

    unit.State().m_mount = nullptr;
}

void Units::SetMountDisplayId(Unit unit, int32_t displayId) {
    if (displayId) {
        Units::MakeMount(unit).m_displayId = displayId;
    } else if (unit.State().m_mount) {
        unit.State().m_mount->m_displayId = 0;
        Units::ReleaseMountIfOnFoot(unit);
    }
}

void Units::SetMountAnimBehaviorId(Unit unit, int32_t animId) {
    if (animId != ANIM_MOUNT) {
        Units::MakeMount(unit).m_animBehaviorId = animId;
    } else if (unit.State().m_mount) {
        unit.State().m_mount->m_animBehaviorId = ANIM_MOUNT;
        Units::ReleaseMountIfOnFoot(unit);
    }
}

void Units::SetMountTransitionSpellId(Unit unit, uint32_t spellId) {
    if (spellId) {
        Units::MakeMount(unit).m_transitionSpellId = spellId;
    } else if (unit.State().m_mount) {
        unit.State().m_mount->m_transitionSpellId = 0;
        Units::ReleaseMountIfOnFoot(unit);
    }
}
const UnitEffects Units::s_noEffects;

UnitEffects& Units::MakeEffects(Unit unit) {
    if (!unit.State().m_effects) {
        unit.State().m_effects = new UnitEffects();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_EFFECTS, unit.State().m_effects);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return *unit.State().m_effects;
}

void Units::ReleaseEffectsIfNone(Unit unit) {
    if (!unit.State().m_effects || !unit.State().m_effects->HoldsNone()) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_EFFECTS);
    } else {
        delete unit.State().m_effects;
    }

    unit.State().m_effects = nullptr;
}

UnitCast& Units::MakeCast(Unit unit) {
    if (!unit.State().m_cast) {
        unit.State().m_cast = new UnitCast();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_CAST, unit.State().m_cast);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return *unit.State().m_cast;
}

void Units::ReleaseCastIfIdle(Unit unit) {
    if (!unit.State().m_cast || unit.State().m_cast->m_castingSpellId || unit.State().m_cast->m_channelSpellId) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_CAST);
    } else {
        delete unit.State().m_cast;
    }

    unit.State().m_cast = nullptr;
}

void Units::ResetUICastingSpell(Unit unit) {
    if (unit.State().m_cast) {
        unit.State().m_cast->m_castingSpellId = 0;
        unit.State().m_cast->m_castStartTime = 0;
        unit.State().m_cast->m_castEndTime = 0;
    }

    Units::UpdateSpellCastBars(unit, FrameTime::s_curTimeMs);
    Units::ReleaseCastIfIdle(unit);
}

void AuraData::Unpack(Unit unit, uint32_t time, CDataStore* msg) {
    msg->Get(reinterpret_cast<uint32_t&>(this->m_spellId));

    if (!this->m_spellId) {
        return;
    }

    msg->Get(this->m_flags);
    msg->Get(this->m_level);
    msg->Get(this->m_stackCount);
    SmartGUID creator;

    if (this->m_flags & AURA_FLAG_SELF_CAST) {
        creator.m_guid = unit->m_obj->m_guid.m_guid;
    } else {
        *msg >> creator;
    }

    this->m_creator = creator;

    if (!(this->m_flags & AURA_FLAG_HAS_DURATION)) {
        this->m_duration = 0;
        this->m_endTime = 0;
        return;
    }

    msg->Get(reinterpret_cast<uint32_t&>(this->m_duration));
    uint32_t remaining;
    msg->Get(remaining);
    this->m_endTime = remaining + time;

    if (!this->m_endTime) {
        this->m_endTime = 1;
    }
}

// Port: the box of the slots is made with the first slot, and stays to the end of the unit: the number of slots never
// goes down, and an emptied slot keeps what it held but its spell. The entity of the unit owns the box when there is
// one; a unit without entity frees it itself.
void Units::MakeAuras(Unit unit) {
    unit.State().m_auras = new UnitAuras();

    if (unit->m_entity) {
        bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_AURAS, unit.State().m_auras);
        STORM_ASSERT(attached);
        static_cast<void>(attached);
    }
}

void Units::AddAuraSlot(Unit unit, uint8_t slot) {
    uint32_t count = Units::GetAuraCount(unit);

    if (count > slot) {
        return;
    }

    if (!unit.State().m_auras) {
        Units::MakeAuras(unit);
    }

    unit.State().m_auras->m_data.SetCount(slot + 1);

    // A new slot holds no spell, and nothing of what its memory held before.
    for (uint32_t i = count; i <= slot; i++) {
        unit.State().m_auras->m_data[i] = AuraData{};
    }

    for (uint32_t j = 0; j < sizeof(unit.State().m_auras->m_sorted) / sizeof(unit.State().m_auras->m_sorted[0]); j++) {
        unit.State().m_auras->m_sorted[j].SetCount(slot + 1);

        for (uint32_t i = count; i <= slot; i++) {
            unit.State().m_auras->m_sorted[j][i].m_auraIndex = 256;
            unit.State().m_auras->m_sorted[j][i].m_spellId = 0;
        }
    }

    unit.State().m_auras->m_handItemSpellIds.SetCount(slot + 1);

    for (uint32_t i = count; i <= slot; i++) {
        unit.State().m_auras->m_handItemSpellIds[i] = 0;
    }
}

void Units::OnAuraUpdate(Unit unit, CDataStore* msg, bool updateAll) {
    uint32_t time = OsGetAsyncTimeMs();
    uint32_t oldCount = Units::GetAuraCount(unit);
    AuraData* oldAuras = static_cast<AuraData*>(alloca(sizeof(AuraData) * oldCount));
    uint8_t updated[256];

    if (oldCount) {
        memcpy(oldAuras, &unit.State().m_auras->m_data[0], sizeof(AuraData) * oldCount);
    }

    if (updateAll) {
        if (oldCount) {
            memset(&unit.State().m_auras->m_data[0], 0, sizeof(AuraData) * oldCount);
        }

        memset(updated, 1, sizeof(updated));
    } else {
        memset(updated, 0, sizeof(updated));
    }

    while (msg->remaining()) {
        uint8_t slot;
        msg->Get(slot);
        updated[slot] = 1;
        Units::AddAuraSlot(unit, slot);
        unit.State().m_auras->m_data[slot].Unpack(unit, time, msg);
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SORTED_AURAS_VALID;
    Units::UpdateAuraEffectMask(unit);
    bool changed = false;

    for (uint32_t i = 0; i < oldCount; i++) {
        if (!updated[i]) {
            continue;
        }

        int32_t oldSpellId = oldAuras[i].m_spellId;
        uint32_t oldActive = oldAuras[i].m_flags & AURA_FLAG_EFFECT_MASK;
        int32_t spellId = unit.State().m_auras->m_data[i].m_spellId;
        bool wasActive = oldSpellId && oldActive;
        bool stillActive = oldSpellId == spellId && (unit.State().m_auras->m_data[i].m_flags & AURA_FLAG_EFFECT_MASK);

        if ((wasActive && !stillActive) || !spellId) {
            if (updateAll) {
                SpellRec spell;

                if (g_spellDB.GetRecord(oldSpellId, &spell)) {
                    Units::RemoveAuraEffect(unit, i, &spell);
                }
            } else {
                Units::OnAuraRemoved(unit, i, oldAuras[i].m_flags >> AURA_HARMFUL_FLAG_SHIFT, &oldAuras[i], oldSpellId);
                changed = true;
            }
        }
    }

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        if (!updated[i]) {
            continue;
        }

        bool hadOld = i < oldCount;
        int32_t oldSpellId = hadOld ? oldAuras[i].m_spellId : 0;
        uint32_t oldActive = hadOld ? oldAuras[i].m_flags & AURA_FLAG_EFFECT_MASK : 0;
        AuraData& aura = unit.State().m_auras->m_data[i];
        int32_t spellId = aura.m_spellId;
        bool same = oldSpellId == spellId && oldActive;

        if (!spellId || !(aura.m_flags & AURA_FLAG_EFFECT_MASK)) {
            continue;
        }

        if (updateAll) {
            SpellRec spell;

            if (g_spellDB.GetRecord(spellId, &spell)) {
                Units::AddAuraEffect(unit, i, &spell);
            }

            if (Units::IsActivePlayer(unit)) {
                CGActionBar::OnAuraChanged(spellId);

                if (CGSpellBook::IsTrackingSpell(spellId)) {
                    CGMinimapFrame::SetTrackingSpell(spellId);
                }
            }
        } else if (!same) {
            Units::OnAuraAdded(unit, i, aura.m_flags >> AURA_HARMFUL_FLAG_SHIFT, &aura, spellId);
            changed = true;
        } else if (hadOld) {
            if (oldAuras[i].m_stackCount != aura.m_stackCount) {
                UnitCombatLogAuraDose(unit, &aura, spellId, oldAuras[i].m_stackCount, aura.m_stackCount, aura.m_flags >> AURA_HARMFUL_FLAG_SHIFT);
            } else if (oldAuras[i].m_endTime != aura.m_endTime) {
                UnitCombatLogAuraRefreshed(unit, &aura, aura.m_spellId, aura.m_flags >> AURA_HARMFUL_FLAG_SHIFT);
            }
        }
    }

    WOWGUID guid = unit->m_obj->m_guid;
    int32_t arenaIndex;
    int32_t arenaOpponent = CGBattlefieldInfo::GetArenaOpponentIndex(guid, &arenaIndex);

    if ((changed && (guid == ClntObjMgrGetActivePlayer() || unit.Fields().unitFieldCharmedby == ClntObjMgrGetActivePlayer() || *Units::GetOwnerGUID(unit) == ClntObjMgrGetActivePlayer() || unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget)) || arenaOpponent) {
        CGSpellBook::UpdateUsable();

        if (unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget || arenaOpponent) {
            SpellRec spell;

            if ((Units::Cast(unit).m_castingSpellId && g_spellDB.GetRecord(Units::Cast(unit).m_castingSpellId, &spell)) || (Units::Cast(unit).m_channelSpellId && g_spellDB.GetRecord(Units::Cast(unit).m_channelSpellId, &spell))) {
                if (spell.m_preventionType == SPELL_PREVENTION_TYPE_SILENCE) {
                    bool notInterruptible = Units::IsCastNotInterruptible(unit);

                    if (notInterruptible != Units::ProcessCastNotInterruptible(unit, &spell)) {
                        Units::UpdateSpellCastBars(unit, FrameTime::s_curTimeMs);
                        Script_SendUnitSignal(unit->m_obj->m_guid, Units::IsCastNotInterruptible(unit) ? SCRIPT_EVENT_UNIT_SPELLCAST_NOT_INTERRUPTIBLE : SCRIPT_EVENT_UNIT_SPELLCAST_INTERRUPTIBLE);
                    }
                }
            }
        }
    }

    Script_SendUniqueSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_AURA);
}

void Units::SetSheatheState(Unit unit, WEAPONMODE weaponMode, BOOL instant, BOOL noSend) {
    if (Units::IsPlayingWeaponAnim(unit)) {
        weaponMode = Units::ResolveSheathState(weaponMode, Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false), Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false));
    }

    if (weaponMode == WEAPONMODE::WEAPONMODE_RANGEDMODE && (unit->m_obj->m_type & TYPE_PLAYER)) {
        ChrClassesRec* classRec = g_chrClassesDB.GetRecord(unit.Fields().classId);

        if (!classRec || (classRec->m_flags & ChrClassesRec::CLASS_FLAGS::HAS_RELIC_SLOT)) {
            return;
        }
    }

    if (weaponMode == unit.State().m_appearance->m_sheatheState) {
        return;
    }

    if (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_DO_NOT_SHEATHE) && !noSend) {
        return;
    }

    if (!unit->m_worldModel) {
        return;
    }

    if (instant) {
        Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, TRUE, TRUE, FALSE);
        Units::UnsetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, TRUE, TRUE, FALSE);
    }

    WEAPONMODE oldState = unit.State().m_appearance->m_sheatheState;
    unit.State().m_appearance->m_sheatheState = weaponMode;
    unit.State().m_appearance->m_previousSheatheState = oldState;

    if (Units::IsActivePlayer(unit) && !noSend) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SET_SHEATHED));
        msg.Put(static_cast<uint32_t>(unit.State().m_appearance->m_sheatheState));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    if (weaponMode) {
        Units::ShowHandItemSpellEffects(unit, FALSE, FALSE);
    }

    if (instant) {
        Units::SetSheatheStateInstant(unit);
    } else {
        Units::SetSheatheStateAnimate(unit);
    }
}

void Units::ModifyPredictedPower(Unit unit, POWER_TYPE powerType, int32_t delta) {
    if (delta < 0 && (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISABLE_PREDICTED_STATS)) {
        return;
    }

    if (powerType != unit.Fields().displayPower) {
        return;
    }

    int32_t value = delta + unit.State().m_power.m_predictedPower[powerType];

    if (value < 0) {
        Units::SetPredictedPower(unit, powerType, 0);
        return;
    }

    int32_t maximum = powerType == POWER_TYPE_HEALTH ? unit.Fields().unitFieldMaxhealth : unit.Fields().unitFieldMaxpower[powerType];

    if (value > maximum) {
        if (powerType == POWER_TYPE_HEALTH) {
            Units::SetPredictedPower(unit, POWER_TYPE_HEALTH, unit.Fields().unitFieldMaxhealth);
            return;
        }

        value = unit.Fields().unitFieldMaxpower[powerType];
    }

    Units::SetPredictedPower(unit, powerType, value);
}

void Units::InitActiveMover(const WOWGUID& guid) {
    Units::s_activeMover = guid;

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SET_ACTIVE_MOVER));
    msg.Put(Units::s_activeMover.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);

    uint32_t time = OsGetAsyncTimeMs();
    CGInputControl::GetActive()->UpdatePlayer(time, 1);
    Unit unit = Unit::Find(Units::s_activeMover);
    STORM_ASSERT(unit);

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVING_MASK) {
        unit.State().m_movement->UpdateHeartbeatTimerA(time);
    }

    WOWGUID transportGuid = WOWGUID{ unit->GetTransportGUID() };

    if (transportGuid) {
        if (GameObject transport = GameObject::Find(transportGuid)) {
            MovementSetTransportUpdateTime(GameObjects::GetTransportUpdateTime(transport));
        }
    }

    CVehiclePassenger_C::OnSetActiveMover(unit);
}

void Units::SetLocalClientControl(Unit unit, bool control) {
    if (control) {
        unit.State().m_clientFlags |= (UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOCAL_CLIENT_CONTROLLED | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_TURN | UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_FORCE_STOP_PITCH);
    } else {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOCAL_CLIENT_CONTROLLED;

        if (unit.Fields().unitFieldCharmedby) {
            unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_CONTROLLED_BY_VIEWER;
        }

        unit.State().m_movement->ResetFallOnControlLoss();
    }

    if (Units::IsActivePlayer(unit)) {
        CGGameUI::OnClientControlChanged((Units::IsLocalClientControlled(unit)) != 0);

        if (Units::IsLocalClientControlled(unit)) {
            Units::VehiclePassengerUpdateWorldCameraStateInstantly(unit);
        }
    }
}

static CharacterPreferences PreferencesOf(const CGPlayer_C& player) {
    CharacterPreferences preferences;
    preferences.m_raceID = player.Fields().raceID;
    preferences.m_sexID = player.Fields().sex;
    preferences.m_classId = player.Fields().classId;
    preferences.m_skinID = player.m_player->skinID;
    preferences.m_faceId = player.m_player->faceID;
    preferences.m_hairStyleId = player.m_player->hairStyleID;
    preferences.m_hairColorId = player.m_player->hairColorID;
    preferences.m_facialHairId = player.m_player->facialHairStyleID;
    return preferences;
}

const CreatureModelRow* Units::ModelOfLook(Unit unit, const CreatureDisplayRow& display) {
    const CreatureModelRow* model = CreatureLooks::ModelOf(display);

    // A player that looks like a creature has the model of that creature.
    if (!(unit->m_obj->m_type & TYPE_PLAYER) || !model || !(model->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL) || display.extendedDisplayInfoId) {
        return model;
    }

    return CharacterChoices::BodyOf(unit->m_obj->m_guid.m_guid, PreferencesOf(*static_cast<const CGPlayer_C*>(unit.Object())), model);
}

/// Another body: the model is read, and the character is dressed at once, for it not to be missing in between.
static void RemakeUnit(CCharacterComponent& component) {
    Unit unit = Unit::From(static_cast<CGObject_C*>(component.m_data.subject.owner));
    unit->UpdateDisplayInfo(1);

    if (unit->m_worldModel && unit->m_worldModel->EnsureInitialized() && Units::InitializeComponent(unit) && unit.State().m_appearance->m_characterComponent) {
        unit.State().m_appearance->m_characterComponent->RenderPrep(1);
    }
}

/// The frames of the interface have copies of the model as it was. A server that changes the hair of a player has them told
/// at once, before the new look is there.
static void ShowUnitInFrames(CCharacterComponent& component) {
    UpdateModelForUI(Unit::From(static_cast<CGObject_C*>(component.m_data.subject.owner))->m_obj->m_guid, UI_MODEL_UPDATE_ALL);
}

/// A player in the world follows its choices.
static CharacterSubject SubjectOf(Unit player) {
    return { CharacterSubject::Kind::Itself, player->m_obj->m_guid.m_guid, &player, &RemakeUnit, &ShowUnitInFrames };
}

int32_t Units::InitializeExtendedDisplay(Unit unit, CGPlayer_C* player, BOOL hasDisplayInfo) {
    ComponentData data;

    if (hasDisplayInfo) {
        data.preferences.m_raceID = unit.State().m_appearance->m_displayInfoExtra->raceId;
        data.preferences.m_sexID = unit.State().m_appearance->m_displayInfoExtra->sexId;
    } else {
        data.preferences.m_raceID = unit.Fields().raceID;
        data.preferences.m_sexID = unit.Fields().sex;
    }

    data.preferences.m_classId = unit.Fields().classId;

    if (player) {
        data.preferences.m_skinID = player->m_player->skinID;
        data.preferences.m_faceId = player->m_player->faceID;
        data.preferences.m_hairStyleId = player->m_player->hairStyleID;
        data.preferences.m_hairColorId = player->m_player->hairColorID;
        data.preferences.m_facialHairId = player->m_player->facialHairStyleID;
    } else {
        const bool dressed = data.SetCreature(*unit.State().m_appearance->m_displayInfoExtra);

        if (CGPlayer_C::IsXRayVisionActive() && Units::UsesNpcBakedTexture(unit)) {
            data.flags &= ~ComponentData::DATA_FLAGS::NPC_SKIN;
        } else if (!dressed) {
            return 0;
        }
    }

    if (player && !hasDisplayInfo) {
        data.subject = SubjectOf(unit);
    }

    data.model2 = unit->m_worldModel;
    data.body = unit.State().m_appearance->m_modelData;
    data.flags ^= (data.flags ^ (static_cast<uint32_t>(Units::IsActivePlayer(unit)) << ComponentData::DATA_BITS::HIGH_RESOLUTION_BIT_INDEX)) & ComponentData::DATA_FLAGS::HIGH_RESOLUTION;
    STORM_ASSERT(data.model2);
    data.model2->m_refCount++;

    if (player) {
        CCharacterComponent::ValidateComponentData(&data, COMPONENT_CONTEXT_1);
    } else {
        CCharacterComponent::ValidateComponentData(&data, COMPONENT_CONTEXT_2);
    }

    // Made only here: a way out above leaves the unit without a component, not with one that has no model.
    unit.State().m_appearance->m_characterComponent = CCharacterComponent::AllocComponent();
    unit.State().m_appearance->m_characterComponent->Init(&data, nullptr);
    return 1;
}

void Units::ApplyComponentItemsFromEffects(Unit unit) {
    for (CEffect* effect = unit->m_effectList; effect;) {
        CEffect* next = effect->m_next;

        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_ITEM_VISUAL) {
            effect->ApplyItemVisual();
        }

        effect = next;
    }
}

// The units that loaded a model of the newer file of which it is not known yet whether it can be drawn on this map.
// Each is asked between two frames, where a unit may change its model, and no more than four times a second.
static std::vector<WOWGUID> s_looksToSettle;

static int32_t SettleLooks(const void* data, void* param) {
    static uint32_t s_asked = 0;
    const uint32_t now = OsGetAsyncTimeMs();

    if (s_looksToSettle.empty() || now - s_asked < 250) {
        return 1;
    }

    s_asked = now;
    std::vector<WOWGUID> units;
    units.swap(s_looksToSettle);

    for (const WOWGUID guid : units) {
        Unit unit = Unit::Find(guid);

        if (unit && !Units::SettleLook(unit)) {
            s_looksToSettle.push_back(guid);
        }
    }

    return 1;
}

static void SettleLookLater(WOWGUID guid) {
    static bool registered = false;

    if (!registered) {
        registered = true;
        EventRegisterEx(EVENT_ID_POLL, &SettleLooks, nullptr, EVENT_PRIORITY_NORMAL);
    }

    // A unit that comes back in range may still wait from before it left.
    if (std::find(s_looksToSettle.begin(), s_looksToSettle.end(), guid) == s_looksToSettle.end()) {
        s_looksToSettle.push_back(guid);
    }
}

int32_t Units::GetLookId(Unit unit) {
    if (!unit.State().m_appearance->m_displayId || unit.Fields().unitFieldNativedisplayid != unit.Fields().unitFieldDisplayid) {
        return unit.Fields().unitFieldDisplayid;
    }

    return unit.State().m_appearance->m_displayId;
}

bool Units::SettleLook(Unit unit) {
    const CreatureDisplayRow* display = unit.State().m_appearance->m_displayInfo;
    const CreatureModelRow* model = unit.State().m_appearance->m_modelData;

    if (!display || !model || !unit->m_worldModel) {
        return true;
    }

    if (CreatureLooks::Watch(*model, *unit->m_worldModel) == CreatureLooks::Watched::AskAgain) {
        return false;
    }

    // The model the unit loaded is no longer the one of its look: it takes its look again.
    const CreatureLook look = CreatureLooks::Find(Units::GetLookId(unit));

    if (look && Units::ModelOfLook(unit, *look.display) != model) {
        unit->UpdateDisplayInfo(1);
    }

    return true;
}

int32_t Units::InitializeComponent(Unit unit) {
    if (!unit->m_worldModel || !unit->m_worldModel->IsLoaded(0, 0)) {
        // A file that is damaged is never read: between two frames, the unit takes another model of its look.
        if (unit->m_worldModel && unit->m_worldModel->m_shared->GetLoadState() == ModelLoadState::Refused) {
            SettleLookLater(unit->m_obj->m_guid);
        }

        return 0;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING;

    if (unit.State().m_appearance->m_characterComponent) {
        CCharacterComponent::FreeComponent(unit.State().m_appearance->m_characterComponent);
        unit.State().m_appearance->m_characterComponent = nullptr;
    }

    if (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_MIRROR_IMAGE) {
        if (!(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MIRROR_IMAGE_DATA_PENDING)) {
            Units::RequestMirrorImageData(unit);
        }

        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING;
        return 0;
    }

    if (Units::HasBakedNpcTexture(unit)) {
        Units::InitializeExtendedDisplay(unit, static_cast<CGPlayer_C*>(unit.Object()), 1);
    } else if (unit.State().m_appearance->m_displayInfoExtra) {
        int32_t result = Units::InitializeExtendedDisplay(unit, nullptr, 1);

        if (!result) {
            return result;
        }
    } else if ((unit->m_obj->m_type & TYPE_PLAYER) && (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL)) {
        Units::InitializeExtendedDisplay(unit, static_cast<CGPlayer_C*>(unit.Object()), 0);
    } else if (const CharacterModelRow* character = CharacterLooks::OfBody(unit.State().m_appearance->m_modelData)) {
        // A creature that is a character of a newer model with nothing said of it: such a model shows nothing without
        // the choices, and takes the first ones.
        ComponentData data;
        data.preferences.m_raceID = CharacterLooks::RaceOf(*character);
        data.preferences.m_sexID = character->sexId;
        data.model2 = unit->m_worldModel;
        data.body = unit.State().m_appearance->m_modelData;
        data.model2->m_refCount++;
        unit.State().m_appearance->m_characterComponent = CCharacterComponent::AllocComponent();
        unit.State().m_appearance->m_characterComponent->Init(&data, nullptr);
    }

    if (!(unit->m_obj->m_type & TYPE_PLAYER) || !static_cast<CGPlayer_C*>(unit.Object())->RefreshVisibleItems()) {
        if ((!CGPlayer_C::IsXRayVisionActive() || !Units::UsesNpcBakedTexture(unit)) && unit.State().m_appearance->m_characterComponent && unit.State().m_appearance->m_displayInfoExtra) {
            for (uint32_t i = 0; i < CreatureExtraRow::ITEMS; i++) {
                int32_t displayId = unit.State().m_appearance->m_displayInfoExtra->items[i];

                if (displayId) {
                    unit.State().m_appearance->m_characterComponent->AddItem(static_cast<ITEM_SLOT>(i), displayId, 0);
                }
            }
        }

        Units::AddHandItem(unit, 0);
        Units::AddHandItem(unit, 1);
        Units::AddHandItem(unit, 2);
    }

    Units::ApplyComponentItemsFromEffects(unit);

    // A model of the newer file: whether it can be drawn here is seen once it is loaded, between two frames.
    if (unit.State().m_appearance->m_modelData && CreatureLooks::IsNewer(*unit.State().m_appearance->m_modelData)) {
        SettleLookLater(unit->m_obj->m_guid);
    }

    CGGameUI::UnitModelUpdate(unit->m_obj->m_guid, UI_MODEL_UPDATE_ALL);
    return 1;
}


void Units::BowModelLoaded(CM2Model* model, void* arg) {
    if (model->HasEvent(M2_EVENT_ID::WeaponTop_WTT) && model->HasEvent(M2_EVENT_ID::WeaponBottom_WTB)) {
        model->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_20;
        model->m_drawCallback = &CDrawBowString::UnitDrawBowStringCB;
        model->m_drawArg = arg;
        return;
    }

    model->EnsureInitialized();

    const ModelData& data = model->m_shared->Model();
    SysMsgPrintf(SYSMSG_WARNING, "Bow model '%s' equipped without proper events.  Bowstring won't draw.", data.names.data() + data.name);
}

BOOL Units::ShowRangedWeapon(Unit unit, bool sheathed, bool* rightHand) {
    if (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::NO_ATTACHED_WEAPONS) {
        return FALSE;
    }

    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

    if (!item) {
        return FALSE;
    }

    Units::CancelRangedMode(unit);
    bool isRightHand = item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN;

    if (rightHand) {
        *rightHand = isRightHand;
    }

    if (unit.State().m_appearance->m_rangedWeaponModel) {
        unit.State().m_appearance->m_rangedWeaponModel->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_20;
        unit.State().m_appearance->m_rangedWeaponModel->m_drawCallback = nullptr;
        unit.State().m_appearance->m_rangedWeaponModel->m_drawArg = nullptr;
        unit.State().m_appearance->m_rangedWeaponModel->Release();
    }

    if (!sheathed) {
        unit->m_worldModel->DetachAllChildrenById(ATTACH_HANDR);
        unit->m_worldModel->DetachAllChildrenById(ATTACH_HANDL);
        unit->m_worldModel->DetachAllChildrenById(ATTACH_SHIELD);
    }

    ItemDisplayInfoRec displayRec;
    const ItemDisplayInfoRec* displayRecPtr = nullptr;

    if (Units::GetVirtualItemDisplayRec(unit, VIRTUAL_MONSTER_SLOT_RANGED, displayRec)) {
        displayRecPtr = &displayRec;
    }

    MODEL_ATTACHMENT_ID link = CCharacterComponent::AddHandItem(unit->m_worldModel, displayRecPtr, INVSLOT_RANGED, static_cast<SHEATHE_TYPE>(item->m_sheatheType), sheathed, false, isRightHand, 0);

    if (unit.State().m_appearance->m_characterComponent) {
        unit.State().m_appearance->m_characterComponent->SetItemSlotUsingAttachSlot(ITEMSLOT_NONE, link);
    }

    CM2Model* child = unit->m_worldModel->m_attachList;

    while (child && child->m_attachmentId != static_cast<uint32_t>(link)) {
        child = child->m_attachNext;
    }

    unit.State().m_appearance->m_rangedWeaponModel = child;

    if (child) {
        child->m_refCount++;
        unit.State().m_appearance->m_rangedWeaponModel->SetSequenceCallback(nullptr, 0);

        if (item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_BOW) {
            unit.State().m_appearance->m_rangedWeaponModel->SetLoadedCallback(&Units::BowModelLoaded, unit.Object());
        }
    }

    if (unit.State().m_appearance->m_characterComponent && (unit->m_obj->m_type & TYPE_PLAYER)) {
        if (sheathed) {
            unit.State().m_appearance->m_characterComponent->RemoveItem(ITEMSLOT_11);
        } else if (!isRightHand) {
            Item ammo = static_cast<CGPlayer_C*>(unit.Object())->m_bag.FindItemOfClass(ITEM_CLASS_QUIVER, 0, BAG_SEARCH_BAG_SLOTS);

            if (ammo) {
                unit.State().m_appearance->m_characterComponent->AddItem(ITEMSLOT_11, Items::GetDisplayID(ammo), 0);
            }
        }
    }

    bool track = false;

    if (unit.State().m_spells.m_castSpellId && (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING)) {
        SpellRec spell;

        if (g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spell) && (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_TRACK_TARGET_IN_CAST_PLAYER_ONLY) && (!(spell.m_facingCasterFlags & SPELL_FACING_FLAG_IN_FRONT) || Units::IsInFrontOfTargetWithGuid(unit, CGGameUI::m_lockedTarget))) {
            track = true;
        }
    } else if (unit.Fields().unitChannelSpell) {
        SpellRec spell;

        if (g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL)) {
            track = true;
        }
    }

    if (Units::IsActivePlayer(unit) && track) {
        Units::SetTrackingTarget(unit, CGGameUI::m_lockedTarget, TRACKTYPE_SPELLPRECAST);
    }

    if (sheathed) {
        Units::ShowHandItemSpellEffects(unit, TRUE, FALSE);
    }

    return TRUE;
}

int32_t Units::SheatheHandItem(Unit unit, uint32_t hand, int32_t sheathe) {
    CM2Model* model = unit->m_worldModel;

    if (!model) {
        return 0;
    }

    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);

    if (!item) {
        return 0;
    }

    bool mainHand = !hand || item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN;
    MODEL_ATTACHMENT_ID handLink;

    switch (hand) {
        case VIRTUAL_MONSTER_SLOT_MAINHAND: {
            handLink = ATTACH_HANDR;
            break;
        }

        case VIRTUAL_MONSTER_SLOT_OFFHAND: {
            handLink = item->m_inventoryType != INVTYPE_SHIELD ? ATTACH_HANDL : ATTACH_SHIELD;
            break;
        }

        case VIRTUAL_MONSTER_SLOT_RANGED: {
            handLink = mainHand ? ATTACH_HANDR : ATTACH_HANDL;
            break;
        }

        default: {
            return 0;
        }
    }

    MODEL_ATTACHMENT_ID from;
    MODEL_ATTACHMENT_ID to;

    if (sheathe) {
        from = handLink;
        to = CCharacterComponent::GetSheatheLink(static_cast<SHEATHE_TYPE>(item->m_sheatheType), mainHand);
    } else {
        to = handLink;
        from = CCharacterComponent::GetSheatheLink(static_cast<SHEATHE_TYPE>(item->m_sheatheType), mainHand);
    }

    bool skipAdd = false;

    if (Units::IsActivePlayer(unit) && CGBarberShop::IsEnabled() && item->m_inventoryType == INVTYPE_SHIELD) {
        skipAdd = true;
        to = ATTACH_NONE;
    }

    CM2Model* child = model->m_attachList;

    while (child && child->m_attachmentId != static_cast<uint32_t>(from)) {
        child = child->m_attachNext;
    }

    if (child) {
        child->m_refCount++;
        child->DetachFromParent();

        if (to != ATTACH_NONE) {
            child->AttachToParent(model, to, nullptr, 0);
        }

        child->Release();

        if (handLink) {
            COMP_HAND_SLOT slot = static_cast<COMP_HAND_SLOT>(handLink != ATTACH_HANDR);

            if (to == handLink) {
                CCharacterComponent::ComponentCloseFingers(model, slot);
            } else {
                CCharacterComponent::ComponentOpenFingers(model, slot);
            }
        }

        if (hand == 2) {
            if (!sheathe) {
                return 1;
            }

            Units::AddHandItem(unit, 0);
            Units::AddHandItem(unit, 1);
        }
    } else if (!skipAdd) {
        Units::AddHandItem(unit, hand);
    }

    if (sheathe && mainHand) {
        Units::ShowHandItemSpellEffects(unit, TRUE, FALSE);
    }

    return 1;
}

void Units::SetSheatheStateInstant(Unit unit) {
    switch (unit.State().m_appearance->m_sheatheState) {
        case WEAPONMODE_SHEATHEDMODE: {
            if (unit.State().m_appearance->m_previousSheatheState == WEAPONMODE_NORMALMODE) {
                Units::SheatheHandItem(unit, 0, 1);
                Units::SheatheHandItem(unit, 1, 1);
            } else if (unit.State().m_appearance->m_previousSheatheState == WEAPONMODE_RANGEDMODE) {
                unit->m_worldModel->DetachAllChildrenById(MODEL_ATTACHMENT_ID::ATTACH_HANDARROW);

                if (unit.State().m_appearance->m_characterComponent && (unit->m_obj->m_type & TYPE_PLAYER)) {
                    unit.State().m_appearance->m_characterComponent->RemoveItem(ITEMSLOT_11);
                }

                if (!Units::s_trackingType) {
                    Units::ClearTrackingTarget(unit, false, true);
                }

                const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

                if (item) {
                    if (item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN) {
                        unit->m_worldModel->DetachAllChildrenById(ATTACH_HANDR);
                        CCharacterComponent::ComponentOpenFingers(unit->m_worldModel, COMP_HAND_RIGHT);
                    } else {
                        unit->m_worldModel->DetachAllChildrenById(ATTACH_HANDL);
                        CCharacterComponent::ComponentOpenFingers(unit->m_worldModel, COMP_HAND_LEFT);
                    }

                    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_HANDS;
                    return;
                }
            }

            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_HANDS;
            return;
        }

        case WEAPONMODE_NORMALMODE: {
            if (unit.State().m_appearance->m_previousSheatheState == WEAPONMODE_RANGEDMODE) {
                Units::ShowRangedWeapon(unit, true, nullptr);
            }

            if (Units::SheatheHandItem(unit, 0, 0)) {
                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
            }

            if (Units::SheatheHandItem(unit, 1, 0)) {
                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
            }

            return;
        }

        case WEAPONMODE_RANGEDMODE: {
            if (unit.State().m_appearance->m_previousSheatheState == WEAPONMODE_NORMALMODE) {
                Units::SheatheHandItem(unit, 0, 1);
                Units::SheatheHandItem(unit, 1, 1);
            }

            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_HANDS;
            bool rightHand;

            if (Units::ShowRangedWeapon(unit, false, &rightHand)) {
                if (rightHand) {
                    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
                } else {
                    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
                }
            }

            return;
        }

        default: {
            return;
        }
    }
}

int32_t Units::UnsheatheRightWeapon(Unit unit) {
    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;

    if (!unit.State().m_appearance->m_previousSheatheState) {
        return 0;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_NORMALMODE) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);

        if (!item) {
            return 0;
        }

        Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
        return 1;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item && (item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN)) {
            Units::ShowRangedWeapon(unit, true, nullptr);
            Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
            return 1;
        }
    }

    return 0;
}

int32_t Units::UnsheatheLeftWeapon(Unit unit) {
    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;

    if (!unit.State().m_appearance->m_previousSheatheState) {
        return 0;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_NORMALMODE) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

        if (!item) {
            return 0;
        }

        Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
        return 1;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item && item->m_inventoryType != INVTYPE_RANGEDRIGHT && item->m_inventoryType != INVTYPE_THROWN) {
            Units::ShowRangedWeapon(unit, true, nullptr);
            Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
            return 1;
        }
    }

    return 0;
}

void Units::SetSheatheStateAnimate(Unit unit) {
    switch (unit.State().m_appearance->m_previousSheatheState) {
        case WEAPONMODE_SHEATHEDMODE: {
            break;
        }

        case WEAPONMODE_NORMALMODE: {
            const CGUnitVirtualItem* right = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
            const CGUnitVirtualItem* left = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

            if (right) {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ((1 << right->m_sheatheType) & 0x88) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
            } else {
                Units::UnsheatheRightWeapon(unit);
            }

            if (left) {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ((1 << left->m_sheatheType) & 0x88) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
            } else {
                Units::UnsheatheLeftWeapon(unit);
            }

            return;
        }

        case WEAPONMODE_RANGEDMODE: {
            unit->m_worldModel->DetachAllChildrenById(MODEL_ATTACHMENT_ID::ATTACH_HANDARROW);

            if (unit.State().m_appearance->m_characterComponent && (unit->m_obj->m_type & TYPE_PLAYER)) {
                unit.State().m_appearance->m_characterComponent->RemoveItem(ITEMSLOT_11);
            }

            if (!Units::s_trackingType) {
                Units::ClearTrackingTarget(unit, false, true);
            }

            const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

            if (!item) {
                break;
            }

            if (item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN) {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
                Units::UnsheatheLeftWeapon(unit);
            } else {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
                Units::UnsheatheRightWeapon(unit);
            }

            return;
        }

        default: {
            return;
        }
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_NORMALMODE) {
        const CGUnitVirtualItem* right = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
        const CGUnitVirtualItem* left = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

        if (right) {
            Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ((1 << right->m_sheatheType) & 0x88) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
        }

        if (left) {
            Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ((1 << left->m_sheatheType) & 0x88) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
        }
    } else if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item) {
            Units::ShowRangedWeapon(unit, true, nullptr);

            if (item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN) {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_R, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT;
            } else {
                Units::SetKeyBoneSequence(unit, unit->m_worldModel, KEY_BONE_SHOULDER_L, ((1 << item->m_sheatheType) & ((1 << SHEATHE_HIP) | (1 << SHEATHE_HIDDEN))) ? ANIM_HIP_SHEATH : ANIM_SHEATH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
                unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT;
            }
        }
    }
}

void Units::AnimEndCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    Unit unit = Unit::Find(WOWGUID{ param });

    if (unit) {
        if (!Units::Mount(unit).m_model && unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->IsBoneAnimPlaying(boneId)) {
            unit.State().m_vehicle->BoneAnimEndHandler(model, boneId, sequenceId, interrupted, time);
        } else {
            Units::AnimEndHandler(unit, model, boneId, sequenceId, interrupted, time);
        }

        return;
    }

    if (boneId != M2_KEY_BONE_NONE && boneId != KEY_BONE_ROOT && !interrupted && model) {
        model->UnsetBoneSequence(boneId, 1, 1);
    }
}

void Units::AnimEndHandler(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time) {
    if (Units::IsInVehicle(unit)) {
        unit.State().m_vehiclePassenger->OnAnimEnd(boneId);
    }

    if (unit.State().m_animation.m_awaitingEndAnimId == static_cast<int32_t>(sequenceId)) {
        unit.State().m_animation.m_awaitingEndAnimId = INVALID_ANIMATION;
    }

    AnimationDataRec* anim = g_animationDataDB.GetRecord(sequenceId);
    int32_t behavior = anim ? anim->m_behaviorID : ANIM_COUNT;

    if (behavior == ANIM_DEATH || behavior == ANIM_DROWN || behavior == ANIM_DEATH_END) {
        if (!unit.State().m_loot.m_lootableTime) {
            unit.State().m_loot.m_lootableTime = FrameTime::s_curTimeMs;
        }

        Units::ShowLootEffect(unit);
    }

    if (static_cast<int32_t>(sequenceId) == Units::GetPrecastStartAnim(unit)) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_PRECAST_START;
    }

    if (unit.State().m_animation.m_specialIdleAnim != INVALID_ANIMATION && unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        BOOL torso = unit.State().m_animation.m_splitBone != -1 && static_cast<int32_t>(unit->m_worldModel->GetBoneSequenceId(unit.State().m_animation.m_splitBone)) == unit.State().m_animation.m_specialIdleAnim;
        int32_t special = unit.State().m_animation.m_specialIdleAnim;
        BOOL base = static_cast<int32_t>(unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE)) == special;

        if ((static_cast<int32_t>(sequenceId) == special && (!torso || !base)) || (!torso && !base)) {
            unit.State().m_animation.m_specialIdleAnim = INVALID_ANIMATION;
        }
    }

    if (IsMeleeAttackAnim(sequenceId) && !IsMeleeAttackAnim(unit.State().m_animation.m_meleeAttackAnimId)) {
        unit.State().m_animation.m_meleeAttackAnimId = INVALID_ANIMATION;
    }

    if (behavior == ANIM_LIFT_OFF || behavior == ANIM_LAND) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_LIFT_OFF_OR_LAND;
    }

    if (behavior == ANIM_KNOCKDOWN) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_KNOCKDOWN;
    }

    if ((unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_NO_TORSO_SPLIT) && (IsMeleeAttackAnim(behavior) || IsSpellCastAnim(behavior))) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_FULL_BODY_ACTION;
    }

    if (behavior == ANIM_JUMP_START) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START;
    }

    AnimationDataRec* ended = g_animationDataDB.GetRecord(sequenceId);

    if (ended && ended->m_behaviorID >= ANIM_TO_FLY && ended->m_behaviorID <= ANIM_TO_GROUND) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_ANIM_TIER_TRANSITION;
    }

    if (interrupted) {
        switch (behavior) {
            case ANIM_JUMP_END: {
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_LANDING;
                return;
            }

            case ANIM_SHEATH:
            case ANIM_HIP_SHEATH: {
                if (boneId == KEY_BONE_SHOULDER_R) {
                    C3Vector position = unit->GetPosition();
                    Units::ExchangeSheathedWeapon(unit, &position, 0, UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT);
                } else {
                    C3Vector position = unit->GetPosition();
                    Units::ExchangeSheathedWeapon(unit, &position, 1, UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT);
                }

                return;
            }

            case ANIM_BIRTH: {
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_BIRTH;
                return;
            }

            case ANIM_SUBMERGE: {
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_SUBMERGE;
                return;
            }

            default: {
                return;
            }
        }
    }

    if (boneId != M2_KEY_BONE_NONE && boneId != KEY_BONE_ROOT) {
        Units::OnKeyBoneAnimEnd(unit, model, boneId, sequenceId);
        return;
    }

    if (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESTORE_SHEATHE_ON_ANIM_END) {
        Units::SetSheatheState(unit, unit.State().m_appearance->m_previousSheatheState, TRUE, FALSE);
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESTORE_SHEATHE_ON_ANIM_END;
    }

    if (Units::Mount(unit).m_transitionObject && SpellVisualsIsMountTransitionFinished(Units::Mount(unit).m_transitionObject)) {
        return;
    }

    unit.State().m_animation.m_animFlags = (unit.State().m_animation.m_animFlags & ~(UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_MOUNT | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO)) | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE;

    if ((unit->m_obj->m_type & TYPE_PLAYER) && static_cast<CGPlayer_C*>(unit.Object())->m_dance) {
        static_cast<CGPlayer_C*>(unit.Object())->DanceMoveAnimComplete();
        return;
    }

    Units::OnBaseAnimEnd(unit, model, boneId, sequenceId);
    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_ALL;
}

void Units::OnBaseAnimEnd(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId) {
    CVehiclePassenger_C* passenger = unit.State().m_vehiclePassenger;

    if (passenger && passenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING && unit.Fields().unitFieldHealth > 0) {
        const VehicleSeatRec* seat = passenger->m_seatRec;

        if (seat) {
            bool ride;

            if (passenger->GetLowerAnim(seat) != ANIM_COUNT) {
                ride = (seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_LOWER_ANIM_FOR_RIDE) && (static_cast<int32_t>(sequenceId) == seat->m_rideAnimStart || static_cast<int32_t>(sequenceId) == seat->m_rideAnimLoop);
            } else {
                ride = (seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_UPPER_ANIM_FOR_RIDE) && (static_cast<int32_t>(sequenceId) == seat->m_rideUpperAnimStart || static_cast<int32_t>(sequenceId) == seat->m_rideUpperAnimLoop);
            }

            if (ride) {
                Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
                return;
            }
        }
    }

    uint32_t next = ANIM_COUNT;
    AnimationDataRec* anim = g_animationDataDB.GetRecord(sequenceId);
    int32_t behavior = anim ? anim->m_behaviorID : ANIM_COUNT;

    if (behavior >= ANIM_TO_FLY && behavior <= ANIM_TO_GROUND) {
        Units::PlayBaseAnimation(unit, ANIM_SETTLE, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
        return;
    }

    switch (behavior) {
        case ANIM_DEATH: {
            if (!Units::IsDeadOrAttachmentDying(unit)) {
                break;
            }

            M2BoneSequenceInfo info;
            model->GetBoneSequenceInfo(boneId, info);
            Units::SetKeyBoneSequence(unit, model, M2_KEY_BONE_NONE, ANIM_DEAD, info.m_variationIndex, 0, 1.0f, 1, 1, 0);
            Units::UpdateObjectEffectAnimationStates(unit);
            return;
        }

        case ANIM_DEAD:
        case ANIM_DEATH_END_HOLD: {
            if (!Units::IsDeadOrAttachmentDying(unit)) {
                break;
            }

            Units::UpdateObjectEffectAnimationStates(unit);
            return;
        }

        case ANIM_JUMP_START:
        case ANIM_JUMP: {
            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) {
                break;
            }

            Units::PlayBaseAnimation(unit, ANIM_JUMP, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_JUMP_END: {
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_LANDING;
            Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED, ANIM_SELECTION_FLAGS::ALL);
            return;
        }

        case ANIM_FALL: {
            Units::PlayBaseAnimation(unit, ANIM_FALL, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_LOOT: {
            Units::PlayBaseAnimation(unit, ANIM_LOOT_HOLD, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_EMOTE_DANCE: {
            if (Units::IsInCombat(unit) || unit.State().m_fight.m_combat.m_attacking.m_guid) {
                break;
            }

            Units::PlayBaseAnimation(unit, ANIM_EMOTE_DANCE, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_SIT_GROUND_DOWN:
        case ANIM_SIT_GROUND: {
            next = (Units::GetClientStandState(unit) != UNIT_SITTING) + ANIM_SIT_GROUND;

            if (next == ANIM_COUNT) {
                break;
            }

            Units::PlayBaseAnimation(unit, next, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_SLEEP_DOWN:
        case ANIM_SLEEP: {
            next = (Units::GetClientStandState(unit) != UNIT_SLEEPING) + ANIM_SLEEP;

            if (next == ANIM_COUNT) {
                break;
            }

            Units::PlayBaseAnimation(unit, next, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_SIT_CHAIR_LOW: {
            if (Units::GetClientStandState(unit) != UNIT_SITTINGCHAIRLOW) {
                break;
            }

            Units::PlayBaseAnimation(unit, ANIM_SIT_CHAIR_LOW, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_SIT_CHAIR_MED: {
            if (Units::GetClientStandState(unit) != UNIT_SITTINGCHAIRMEDIUM) {
                break;
            }

            Units::PlayBaseAnimation(unit, ANIM_SIT_CHAIR_MED, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_SIT_CHAIR_HIGH: {
            if (Units::GetClientStandState(unit) != UNIT_SITTINGCHAIRHIGH) {
                break;
            }

            Units::PlayBaseAnimation(unit, ANIM_SIT_CHAIR_HIGH, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_LOAD_BOW: {
            Units::PlayBaseAnimation(unit, ANIM_HOLD_BOW, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_LOAD_RIFLE: {
            Units::PlayBaseAnimation(unit, ANIM_HOLD_RIFLE, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_HOLD_BOW: {
            if (!unit.State().m_appearance->m_rangedWeaponModel) {
                break;
            }

            if (unit.Fields().unitChannelSpell || (unit.State().m_animation.m_animFlags & (UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING))) {
                Units::PlayBaseAnimation(unit, ANIM_HOLD_BOW, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
                return;
            }

            if (!unit.State().m_appearance->m_rangedWeaponModel || !unit.State().m_appearance->m_ammoModel || !unit.State().m_appearance->m_ammoModel->m_attachParent) {
                break;
            }

            unit.State().m_appearance->m_ammoModel->DetachFromParent();
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED;
            unit.State().m_appearance->m_rangedWeaponModel->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_ITEM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
            Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED, ANIM_SELECTION_FLAGS::ALL);
            return;
        }

        case ANIM_HOLD_RIFLE: {
            if (!unit.State().m_appearance->m_rangedWeaponModel || (!unit.Fields().unitChannelSpell && !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING))) {
                break;
            }

            Units::PlayBaseAnimation(unit, ANIM_HOLD_RIFLE, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_HOLD_THROWN:
        case ANIM_LOAD_THROWN: {
            if (!unit.State().m_appearance->m_rangedWeaponModel || (!unit.Fields().unitChannelSpell && !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING))) {
                break;
            }

            Units::PlayBaseAnimation(unit, ANIM_HOLD_THROWN, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_KNEEL_START:
        case ANIM_KNEEL_LOOP: {
            next = (Units::GetClientStandState(unit) != UNIT_KNEEL) + ANIM_KNEEL_LOOP;

            if (next == ANIM_COUNT) {
                break;
            }

            Units::PlayBaseAnimation(unit, next, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_BIRTH: {
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_BIRTH;
            Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED, ANIM_SELECTION_FLAGS::ALL);
            return;
        }

        case ANIM_DROWN: {
            if (!Units::IsDeadOrAttachmentDying(unit)) {
                break;
            }

            M2BoneSequenceInfo info;
            model->GetBoneSequenceInfo(boneId, info);
            Units::SetKeyBoneSequence(unit, model, M2_KEY_BONE_NONE, ANIM_DROWNED, info.m_variationIndex, 0, 1.0f, 1, 1, 0);
            Units::UpdateObjectEffectAnimationStates(unit);
            return;
        }

        case ANIM_DROWNED: {
            if (!Units::IsDeadOrAttachmentDying(unit)) {
                break;
            }

            return;
        }

        case ANIM_FISHING_CAST: {
            Units::CreateFishingLineEffect(unit);
            Units::PlayBaseAnimation(unit, ANIM_FISHING_LOOP, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_SUBMERGE: {
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_SUBMERGE;
            Units::PlayBaseAnimation(unit, ANIM_SUBMERGED, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_SETTLE: {
            Units::ChooseDefaultAnim(unit, next, 1);

            if (next == ANIM_COUNT) {
                break;
            }

            Units::PlayBaseAnimation(unit, next, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_DEATH_START:
        case ANIM_DEATH_LOOP: {
            if (!Units::IsDeadOrAttachmentDying(unit)) {
                break;
            }

            Units::PlayBaseAnimation(unit, (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_AIRBORNE_DEATH) ? ANIM_DEATH_LOOP : ANIM_DEATH_END, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED);
            return;
        }

        case ANIM_DEATH_END: {
            if (!Units::IsDeadOrAttachmentDying(unit)) {
                break;
            }

            M2BoneSequenceInfo info;
            model->GetBoneSequenceInfo(boneId, info);
            Units::SetKeyBoneSequence(unit, model, M2_KEY_BONE_NONE, Units::ResolveAnimForModel(unit, ANIM_DEATH_END_HOLD, nullptr), info.m_variationIndex, 0, 1.0f, 1, 1, 0);
            Units::UpdateObjectEffectAnimationStates(unit);
            return;
        }

        default: {
            break;
        }
    }

    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_SEQUENCE_ENDED, ANIM_SELECTION_FLAGS::ALL);
}

void Units::OnKeyBoneAnimEnd(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId) {
    if (sequenceId == ANIM_HANDS_CLOSED) {
        return;
    }

    if (sequenceId > ANIM_ATTACK_OFF_PIERCE && sequenceId <= ANIM_HIP_SHEATH) {
        if (boneId == KEY_BONE_SHOULDER_L) {
            if (!(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT) && Units::UnsheatheLeftWeapon(unit)) {
                return;
            }
        } else if (boneId == KEY_BONE_SHOULDER_R) {
            if (!(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT) && Units::UnsheatheRightWeapon(unit)) {
                return;
            }
        }
    }

    M2BoneSequenceInfo torso;
    torso.m_sequenceId = INVALID_ANIMATION;
    torso.m_variationIndex = 0xFFFFFFFF;
    torso.m_time = 0;
    torso.m_speed = 1.0f;
    torso.m_startTime = 0;
    torso.m_endTime = 0;
    torso.m_finished = 0;
    torso.m_complete = 0;
    uint32_t anim = INVALID_ANIMATION;
    int32_t unsetTorso = 0;
    BOOL usedDefault = FALSE;

    if (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        uint32_t playbackFlags = ANIM_PLAY_FLAGS::PLAY_NONE;
        uint32_t chosen = Units::ChooseAnimation(unit, ANIM_SELECTION_FLAGS::ALL, &playbackFlags, &usedDefault);
        anim = Units::ResolveAnimForModel(unit, chosen, nullptr);
        torso.m_sequenceId = anim;
        CVehiclePassenger_C* passenger = unit.State().m_vehiclePassenger;
        const VehicleSeatRec* seat = passenger ? passenger->m_seatRec : nullptr;
        BOOL ridingLower = passenger && passenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING && passenger->GetLowerAnim(seat) != ANIM_COUNT;

        if (static_cast<int32_t>(boneId) == unit.State().m_animation.m_splitBone) {
            if (!usedDefault && chosen == ANIM_COUNT && ridingLower) {
                Units::UpdateObjectEffectAnimationStates(unit);
                return;
            }
        }

        if (static_cast<int32_t>(boneId) != unit.State().m_animation.m_splitBone || !ridingLower || unit.State().m_vehiclePassenger->GetUpperAnim(seat) == ANIM_COUNT) {
            uint32_t current = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);

            if (!IsUpperBodyAnim(anim) || !Units::ShouldSplitTorsoAnimation(unit, anim, current) || anim == current) {
                unsetTorso = 1;
            }
        }
    }

    M2BoneSequenceInfo overrideTorso;

    if (Units::ApplyAttachmentAnimOverride(unit, nullptr, nullptr, &torso, 1, nullptr, nullptr, &overrideTorso, nullptr, nullptr)) {
        Units::SetKeyBoneSequence(unit, model, boneId, overrideTorso.m_sequenceId, overrideTorso.m_variationIndex, overrideTorso.m_time, overrideTorso.m_speed, 1, 1, 0);
    } else if (!unsetTorso) {
        Units::SetKeyBoneSequence(unit, model, boneId, anim, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
    } else if (model && (!unit.State().m_vehiclePassenger || !unit.State().m_vehiclePassenger->OverridesModelAnimation())) {
        if (model->IsLoaded(0, 0) && model->BoneHasParent(boneId)) {
            model->UnsetBoneSequence(boneId, 1, 1);
        }

        CVehicle_C* vehicle = unit.State().m_vehicle;

        if (vehicle && vehicle->m_vehicleRec && vehicle->IsMirroringAnimsToPassengers() && model == unit->GetObjectModel()) {
            for (CPassenger* rider = vehicle->m_passengers.Head(); rider; rider = vehicle->m_passengers.Next(rider)) {
                Unit other = Unit::Find(*rider->m_ownerGuid);

                if (other && other.State().m_vehiclePassenger && other.State().m_vehiclePassenger->OverridesModelAnimation()) {
                    Units::UnsetKeyBoneSequence(other, other->GetObjectModel(), boneId, TRUE, TRUE, TRUE);
                }
            }
        }
    }

    Units::UpdateObjectEffectAnimationStates(unit);
}

void Units::ExchangeSheathedWeapon(Unit unit, const C3Vector* position, uint32_t hand, uint32_t flag) {
    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);
    const CGUnitVirtualItem* ranged = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);
    WEAPONMODE state;
    bool sheathe;

    if ((flag & unit.State().m_animation.m_animFlags) && (state = unit.State().m_appearance->m_sheatheState) != 0) {
        sheathe = false;
    } else {
        state = unit.State().m_appearance->m_previousSheatheState;
        sheathe = true;
    }

    if (state != WEAPONMODE_RANGEDMODE) {
        Units::SheatheHandItem(unit, hand, sheathe);
        SI2::PlaySheatheSound(item, sheathe, position, unit->m_obj->m_guid == Units::s_activeMover);
    } else if (!ranged || (ranged->m_inventoryType == INVTYPE_RANGED ? hand != 0 : (static_cast<uint8_t>(ranged->m_inventoryType - INVTYPE_THROWN) > 1 || hand != 1))) {
        Units::ShowRangedWeapon(unit, sheathe, nullptr);
        SI2::PlaySheatheSound(ranged, sheathe, position, unit->m_obj->m_guid == Units::s_activeMover);
    }

    if (unit.State().m_appearance->m_previousSheatheState == WEAPONMODE_RANGEDMODE) {
        Units::AddHandItem(unit, 0);
    }

    WOWGUID guid = unit->m_obj->m_guid;
    CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_MODEL);
}

int32_t Units::GetPrecastStartAnim(Unit unit) {
    SpellRec spell;

    if (!g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spell)) {
        return -1;
    }

    const SpellVisualRec* visual = GetSpellVisual(&spell);

    if (!visual) {
        return -1;
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_precastKit);

    if (!kit) {
        return -1;
    }

    return kit->m_startAnimID;
}

static int32_t UpdateAllSmoothFacingCallback(CGObject_C* object, CGCamera* camera) {
    Unit unit = Unit::From(object);

    if (unit && unit->m_obj->m_guid != camera->m_targetGUID && !Units::HasVehicleTransport(unit)) {
        Units::UpdateSmoothFacing(unit, nullptr);
    }

    return 1;
}

void Units::UpdateAllSmoothFacing() {
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera) {
        ClntObjMgrForEachVisible([camera](CGObject_C* object) { UpdateAllSmoothFacingCallback(object, camera); });
    }
}

static bool IsOwnedByActivePlayer(const WOWGUID& guid, bool* isPlayer) {
    if (guid == ClntObjMgrGetActivePlayer()) {
        *isPlayer = true;
        return true;
    }

    Unit unit = Unit::Find(guid);

    if (!unit || !Units::GetOwnerGUID(unit)->m_guid) {
        return false;
    }

    Unit owner = Unit::Find(*Units::GetOwnerGUID(unit));

    if (*Units::GetOwnerGUID(unit) == ClntObjMgrGetActivePlayer() || (owner && *Units::GetOwnerGUID(owner) == ClntObjMgrGetActivePlayer())) {
        *isPlayer = false;
        return true;
    }

    return false;
}

void Units::AddWorldText(Unit unit, const WOWGUID& source, MISS_REASON reason, const SpellRec* spell, bool periodic) {
    bool melee = !spell || (spell->m_attributesExC & SPELL_ATTR3::SPELL_ATTR3_NORMAL_RANGED_ATTACK);
    bool isPlayer;

    if (unit->m_obj->m_guid == Units::s_activeMover || !IsOwnedByActivePlayer(source, &isPlayer) || !g_combatDamageCVar->m_intValue || (periodic && !s_cvCombatLogPeriodicSpells->m_intValue)) {
        return;
    }

    const CImVector* color;

    if (melee) {
        if (isPlayer) {
            color = nullptr;
        } else {
            if (!g_petMeleeDamageCVar->m_intValue) {
                return;
            }

            color = reinterpret_cast<const CImVector*>(&s_petMeleeDamageColor);
        }
    } else {
        if (!isPlayer && !g_petSpellDamageCVar->m_intValue) {
            return;
        }

        color = reinterpret_cast<const CImVector*>(&s_petSpellDamageColor);
    }

    STORM_ASSERT(reason < MISS_NUMMISSTYPES);

    // The reason may come from a packet, and the first one has no style of text.
    if (static_cast<uint32_t>(reason) >= MISS_NUMMISSTYPES || s_combatTextTypes[reason] >= NUM_WORLDTEXTTYPES) {
        return;
    }

    const char* text = FrameScript_GetText(s_combatTextTokens[reason], -1, GENDER_NOT_APPLICABLE);

    if (text && *text) {
        PlayerNameCreateText(unit->m_nameDesc, s_combatTextTypes[reason], text, color, nullptr);
    }
}

void Units::AddWorldDamageText(Unit unit, const WOWGUID& source, int32_t amount, const SpellRec* spell, bool crit, bool periodic, bool spellColor) {
    bool melee = !spellColor && (!spell || (spell->m_attributesExC & SPELL_ATTR3::SPELL_ATTR3_NORMAL_RANGED_ATTACK));
    bool isPlayer;

    if (!amount || unit->m_obj->m_guid == Units::s_activeMover || !IsOwnedByActivePlayer(source, &isPlayer) || !g_combatDamageCVar->m_intValue || (periodic && !s_cvCombatLogPeriodicSpells->m_intValue)) {
        return;
    }

    char text[32];
    SStrPrintf(text, sizeof(text), "%d", amount);
    const CImVector* color;

    if (melee) {
        if (isPlayer) {
            color = nullptr;
        } else {
            if (!g_petMeleeDamageCVar->m_intValue) {
                return;
            }

            color = reinterpret_cast<const CImVector*>(&s_petMeleeDamageColor);
        }
    } else {
        if (!isPlayer && !g_petSpellDamageCVar->m_intValue) {
            return;
        }

        color = reinterpret_cast<const CImVector*>(&s_petSpellDamageColor);
    }

    PlayerNameCreateText(unit->m_nameDesc, crit ? WT_CRIT : WT_DAMAGE, text, color, nullptr);
}

void Units::SetUpdateInfo(Unit unit, const CClientMoveUpdate& update, int32_t activeMover) {
    unit.State().m_movement->SetUpdateInfo(OsGetAsyncTimeMs(), update, activeMover);

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING_FAR) {
        Units::OnCollideFalling(unit);
    }
}

void Units::ApplyModelFade(Unit unit) {
    float alpha = unit->GetBaseAlpha();
    CEffect* effect = Units::Effects(unit).m_auraEffects;
    uint32_t time = DEFAULT_MODEL_FADE_TIME;

    if (effect) {
        alpha *= effect->m_alpha;

        if (effect->m_fadeTime) {
            time = effect->m_fadeTime;
        }
    }

    unit->DoFade(alpha, time);
}

void Units::UpdateModelScale(Unit unit, const CreatureModelRow* modelRec) {
    float oldScale = unit.State().m_appearance->m_modelScale;
    unit.State().m_appearance->m_modelScale = Units::GetModelScale(unit, unit.Fields().unitFieldDisplayid);
    float scale;

    if (modelRec) {
        scale = unit->m_scale;
    } else {
        scale = oldScale / unit.State().m_appearance->m_modelScale * unit->m_scale;
    }

    unit->CGObject_C::HandleScaleUpdate(scale);
    Units::UpdateSelectionRadius(unit);
    unit->UpdateEffectAttachments();

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        unit.State().m_vehicle->UpdateLargestPassengerBoundsRadius();
    }
}

BOOL Units::IsSeatedInVehicle(Unit unit) {
    return unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING;
}

BOOL Packet_SMSG_FORCE_DISPLAY_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_FORCE_DISPLAY_UPDATE);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        unit->UpdateDisplayInfo(1);
    }

    return TRUE;
}

BOOL Packet_SMSG_STANDSTATE_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t standState = UNIT_STANDING;
    msg->Get(standState);
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        Units::UpdateClientStandState(player, static_cast<UNITSTANDSTATE>(standState));
    }

    return TRUE;
}

BOOL Packet_SMSG_FLIGHT_SPLINE_SYNC(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_FLIGHT_SPLINE_SYNC);

    float progress;
    SmartGUID guid;
    msg->Get(progress);
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        unit.State().m_movement->ComputeSplineDurationModifier(progress);
    }

    return TRUE;
}

BOOL Packet_SMSG_HEALTH_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_HEALTH_UPDATE);

    SmartGUID guid;
    uint32_t health;
    *msg >> guid;
    msg->Get(health);
    Unit unit = Unit::Find(guid);

    if (unit) {
        unit.State().m_power.m_predictedHealth = health;
    }

    return TRUE;
}

BOOL Packet_SMSG_POWER_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_POWER_UPDATE);

    SmartGUID guid;
    uint8_t powerType;
    uint32_t value;
    *msg >> guid;
    msg->Get(powerType);
    msg->Get(value);
    Unit unit = Unit::Find(guid);

    if (unit && powerType < NUM_POWER_TYPES) {
        Units::SetPredictedPower(unit, static_cast<POWER_TYPE>(powerType), value);
    }

    return TRUE;
}

bool Units::IsInMyParty(Unit unit, Unit other) {
    if (other == unit) {
        return true;
    }

    if (other.State().m_stats && (other.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_TREAT_AS_RAID_UNIT)) {
        return true;
    }

    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) || !(other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        return false;
    }

    Unit controller = Units::GetControllingPlayer(unit);
    Unit otherController = Units::GetControllingPlayer(other);

    if (!controller || !otherController) {
        return false;
    }

    if (Units::IsActivePlayer(controller)) {
        WOWGUID guid = otherController->m_obj->m_guid;

        if (CGGameUI::IsPartyMember(guid)) {
            return true;
        }
    }

    if (Units::IsActivePlayer(otherController)) {
        WOWGUID guid = controller->m_obj->m_guid;

        if (CGGameUI::IsPartyMember(guid)) {
            return true;
        }
    }

    return false;
}

void Units::ExecuteClientControlUpdate(Unit unit, WOWGUID guid, uint8_t state) {
    Units::SetLocalClientControl(unit, state != 0);
    CGCamera* camera = CGWorldFrame::GetActiveCamera();
    WOWGUID target = camera->m_targetGUID;

    if (target == guid) {
        if (Units::IsLocalClientControlled(unit)) {
            Units::SetActiveMover(guid.m_guid);
            return;
        }

        if (unit->m_obj->m_guid == Units::s_activeMover) {
            Units::SetActiveMover(0);
        }
    } else if (unit->m_obj->m_guid == Units::s_activeMover && !(Units::IsLocalClientControlled(unit))) {
        Unit other = Unit::From(ClntObjMgrObjectPtr(target, TYPE_OBJECT, __FILE__, __LINE__));

        if (other && (other->m_obj->m_type & TYPE_UNIT) && (Units::IsLocalClientControlled(other))) {
            Units::SetActiveMover(target.m_guid);
            return;
        }

        Units::SetActiveMover(0);
    }
}

bool Units::IsInMyPartyOrRaid(Unit unit, Unit other) {
    if (other == unit) {
        return true;
    }

    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) || !(other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        return false;
    }

    Unit controller = Units::GetControllingPlayer(unit);
    Unit otherController = Units::GetControllingPlayer(other);

    if (!controller || !otherController) {
        return false;
    }

    if (Units::IsActivePlayer(controller)) {
        WOWGUID guid = otherController->m_obj->m_guid;

        if (CGGameUI::IsInParty(guid)) {
            return true;
        }
    }

    if (Units::IsActivePlayer(otherController)) {
        WOWGUID guid = controller->m_obj->m_guid;

        if (CGGameUI::IsInParty(guid)) {
            return true;
        }
    }

    return false;
}

void Units::OnVisFlagChanged(Unit unit, uint8_t oldFlags) {
    uint8_t changed = oldFlags ^ unit.Fields().visFlags;

    if (changed & UNIT_VIS_FLAG_CREEP) {
        Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);

        Units::UpdateUnitNameText(unit);

        if (Units::IsActivePlayer(unit)) {
            FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_STEALTH, nullptr);
            CGSpellBook::UpdateUsable();
        }
    }

    if (changed & UNIT_VIS_FLAG_UNKNOWN_0) {
        Units::UpdateUnitNameText(unit);
    }
}

bool Units::IsSpellKnown(Unit unit, int32_t spellId) {
    if (Units::IsActivePlayer(unit)) {
        if (static_cast<uint32_t>(spellId) <= static_cast<uint32_t>(g_spellDB.GetMaxID())) {
            return s_knownSpellBits.IsSet(spellId);
        }
    } else if (unit->m_obj->m_guid == CGPetInfo::GetPet(0)) {
        return HasPetSpell(spellId);
    }

    return false;
}

const char* Units::GetDisplayRaceName(Unit unit, const NameCache* name, int32_t* displaySex) {
    int32_t sex = 2;
    ChrRacesRec* rec;

    if (unit) {
        rec = g_chrRacesDB.GetRecord(unit.Fields().raceID);
        sex = unit.Fields().sex;
    } else {
        if (!name) {
            if (displaySex) {
                *displaySex = sex;
            }

            return nullptr;
        }

        rec = g_chrRacesDB.GetRecord(name->m_race);
        sex = name->m_sex;
    }

    if (rec) {
        return Units::GetDisplayRaceNameFromRecord(rec, sex, displaySex);
    }

    if (displaySex) {
        *displaySex = sex;
    }

    return nullptr;
}

int32_t Units::GetDisplayRaceGender(Unit unit, const NameCache* name) {
    if (unit) {
        if (!(unit->m_obj->m_type & TYPE_PLAYER)) {
            return unit.Fields().sex;
        }
    } else if (!name) {
        return 2;
    }

    int32_t displaySex = 0;
    Units::GetDisplayRaceName(unit, name, &displaySex);
    return displaySex;
}

const char* Units::GetDisplayClassName(Unit unit, const NameCache* name, int32_t* displaySex) {
    int32_t sex = 2;
    ChrClassesRec* rec;

    if (unit) {
        rec = g_chrClassesDB.GetRecord(unit.Fields().classId);
        sex = unit.Fields().sex;
    } else {
        if (!name) {
            if (displaySex) {
                *displaySex = sex;
            }

            return nullptr;
        }

        rec = g_chrClassesDB.GetRecord(name->m_class);
        sex = name->m_sex;
    }

    if (rec) {
        return Units::GetDisplayClassNameFromRecord(rec, sex, displaySex);
    }

    if (displaySex) {
        *displaySex = sex;
    }

    return nullptr;
}

int32_t Units::GetDisplayClassGender(Unit unit, const NameCache* name) {
    if (unit) {
        if (!(unit->m_obj->m_type & TYPE_PLAYER)) {
            return unit.Fields().sex;
        }
    } else if (!name) {
        return 2;
    }

    int32_t displaySex = 0;
    Units::GetDisplayClassName(unit, name, &displaySex);
    return displaySex;
}

bool Units::AffectedByAura(Unit unit, int32_t auraType, const SpellRec* spell) {
    SpellRec auraSpell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        const AuraData* aura = &unit.State().m_auras->m_data[i];

        if (!g_spellDB.GetRecord(aura->m_spellId, &auraSpell)) {
            continue;
        }

        for (int32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
            if (auraSpell.m_effectAura[effect] == auraType && ((1 << effect) & aura->m_flags) && SpellRec::IsAffectedBy(spell, &auraSpell, effect)) {
                return true;
            }
        }
    }

    return false;
}

bool Units::IsSpellSuperceded(Unit unit, int32_t spellId) {
    SkillLineAbilityRec* ability = Units::LookupAbility(unit, spellId);

    if (!ability) {
        return false;
    }

    while (ability->m_supercededBySpell > 0) {
        if (Units::IsSpellKnown(unit, ability->m_supercededBySpell)) {
            return true;
        }

        ability = Units::LookupAbility(unit, ability->m_supercededBySpell);

        if (!ability) {
            return false;
        }
    }

    return false;
}

void Units::PlayEmoteAnimation(Unit unit, uint32_t emote) {
    EmotesRec* rec = g_emotesDB.GetRecord(emote);

    if (!rec) {
        return;
    }

    int32_t anim = rec->m_animID;

    if (anim < 0 || anim >= ANIM_COUNT) {
        return;
    }

    if (Units::GetCurrentTorsoAnimId(unit) == static_cast<uint32_t>(anim)) {
        return;
    }

    bool flight = anim == ANIM_LIFT_OFF || anim == ANIM_LAND;

    if (unit.Fields().unitChannelSpell || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING)) {
        return;
    }

    if (!flight && Units::IsInCombat(unit)) {
        return;
    }

    Units::PlayBaseAnimation(unit, anim, ANIM_PLAY_FLAGS::PLAY_NONE);
}

void Units::RequestTalkEmote(Unit unit, TALKANIMATION talkAnim) {
    STORM_ASSERT(talkAnim < TALKANIM_NUMTALKANIMS);

    if (!s_talkEmotes[talkAnim]) {
        return;
    }

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING) {
        return;
    }

    if (Units::GetClientStandState(unit) == UNIT_SLEEPING) {
        return;
    }

    Units::PlayEmoteAnimation(unit, s_talkEmotes[talkAnim]->m_ID);
}

void Units::PlayEmotes(Unit unit, const QUESTGIVEREMOTEQUEUE& emotes) {
    Units::SetEmoteQueue(unit, emotes.m_nodes, emotes.m_count);
}

const char* Units::GetDisplayRaceName(Unit unit, const NameCache* name) {
    if (unit) {
        if (!(unit->m_obj->m_type & TYPE_PLAYER)) {
            return Units::GetUnitName(unit, nullptr, 1);
        }
    } else if (!name) {
        return nullptr;
    }

    return Units::GetDisplayRaceName(unit, name, nullptr);
}

const char* Units::GetDisplayClassName(Unit unit, const NameCache* name) {
    if (unit) {
        if (!(unit->m_obj->m_type & TYPE_PLAYER)) {
            return Units::GetUnitName(unit, nullptr, 1);
        }
    } else if (!name) {
        return nullptr;
    }

    return Units::GetDisplayClassName(unit, name, nullptr);
}

void Units::ClearUIChannel(Unit unit) {
    if (unit.State().m_cast) {
        unit.State().m_cast->m_channelSpellId = 0;
        unit.State().m_cast->m_channelStartTime = 0;
        unit.State().m_cast->m_channelEndTime = 0;
    }

    Units::UpdateSpellCastBars(unit, FrameTime::s_curTimeMs);
    Units::ReleaseCastIfIdle(unit);
}

void Units::DelayCast(Unit unit, int32_t delay) {
    if (unit.State().m_cast) {
        unit.State().m_cast->m_castStartTime += delay;
        unit.State().m_cast->m_castEndTime += delay;
    }

    Units::ClearUIChannel(unit);
}

void Units::SetUICastingDirect(Unit unit, int32_t spellId, const WOWGUID& target, uint32_t start, uint32_t end) {
    UnitCast& cast = Units::MakeCast(unit);
    cast.m_castingSpellId = spellId;
    cast.m_castingObject = target;
    cast.m_castStartTime = start;
    cast.m_castEndTime = end;

    if (unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget) {
        SpellRec spell;

        if (g_spellDB.GetRecord(spellId, &spell)) {
            Units::ProcessCastNotInterruptible(unit, &spell);
        }
    }

    Units::ClearUIChannel(unit);
}

void Units::SetUIChannelDirect(Unit unit, int32_t spellId, uint32_t start, uint32_t end) {
    UnitCast& cast = Units::MakeCast(unit);
    cast.m_channelSpellId = spellId;
    cast.m_channelStartTime = start;
    cast.m_channelEndTime = end;

    if (unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget) {
        SpellRec spell;

        if (g_spellDB.GetRecord(spellId, &spell)) {
            Units::ProcessCastNotInterruptible(unit, &spell);
        }
    }

    Units::ResetUICastingSpell(unit);
}

void Units::UpdateChainTargets(Unit unit, const TSStackArray<WOWGUID>& targets, int32_t spellId) {
    WOWGUID first = targets.m_count ? targets.m_data[0] : WOWGUID{ 0 };

    if (first && first != unit.Fields().unitFieldChannelObject) {
        SpellRec spell;

        if (g_spellDB.GetRecord(spellId, &spell) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_IS_CHANNELLED)) {
            unit.Fields().unitFieldChannelObject = targets.m_data[0];
        }
    }

    Units::SaveChainSpellTargets(unit, targets);
    Units::OnChannelSpellChanged(unit, spellId);
}

void WriteMovementPacket(Unit unit, uint32_t msgId, CDataStore* msg, int32_t include) {
    if (!include || !unit || !Units::IsAllowedToSendMessage(unit, msgId)) {
        msg->Put(static_cast<uint8_t>(0));
        return;
    }

    msg->Put(static_cast<uint8_t>(1));
    Units::BuildMovementUpdate(unit, CMovement_C::GetCurrUpdateTime(), msgId, msg, 0.0f, 0);
}

bool Units::HasDispellableAura(Unit unit, int32_t dispelType, int32_t harmful, bool mechanic, bool steal) {
    uint32_t mask = 0;

    if (!mechanic) {
        SpellDispelTypeRec* rec = g_spellDispelTypeDB.GetRecord(dispelType);
        mask = rec && rec->m_mask ? rec->m_mask : 1 << dispelType;
    }

    bool charmed = false;

    if (unit.Fields().unitFieldCharmedby && !unit->m_obj->m_guid.IsVehicle()) {
        if (!harmful) {
            return false;
        }

        if (harmful == 1) {
            harmful = 0;
            charmed = true;
        }
    }

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        uint32_t count = Units::GetAuraCount(unit);
        AuraData* aura = i < count ? &unit.State().m_auras->m_data[i] : nullptr;

        if (harmful == 1 && (aura->m_flags & AURA_FLAG_HARMFUL)) {
            continue;
        }

        SpellRec spell;

        if (!g_spellDB.GetRecord(unit.State().m_auras->m_data[i].m_spellId, &spell) || (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_PASSIVE)) {
            continue;
        }

        bool area = false;

        for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
            if ((aura->m_flags & (1 << j)) && Spell_IsAreaAuraEffect(spell.m_effect[j])) {
                area = true;
                break;
            }
        }

        if (area) {
            continue;
        }

        if (charmed) {
            bool charm = false;

            if ((spell.m_effect[0] == SPELL_AURA_MOD_CHARM || spell.m_effect[0] == SPELL_AURA_AOE_CHARM || spell.m_effect[0] == SPELL_AURA_MOD_POSSESS) && (unit.State().m_auras->m_data[i].m_flags & AURA_FLAG_EFFECT_0)) {
                charm = true;
            }

            if ((spell.m_effect[1] == SPELL_AURA_MOD_CHARM || spell.m_effect[1] == SPELL_AURA_AOE_CHARM || spell.m_effect[1] == SPELL_AURA_MOD_POSSESS) && (unit.State().m_auras->m_data[i].m_flags & AURA_FLAG_EFFECT_1)) {
                charm = true;
            }

            if ((spell.m_effect[2] == SPELL_AURA_MOD_CHARM || spell.m_effect[2] == SPELL_AURA_AOE_CHARM || spell.m_effect[2] == SPELL_AURA_MOD_POSSESS) && (unit.State().m_auras->m_data[i].m_flags & AURA_FLAG_EFFECT_2)) {
                charm = true;
            }

            if (!charm) {
                continue;
            }
        }

        if (steal && ((spell.m_attributesEx & (SPELL_ATTR1::SPELL_ATTR1_IS_CHANNELLED | SPELL_ATTR1::SPELL_ATTR1_IS_SELF_CHANNELLED)) || (spell.m_attributesExD & SPELL_ATTR4::SPELL_ATTR4_CANNOT_BE_STOLEN))) {
            continue;
        }

        if (mechanic) {
            if (spell.m_mechanic == dispelType) {
                return true;
            }

            int32_t effects = 0;

            if (spell.m_effect[0] && spell.m_effectMechanic[0] == dispelType) {
                effects = 1;
            }

            if (spell.m_effect[1] && spell.m_effectMechanic[1] == dispelType) {
                effects |= 2;
            }

            if (spell.m_effect[2] && spell.m_effectMechanic[2] == dispelType) {
                effects |= 4;
            }

            if (effects) {
                return true;
            }
        } else if ((1 << spell.m_dispelType) & mask) {
            return true;
        }
    }

    return false;
}

uint8_t Units::GetActivePlayerFieldBytes0(Unit unit) {
    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return CGPlayerLocalData::LOCAL_FLAG_NONE;
    }

    return static_cast<CGPlayer_C*>(unit.Object())->m_player->m_playerLocalFlags;
}

bool Units::GetSpellRequiredLevel(Unit unit, int32_t spellId, int32_t* level) {
    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return false;
    }

    SkillLineAbilityRec* ability = Units::LookupAbility(unit, spellId);

    if (!ability) {
        return false;
    }

    const SkillRaceClassInfoRec* info = SpellTableLookupInfo(unit.Fields().raceID, unit.Fields().classId, ability->m_skillLine);

    if (info) {
        int32_t required = info->m_minLevel;

        if (spell.m_spellLevel > required) {
            required = spell.m_spellLevel;
        }

        *level = required;
        return true;
    }

    *level = spell.m_spellLevel;
    return true;
}

bool Units::CheckAndReportSpellInhibitFlags(Unit unit, PendingSpellCast* cast, const SpellRec* spell, Item item) {
    if (!spell) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return false;
    }

    MapRec* map = g_mapDB.GetRecord(CGGameUI::m_iCurrentMapID);

    if (map) {
        if (!Units::IsSpellAllowedInArena(spell)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_IN_ARENA, -1, -1, false);
            return false;
        }

        if (map->m_instanceType != MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD && (spell->m_attributesExF & SPELL_ATTR6::SPELL_ATTR6_ONLY_IN_ARENA)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_IN_ARENA, -1, -1, false);
            return false;
        }
    }

    if (item) {
        if (Spell_C_GetItemCooldown(item, nullptr, nullptr, nullptr)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ITEM_NOT_READY, -1, -1, false);
            return false;
        }
    } else {
        bool player = Units::IsActivePlayer(unit);

        if (Spell_C_GetSpellCooldown(spell->m_ID, !player, nullptr, nullptr, nullptr)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_READY, -1, -1, false);
            return false;
        }

        if (!Spell_C_HaveSpellPower(unit, spell)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NO_POWER, -1, -1, false);
            return false;
        }
    }

    for (uint32_t i = 0; i < sizeof(spell->m_effect) / sizeof(spell->m_effect[0]); i++) {
        int32_t effect = spell->m_effect[i];

        if (effect == SPELL_EFFECT_LEARN_SPELL) {
            int32_t learn = spell->m_effectTriggerSpell[i];

            if (!learn) {
                WOWGUID none = { 0 };
                ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), none, nullptr, nullptr, false);

                if (stats) {
                    for (uint32_t j = 0; j < NUM_ITEM_SPELLS; j++) {
                        if (stats->m_spellTrigger[j] == ITEM_SPELL_TRIGGER::ITEM_SPELL_TRIGGER_LEARN_SPELL) {
                            learn = stats->m_spellId[j];
                            break;
                        }
                    }
                }
            }

            if (Units::IsSpellKnown(unit, learn) || Units::IsSpellSuperceded(unit, learn)) {
                SpellRec known;

                if (g_spellDB.GetRecord(learn, &known)) {
                    CGGameUI::DisplayError(ERR_SPELL_ALREADY_KNOWN_S, known.m_name_lang);
                } else {
                    CGGameUI::DisplayError(ERR_SPELL_ALREADY_KNOWN_S, "UNKNOWN");
                }

                return false;
            }
        }

        if (effect == SPELL_EFFECT_SUMMON_PET || effect == SPELL_EFFECT_TAMECREATURE || spell->m_effectAura[i] == SPELL_AURA_MOD_CHARM || spell->m_effectAura[i] == SPELL_AURA_MOD_POSSESS) {
            const WOWGUID* controlled = &unit.Fields().unitFieldCharm;

            if (!*controlled) {
                controlled = &unit.Fields().unitFieldSummon;
            }

            if (*controlled && !(spell->m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_DISMISS_PET_FIRST)) {
                Spell_C_SpellFailed(cast, spell, unit.Fields().unitFieldCharm ? SPELL_FAILED_ALREADY_HAVE_CHARM : SPELL_FAILED_ALREADY_HAVE_SUMMON, -1, -1, false);
                return false;
            }
        }

        if (spell->m_implicitTargetA[i] == SPELL_IMPLICIT_TARGET::TARGET_UNIT_PET || spell->m_implicitTargetB[i] == SPELL_IMPLICIT_TARGET::TARGET_UNIT_PET) {
            const WOWGUID* controlled = &unit.Fields().unitFieldCharm;

            if (!*controlled) {
                controlled = &unit.Fields().unitFieldSummon;
            }

            if (!*controlled) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NO_PET, -1, -1, false);
                return false;
            }

            if (effect == SPELL_EFFECT_LEARN_SPELL) {
                const WOWGUID* pet = &unit.Fields().unitFieldCharm;

                if (!*pet) {
                    pet = &unit.Fields().unitFieldSummon;
                }

                Unit petUnit = Unit::Find(*pet);

                if (petUnit) {
                    int32_t learn = spell->m_effectTriggerSpell[i];
                    int32_t level;

                    if (!Units::GetSpellRequiredLevel(petUnit, learn, &level)) {
                        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_SPELL_UNAVAILABLE, -1, -1, false);
                        return false;
                    }

                    if (Units::IsSpellKnown(petUnit, learn) || Units::IsSpellSuperceded(petUnit, learn)) {
                        CGGameUI::DisplayError(ERR_PET_SPELL_ALREADY_KNOWN_S, spell->m_name_lang);
                        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_DONT_REPORT, -1, -1, false);
                        return false;
                    }
                }
            }
        }
    }

    int32_t reason;

    if (unit.Fields().unitFieldHealth > 0) {
        if ((unit->m_obj->m_type & TYPE_PLAYER) && (static_cast<CGPlayer_C*>(unit.Object())->m_player->m_playerLocalFlags & CGPlayerLocalData::LOCAL_FLAG_UNKNOWN_2)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_SPELL_IN_PROGRESS, -1, -1, false);
            return false;
        }

        if (unit.Fields().unitFieldCharmedby && unit.Fields().unitFieldCharmedby != ClntObjMgrGetActivePlayer() && !Spell_C_CancelsCharm(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CHARMED, -1, -1, false);
            }

            return false;
        }

        if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) && !(spell->m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_STUNNED) && !(spell->m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_NO_CLIENT_FAIL_WHILE_STUNNED_FLEEING_CONFUSED) && !Spell_C_CancelsStun(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_STUNNED, -1, -1, false);
            }

            return false;
        }

        if (spell->m_preventionType == SPELL_PREVENTION_TYPE_SILENCE && (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SILENCED) && !Spell_C_CancelsSilence(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_SILENCED, -1, -1, false);
            }

            return false;
        }

        if (spell->m_preventionType == SPELL_PREVENTION_TYPE_PACIFY && (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PACIFIED) && !Spell_C_CancelsPacify(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PACIFIED, -1, -1, false);
            }

            return false;
        }

        if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_FLEEING) && !(spell->m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_FLEEING) && !(spell->m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_NO_CLIENT_FAIL_WHILE_STUNNED_FLEEING_CONFUSED) && !Spell_C_CancelsFear(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_FLEEING, -1, -1, false);
            }

            return false;
        }

        if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_CONFUSED) && !(spell->m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_CONFUSED) && !(spell->m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_NO_CLIENT_FAIL_WHILE_STUNNED_FLEEING_CONFUSED) && !Spell_C_CancelsConfuse(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CONFUSED, -1, -1, false);
            }

            return false;
        }
    }

    int32_t auraInterrupt = spell->m_auraInterruptFlags;

    if (((auraInterrupt & SpellRec::AuraInterruptFlags::AURA_REQUIRE_UNSHEATHED) && !unit.State().m_appearance->m_sheatheState) || ((spell->m_attributesEx & (SPELL_ATTR1::SPELL_ATTR1_IS_CHANNELLED | SPELL_ATTR1::SPELL_ATTR1_IS_SELF_CHANNELLED)) && (spell->m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_REQUIRE_UNSHEATHED) && !unit.State().m_appearance->m_sheatheState)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_UNSHEATHED, -1, -1, false);
        return false;
    }

    if (((auraInterrupt & SpellRec::AuraInterruptFlags::AURA_REQUIRE_MOUNTED) && (Units::Mount(unit).m_displayId <= 0 || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING))) || ((spell->m_attributesEx & (SPELL_ATTR1::SPELL_ATTR1_IS_CHANNELLED | SPELL_ATTR1::SPELL_ATTR1_IS_SELF_CHANNELLED)) && (spell->m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_REQUIRE_MOUNTED) && !Units::IsMounted(unit))) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_MOUNTED, -1, -1, false);
        return false;
    }

    if (!(spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_ALLOW_WHILE_MOUNTED) && Units::IsMounted(unit) && !Units::MountedCombatAllowed(unit) && !Units::CanAutoDismount(unit)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_MOUNTED, -1, -1, false);
        return false;
    }

    if (!(spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_ALLOW_WHILE_SITTING) && (Units::GetClientStandState(unit) != UNIT_STANDING) && !Units::CanAutoStand(unit)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_STANDING, -1, -1, false);
        return false;
    }

    if ((spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_DAYTIME_ONLY) && !g_clientGameTime.IsDaytime()) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_DAYTIME, -1, -1, false);
        return false;
    }

    if ((spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_NIGHT_ONLY) && g_clientGameTime.IsDaytime()) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_NIGHTTIME, -1, -1, false);
        return false;
    }

    auraInterrupt = spell->m_auraInterruptFlags;
    int32_t channeled = spell->m_attributesEx & (SPELL_ATTR1::SPELL_ATTR1_IS_CHANNELLED | SPELL_ATTR1::SPELL_ATTR1_IS_SELF_CHANNELLED);

    if (((auraInterrupt & SpellRec::AuraInterruptFlags::AURA_REQUIRE_SWIMMING) && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING)) || (channeled && (spell->m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_REQUIRE_SWIMMING) && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING))) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_UNDERWATER, -1, -1, false);
        return false;
    }

    if (((auraInterrupt & SpellRec::AuraInterruptFlags::AURA_REQUIRE_NOT_SWIMMING) && (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING)) || (channeled && (spell->m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_REQUIRE_NOT_SWIMMING) && (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING))) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_ABOVEWATER, -1, -1, false);
        return false;
    }

    if ((channeled && (spell->m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_MOVEMENT_OR_TURN_MASK) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVING_MASK) && !(spell->m_targets & SPELL_TARGET_TYPE::TARGET_FLAG_LOCATION_MASK)) || ((spell->m_interruptFlags & SpellRec::InterruptFlags::INTERRUPT_ON_MOVEMENT) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVING_MASK) && !(spell->m_targets & SPELL_TARGET_TYPE::TARGET_FLAG_LOCATION_MASK) && !(spell->m_attributesExB & SPELL_ATTR2::SPELL_ATTR2_AUTO_REPEAT) && (SpellRec::GetCastTime(spell, unit.Fields().unitFieldPetnumber != 0, 0, 0) || (spell->m_auraInterruptFlags & SpellRec::AuraInterruptFlags::AURA_MOVEMENT_GATE_MASK)))) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_MOVING, -1, -1, false);
        return false;
    }

    if (!Units::CheckShapeshiftRules(unit, spell, &reason) && (reason == 94 || !Units::CanAutoUnshift(unit))) {
        Spell_C_SpellFailed(cast, spell, reason, -1, -1, false);
        return false;
    }

    if (!Units::CheckStealthRules(unit, spell, &reason)) {
        Spell_C_SpellFailed(cast, spell, reason, -1, -1, false);
        return false;
    }

    if ((spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_NOT_IN_COMBAT_ONLY_PEACEFUL) && (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT) && !Units::IgnoresAuraState(unit, spell)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_AFFECTING_COMBAT, -1, -1, false);
        return false;
    }

    if (spell->m_casterAuraState && !Units::HasAuraState(unit, spell->m_casterAuraState) && !Units::IgnoresAuraState(unit, spell)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CASTER_AURASTATE, -1, -1, false);
        return false;
    }

    if (spell->m_excludeCasterAuraState && Units::HasAuraState(unit, spell->m_excludeCasterAuraState) && !Units::IgnoresAuraState(unit, spell)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CASTER_AURASTATE, -1, -1, false);
        return false;
    }

    int32_t casterAura = QuestTextParser::Spell_C_SpellGetSpellIDForDifficulty(spell->m_casterAuraSpell);

    if (casterAura && !Units::HasAuraBySpellId(unit, casterAura) && !Units::IgnoresAuraState(unit, spell)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CASTER_AURASTATE, -1, -1, false);
        return false;
    }

    int32_t excludeCasterAura = QuestTextParser::Spell_C_SpellGetSpellIDForDifficulty(spell->m_excludeCasterAuraSpell);

    if (excludeCasterAura && Units::HasAuraBySpellId(unit, excludeCasterAura) && !Units::IgnoresAuraState(unit, spell)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CASTER_AURASTATE, -1, -1, false);
        return false;
    }

    if (spell->m_minFactionID && GetRepListRepValue(spell->m_minFactionID) < CGReputationInfo::m_reactionThresholds[spell->m_minReputation]) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_REPUTATION, -1, -1, false);
        return false;
    }

    if (spell->m_requiredAreasID > 0) {
        AreaTableRec* area = CGGameUI::GetCurrentSubzoneRec();

        if (!area) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_INCORRECT_AREA, -1, -1, false);
            return false;
        }

        int32_t group = spell->m_requiredAreasID;
        int32_t checked;

        if (!Units::IsAreaInAreaGroup(area->m_ID, group, &checked)) {
            if (checked == 1) {
                AreaGroupRec* groupRec = g_areaGroupDB.GetRecord(group);

                if (groupRec) {
                    Spell_C_SpellFailed(cast, spell, SPELL_FAILED_REQUIRES_AREA, groupRec->m_areaID[0], -1, false);
                    return false;
                }
            }

            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_INCORRECT_AREA, -1, -1, false);
            return false;
        }
    }

    if (spell->m_attributes & (SPELL_ATTR0::SPELL_ATTR0_ONLY_INDOORS | SPELL_ATTR0::SPELL_ATTR0_ONLY_OUTDOORS)) {
        if (Units::IsOutdoors(unit)) {
            if (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_ONLY_INDOORS) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_INDOORS, -1, -1, false);
                return false;
            }
        } else if (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_ONLY_OUTDOORS) {
            Spell_C_SpellFailed(cast, spell, SpellRec::HasAura(spell, SPELL_AURA_MOUNTED) ? SPELL_FAILED_NO_MOUNTS_ALLOWED : SPELL_FAILED_ONLY_OUTDOORS, -1, -1, false);
            return false;
        }
    }

    if ((spell->m_attributesExD & SPELL_ATTR4::SPELL_ATTR4_ONLY_FLYING_AREAS) && !static_cast<CGPlayer_C*>(unit.Object())->IsInFlyableZone(!(spell->m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_IGNORES_COLD_WEATHER_FLYING_REQUIREMENT))) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_HERE, -1, -1, false);
        return false;
    }

    int32_t mapId = CGGameUI::m_iCurrentMapID;
    MapRec* current;

    if ((spell->m_attributesExC & SPELL_ATTR3::SPELL_ATTR3_ONLY_BATTLEGROUNDS)
        && (current = g_mapDB.GetRecord(mapId)) != nullptr
        && current->m_instanceType != MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_PVP_BATTLEFIELD) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_BATTLEGROUNDS, -1, -1, false);
        return false;
    }

    if ((spell->m_attributesExF & SPELL_ATTR6::SPELL_ATTR6_NOT_IN_RAID_INSTANCES)
        && (current = g_mapDB.GetRecord(mapId)) != nullptr
        && current->m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_RAID_DUNGEON) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_IN_RAID_INSTANCE, -1, -1, false);
        return false;
    }

    if ((spell->m_attributesExB & SPELL_ATTR2::SPELL_ATTR2_NO_ACTIVE_PETS) && (unit->m_obj->m_type & TYPE_PLAYER) && (Units::GetActivePlayerFieldBytes0(unit) & CGPlayerLocalData::LOCAL_FLAG_ACTIVE_PET)) {
        Spell_C_PetTameFailure(PET_TAME_FAILURE::PET_TAME_TOO_MANY);
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_DONT_REPORT, -1, -1, false);
        return false;
    }

    return true;
}

void Units::InsertSortedAura(Unit unit, uint32_t sortedAurasIndex, uint32_t auraSlot, int32_t sortedAurasSlot) {
    STORM_ASSERT(auraSlot < Units::GetAuraCount(unit));
    STORM_ASSERT(static_cast<uint32_t>(sortedAurasSlot) < unit.State().m_auras->m_sorted[sortedAurasIndex].Count());

    AuraData* aura = auraSlot < Units::GetAuraCount(unit) ? &unit.State().m_auras->m_data[auraSlot] : nullptr;
    WOWGUID player = ClntObjMgrGetActivePlayer();
    TSCGrowableArray<SortedAuraInfo, 16>& sorted = unit.State().m_auras->m_sorted[sortedAurasIndex];

    if (sortedAurasSlot) {
        if (CGSpellBook::IsAuraCaster(player, &aura->m_creator)) {
            int32_t i = sortedAurasSlot - 1;

            for (; i >= 0; i--) {
                uint32_t otherIndex = sorted[i].m_auraIndex;
                AuraData* other = otherIndex < Units::GetAuraCount(unit) ? &unit.State().m_auras->m_data[otherIndex] : nullptr;

                if (CGSpellBook::IsAuraCaster(player, &other->m_creator)) {
                    break;
                }

                sorted[i + 1] = sorted[i];
            }

            sortedAurasSlot = i + 1;
        } else if (CGSpellBook::CanApplyAura(aura)) {
            int32_t i = sortedAurasSlot - 1;

            for (; i >= 0; i--) {
                AuraData* other = Units::GetAura(unit, sorted[i].m_auraIndex);

                if (CGSpellBook::IsAuraCaster(player, &other->m_creator) || CGSpellBook::CanApplyAura(other)) {
                    break;
                }

                sorted[i + 1] = sorted[i];
            }

            sortedAurasSlot = i + 1;
        }
    }

    sorted[sortedAurasSlot].m_auraIndex = auraSlot;
    sorted[sortedAurasSlot].m_spellId = aura->m_spellId;
}

void Units::SortAuras(Unit unit) {
    if (!unit.State().m_auras) {
        // Port: no slot, nothing to sort.
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SORTED_AURAS_VALID;
        return;
    }

    for (uint32_t list = 0; list < 2; list++) {
        TSCGrowableArray<SortedAuraInfo, 16>& sorted = unit.State().m_auras->m_sorted[list];
        uint32_t i = 0;

        while (i < Units::GetAuraCount(unit) && sorted[i].m_spellId) {
            AuraData& aura = unit.State().m_auras->m_data[sorted[i].m_auraIndex];

            if (aura.m_spellId == sorted[i].m_spellId && (aura.m_flags & AURA_FLAG_EFFECT_MASK)) {
                i++;
                continue;
            }

            uint32_t last = Units::GetAuraCount(unit) - 1;

            if (i < last) {
                memcpy(&sorted[i], &sorted[i + 1], sizeof(SortedAuraInfo) * (last - i));
            }

            sorted[last].m_auraIndex = 256;
            sorted[last].m_spellId = 0;
        }
    }

    SpellRec spell;

    for (uint32_t index = Units::GetAuraCount(unit); index; ) {
        index--;

        AuraData* aura = index < Units::GetAuraCount(unit) ? &unit.State().m_auras->m_data[index] : nullptr;

        if (!aura->m_spellId || !(aura->m_flags & AURA_FLAG_EFFECT_MASK) || !g_spellDB.GetRecord(aura->m_spellId, &spell)) {
            continue;
        }

        if (!CGSpellBook::CanShowAura(&spell, &aura->m_creator, (unit.State().m_auras->m_data[index].m_flags & AURA_FLAG_SELF_CAST) != 0)) {
            continue;
        }

        for (uint32_t j = 0; j < Units::GetAuraCount(unit); j++) {
            if (unit.State().m_auras->m_sorted[0][j].m_spellId <= 0) {
                Units::InsertSortedAura(unit, 0, index, j);
                break;
            }

            if (unit.State().m_auras->m_sorted[0][j].m_spellId == aura->m_spellId && unit.State().m_auras->m_sorted[0][j].m_auraIndex == index) {
                break;
            }
        }

        if ((!(aura->m_flags & AURA_FLAG_HARMFUL) && CGSpellBook::FindRaidBuff(aura->m_spellId)) || ((aura->m_flags & AURA_FLAG_HARMFUL) && CGSpellBook::FindRaidDispel(spell.m_dispelType))) {
            for (uint32_t j = 0; j < Units::GetAuraCount(unit); j++) {
                if (unit.State().m_auras->m_sorted[1][j].m_spellId <= 0) {
                    Units::InsertSortedAura(unit, 1, index, j);
                    break;
                }

                if (unit.State().m_auras->m_sorted[1][j].m_spellId == aura->m_spellId && unit.State().m_auras->m_sorted[1][j].m_auraIndex == index) {
                    break;
                }
            }
        }
    }

    unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SORTED_AURAS_VALID;
}

uint32_t Units::GetSortedAuraSlot(Unit unit, int32_t index, const char* name, const char* rank, uint32_t filter) {
    if (index < 0 && !name) {
        return 0xFFFFFFFF;
    }

    if (!(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SORTED_AURAS_VALID)) {
        Units::SortAuras(unit);
    }

    WOWGUID player = ClntObjMgrGetActivePlayer();
    bool helpful = filter & BUFF_FILTER_HELPFUL;
    bool playerOnly = (filter & BUFF_FILTER_PLAYER) != 0;
    int32_t found = 0;

    if (!Units::GetAuraCount(unit)) {
        return 0xFFFFFFFF;
    }

    TSCGrowableArray<SortedAuraInfo, 16>& sorted = unit.State().m_auras->m_sorted[(filter & BUFF_FILTER_RAID) != 0];

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        uint32_t auraIndex = sorted[i].m_auraIndex;
        AuraData* aura = auraIndex < Units::GetAuraCount(unit) ? &unit.State().m_auras->m_data[auraIndex] : nullptr;

        if (!aura || !aura->m_spellId || helpful != !(aura->m_flags & AURA_FLAG_HARMFUL)) {
            continue;
        }

        if (playerOnly && !CGSpellBook::IsAuraCaster(player, &aura->m_creator)) {
            continue;
        }

        if ((aura->m_flags & AURA_FLAG_CANCELABLE) ? (filter & BUFF_FILTER_NOT_CANCELABLE) : (filter & BUFF_FILTER_CANCELABLE)) {
            continue;
        }

        if (index >= 0) {
            if (index == found) {
                return auraIndex;
            }

            found++;
            continue;
        }

        SpellRec spell;

        if (g_spellDB.GetRecord(Units::GetAuraSpellId(unit, auraIndex), &spell) && !SStrCmpUTF8I(name, spell.m_name_lang, STORM_MAX_STR) && (!rank || !SStrCmpUTF8I(rank, spell.m_nameSubtext_lang, STORM_MAX_STR))) {
            return auraIndex;
        }
    }

    return 0xFFFFFFFF;
}

void Units::ReleaseAurasBySpell(Unit unit, int32_t spellId) {
    CEffect* effect = Units::Effects(unit).m_auraEffects;

    while (effect) {
        CEffect* next = effect->m_next;

        if (effect->m_spellId == static_cast<uint32_t>(spellId)) {
            unit->m_fade->m_skipMountAlpha = effect->m_kitRec && (effect->m_kitRec->m_flags & SpellVisualKitRec::KIT_FLAGS::SKIP_MOUNT_ALPHA);
            effect->Release();
        }

        effect = next;
    }
}

float Units::GetSpellChanceToCrit(Unit unit) {
    float base = GetGameTableValue(GAME_TABLE_CHANCE_TO_SPELL_CRIT_BASE, 0, unit.Fields().classId - 1);
    float ratio = GetGameTableValue(GAME_TABLE_CHANCE_TO_SPELL_CRIT, unit.Fields().unitFieldLevel - 1, unit.Fields().classId - 1);

    if (ratio == 0.0f) {
        return 0.0f;
    }

    int32_t intellect = unit.Fields().unitFieldStat[STAT_INTELLECT];
    return (ratio * (intellect < 0 ? 0 : intellect) + base) * 100.0f;
}

void Units::OnAuraRemoved(Unit unit, uint32_t index, uint8_t harmful, AuraData* aura, int32_t spellId) {
    SpellRec spell;
    memset(&spell, 0, sizeof(spell));
    g_spellDB.GetRecord(spellId, &spell);
    Units::RemoveAuraEffect(unit, index, &spell);

    if (Units::IsActivePlayer(unit)) {
        CGActionBar::OnAuraChanged(spellId);

        if (CGSpellBook::IsTrackingSpell(spellId)) {
            CGMinimapFrame::SetTrackingSpell(0);
        }

        if (CGSpellBook::IsShapeshiftSpell(spellId) && !SpellRec::HasAura(&spell, SPELL_AURA_MOD_SHAPESHIFT)) {
            FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_SHAPESHIFT_FORM, nullptr);
        }
    }

    UnitCombatLogAuraAddedOrRemoved(unit, aura, &spell, harmful, 0);
}

void Units::OnAuraAdded(Unit unit, uint32_t index, uint8_t harmful, AuraData* aura, int32_t spellId) {
    SpellRec spell;
    memset(&spell, 0, sizeof(spell));
    g_spellDB.GetRecord(spellId, &spell);
    Units::AddAuraEffect(unit, index, &spell);
    UnitCombatLogAuraAddedOrRemoved(unit, aura, &spell, harmful, 1);

    if (Units::IsActivePlayer(unit)) {
        CGActionBar::OnAuraChanged(spellId);

        if (spellId != CGMinimapFrame::s_trackingSpell && CGSpellBook::IsTrackingSpell(spellId)) {
            CGMinimapFrame::SetTrackingSpell(spellId);
        }

        if (CGSpellBook::IsShapeshiftSpell(spellId) && !SpellRec::HasAura(&spell, SPELL_AURA_MOD_SHAPESHIFT)) {
            FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_SHAPESHIFT_FORM, nullptr);
        }
    }
}

void Units::AuraVisionUpdated(Unit unit, uint8_t vision) {
    bool changed = false;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        SpellRec spell;

        if (!g_spellDB.GetRecord(unit.State().m_auras->m_data[i].m_spellId, &spell)) {
            continue;
        }

        int32_t requiredAuraVisionBitmask = static_cast<int32_t>(GetRequiredAuraVisionBitmask(&spell));
        STORM_ASSERT((requiredAuraVisionBitmask >= 0) && (requiredAuraVisionBitmask <= 0xFF));

        if (!(static_cast<uint8_t>(requiredAuraVisionBitmask) & vision)) {
            continue;
        }

        CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

        STORM_ASSERT(player);

        if (static_cast<uint8_t>(requiredAuraVisionBitmask) & player->m_player->m_auraVision) {
            Units::AddAuraEffect(unit, i, &spell);
        } else {
            Units::RemoveAuraEffect(unit, i, &spell);
        }

        changed = true;
    }

    if (changed) {
        Script_SendUniqueSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_AURA);
    }
}

void Units::ScanAuraSpellsOnDisplayUpdate(Unit unit) {
    SpellRec spell;

    for (uint32_t i = Units::GetAuraCount(unit); i; ) {
        i--;

        int32_t spellId = unit.State().m_auras->m_data[i].m_spellId;

        if (spellId && g_spellDB.GetRecord(spellId, &spell)) {
            Units::AddAuraEffect(unit, i, &spell);
        }
    }
}

void Units::AddAuraEffect(Unit unit, uint32_t index, const SpellRec* spell) {
    uint32_t count = Units::GetAuraCount(unit);

    if (index >= count) {
        return;
    }

    int32_t spellId = unit.State().m_auras->m_data[index].m_spellId;
    bool hasSpell = spell != nullptr;

    if (unit.State().m_auras->m_handItemSpellIds[index]) {
        if (!hasSpell) {
            goto store;
        }

        if (unit.State().m_auras->m_handItemSpellIds[index] == static_cast<uint32_t>(spell->m_ID)) {
            return;
        }

        SpellRec current;

        if (g_spellDB.GetRecord(unit.State().m_auras->m_handItemSpellIds[index], &current) && current.m_spellPriority > spell->m_spellPriority) {
            return;
        }
    }

    if (hasSpell) {
        uint32_t mask = GetRequiredAuraVisionBitmask(spell);

        if (mask) {
            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            if (!player || !(static_cast<uint8_t>(mask) & player->m_player->m_auraVision)) {
                return;
            }
        }
    }

store:
    unit.State().m_auras->m_handItemSpellIds[index] = spellId;

    if (!hasSpell) {
        return;
    }

    const int32_t* visualIds = spell->m_spellVisualID;

    if (!visualIds) {
        return;
    }

    if (Units::IsActivePlayer(unit)) {
        for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            switch (spell->m_effectAura[i]) {
                case SPELL_AURA_FAR_SIGHT:
                    CGWorldFrame::GetActiveCamera()->SetTelescope(spell->m_effectMiscValue[i]);
                    break;

                case SPELL_AURA_CHANGE_MODEL_FOR_ALL_HUMANOIDS:
                    EnumVisibleForAuraEffect(spell, spell->m_effectMiscValue[i], spell->m_effectMiscValueB[i]);
                    break;

                case SPELL_AURA_SCREEN_EFFECT:
                    CGWorldFrame::UpdateScreenEffect();
                    break;

                case SPELL_AURA_ABILITY_IGNORE_AURASTATE:
                case SPELL_AURA_MOD_IGNORE_SHAPESHIFT:
                    CGSpellBook::UpdateUsable();
                    break;

                case SPELL_AURA_X_RAY:
                    CGPlayer_C::UpdateXRayVision(spell);
                    break;

                default:
                    break;
            }
        }
    }

    for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
        if (spell->m_effectAura[i] == SPELL_AURA_MOUNTED) {
            CGSpellBook::SendCompanionUpdate(COMPANION_TYPE_MOUNT);

            if (visualIds[0]) {
                SpellVisualRec* visual = g_spellVisualDB.GetRecord(visualIds[0]);
                SpellVisualKitRec* kit = visual ? g_spellVisualKitDB.GetRecord(visual->m_stateKit) : nullptr;

                if (kit && kit->m_animID >= 0) {
                    Units::SetMountAnimBehaviorId(unit, kit->m_animID);
                }
            }
        } else if (spell->m_effectAura[i] == SPELL_AURA_INITIALIZE_IMAGES) {
            WOWGUID guid = unit->m_obj->m_guid;
            CGGameUI::UnitNameUpdate(guid);
        }
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (Units::GetControllingPlayer(unit) == player || Units::IsActivePlayer(unit)) {
        for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            if (spell->m_effectAura[i] == SPELL_AURA_PERIODIC_TRIGGER_SPELL_FROM_CLIENT) {
                int32_t period = spell->m_effectAuraPeriod[i];
                Spell_C_ModifySpellValue(spell, period, SPELLMOD_ACTIVATION_TIME);
                Spell_C_AddPeriodicClientTrigger(unit->m_obj->m_guid, spell->m_ID, spell->m_effectTriggerSpell[i], period);
            }
        }
    }

    const SpellVisualRec* visual = GetSpellVisual(spell);

    if (!visual) {
        NewerVisuals::AuraStart(unit, spell, unit.State().m_auras->m_data[index].m_creator);
        return;
    }

    if (visual->m_hasMissile) {
        for (CMissile* missile = Units::Effects(unit).m_missileList; missile; missile = missile->m_next) {
            if (missile->m_spellID == static_cast<uint32_t>(spellId)) {
                return;
            }
        }
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_stateKit);

    if (!kit) {
        return;
    }

    for (uint32_t i = 0; i < NUM_SPELL_VISUAL_CHAR_PROCS; i++) {
        if (kit->m_charProc[i] == SPELL_VISUAL_CHAR_PROC_FREEZE_ANIMATION && !unit->m_worldModel->IsLoaded(0, 0)) {
            unit.State().m_spells.m_pendingModelAuraSpellId = spell->m_ID;
            goto handItems;
        }
    }

    {
        PlaySpellVisuaKitData data(spell, kit, SPELL_VISUAL_KIT_STATE);
        data.m_someGUID = unit.State().m_auras->m_data[index].m_creator;
        unit->PlaySpellVisualKit(data);
    }

handItems:
    if (visual->m_flags & SPELL_VISUAL_FLAG_HAND_EFFECTS_ACT_LIKE_ITEMS) {
        Units::ShowHandItemSpellEffects(unit, TRUE, TRUE);
    }
}

void Units::RemoveAuraEffect(Unit unit, uint32_t index, const SpellRec* spell) {
    uint32_t count = Units::GetAuraCount(unit);

    if (index >= count) {
        return;
    }

    if (Units::IsActivePlayer(unit)) {
        for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            switch (spell->m_effectAura[i]) {
                case SPELL_AURA_FAR_SIGHT:
                    CGWorldFrame::GetActiveCamera()->SetTelescope(0);
                    break;

                case SPELL_AURA_MOUNTED: {
                    CGSpellBook::SendCompanionUpdate(COMPANION_TYPE_MOUNT);

                    if (spell->m_spellVisualID[0]) {
                        SpellVisualRec* visual = g_spellVisualDB.GetRecord(spell->m_spellVisualID[0]);

                        if (visual) {
                            SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_stateKit);

                            if (kit && kit->m_animID >= 0 && Units::Mount(unit).m_animBehaviorId == kit->m_animID) {
                                Units::SetMountAnimBehaviorId(unit, ANIM_MOUNT);
                            }
                        }
                    }

                    break;
                }

                case SPELL_AURA_CHANGE_MODEL_FOR_ALL_HUMANOIDS:
                    EnumVisibleForAuraEffect(spell, 0, 0);
                    break;

                case SPELL_AURA_SCREEN_EFFECT:
                    CGWorldFrame::UpdateScreenEffect();
                    break;

                case SPELL_AURA_ABILITY_IGNORE_AURASTATE:
                case SPELL_AURA_MOD_IGNORE_SHAPESHIFT:
                    CGSpellBook::UpdateUsable();
                    break;

                case SPELL_AURA_X_RAY:
                    CGPlayer_C::UpdateXRayVision(spell);
                    break;

                case SPELL_AURA_OPEN_STABLE:
                    CGStableInfo::CloseStables(true);
                    break;

                default:
                    break;
            }
        }
    }

    for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
        if (spell->m_effectAura[i] == SPELL_AURA_INITIALIZE_IMAGES) {
            WOWGUID guid = unit->m_obj->m_guid;
            CGGameUI::UnitNameUpdate(guid);
        }
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (Units::GetControllingPlayer(unit) == player || Units::IsActivePlayer(unit)) {
        for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            if (spell->m_effectAura[i] == SPELL_AURA_PERIODIC_TRIGGER_SPELL_FROM_CLIENT) {
                Spell_C_RemovePeriodicClientTrigger(unit->m_obj->m_guid, spell->m_ID);
            }
        }
    }

    if (!unit.State().m_auras->m_handItemSpellIds[index]) {
        return;
    }

    Units::ReleaseAurasBySpell(unit, unit.State().m_auras->m_handItemSpellIds[index]);

    float alpha = unit->GetBaseAlpha();
    uint32_t time = 1000;

    if (Units::Effects(unit).m_auraEffects) {
        alpha *= Units::Effects(unit).m_auraEffects->m_alpha;

        if (Units::Effects(unit).m_auraEffects->m_fadeTime) {
            time = Units::Effects(unit).m_auraEffects->m_fadeTime;
        }
    }

    unit->DoFade(alpha, time);

    uint32_t auraSpellId = unit.State().m_auras->m_handItemSpellIds[index];

    for (CEffect* effect = Units::Effects(unit).m_procEffects; effect; ) {
        CEffect* next = effect->m_next;

        if (effect->m_spellId == auraSpellId) {
            effect->Release();
        }

        effect = next;
    }

    // What a newer visual shows ends below, by its own rule: on this unit, the spell may also show what another one
    // still channels on it.
    if (!NewerVisuals::Of(spell)) {
        unit->ClearSpellEffect(unit.State().m_auras->m_handItemSpellIds[index], 1);
    }

    const SpellVisualRec* visual = GetSpellVisual(spell);

    if (visual) {
        SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_stateDoneKit);

        if (kit) {
            PlaySpellVisuaKitData data(nullptr, kit, SPELL_VISUAL_KIT_STATE_DONE);
            unit->PlaySpellVisualKit(data);
        }
    } else {
        bool last = true;

        for (uint32_t i = 0; i < count; i++) {
            last = last && (i == index || unit.State().m_auras->m_handItemSpellIds[i] != auraSpellId);
        }

        NewerVisuals::AuraEnd(unit, spell, unit.State().m_auras->m_data[index].m_creator, last);
    }

    unit.State().m_auras->m_handItemSpellIds[index] = 0;
}

void Units::SetUICastingSpell(Unit unit, int32_t spellId, const WOWGUID& target, int32_t castTime) {
    UnitCast& cast = Units::MakeCast(unit);
    cast.m_castingSpellId = spellId;
    cast.m_castingObject = target;
    cast.m_castStartTime = FrameTime::s_curTimeMs;
    cast.m_castEndTime = castTime + FrameTime::s_curTimeMs;

    int32_t arenaIndex;

    if (unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget || CGBattlefieldInfo::GetArenaOpponentIndex(unit->m_obj->m_guid, &arenaIndex)) {
        SpellRec spell;

        if (g_spellDB.GetRecord(spellId, &spell)) {
            Units::ProcessCastNotInterruptible(unit, &spell);
        }
    }

    Units::ClearUIChannel(unit);
}

void Units::SetUIChannelSpell(Unit unit, int32_t spellId, int32_t duration) {
    UnitCast& cast = Units::MakeCast(unit);
    cast.m_channelSpellId = spellId;
    cast.m_channelStartTime = FrameTime::s_curTimeMs;
    cast.m_channelEndTime = duration + FrameTime::s_curTimeMs;

    int32_t arenaIndex;

    if (unit->m_obj->m_guid == CGGameUI::m_lockedTarget || unit->m_obj->m_guid == CGGameUI::m_focusTarget || CGBattlefieldInfo::GetArenaOpponentIndex(unit->m_obj->m_guid, &arenaIndex)) {
        SpellRec spell;

        if (g_spellDB.GetRecord(spellId, &spell)) {
            Units::ProcessCastNotInterruptible(unit, &spell);
        }
    }

    Units::ResetUICastingSpell(unit);
}

void Units::OnChannelSpellChanged(Unit unit, int32_t oldSpell) {
    if (oldSpell) {
        NewerVisuals::ChannelEnd(unit, oldSpell);
        Units::ReleaseAurasBySpell(unit, oldSpell);

        float alpha = unit->GetBaseAlpha();
        uint32_t time = 1000;

        if (Units::Effects(unit).m_auraEffects) {
            alpha *= Units::Effects(unit).m_auraEffects->m_alpha;

            if (Units::Effects(unit).m_auraEffects->m_fadeTime) {
                time = Units::Effects(unit).m_auraEffects->m_fadeTime;
            }
        }

        unit->DoFade(alpha, time);
        Units::ReleaseEffectsBySpell(unit, oldSpell);
        unit->ClearSpellEffect(oldSpell, 1);

        if (Units::Effects(unit).m_fishingLineEffect) {
            Units::Effects(unit).m_fishingLineEffect->Release();
            unit.State().m_effects->m_fishingLineEffect = nullptr;
        }

        for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
            if (unit.State().m_auras->m_handItemSpellIds[i] && unit.State().m_auras->m_handItemSpellIds[i] == static_cast<uint32_t>(oldSpell)) {
                unit.State().m_auras->m_handItemSpellIds[i] = 0;
            }
        }
    }

    if (unit.Fields().unitChannelSpell) {
        Units::UpdateChannelEffects(unit);
        return;
    }

    SpellRec spell;

    if (g_spellDB.GetRecord(oldSpell, &spell) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL) && Units::IsActiveMoverTracking(unit, 2)) {
        Units::ClearTrackingTarget(unit, false, true);
    }

    unit->ClearSpellEffect(oldSpell, 1);

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    // WoWFix335 missing-pre-cast-animation: original ends with UpdateBaseAnimation(0, -1)
}

void Units::HandleSpellEventSound(Unit unit) {
    if (!unit.State().m_spells.m_castSpellId) {
        return;
    }

    SpellRec spell;

    if (!g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spell)) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "NOSPELLIDFOUND|%d", unit.State().m_spells.m_castSpellId);
        return;
    }

    SpellVisualRec visualRec;
    const SpellVisualRec* visual = unit->GetAppropriateSpellVisual(&spell, visualRec, 0, 0);

    if (!visual) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "SPELLVISUALIDNOTFOUND|%d", spell.m_spellVisualID[0]);
        return;
    }

    if (visual->m_animEventSoundID) {
        C3Vector position = unit->GetPosition();
        position.z += 1.0f;
        SI2::PlaySoundKit(visual->m_animEventSoundID, &position, nullptr, nullptr, 0, nullptr, 1, 0);
    }
}

BOOL UnitBase::PlaySpellVisualKit_DelayLightningEffects(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, WOWGUID guid, BOOL playAnim, BOOL harmful, BOOL skipBeamWait, int32_t lightningAttachment, uint32_t unusedFlags, const SpellVisualRec* visual) {
    Unit unit = Unit::Of(object);

    if (!spell || !visual || !Spell_C_SpellVisualHasChainEffect(visual) || skipBeamWait || !(kit->m_flags & SpellVisualKitRec::KIT_FLAGS::WAIT_FOR_BEAM_ACTIVATION)) {
        return FALSE;
    }

    Units::DelaySpellVisualKit(unit, spell->m_ID, kit->m_ID, type, position, guid, playAnim, harmful, lightningAttachment, DelayedSpellVisualKit::ACTIVATION_TYPE::WAIT_FOR_BEAM, FrameTime::s_curTimeMs + DelayedSpellVisualKit::TIMING::BEAM_WAIT_TIMEOUT_MS);
    return TRUE;
}

void UnitBase::PlaySpellVisualKit_HandleWeapons(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, const C3Vector* position, WOWGUID guid, uint32_t fadeTime, uint32_t flags, void (*callback)(CM2Model*, uint32_t, uint32_t, int32_t, uint32_t, uint64_t), BOOL* hasEffect) {
    Unit unit = Unit::Of(object);

    int32_t spellId = 0;

    if (spell) {
        spellId = spell->m_ID;
    }

    SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(kit->m_leftWeaponEffect);

#if defined(WOWDECOMP_ASSERTIONS)
    if (effectName) {
        STORM_ASSERT(Units::GetModelData(unit));
    }
#endif

    if (effectName && !(Units::GetModelData(unit)->flags & CreatureModelDataRec::MODEL_FLAGS::NO_ATTACHED_WEAPONS)) {
        if (!spell || !(spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_DO_NOT_SHEATH)) {
            Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
        }

        unit->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_HANDL, 0, spellId, kit, effectName, &flags, callback, position, guid, fadeTime, nullptr);
        *hasEffect = TRUE;
    }

    effectName = g_spellVisualEffectNameDB.GetRecord(kit->m_rightWeaponEffect);

#if defined(WOWDECOMP_ASSERTIONS)
    if (effectName) {
        STORM_ASSERT(Units::GetModelData(unit));
    }
#endif

    if (effectName && !(Units::GetModelData(unit)->flags & CreatureModelDataRec::MODEL_FLAGS::NO_ATTACHED_WEAPONS)) {
        if (!spell || !(spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_DO_NOT_SHEATH)) {
            Units::SetSheatheState(unit, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);
        }

        unit->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_HANDR, 0, spellId, kit, effectName, &flags, callback, position, guid, fadeTime, nullptr);
        *hasEffect = TRUE;
    }
}

static BOOL IsWoundAnim(int32_t animId) {
    AnimationDataRec* anim = g_animationDataDB.GetRecord(animId);
    return anim && anim->m_behaviorID >= ANIM_STAND_WOUND && anim->m_behaviorID <= ANIM_COMBAT_CRITICAL;
}

void UnitBase::PlaySpellVisualKit_PlayAnims(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, BOOL playAnim, BOOL harmful, WOWGUID guid, uint32_t effectFadeTime, const SpellVisualRec* visual, uint32_t effectFlags, BOOL hasEffect) {
    Unit unit = Unit::Of(object);

    int32_t spellId = 0;

    if (spell) {
        spellId = spell->m_ID;
    }

    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED;

    if (spell && (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) && (type == SPELL_VISUAL_KIT_PRECAST || type == SPELL_VISUAL_KIT_CAST)) {
        Units::SetSheatheState(unit, WEAPONMODE_RANGEDMODE, TRUE, FALSE);
    }

    if (playAnim) {
        uint8_t playbackFlags = ANIM_PLAY_FLAGS::PLAY_NONE;

        if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::FORCE_SPECIFIC_ANIMATION) {
            playbackFlags = ANIM_PLAY_FLAGS::PLAY_FORCE_SPECIFIC_ANIMATION;
        }

        if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::BYPASS_ANIMATION_TIERS) {
            playbackFlags |= ANIM_PLAY_FLAGS::PLAY_BYPASS_ANIMATION_TIERS;
        }

        if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL) {
            playbackFlags |= ANIM_PLAY_FLAGS::PLAY_SPECIFIC_WEAPON_SPECIAL;
        }

        if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::DO_NOT_SHEATHE_WEAPON) {
            playbackFlags |= ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON;
        }

        if (spell && (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_DO_NOT_SHEATH)) {
            playbackFlags |= ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON;
        }

        if (visual && static_cast<uint32_t>(visual->m_missileModel) >= SPELL_MISSILE_MODEL_HAND_WEAPON_UNSIGNED_MIN) {
            playbackFlags |= ANIM_PLAY_FLAGS::PLAY_DO_NOT_SHEATHE_WEAPON;
        }

        if ((effectFlags & CEffect::EFFECT_FLAGS::EFFECT_PRECAST) && kit->m_startAnimID >= 0) {
            Units::PlayBaseAnimation(unit, kit->m_startAnimID, playbackFlags);
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_PRECAST_START;
        } else if (kit->m_animID >= 0) {
            SpellVisualKitRec* castKit = visual ? g_spellVisualKitDB.GetRecord(visual->m_castKit) : nullptr;
            bool sameAnim = castKit && castKit->m_animID > 0 && castKit->m_animID == Units::GetCurrentTorsoAnimId(unit);
            bool noCastTime = Units::GetSpellCastingTime(unit, spell) <= 0;
            BOOL holdCast = (effectFlags & CEffect::EFFECT_FLAGS::EFFECT_PRECAST) && !noCastTime && sameAnim;
            BOOL holdChannel = (effectFlags & CEffect::EFFECT_FLAGS::EFFECT_AURA_ANIMATION) && sameAnim;

            if (type == SPELL_VISUAL_KIT_STATE) {
                if (!holdChannel && !hasEffect) {
                    CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
                    WOWGUID owner = unit->m_obj->m_guid;
                    effect->AddAnimKitEffect(spellId, kit, &owner, effectFlags, effectFadeTime);
                    effect->Release();
                }

                int32_t animId = kit->m_animID;

                if (Units::GetCurrentTorsoAnimId(unit) != animId) {
                    if (IsDeadOrDyingAnim(animId)) {
                        Units::PlayBaseAnimation(unit, animId, playbackFlags);
                    }

                    Units::UpdateBaseAnimation(unit, playbackFlags, ANIM_SELECTION_FLAGS::ALL);
                }
            } else if (!(effectFlags & CEffect::EFFECT_FLAGS::EFFECT_PRECAST) || (!noCastTime && !holdCast)) {
                if (IsWoundAnim(kit->m_animID)) {
                    Units::PlayWoundAnimKit(unit, kit->m_animID == ANIM_COMBAT_CRITICAL);
                } else {
                    Units::PlayBaseAnimation(unit, kit->m_animID, playbackFlags);
                }

                if (effectFlags & CEffect::EFFECT_FLAGS::EFFECT_SET_SPECIAL_IDLE) {
                    unit.State().m_animation.m_specialIdleAnim = kit->m_animID;
                }
            }

            if (!hasEffect && (holdCast || holdChannel)) {
                CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
                WOWGUID owner = unit->m_obj->m_guid;
                effect->AddAnimKitEffect(spellId, kit, &owner, effectFlags, effectFadeTime);
                effect->Release();
            }

            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_PRECAST_START;
        }

        if (harmful) {
            Units::PlayWoundAnimKit(unit, 0);
        }
    }

    Units::CreateProceduralEffect(unit, spell, visual, kit, 0, effectFlags, guid);

    if (unit.State().m_weapons.m_pendingWeaponTrailDuration) {
        Units::UpdateWeaponTrails(unit, &unit.State().m_weapons.m_pendingWeaponTrailColor, unit.State().m_weapons.m_pendingWeaponTrailDuration);
        unit.State().m_weapons.m_pendingWeaponTrailDuration = 0;
    }

    if (!(effectFlags & CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND) && kit->m_soundID) {
        CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
        effect->m_flags = effectFlags;
        effect->m_kitRec = kit;
        effect->AddSoundEffect(kit->m_soundID, 0, spellId, position, unit.Object(), effectFadeTime);
        effect->Release();
    }

    if (!hasEffect && kit->m_shakeID > 0) {
        C3Vector objectPosition;
        const C3Vector* shakePosition = position;

        if (!shakePosition) {
            objectPosition = unit->GetPosition();
            shakePosition = &objectPosition;
        }

        SpellVisualsPlayCameraShakeID(kit->m_shakeID, shakePosition);
    }
}

void Units::PlayAnimationOfVisual(Unit unit, uint32_t animId, bool keep) {
    if (IsWoundAnim(animId)) {
        Units::PlayWoundAnimKit(unit, animId == ANIM_COMBAT_CRITICAL);
        return;
    }

    Units::PlayBaseAnimation(unit, animId, ANIM_PLAY_FLAGS::PLAY_NONE);

    if (keep) {
        unit.State().m_animation.m_specialIdleAnim = static_cast<int32_t>(animId);
    }
}

void Units::PlayWoundAnimKit(Unit unit, int32_t crit) {
    if (Units::IsDeadOrAttachmentDying(unit) || !unit->m_worldModel || !unit->m_worldModel->IsLoaded(0, 0) || Units::DoNotPlayWoundAnim(unit)) {
        return;
    }

    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_FREEZE_ANIMATION) {
            return;
        }
    }

    uint32_t animId;
    uint32_t keyBone = unit.State().m_animation.m_splitBone;

    if (crit) {
        animId = ANIM_COMBAT_CRITICAL;
    } else if (unit.State().m_fight.m_combat.m_attacking.m_guid) {
        animId = ANIM_COMBAT_WOUND;
    } else {
        animId = ANIM_STAND_WOUND;

        if (!Units::Mount(unit).m_model && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_LOCOMOTION_MASK) && !unit.State().m_movement->IsSplineFlyerOrHovering() && !Units::IsSitting(unit) && GetAnimBehaviorId(Units::GetCurrentTorsoAnimId(unit)) != ANIM_SIT_GROUND_UP) {
            keyBone = 0xFFFFFFFF;
        }
    }

    if (keyBone == static_cast<uint32_t>(unit.State().m_animation.m_splitBone)) {
        uint32_t sequenceId = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);

        if (IsWeaponReadyAnim(sequenceId) || !sequenceId) {
            keyBone = 0xFFFFFFFF;
        }
    }

    uint32_t resolved = Units::ResolveAnimForModel(unit, animId, nullptr);

    if (unit->m_worldModel->HasSequence(resolved)) {
        Units::SetKeyBoneSequence(unit, unit->m_worldModel, keyBone, resolved, M2_RANDOM_VARIATION, 0, 1.0f, 0, 0, 0);
    }

    Units::UpdateObjectEffectAnimationStates(unit);
}

void Units::TriggerDamageFeedback(Unit unit) {
    if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
        namePlate->TriggerDamageFeedback();
    }
}

int32_t Units::VerifyAttackIconPressed(Unit unit, WOWGUID* target, BOOL useGiven, int32_t checkRange, bool autoTarget, bool showErrors) {
    if (Units::IsDeadOrGhost(unit)) {
        CGPlayer_C* player;

        if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !(player = ClntObjMgrGetActivePlayerObj()) || !player->GetPossessedUnit()) {
            if (showErrors) {
                CGGameUI::DisplayError(ERR_ATTACK_DEAD);
            }

            return 0;
        }
    } else {
        if ((unit->m_obj->m_type & TYPE_PLAYER) && (static_cast<CGPlayer_C*>(unit.Object())->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DISABLE_ATTACKS)) {
            if (showErrors) {
                CGGameUI::DisplayError(ERR_CLIENT_LOCKED_OUT);
            }

            return 0;
        }

        int32_t mechanic;

        if (unit.Fields().unitFieldCharmedby && unit.Fields().unitFieldCharmedby != ClntObjMgrGetActivePlayer()) {
            Spell_C_CancelsCharm(unit, nullptr, &mechanic);

            if (!showErrors) {
                return 0;
            }

            if (!mechanic) {
                CGGameUI::DisplayError(ERR_ATTACK_CHARMED);
                return 0;
            }
        } else {
            uint32_t flags = unit.Fields().unitFieldFlags;

            if (flags & UNIT_FLAGS::UNIT_FLAG_STUNNED) {
                Spell_C_CancelsStun(unit, nullptr, &mechanic);

                if (!showErrors) {
                    return 0;
                }

                if (!mechanic) {
                    CGGameUI::DisplayError(ERR_ATTACK_STUNNED);
                    return 0;
                }
            } else if (flags & UNIT_FLAGS::UNIT_FLAG_PACIFIED) {
                Spell_C_CancelsPacify(unit, nullptr, &mechanic);

                if (!showErrors) {
                    return 0;
                }

                if (!mechanic) {
                    CGGameUI::DisplayError(ERR_ATTACK_PACIFIED);
                    return 0;
                }
            } else if (flags & UNIT_FLAGS::UNIT_FLAG_FLEEING) {
                Spell_C_CancelsFear(unit, nullptr, &mechanic);

                if (!showErrors) {
                    return 0;
                }

                if (!mechanic) {
                    CGGameUI::DisplayError(ERR_ATTACK_FLEEING);
                    return 0;
                }
            } else if (flags & UNIT_FLAGS::UNIT_FLAG_CONFUSED) {
                Spell_C_CancelsConfuse(unit, nullptr, &mechanic);

                if (!showErrors) {
                    return 0;
                }

                if (!mechanic) {
                    CGGameUI::DisplayError(ERR_ATTACK_CONFUSED);
                    return 0;
                }
            } else {
                mechanic = -1;
            }
        }

        if (mechanic != -1) {
            SpellMechanicRec* mechanicRec = g_spellMechanicDB.GetRecord(mechanic);
            CGGameUI::DisplayError(ERR_ATTACK_PREVENTED_BY_MECHANIC_S, mechanicRec ? mechanicRec->m_stateName : "UNKNOWN");
            return 0;
        }

        if (unit.Fields().unitChannelSpell) {
            SpellRec spell;

            if (g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell)) {
                if ((spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_IS_PICKPOCKET) && showErrors) {
                    CGGameUI::DisplayError(ERR_ATTACK_CHANNEL);
                }

                return 0;
            }
        }

        if (Units::IsMounted(unit) && !Units::MountedCombatAllowed(unit) && !Units::CanAutoDismount(unit)) {
            if (showErrors) {
                CGGameUI::DisplayError(ERR_ATTACK_MOUNTED);
            }

            return 0;
        }
    }

    if (!useGiven) {
        bool haveTarget = true;

        if (!*target) {
            *target = CGGameUI::m_lockedTarget;
            haveTarget = static_cast<bool>(*target);
        }

        if (haveTarget) {
            Unit other = Unit::Find(*target);

            if (other && Units::IsFriendly(unit, other)) {
                *target = WOWGUID();
            } else if (*target) {
                CGGameUI::Target(*target);
                *target = CGGameUI::m_lockedTarget;
                goto checkTarget;
            }
        }

        if (autoTarget) {
            TargetNearestEnemy(0, UNIT_TARGET_ENEMY);
        }

        *target = CGGameUI::m_lockedTarget;
    }

checkTarget:
    if (!*target) {
        if (showErrors) {
            CGGameUI::DisplayError(ERR_NO_ATTACK_TARGET);
        }

        return 0;
    }

    if (Units::IsActivePlayer(unit)) {
        CGGameUI::Target(*target);
    }

    Unit other = Unit::Find(*target);

    if (!other) {
        return 0;
    }

    if (Units::IsMounted(unit) && !Units::MountedCombatAllowed(unit) && checkRange) {
        float minRange;
        float maxRange;
        int32_t spellId;

        if (Units::IsActivePlayer(unit) && (spellId = GetModalNextSpell())) {
            Spell_C::GetSpellRange(unit, spellId, &minRange, &maxRange, other.Object());
        } else {
            maxRange = Units::GetMeleeRange(unit, other);
        }

        if (maxRange * maxRange < Units::GetDistanceToPos(unit, other->GetPosition())) {
            if (showErrors) {
                CGGameUI::DisplayError(ERR_OUT_OF_RANGE);
            }

            return 0;
        }
    }

    if (Units::CanAttackNow(unit, other)) {
        return 1;
    }

    if (showErrors) {
        CGGameUI::DisplayError(ERR_INVALID_ATTACK_TARGET);
    }

    return 0;
}

int32_t Units::OnAttackIconPressed(Unit unit, WOWGUID target, BOOL useGiven) {
    WOWGUID previousTarget = CGGameUI::m_lockedTarget;
    int32_t targetChanged = 0;

    if (!Units::VerifyAttackIconPressed(unit, &target, useGiven, 1, true, true)) {
        return 0;
    }

    if (previousTarget != target) {
        targetChanged = 1;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();
    int32_t controlsPet = 0;

    if (player && player->GetTransportGUID() == CGPetInfo::GetPet(0).m_guid) {
        const WOWGUID& charm = player->Fields().unitFieldCharm ? player->Fields().unitFieldCharm : player->Fields().unitFieldSummon;

        if (charm == CGPetInfo::GetPet(0)) {
            controlsPet = 1;
        }
    }

    BOOL isPlayer = (ClntObjMgrGetActivePlayer() == unit->m_obj->m_guid) || controlsPet;
    BOOL petAttack = (CGPetInfo::GetPet(0) == unit->m_obj->m_guid) || controlsPet;

    if (isPlayer) {
        if (((player->m_combatModeFlags & CGPlayer_C::COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_COMBAT) || player->State().m_fight.m_combat.m_attacking) && CGGameUI::m_hasControl) {
            player->SetCombatMode();
        } else {
            player->CombatModeEnter(target, targetChanged, 0);
        }

        if (petAttack) {
            Unit pet = Unit::Find(CGPetInfo::GetPet(0));
            Unit victim = Unit::Find(target);

            if (!pet || !victim || !Units::CanAttackNow(pet, victim)) {
                petAttack = 0;
            }
        }

        if (player->m_obj->m_guid == Units::s_activeMover && Units::HasVehicleTransport(player)) {
            Units::CheckVehicleExitOnCast(player);
        }
    }

    if (petAttack) {
        CGPetInfo::PetAttackTarget(target, useGiven);

        if (CGPetInfo::GetPet(0) == Units::s_activeMover) {
            Unit mover = Unit::Find(Units::s_activeMover);

            if (mover && Units::HasVehicleTransport(mover)) {
                Units::CheckVehicleExitOnCast(mover);
            }
        }
    }

    return 1;
}

bool Units::CheckShapeshiftRules(Unit unit, const SpellRec* spell, int32_t* reason) {
    int32_t form = unit.State().m_appearance->m_shapeshiftSuppressed ? 0 : unit.Fields().shapeshiftForm;

    if (SpellRec::NotUsableInShapeshiftForm(spell, form - 1)) {
        if (!Units::AffectedByAura(unit, SPELL_AURA_MOD_IGNORE_SHAPESHIFT, spell)) {
            *reason = 68;
            return false;
        }

        return true;
    }

    form = unit.State().m_appearance->m_shapeshiftSuppressed ? 0 : unit.Fields().shapeshiftForm;

    if (SpellRec::UsableInShapeshift(spell, form - 1)) {
        return true;
    }

    if (Units::IsShapeShifted(unit)) {
        if (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_NOT_SHAPESHIFTED) {
            if (!Units::AffectedByAura(unit, SPELL_AURA_MOD_IGNORE_SHAPESHIFT, spell)) {
                *reason = 68;
                return false;
            }

            return true;
        }

        form = unit.State().m_appearance->m_shapeshiftSuppressed ? 0 : unit.Fields().shapeshiftForm;
        SpellShapeshiftFormRec* shapeshift = g_spellShapeshiftFormDB.GetRecord(form);

        if (shapeshift && (shapeshift->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_RESTRICT_SPELLS_TO_FORM)) {
            if (!Units::AffectedByAura(unit, SPELL_AURA_MOD_IGNORE_SHAPESHIFT, spell)) {
                *reason = 68;
                return false;
            }

            return true;
        }
    } else if (spell->m_attributesExB & SPELL_ATTR2::SPELL_ATTR2_ALLOW_WHILE_NOT_SHAPESHIFTED_CASTER_FORM) {
        return true;
    }

    if ((spell->m_shapeshiftMask[0] || spell->m_shapeshiftMask[1]) && !Units::AffectedByAura(unit, SPELL_AURA_MOD_IGNORE_SHAPESHIFT, spell)) {
        *reason = 94;
        return false;
    }

    return true;
}

void Units::AddWorldXPGainText(Unit unit, int32_t xpGain) {
    char text[64] = {};
    char label[64];
    SStrCopy(label, FrameScript_GetText("XP", -1, GENDER_NOT_APPLICABLE), sizeof(label));
    SStrPrintf(text, sizeof(text), "%s: %d", label, xpGain);
    PlayerNameCreateText(unit->m_nameDesc, WT_XPGAIN, text, nullptr, nullptr);
}

UnitThreat* UnitThreatHeap::New() {
    uint32_t memHandle;
    void* memory = nullptr;

    if (!ObjectAlloc(this->m_heapId, &memHandle, &memory, false)) {
        return nullptr;
    }

    UnitThreat* threat = memory ? new (memory) UnitThreat : nullptr;
    threat->m_memHandle = memHandle;

    return threat;
}

// Port: the threat list of a unit and whom it attacks are in a box that exists only while one of them holds something.
// A unit without box answers as one with an empty list that attacks nobody. The entity of the unit owns the box when
// there is one; a unit without entity frees it itself.
UnitThreat* Units::FindThreat(Unit unit, const WOWGUID& guid) {
    return unit.State().m_threats ? unit.State().m_threats->m_list.Ptr(guid.GetLow(), CHashKeyGUID(guid.m_guid)) : nullptr;
}

UnitThreats& Units::MakeThreats(Unit unit) {
    if (!unit.State().m_threats) {
        unit.State().m_threats = new UnitThreats();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_THREAT, unit.State().m_threats);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return *unit.State().m_threats;
}

void Units::ReleaseThreatsIfEmpty(Unit unit) {
    if (!unit.State().m_threats || unit.State().m_threats->m_highest || unit.State().m_threats->m_list.m_fulllist.Head()) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_THREAT);
    } else {
        delete unit.State().m_threats;
    }

    unit.State().m_threats = nullptr;
}

bool Units::CalculateThreat(Unit unit, const WOWGUID& guid, uint8_t* status, uint8_t* rawPercent, float* percent, int32_t* threat) {
    UnitThreat* entry = Units::FindThreat(unit, guid);

    if (!Units::GetHighestThreatGuid(unit) || !entry) {
        if (status) {
            *status = entry ? UnitThreat::THREAT_STATUS_LOW : UnitThreat::THREAT_STATUS_NONE;
        }

        if (rawPercent) {
            *rawPercent = 0;
        }

        if (percent) {
            *percent = 0.0f;
        }

        if (threat) {
            *threat = 0;
        }

        return false;
    }

    if (status) {
        *status = entry->m_status;
    }

    if (rawPercent) {
        *rawPercent = entry->m_percent;
    }

    if (percent) {
        if (guid == Units::GetHighestThreatGuid(unit)) {
            *percent = 100.0f;
        } else {
            Unit other = Unit::Find(guid);
            float range;

            if (other && (range = Units::GetMeleeRange(unit, other), range * range >= Units::GetDistanceToPos(unit, other->GetPosition()))) {
                *percent = entry->m_percent * 0.90909088f;
            } else {
                *percent = entry->m_percent * 0.76923078f;
            }
        }
    }

    if (threat) {
        *threat = entry->m_threat;
    }

    return true;
}

void Units::ClearThreatList(Unit unit) {
    UnitThreats* threats = unit.State().m_threats;

    if (!threats || !threats->m_list.m_fulllist.Head()) {
        return;
    }

    UnitThreat* entry;

    while ((entry = threats->m_list.m_fulllist.Head())) {
        WOWGUID target = entry->m_key.m_guid;
        Script_SendUniqueSignal(target, SCRIPT_EVENT_UNIT_THREAT_SITUATION_UPDATE);
        CGGameUI::ThreatMapRemove(unit->m_obj->m_guid, target);
        threats->m_list.Unlink(entry);
        UnitThreatHeap* heap = s_unitThreatPool;
        entry->~UnitThreat();
        ObjectFree(heap->m_heapId, entry->m_memHandle);
    }

    threats->m_highest = WOWGUID();
    Units::ReleaseThreatsIfEmpty(unit);
    Script_SendUniqueSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_THREAT_LIST_UPDATE);
    CGGameUI::UnitTooltipUpdate(unit->m_obj->m_guid);
}

void Units::AddWorldThreatUpdateText(Unit unit, int32_t oldStatus, int32_t newStatus) {
    if (!CGGameUI::m_threatWarningEnabled || !g_threatWorldTextCVar->m_intValue) {
        return;
    }

    if ((oldStatus == UnitThreat::THREAT_STATUS_HIGH && newStatus == UnitThreat::THREAT_STATUS_LOW) || (oldStatus == UnitThreat::THREAT_STATUS_TANKING_INSECURE && newStatus == UnitThreat::THREAT_STATUS_TANKING_SECURE)) {
        return;
    }

    char token[32];
    SStrPrintf(token, sizeof(token), "COMBAT_THREAT_%s_%d", newStatus > oldStatus ? "INCREASE" : "DECREASE", newStatus);
    const char* text = FrameScript_GetText(token, -1, GENDER_NOT_APPLICABLE);

    if (*text) {
        PlayerNameDeleteText(unit->m_nameDesc, WT_THREAT);
        PlayerNameCreateText(unit->m_nameDesc, WT_THREAT, text, nullptr, nullptr);
    }
}

UnitThreat* Units::CreateThreatEntry(Unit unit, const WOWGUID& guid) {
    UnitThreat* entry = Units::FindThreat(unit, guid);

    if (entry) {
        return entry;
    }

    entry = s_unitThreatPool->New();
    entry->m_status = UnitThreat::THREAT_STATUS_LOW;
    entry->m_percent = 0xFF;
    entry->m_threat = 0;
    Units::MakeThreats(unit).m_list.Insert(entry, guid.GetLow(), CHashKeyGUID(guid.m_guid));

    if (guid == ClntObjMgrGetActivePlayer()) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_NEW_ACTIVE_PLAYER_THREAT_ENTRY;
    }

    CGGameUI::ThreatMapAdd(unit->m_obj->m_guid, guid);
    return entry;
}

bool Units::UpdateThreatEntry(Unit unit, UnitThreat* entry, int32_t highestThreat, bool activePlayer) {
    bool changed = false;
    uint8_t percent;

    if (!highestThreat) {
        percent = 100;
    } else if (entry->m_threat <= 0) {
        percent = 0;
    } else {
        int64_t scaled = 100ll * entry->m_threat / highestThreat;
        percent = scaled >= 250 ? 250 : static_cast<uint8_t>(scaled);
    }

    if (percent == entry->m_percent) {
        return changed;
    }

    entry->m_percent = percent;
    uint8_t status = percent < 100 ? UnitThreat::THREAT_STATUS_LOW : UnitThreat::THREAT_STATUS_HIGH;

    if (status != entry->m_status) {
        if (activePlayer) {
            if (s_cvThreatPlaySounds->m_intValue && status == UnitThreat::THREAT_STATUS_HIGH && entry->m_status == UnitThreat::THREAT_STATUS_LOW) {
                SI2::PlayUISound(SOUND_ENTRY_ID_AGGRO_ENTER_WARNING_STATE);
            }

            if (!(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_NEW_ACTIVE_PLAYER_THREAT_ENTRY)) {
                Units::AddWorldThreatUpdateText(unit, entry->m_status, status);
            }
        }

        entry->m_status = status;
        Script_SendUniqueSignal(entry->m_key.m_guid, SCRIPT_EVENT_UNIT_THREAT_SITUATION_UPDATE);
        changed = true;
    }

    if (activePlayer) {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_NEW_ACTIVE_PLAYER_THREAT_ENTRY;
        CGGameUI::UnitTooltipUpdate(unit->m_obj->m_guid);
    }

    return changed;
}

void Units::UpdateThreatStatus(Unit unit) {
    // An entry was found: the unit has its box, and nothing below takes it away.
    const WOWGUID highestGuid = Units::GetHighestThreatGuid(unit);
    UnitThreat* highest = Units::FindThreat(unit, highestGuid);

    if (!highest) {
        return;
    }

    uint8_t status = UnitThreat::THREAT_STATUS_TANKING_SECURE;

    for (UnitThreat* entry = unit.State().m_threats->m_list.m_fulllist.Head(); entry; entry = unit.State().m_threats->m_list.m_fulllist.Next(entry)) {
        if (entry->m_key.m_guid != highestGuid && entry->m_status == UnitThreat::THREAT_STATUS_HIGH) {
            status = UnitThreat::THREAT_STATUS_TANKING_INSECURE;
        }
    }

    if (status != highest->m_status) {
        if (highestGuid == ClntObjMgrGetActivePlayer() && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_NEW_ACTIVE_PLAYER_THREAT_ENTRY)) {
            Units::AddWorldThreatUpdateText(unit, highest->m_status, status);

            if (s_cvThreatPlaySounds->m_intValue) {
                SI2::PlayUISound(SOUND_ENTRY_ID_AGGRO_PULLED_AGGRO);
            }
        }

        highest->m_status = status;
        Script_SendUniqueSignal(highestGuid, SCRIPT_EVENT_UNIT_THREAT_SITUATION_UPDATE);
    }

    if (highestGuid == ClntObjMgrGetActivePlayer()) {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_NEW_ACTIVE_PLAYER_THREAT_ENTRY;
        CGGameUI::UnitTooltipUpdate(unit->m_obj->m_guid);
    }
}

void Units::UpdateThreat(Unit unit, CDataStore* msg, bool highest) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();
    bool highestInList = highest;

    if (highest) {
        SmartGUID highestGuid;
        *msg >> highestGuid;

        // Nobody named for a unit that has no list: nothing to write, and no box to make for it.
        if (highestGuid || unit.State().m_threats) {
            Units::MakeThreats(unit).m_highest = highestGuid;
        }

        if (highestGuid) {
            Units::CreateThreatEntry(unit, Units::GetHighestThreatGuid(unit));
        }
    }

    // An entry takes at least 5 bytes of the packet: a count the packet cannot hold stops at what it holds.
    uint32_t count = msg->clampCount(msg->read<uint32_t>(), 5);
    std::vector<UnitThreat*> entries(count);

    for (uint32_t i = 0; i < count; i++) {
        SmartGUID guid;
        *msg >> guid;
        uint32_t threat;
        msg->Get(threat);
        WOWGUID target = guid;
        UnitThreat* entry = Units::CreateThreatEntry(unit, target);
        STORM_ASSERT(entry);
        entry->m_threat = threat;

        if (guid == Units::GetHighestThreatGuid(unit)) {
            highestInList = true;
        }

        entries[i] = entry;
    }

    bool changed = false;
    const WOWGUID highestGuid = Units::GetHighestThreatGuid(unit);
    UnitThreat* top = Units::FindThreat(unit, highestGuid);

    if (highestGuid && top) {
        int32_t highestThreat = top->m_threat;

        if (highestInList) {
            for (UnitThreat* entry = unit.State().m_threats->m_list.m_fulllist.Head(); entry; entry = unit.State().m_threats->m_list.m_fulllist.Next(entry)) {
                if (entry->m_key.m_guid != highestGuid && Units::UpdateThreatEntry(unit, entry, highestThreat, entry->m_key.m_guid == activePlayer)) {
                    changed = true;
                }
            }
        } else {
            for (uint32_t i = 0; i < count; i++) {
                UnitThreat* entry = entries[i];

                if (entry->m_key.m_guid != highestGuid && Units::UpdateThreatEntry(unit, entry, highestThreat, entry->m_key.m_guid == activePlayer)) {
                    changed = true;
                }
            }
        }
    }

    if (highest || changed) {
        Units::UpdateThreatStatus(unit);
    }

    Units::ReleaseThreatsIfEmpty(unit);
    Script_SendUniqueSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_THREAT_LIST_UPDATE);
}

void Units::RemoveThreat(Unit unit, const WOWGUID& guid) {
    UnitThreat* entry = Units::FindThreat(unit, guid);

    if (!entry) {
        return;
    }

    bool update = false;

    if (guid == unit.State().m_threats->m_highest) {
        unit.State().m_threats->m_highest = WOWGUID();
    } else if (entry->m_status > UnitThreat::THREAT_STATUS_LOW) {
        update = true;
    }

    CGGameUI::ThreatMapRemove(unit->m_obj->m_guid, guid);
    unit.State().m_threats->m_list.Unlink(entry);
    UnitThreatHeap* heap = s_unitThreatPool;
    entry->~UnitThreat();
    ObjectFree(heap->m_heapId, entry->m_memHandle);
    Script_SendUniqueSignal(guid, SCRIPT_EVENT_UNIT_THREAT_SITUATION_UPDATE);

    if (update) {
        Units::UpdateThreatStatus(unit);
    }

    Units::ReleaseThreatsIfEmpty(unit);
    Script_SendUniqueSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_THREAT_LIST_UPDATE);

    if (guid == ClntObjMgrGetActivePlayer()) {
        CGGameUI::UnitTooltipUpdate(unit->m_obj->m_guid);
    }
}

BOOL Packet_ThreatUpdate(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::UpdateThreat(unit, msg, msgId == SMSG_HIGHEST_THREAT_UPDATE);
    } else {
        msg->m_read = msg->m_size;
    }

    return TRUE;
}

BOOL Packet_SMSG_THREAT_REMOVE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        *msg >> guid;
        WOWGUID target = guid;
        Units::RemoveThreat(unit, target);
    } else {
        msg->m_read = msg->m_size;
    }

    return TRUE;
}

BOOL Packet_SMSG_THREAT_CLEAR(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::ClearThreatList(unit);
    }

    return TRUE;
}

BOOL Packet_SMSG_AI_REACTION(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_AI_REACTION);

    WOWGUID guid;
    msg->Get(guid.m_guid);
    uint32_t reaction;
    msg->Get(reaction);
    Unit unit = Unit::Find(guid);

    if (unit) {
        STORM_ASSERT(reaction < NUM_AI_REACTIONS);

        if (reaction == AI_REACT_ALERT) {
            Units::PlayUnitSound(unit, UNITSOUNDTYPE_ALERT, 0);
        } else if (reaction == AI_REACT_HOSTILE) {
            Units::OnAiReaction(unit, AI_REACTION_SOUND_AGGRO);
        }
    }

    return TRUE;
}

BOOL Packet_SMSG_PET_ACTION_SOUND(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_PET_ACTION_SOUND);

    WOWGUID guid;
    msg->Get(guid.m_guid);
    uint32_t action;
    msg->Get(action);
    Unit unit = Unit::Find(guid);

    if (unit) {
        if (action == PET_ACTION_SOUND_ORDER) {
            Units::OnAiReaction(unit, AI_REACTION_SOUND_PET_ORDER);
        } else if (action == PET_ACTION_SOUND_ATTACK) {
            Units::OnAiReaction(unit, AI_REACTION_SOUND_PET_ATTACK);
        }
    }

    return TRUE;
}

void Units::DoPowerRegen(Unit unit, POWER_TYPE powerType, uint32_t elapsed) {
    if (Units::IsActivePlayer(unit) && (static_cast<CGPlayer_C*>(unit.Object())->m_player->m_powerRegenDisabledMask & (1 << powerType))) {
        return;
    }

    bool interrupted = false;

    if (!powerType) {
        if (unit.State().m_power.m_manaRegenInterruptTime) {
            if (static_cast<int32_t>(FrameTime::s_curTimeMs - unit.State().m_power.m_manaRegenInterruptTime) < 0) {
                interrupted = true;
            } else {
                unit.State().m_power.m_manaRegenInterruptTime = 0;
            }
        }

        int32_t channelSpell = unit.Fields().unitChannelSpell;

        if (channelSpell) {
            SpellRec spell;

            if (g_spellDB.GetRecord(channelSpell, &spell) && !(spell.m_attributesExB & SPELL_ATTR2::SPELL_ATTR2_DONT_BLOCK_MANA_REGEN) && !spell.m_powerType && Spell_C_GetPowerCost(&spell, unit) > 0) {
                interrupted = true;
            }
        }
    } else {
        interrupted = (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT) || Units::HasAuraEffect(unit, SPELL_AURA_INTERRUPT_REGEN);
    }

    float regen = Units::GetPowerRegen(unit, powerType, interrupted);

    if (fabs(regen) < 0.00000023841858f) {
        return;
    }

    float delta = regen * static_cast<float>(elapsed) * 0.001f;

    if (delta >= 0.0f) {
        int32_t maxPower = powerType == POWER_TYPE_HEALTH ? unit.Fields().unitFieldMaxhealth : unit.Fields().unitFieldMaxpower[powerType];

        if (Units::GetPredictedPower(unit, powerType) < maxPower) {
            int32_t predicted = Units::GetPredictedPower(unit, powerType);
            unit.State().m_power.m_powerRegenRemainder += static_cast<int32_t>(delta * 1000.0f);
            Units::SetPredictedPower(unit, powerType, predicted + unit.State().m_power.m_powerRegenRemainder / 1000);
            unit.State().m_power.m_powerRegenRemainder %= 1000;
            return;
        }
    }

    if (delta < 0.0f && Units::GetPredictedPower(unit, powerType) > 0 && !(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISABLE_PREDICTED_STATS)) {
        int32_t predicted = Units::GetPredictedPower(unit, powerType);
        float value = delta + (static_cast<float>(unit.State().m_power.m_powerRegenRemainder) * 0.001f + static_cast<float>(predicted));

        if (value < 0.0f) {
            value = 0.0f;
        }

        int32_t power = CMath::ftrunc(value);
        Units::SetPredictedPower(unit, powerType, power);
        float remainder = value * 1000.0f - static_cast<float>(static_cast<uint32_t>(power * 1000));
        unit.State().m_power.m_powerRegenRemainder = CMath::fint_(remainder - 0.5f);
    }
}

void Units::DoPowerRegen(Unit unit, uint32_t elapsed) {
    if (Units::IsDeadOrGhost(unit) || !(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_REGENERATE_POWER)) {
        return;
    }

    POWER_TYPE powerType = static_cast<POWER_TYPE>(unit.Fields().displayPower);
    Units::DoPowerRegen(unit, powerType, elapsed);

    if (unit.Fields().classId == CLASS_DRUID) {
        if (powerType) {
            Units::DoPowerRegen(unit, POWER_TYPE_MANA, elapsed);
        }

        if (powerType != POWER_TYPE_ENERGY) {
            Units::DoPowerRegen(unit, POWER_TYPE_ENERGY, elapsed);
        }
    }

    if (Units::IsActivePlayer(unit) && powerType == POWER_TYPE_RUNIC_POWER) {
        uint32_t runes = CGRuneInfo::GetPredictedRunes();
        uint32_t previous = CGRuneInfo::GetPredictedRunes();
        uint32_t now = FrameTime::s_curTimeMs;

        for (int32_t i = 0; i < 8; i++) {
            uint32_t bit = 1 << i;

            if (!(bit & CGRuneInfo::GetPredictedRunes()) && static_cast<int32_t>(now - CGRuneInfo::GetRuneRechargeTime(i)) >= 0) {
                runes |= bit;
            }
        }

        if (runes != previous) {
            CGRuneInfo::SetPredictedRunes(previous, runes, nullptr);
        }
    }
}

void Units::OnLevelChange(Unit unit) {
    void* memory = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
    CEffect* effect = memory ? new (memory) CEffect() : nullptr;
    WOWGUID guid = unit->m_obj->m_guid;
    effect->AddSpecialEffect(SPECIALEFFECT_LEVELUP, guid, CGObject_C::EffectOnceHandler);
    effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME;
    effect->Release();

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        static_cast<CGPlayer_C*>(unit.Object())->OnLevelChange();
    } else {
        Units::UpdateModelScale(unit, nullptr);
    }

    if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
        namePlate->UpdateLevelDisplay(unit);
    }
}

void Units::HandleBloodPool(Unit unit, uint32_t currentTime) {
    if (!unit.State().m_appearance->m_bloodRec) {
        return;
    }

    if (!g_unitBloodDB.GetRecord(unit.State().m_appearance->m_bloodRec->m_Violencelevel[ViolenceGetLevel()])) {
        return;
    }

    if (static_cast<int32_t>(currentTime - unit.State().m_fight.m_nextBloodPoolTime) < 0) {
        return;
    }

    unit.State().m_fight.m_nextBloodPoolTime = CRandom::dice_(3000, g_rndSeed) + currentTime + 2000;
    CRandom::sfloat_(g_rndSeed);
    CRandom::sfloat_(g_rndSeed);
}

void Units::ReadLootList(Unit unit, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    unit.State().m_loot.m_masterLooter = guid;
    *msg >> guid;
    unit.State().m_loot.m_looter = guid;
}

BOOL Packet_SMSG_LOOT_LIST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::ReadLootList(unit, msg);
    } else {
        msg->m_read = msg->m_size;
    }

    return TRUE;
}

void Units::RemoveLootEffect(Unit unit) {
    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_LOOT_ART) {
            effect->MoveToDestroyList();
            return;
        }
    }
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

void Units::OnDynamicFlagsChanged(Unit unit, uint32_t oldFlags) {
    uint32_t dynamicFlags = unit.Fields().unitDynamicFlags;

    if ((oldFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE) && !(dynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE)) {
        Units::RemoveLootEffect(unit);
    } else if (!(oldFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE) && (dynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE)) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_LOOTING);
    }

    if ((oldFlags ^ unit.Fields().unitDynamicFlags) & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) {
        Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_HEALTH);
        Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_MANA + unit.Fields().displayPower);

        if (unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) {
            Units::OnDeath(unit);
        } else {
            Units::OnLife(unit, true);
        }
    }

    if (static_cast<int32_t>(unit.Fields().unitFieldHealth) <= 0 && (unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE)) {
        if (unit.State().m_loot.m_lootableTime) {
            unit->ClearEffectList(0);
        }

        Units::ShowLootEffect(unit);
    }

    if ((oldFlags ^ unit.Fields().unitDynamicFlags) & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_TAPPED) {
        Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_FACTION);
    }
}

static int32_t PetColorUpdateProc(WOWGUID guid, void* param) {
    Unit unit = Unit::Find(guid);

    if (!unit) {
        return 1;
    }

    const WOWGUID& owner = unit.Fields().unitFieldCharmedby ? unit.Fields().unitFieldCharmedby : unit.Fields().unitFieldCreatedby;

    if (owner == Unit::From(static_cast<CGObject_C*>(param))->m_obj->m_guid && !(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_PC)) {
        Units::UpdateUnitNameColor(unit);

        Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_FACTION);
    }

    return 1;
}

void Units::UpdatePetReaction(Unit unit) {
    ClntObjMgrEnumVisibleObjects(PetColorUpdateProc, unit.Object());
}

void Units::ShowLootEffect(Unit unit) {
    if (!(unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE)) {
        return;
    }

    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_LOOT_ART) {
            return;
        }
    }

    void* memory = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
    CEffect* effect = memory ? new (memory) CEffect() : nullptr;
    effect->AddLootEffect(unit, nullptr);
    effect->Release();
}

void Units::CompleteMountTransition(Unit unit) {
    STORM_ASSERT(Units::Effects(unit).m_mountTransitionEffect);

    if (Units::Effects(unit).m_mountTransitionEffect) {
        Units::OnMountDisplayChanged(unit, Units::Effects(unit).m_mountTransitionEffect->m_displayId);
    }

    if (unit.State().m_effects) {
        unit.State().m_effects->m_mountTransitionEffect = nullptr;
    }

    if (unit.State().m_mount) {
        unit.State().m_mount->m_transitionObject = nullptr;
        Units::ReleaseMountIfOnFoot(unit);
    }
}

void Units::RefreshComponentItem(Unit unit, int32_t slot) {
    STORM_ASSERT(slot < NUM_ITEM_SLOT);
    if (Units::CanEquipItemsInThisForm(unit) && (unit->m_obj->m_type & TYPE_PLAYER)) {
        CGPlayer_C* playerPtr = static_cast<CGPlayer_C*>(unit.Object());
        STORM_ASSERT(playerPtr);

        if (!playerPtr->GetBag()) {
            return;
        }

        INVENTORY_SLOTS invSlot = CCharacterComponent::GetInvSlotForItemSlot(static_cast<ITEM_SLOT>(slot));

        if (invSlot == -1) {
            return;
        }

        unit.State().m_appearance->m_characterComponent->RemoveItem(static_cast<ITEM_SLOT>(slot));
        const VisibleItem_C* item = playerPtr->GetVisibleItem(invSlot);

        if (item && abs(item->m_itemId)) {
            playerPtr->EquipVisibleItem(item, invSlot);
        }
    } else if (unit.State().m_appearance->m_characterComponent && unit.State().m_appearance->m_displayInfoExtra) {
        unit.State().m_appearance->m_characterComponent->RemoveItem(static_cast<ITEM_SLOT>(slot));
        int32_t displayId = unit.State().m_appearance->m_displayInfoExtra->items[slot];

        if (displayId) {
            unit.State().m_appearance->m_characterComponent->AddItem(static_cast<ITEM_SLOT>(slot), displayId, 0);
        }
    }
}

void Units::ClearCastingSpell(Unit unit, int32_t spellId, bool clearChannel, bool fullClear) {
    if (spellId != unit.State().m_spells.m_castSpellId) {
        return;
    }

    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING;
    Units::SetCastingSpell(unit, 0, 0);
    unit.State().m_spells.m_castSchoolImmunities = 0;
    unit.State().m_spells.m_castImmunities = 0;

    if (!fullClear) {
        return;
    }

    if (clearChannel) {
        if (Units::IsAutoTracking(unit) && !Units::s_trackingType) {
            CGObject_C* target = ClntObjMgrObjectPtr(Units::s_trackingGUID, TYPE_OBJECT, __FILE__, __LINE__);

            if (target) {
                C3Vector targetPosition = target->GetPosition();
                C3Vector position = unit->GetPosition();
                float facing = CalculateFacingTo(&position, &targetPosition);
                C3Vector none = C3Vector();
                WOWGUID guid = WOWGUID();
                static_cast<CGPlayer_C*>(unit.Object())->ClickToMove(TRACKTYPE_FACE, &guid, &none, facing);
            }
        }

        SpellRec spell;

        if (g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL) && Units::IsActiveMoverTracking(unit, 2)) {
            Units::ClearTrackingTarget(unit, false, true);
        }
    }

    unit.State().m_spells.m_chainSpellTargets.SetCount(0);

    if (spellId != Spell_C_GetAutoRepeatingSpell()) {
        Units::CancelRangedMode(unit);
    }

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    if (Units::IsActivePlayer(unit)) {
        CGGameUI::CloseLoot(true, (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVING_MASK) != 0, false);
    }
}

void Units::ReleaseMissiles(Unit unit, const C3Vector& position) {
    if (Units::Effects(unit).m_missileList) {
        Units::CancelRangedMode(unit);
    }

    SpellRec spell;

    while (Units::Effects(unit).m_missileList) {
        STORM_ASSERT(Units::Effects(unit).m_missileList->m_caster == unit->m_obj->m_guid);
        CM2Model* model = Units::Effects(unit).m_missileList->m_model;

        if (model) {
            if (!model->IsLoaded(0, 0)) {
                unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MISSILE_RELEASE_PENDING;
                break;
            }

            Units::Effects(unit).m_missileList->m_model->SetFadeAlpha(1.0f);
        }

        if (Units::IsMissileTrajectoryUpdateWaitingForMissileRelease(unit) && unit.State().m_trajectory.m_missileTrajectoryReleased == Units::Effects(unit).m_missileList->m_castID) {
            Units::SendFinalMissileTrajectoryUpdate(unit);
        }

        PendingSpellCast* cast = Spell_C_GetDelayedTrajectoryCast();

        if (cast && Units::Effects(unit).m_missileList->m_castID == cast->m_data.m_castCount) {
            if (!Spell_C_SendDelayedMissileTrajectoryCast(unit)) {
                if (!Units::Effects(unit).m_missileList) {
                    break;
                }

                if (unit.State().m_spells.m_precastMissileModel == Units::Effects(unit).m_missileList->m_model) {
                    if (unit.State().m_spells.m_precastMissileModel) {
                        if (unit.State().m_spells.m_precastMissileModel->m_attachParent) {
                            unit.State().m_spells.m_precastMissileModel->DetachFromParent();
                        }

                        unit.State().m_spells.m_precastMissileModel->Release();
                        unit.State().m_spells.m_precastMissileModel = nullptr;
                        unit.State().m_spells.m_precastCastCount = 0;
                    }

                    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
                }

                Units::Effects(unit).m_missileList->DeleteSelf();
                continue;
            }

            if (!Units::Effects(unit).m_missileList) {
                break;
            }
        }

        CM2Model* precast = unit.State().m_spells.m_precastMissileModel;

        if (precast && precast == Units::Effects(unit).m_missileList->m_model) {
            precast->Animate();
            C44Matrix transform = precast->m_matrixF4 * precast->m_scene->m_viewInv;

            if (unit.State().m_spells.m_precastMissileModel) {
                if (unit.State().m_spells.m_precastMissileModel->m_attachParent) {
                    unit.State().m_spells.m_precastMissileModel->DetachFromParent();
                }

                unit.State().m_spells.m_precastMissileModel->Release();
                unit.State().m_spells.m_precastMissileModel = nullptr;
                unit.State().m_spells.m_precastCastCount = 0;
            }

            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
            Units::Effects(unit).m_missileList->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_USE_ANIMATED_MODEL_TRANSFORM;
            CM2Model* missileModel = Units::Effects(unit).m_missileList->m_model;
            missileModel->SetWorldTransform(transform);
            C3Vector firePosition(transform.d0, transform.d1, transform.d2);
            Units::Effects(unit).m_missileList->FireMissiles(&firePosition);
            continue;
        }

        // Only the place a spell chooses for its missile needs the record of the spell: a missile without one leaves
        // from the place given, and leaves the list as the others do.
        C3Vector overridePosition = C3Vector();

        if (g_spellDB.GetRecord(Units::Effects(unit).m_missileList->m_spellID, &spell) && Units::OverrideMissileFirePos(unit, &overridePosition, &spell)) {
            Units::Effects(unit).m_missileList->FireMissiles(&overridePosition);
        } else {
            Units::Effects(unit).m_missileList->FireMissiles(&position);
        }
    }

    if (unit.State().m_spells.m_precastMissileModel) {
        if (unit.State().m_spells.m_precastMissileModel->m_attachParent) {
            unit.State().m_spells.m_precastMissileModel->DetachFromParent();
        }

        unit.State().m_spells.m_precastMissileModel->Release();
        unit.State().m_spells.m_precastMissileModel = nullptr;
        unit.State().m_spells.m_precastCastCount = 0;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
}

void Units::OnChannelObjectChanged(Unit unit, WOWGUID oldObject, int32_t oldSpell) {
    CGObject_C* object = ClntObjMgrObjectPtr(oldObject, TYPE_OBJECT, __FILE__, __LINE__);

    if (object && oldSpell) {
        object->ClearEffectKit(oldSpell, SPELL_VISUAL_KIT_STATE, 0, 0, 0);
        object->ClearEffectKit(oldSpell, SPELL_VISUAL_KIT_IMPACT, 0, 0, 0);
        object->ClearEffectKit(oldSpell, SPELL_VISUAL_KIT_CASTER_IMPACT, 0, 0, 0);
        object->ClearEffectKit(oldSpell, SPELL_VISUAL_KIT_TARGET_IMPACT, 0, 0, 0);
    }

    if (Units::Effects(unit).m_fishingLineEffect) {
        Units::Effects(unit).m_fishingLineEffect->Release();
        unit.State().m_effects->m_fishingLineEffect = nullptr;
    }

    GameObject gameObject = GameObject::Find(unit.Fields().unitFieldChannelObject);

    if (gameObject && unit.Fields().unitChannelSpell && gameObject.Fields().m_typeID == TYPE_FISHINGNODE) {
        if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_NORMALMODE) {
            Units::CreateFishingLineEffect(unit);
        } else {
            Units::SetSheatheState(unit, WEAPONMODE_NORMALMODE, TRUE, FALSE);
        }

        return;
    }

    if (!ClntObjMgrObjectPtr(unit.Fields().unitFieldChannelObject, TYPE_UNIT, __FILE__, __LINE__)) {
        return;
    }

    SpellRec spell;

    if (g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell) && (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL) && Units::IsActivePlayer(unit)) {
        WOWGUID target = unit.Fields().unitFieldChannelObject;
        Units::SetTrackingTarget(unit, target, TRACKTYPE_SPELLCHANNEL);
    }
}

void Units::UpdateChannelEffects(Unit unit) {
    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_TRACK_CHANNEL_TARGET;
    SpellRec spell;

    if (!g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell)) {
        return;
    }

    if (spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_TRACK_TARGET_IN_CHANNEL) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_TRACK_CHANNEL_TARGET;

        if (Units::IsActivePlayer(unit)) {
            WOWGUID target = unit.Fields().unitFieldChannelObject;
            Units::SetTrackingTarget(unit, target, TRACKTYPE_SPELLCHANNEL);
        }
    }

    const SpellVisualRec* visual = GetSpellVisual(&spell);

    if (!visual) {
        NewerVisuals::ChannelStart(unit, &spell, unit.Fields().unitFieldChannelObject);
        return;
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_channelKit);

    if (!kit) {
        return;
    }

    BOOL playAnim = TRUE;
    SpellVisualKitRec* castKit = g_spellVisualKitDB.GetRecord(visual->m_castKit);

    if (castKit && Units::GetCurrentTorsoAnimId(unit) == static_cast<uint32_t>(castKit->m_animID)) {
        playAnim = FALSE;
    }

    PlaySpellVisuaKitData data(&spell, kit, SPELL_VISUAL_KIT_STATE);
    data.m_playAnim = playAnim;
    unit->PlaySpellVisualKit(data);
    Units::CreateFishingLineEffect(unit);
}

bool Units::CanInteract(Unit unit, GameObject gameObject) {
    return (!(unit->m_obj->m_type & TYPE_PLAYER) || !(static_cast<const CGPlayer_C*>(unit.Object())->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) && GameObjects::GetReaction(gameObject, unit) >= UNIT_REACTION_NEUTRAL;
}

static int32_t UnitColorUpdateProc(WOWGUID guid, void* param) {
    Unit unit = Unit::Find(guid);

    if (!unit || Units::IsActivePlayer(unit)) {
        return 1;
    }

    const WOWGUID& owner = unit.Fields().unitFieldCharmedby ? unit.Fields().unitFieldCharmedby : unit.Fields().unitFieldCreatedby;

    if (owner != ClntObjMgrGetActivePlayer()) {
        Units::UpdateUnitNameColor(unit);

        Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_FACTION);
    }

    return 1;
}

void Units::UpdateReaction(Unit unit, bool updatePetColors) {
    Units::UpdateUnitNameColor(unit);

    Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_FACTION);

    if (Units::IsActivePlayer(unit)) {
        SendQuestGiverStatusMultipleQuery();
        ClntObjMgrEnumVisibleObjects(UnitColorUpdateProc, nullptr);
        return;
    }

    if (updatePetColors) {
        ClntObjMgrEnumVisibleObjects(PetColorUpdateProc, unit.Object());
    }

    unit->RefreshInteractIcon();
}

void Units::OnFlagChangedActivePlayer(Unit unit, uint32_t oldFlags, uint32_t changed) {
    if (changed & UNIT_FLAGS::UNIT_FLAG_STUNNED) {
        uint32_t time = OsGetAsyncTimeMs();
        CGInputControl::GetActive()->UpdatePlayer(time, 1);
    }

    if (changed & (UNIT_FLAGS::UNIT_FLAG_PACIFIED | UNIT_FLAGS::UNIT_FLAG_CONFUSED | UNIT_FLAGS::UNIT_FLAG_FLEEING | UNIT_FLAGS::UNIT_FLAG_POSSESSED)) {
        CGSpellBook::UpdateUsable();
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT) {
        CGSpellBook::UpdateUsable();
        CGGameUI::SetRegenEnabled(!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT));
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) {
        if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) {
            Units::ClearTrackingTarget(unit, false, true);
        } else if (!CGGameUI::m_inCinematic) {
            CGChat::ZoneUpdate();
        }
    }
}

void Units::OnFlagChanged(Unit unit, uint32_t oldFlags) {
    uint32_t flags = unit.Fields().unitFieldFlags;
    uint32_t changed = oldFlags ^ flags;

    if (Units::IsActivePlayer(unit)) {
        Units::OnFlagChangedActivePlayer(unit, flags, changed);
    } else if (static_cast<int32_t>(unit.Fields().unitFieldHealth) > 0 && (changed & UNIT_FLAGS::UNIT_FLAG_LOOTING)) {
        Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_DISARMED) {
        const CGUnitVirtualItem* mainHand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

        if (mainHand && mainHand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            const CGUnitVirtualItem* item;

            if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) && (item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true)) && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && unit.State().m_appearance->m_sheatheState <= WEAPONMODE_NORMALMODE) {
                CCharacterComponent::RemoveHandItem(unit->m_worldModel, INVSLOT_MAINHAND, static_cast<SHEATHE_TYPE>(unit.State().m_appearance->m_sheatheState ? 0 : mainHand->m_sheatheType), false);
            } else {
                if (Units::Effects(unit).unk_0988) {
                    Units::Effects(unit).unk_0988->DeleteSelf();
                }

                Units::AddHandItem(unit, 0);
            }
        }

        const CGUnitVirtualItem* offHand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true);

        if (offHand && offHand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            const CGUnitVirtualItem* item;

            if ((((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) && (Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true), !Units::IsDisarmed(unit, 0)) && (item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true)) && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) || (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND)) && unit.State().m_appearance->m_sheatheState == WEAPONMODE_NORMALMODE) {
                CCharacterComponent::RemoveHandItem(unit->m_worldModel, INVSLOT_OFFHAND, SHEATHE_NONE, false);
            } else {
                Units::AddHandItem(unit, 1);
            }
        }

        if (Units::IsActivePlayer(unit)) {
            CGSpellBook::UpdateUsable();
        }
    }

    if (changed & (UNIT_FLAGS::UNIT_FLAG_NON_ATTACKABLE_1 | UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_PC)) {
        Units::UpdateReaction(unit, false);
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_PET_IN_COMBAT) {
        const WOWGUID& owner = unit.Fields().unitFieldCharmedby ? unit.Fields().unitFieldCharmedby : unit.Fields().unitFieldSummonedby;

        if (owner == ClntObjMgrGetActivePlayer()) {
            CGPetInfo::SetIsAttackingTarget((flags & UNIT_FLAGS::UNIT_FLAG_PET_IN_COMBAT) != 0);
        }
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_SKINNABLE) {
        CGGameUI::UnitTooltipUpdate(unit->m_obj->m_guid);
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_MOUNT) {
        Script_SendUniqueSignal(unit->m_obj->m_guid, 142);
    }

    if ((changed & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) && (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE)) {
        CGGameUI::BreakTarget(unit->m_obj->m_guid);
    }
}

void Units::AnimEventCallback(CM2Model* model, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time, uint64_t param) {
    Unit unit = Unit::Find(WOWGUID{ param });

    if (!unit) {
        return;
    }

    if (std::isnan(static_cast<double>(position->x)) || std::isnan(static_cast<double>(position->y)) || std::isnan(static_cast<double>(position->z))) {
        Units::GetUnitName(unit, nullptr, 1);
    }

    Units::HandleAnimEvent(unit, boneId, eventId, data, position, time);
}

void Units::HandleAnimEvent(Unit unit, uint32_t boneId, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time) {
    switch (eventId) {
        case M2_EVENT_ID::ResolveAttackRound_CAH:
        case M2_EVENT_ID::Death_DTH:
        case M2_EVENT_ID::CombatDefense_CPP:
        case M2_EVENT_ID::RangedWeaponPull_BWP:
        case M2_EVENT_ID::PlayWeaponSwooshSound_CSS:
        case M2_EVENT_ID::PlayCustomAttackSound_AH0:
        case M2_EVENT_ID::PlayCustomAttackSound_AH1:
        case M2_EVENT_ID::PlayCustomAttackSound_AH2:
        case M2_EVENT_ID::PlayCustomAttackSound_AH3:
            Units::HandleCombatAnimEvent(unit, eventId, data, position, time);
            return;

        case M2_EVENT_ID::PlayFidgetSound1_FD1:
        case M2_EVENT_ID::PlayFidgetSound2_FD2:
        case M2_EVENT_ID::PlayFidgetSound3_FD3:
        case M2_EVENT_ID::PlayFidgetSound4_FD4:
        case M2_EVENT_ID::PlayFidgetSound5_FD5:
        case M2_EVENT_ID::FidgetSound6_FD6:
        case M2_EVENT_ID::FidgetSound7_FD7:
        case M2_EVENT_ID::FidgetSound8_FD8:
        case M2_EVENT_ID::FidgetSound9_FD9:
        case M2_EVENT_ID::PlayStandSound_FDX:
            Units::HandlePlayStandSound(unit, eventId, data);
            return;

        case M2_EVENT_ID::MissileReleaseLeft_CSL:
        case M2_EVENT_ID::MissileReleaseRight_CSR:
        case M2_EVENT_ID::MissileRelease_CST:
            if (Units::Effects(unit).m_missileList) {
                Units::SetAnimEventPosition(unit, position);
            }
            return;

        case M2_EVENT_ID::FootLeft_BL0:
        case M2_EVENT_ID::FootLeft_FL0:
        case M2_EVENT_ID::FootLeft_RL0:
        case M2_EVENT_ID::FootLeft_SL0:
        case M2_EVENT_ID::FootLeft_WL0:
        case M2_EVENT_ID::FootLeft_BL1:
        case M2_EVENT_ID::FootLeft_FL1:
        case M2_EVENT_ID::FootLeft_RL1:
        case M2_EVENT_ID::FootLeft_SL1:
        case M2_EVENT_ID::FootLeft_WL1:
        case M2_EVENT_ID::FootLeft_BL2:
        case M2_EVENT_ID::FootLeft_FL2:
        case M2_EVENT_ID::FootLeft_RL2:
        case M2_EVENT_ID::FootLeft_SL2:
        case M2_EVENT_ID::FootLeft_WL2:
        case M2_EVENT_ID::FootLeft_BL3:
        case M2_EVENT_ID::FootLeft_FL3:
        case M2_EVENT_ID::FootLeft_RL3:
        case M2_EVENT_ID::FootLeft_SL3:
        case M2_EVENT_ID::FootLeft_WL3:
            Units::FootstepAnimEventHit(unit, position, 1);
            return;

        case M2_EVENT_ID::FootRight_BR0:
        case M2_EVENT_ID::FootRight_FR0:
        case M2_EVENT_ID::FootRight_RR0:
        case M2_EVENT_ID::FootRight_SR0:
        case M2_EVENT_ID::FootRight_WR0:
        case M2_EVENT_ID::FootRight_BR1:
        case M2_EVENT_ID::FootRight_FR1:
        case M2_EVENT_ID::FootRight_RR1:
        case M2_EVENT_ID::FootRight_SR1:
        case M2_EVENT_ID::FootRight_WR1:
        case M2_EVENT_ID::FootRight_BR2:
        case M2_EVENT_ID::FootRight_FR2:
        case M2_EVENT_ID::FootRight_RR2:
        case M2_EVENT_ID::FootRight_SR2:
        case M2_EVENT_ID::FootRight_WR2:
        case M2_EVENT_ID::FootRight_BR3:
        case M2_EVENT_ID::FootRight_FR3:
        case M2_EVENT_ID::FootRight_RR3:
        case M2_EVENT_ID::FootRight_SR3:
        case M2_EVENT_ID::FootRight_WR3:
            Units::FootstepAnimEventHit(unit, position, 0);
            return;

        case M2_EVENT_ID::VehicleBoneGrab_VG0:
        case M2_EVENT_ID::VehicleBoneGrab_VG1:
        case M2_EVENT_ID::VehicleBoneGrab_VG2:
        case M2_EVENT_ID::VehicleBoneGrab_VG3:
        case M2_EVENT_ID::VehicleBoneGrab_VG4:
        case M2_EVENT_ID::VehicleBoneGrab_VG5:
        case M2_EVENT_ID::VehicleBoneGrab_VG6:
        case M2_EVENT_ID::VehicleBoneGrab_VG7:
        case M2_EVENT_ID::VehicleBoneGrab_VG8:
            if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
                unit.State().m_vehicle->HandleBoneAnimGrabEvent(boneId, eventId);
            }
            return;

        case M2_EVENT_ID::VehicleBoneThrow_VT0:
        case M2_EVENT_ID::VehicleBoneThrow_VT1:
        case M2_EVENT_ID::VehicleBoneThrow_VT2:
        case M2_EVENT_ID::VehicleBoneThrow_VT3:
        case M2_EVENT_ID::VehicleBoneThrow_VT4:
        case M2_EVENT_ID::VehicleBoneThrow_VT5:
        case M2_EVENT_ID::VehicleBoneThrow_VT6:
        case M2_EVENT_ID::VehicleBoneThrow_VT7:
        case M2_EVENT_ID::VehicleBoneThrow_VT8:
            if (Units::GetVehicleRec(unit)) {
                unit.State().m_vehicle->HandleBoneAnimThrowEvent(boneId, eventId);
            }
            return;

        case M2_EVENT_ID::PlayDirectedSpellCastSound_SCD:
            if (unit.State().m_appearance->m_soundData) {
                SI2::PlaySoundKit(unit.State().m_appearance->m_soundData->m_spellCastDirectedSoundID, position, nullptr, nullptr, 0, nullptr, 1, 0);
            }
            return;

        case M2_EVENT_ID::ExchangeSheathedWeaponLeft_SHL:
            Units::ExchangeSheathedWeapon(unit, position, 1, UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_LEFT);
            return;

        case M2_EVENT_ID::ExchangeSheathedWeaponRight_SHR:
            Units::ExchangeSheathedWeapon(unit, position, 0, UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UNSHEATHE_RIGHT);
            return;

        case M2_EVENT_ID::Breath_BTH: {
            if (ClntObjMgrGetPlayerType() == PLAYER_BOT || !unit.State().m_appearance->m_modelData || (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::NO_BREATH_PARTICLES)) {
                return;
            }

            int32_t type;

            if ((unit->m_obj->m_type & TYPE_PLAYER) && static_cast<CGPlayer_C*>(unit.Object())->GetDrunknessTurnValue() >= 0.5f) {
                type = SPECIALEFFECT_INEBRIATEDBUBBLES;
            } else if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_UNDERWATER_BREATH_PARTICLES) {
                type = SPECIALEFFECT_UNDERWATERBUBBLES;
            } else if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COLD_BREATH_PARTICLES) {
                type = SPECIALEFFECT_COLDBREATH;
            } else {
                return;
            }

            void* memory = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
            CEffect* effect = memory ? new (memory) CEffect() : nullptr;
            WOWGUID guid = unit->m_obj->m_guid;
            effect->AddSpecialEffect(type, guid, CGObject_C::EffectOnceHandler);
            effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME;
            effect->Release();
            return;
        }

        case M2_EVENT_ID::PlaySubmergeSound_SMG:
            if (unit.State().m_appearance->m_soundData) {
                SI2::PlaySoundKit(unit.State().m_appearance->m_soundData->m_submergeSoundID, position, nullptr, nullptr, 0, nullptr, 1, 0);
            }
            return;

        case M2_EVENT_ID::PlaySubmergedSound_SMD:
            if (unit.State().m_appearance->m_soundData) {
                SI2::PlaySoundKit(unit.State().m_appearance->m_soundData->m_submergedSoundID, position, nullptr, nullptr, 0, nullptr, 1, 0);
            }
            return;

        case M2_EVENT_ID::PlayWingFlapSound_WNG:
            Units::PlayUnitSound(unit, UNITSOUNDTYPE_WINGFLAP, 0);
            return;

        case M2_EVENT_ID::PlayWingGlideSound_WGG:
            Units::PlayUnitSound(unit, UNITSOUNDTYPE_WINGGLIDE, 0);
            return;

        case M2_EVENT_ID::PlayEmoteStateSound_ESD:
            Units::PlayEmoteStateSound(unit, position);
            return;

        case M2_EVENT_ID::Footfall_FSD:
            Units::HandleFootfallAnimEvent(unit, *position);
            return;

        case M2_EVENT_ID::PlayEmoteSound_CSD:
            Units::PlayEmoteSound(unit, data, true, -1);
            return;

        case M2_EVENT_ID::SpellEventSound_TRD:
            if (unit->m_obj->m_type & TYPE_PLAYER) {
                Units::HandleSpellEventSound(static_cast<CGPlayer_C*>(unit.Object()));
            }
            return;

        case M2_EVENT_ID::PlayBirthSound_BRT:
            if (unit.State().m_appearance->m_soundData) {
                SI2::PlaySoundKit(unit.State().m_appearance->m_soundData->m_birthSoundID, position, nullptr, nullptr, 0, nullptr, 1, 0);
            }
            return;

        case M2_EVENT_ID::RangedWeaponRelease_BWR: {
            if (!Units::s_trackingType) {
                Units::ClearTrackingTarget(unit, false, true);
            }

            if (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED) {
                unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED;
            }

            if (Units::Effects(unit).m_missileList) {
                C3Vector eventPosition;

                if (IsBowAnim(Units::GetCurrentTorsoAnimId(unit)) && unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_HANDARROW)) {
                    eventPosition = unit->m_worldModel->GetAttachmentPosition(MODEL_ATTACHMENT_ID::ATTACH_HANDARROW);

                    if (unit.State().m_appearance->m_rangedWeaponModel) {
                        unit.State().m_appearance->m_rangedWeaponModel->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_ITEM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
                    }
                } else if (IsRifleAnim(Units::GetCurrentTorsoAnimId(unit)) && unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_BULLET)) {
                    eventPosition = unit->m_worldModel->GetAttachmentPosition(MODEL_ATTACHMENT_ID::ATTACH_BULLET);

                    if (unit.State().m_appearance->m_rangedWeaponModel) {
                        unit.State().m_appearance->m_rangedWeaponModel->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_ITEM_BOWRELEASE, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
                    }
                } else {
                    eventPosition = *position;
                }

                Units::SetAnimEventPosition(unit, &eventPosition);
            }

            if (unit.State().m_appearance->m_ammoModel && unit.State().m_appearance->m_ammoModel->m_attachParent) {
                unit.State().m_appearance->m_ammoModel->DetachFromParent();
            }

            return;
        }

        default:
            return;
    }
}

void Units::PlayParryAnimation(Unit unit) {
    if (Units::IsDeadOrAttachmentDying(unit) || !unit->m_worldModel->IsLoaded(0, 0) || Units::DoNotPlayWoundAnim(unit)) {
        return;
    }

    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);

    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON || !unit.Fields().sheatheState) {
        Units::PlayBaseAnimation(unit, ANIM_PARRY_UNARMED, ANIM_PLAY_FLAGS::PLAY_NONE);
        return;
    }

    uint32_t twoHandAnim = ANIM_PARRY_2H - (Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false) != nullptr);

    switch (item->m_subclassID) {
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MISCELLANEOUS:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_DAGGER:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FISHING_POLE:
            Units::PlayBaseAnimation(unit, ANIM_PARRY_1H, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC2:
            Units::PlayBaseAnimation(unit, twoHandAnim, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_POLEARM:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_STAFF:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SPEAR:
            Units::PlayBaseAnimation(unit, ANIM_PARRY_2HL, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FIST_WEAPON:
            Units::PlayBaseAnimation(unit, ANIM_PARRY_UNARMED, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        default:
            break;
    }
}

void Units::CreateMissile(Unit unit, const WOWGUID* target, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, int32_t hit, MISS_REASON missReason, MISS_REASON reflectResult, const SpellVisualRec* rec, int32_t spellId, const TSStackArray<WOWGUID>* targets, const TSStackArray<MISS_REASON>* missReasons, const TSStackArray<MISS_REASON>* reflectResults, uint32_t delay) {
    STORM_ASSERT(rec);

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return;
    }

    float scale = 1.0f;
    CM2Model* model = nullptr;

    if (unit.State().m_spells.m_precastMissileModel && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED)) {
        unit.State().m_spells.m_precastMissileModel->m_refCount++;
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
        model = unit.State().m_spells.m_precastMissileModel;
        SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

        if (effectName && *effectName->m_fileName) {
            scale = effectName->m_scale;
        }
    } else if (rec->m_missileModel) {
        switch (rec->m_missileModel) {
            case SPELL_MISSILE_MODEL_AMMUNITION_5:
            case SPELL_MISSILE_MODEL_AMMUNITION:
                model = Units::CreateItemModel(unit, ammoDisplayId, ammoInventoryType, nullptr);
                break;

            case SPELL_MISSILE_MODEL_RANGED:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_RANGED, &scale);
                break;

            case SPELL_MISSILE_MODEL_OFFHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, &scale);
                break;

            case SPELL_MISSILE_MODEL_MAINHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, &scale);
                break;

            default: {
                SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

                if (effectName && *effectName->m_fileName) {
                    model = World::s_m2Scene->CreateModel(effectName->m_fileName, M2_MODEL_CREATE_FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL);
                    scale = effectName->m_scale;
                }

                break;
            }
        }
    } else if (ammoDisplayId) {
        ItemDisplayInfoRec displayRec;

        if (g_itemDisplayInfoDB.GetRecord(ammoDisplayId, &displayRec)) {
            model = CCharacterComponent::MakeAmmoModel(unit->m_worldModel, &displayRec, ammoInventoryType);
        }
    }

    if (!model) {
        model = World::s_m2Scene->CreateModel("Spells\\ErrorCube.mdx", 0);
    }

    AnimationDataRec* animation = g_animationDataDB.GetRecord(Units::GetCurrentTorsoAnimId(unit));

    if (animation && (animation->m_behaviorID == ANIM_ATTACK_RIFLE || animation->m_behaviorID == ANIM_LOAD_RIFLE || animation->m_behaviorID == ANIM_HOLD_RIFLE)) {
        model->SetFadeAlpha(0.0f);
    }

    CMissile* missile = CMissile::NewMissile();
    missile->m_model = model;
    missile->m_caster = unit->m_obj->m_guid;
    missile->m_targetGuid = *target;
    missile->m_spellID = spell.m_ID;
    missile->m_castID = data->m_castCount;
    missile->m_speed = spell.m_speed;
    missile->m_baseSpeed = spell.m_speed;
    missile->m_hitResult = missReason;
    missile->m_missReason = reflectResult;

    if (hit) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
    }

    if (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && (item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_BOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_THROWN)) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_ATTACH_ON_HIT;
        }
    }

    if (missReason == MISS_REFLECTED && (spell.m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_REFLECTION_ONLY_DEFENDS)) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_REFLECT_AS_DEFLECT;
    }

    missile->m_scale = scale;
    missile->m_soundKitID = rec->m_missileSound;
    const SpellVisualRec* spellVisual = GetSpellVisual(&spell);

    if (spellVisual) {
        float height = spellVisual->m_missileFollowGroundHeight * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (height <= MISSILE_MIN_HEIGHT) {
            height = MISSILE_MIN_HEIGHT;
        }

        missile->m_groundOffset = height;
        float rate = spellVisual->m_missileFollowGroundDropSpeed * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (rate <= MISSILE_MIN_GROUND_DROP_SPEED) {
            rate = MISSILE_MIN_GROUND_DROP_SPEED;
        }

        missile->m_followGroundRate = rate;
        float approach = SPELL_VISUAL_GROUND_PARAMETER_SCALE * spellVisual->m_missileFollowGroundApproach;

        if (approach < 0.0f) {
            approach = 0.0f;
        } else if (approach >= 1.0f) {
            approach = 1.0f;
        }

        missile->m_followGroundStart = approach;
        missile->m_motionFlags = spellVisual->m_missileFollowGroundFlags;

        if (spellVisual->m_missileFollowGroundFlags & SPELL_VISUAL_FOLLOW_GROUND_ENABLED) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_GROUND_FOLLOW_SETUP_MASK;
        }
    }

    int32_t attachment = (rec->m_flags & SPELL_VISUAL_FLAG_RAW_ATTACHMENT_IDS) ? rec->m_missileDestinationAttachment : s_effectAttachmentIds[rec->m_missileDestinationAttachment];
    C3Vector offset(rec->m_missileImpactOffset[0], -rec->m_missileImpactOffset[1], rec->m_missileImpactOffset[2]);
    bool hasOffset = 0.0f != offset.x || 0.0f != offset.y || offset.z != 0.0f;

    if (*target) {
        missile->m_attachmentID = attachment;
        missile->m_attachOffset = offset;
        CGObject_C* object = ClntObjMgrObjectPtr(*target, TYPE_OBJECT, __FILE__, __LINE__);

        if (object) {
            missile->m_impactPos = object->GetPosition();
        }
    } else {
        if ((data->m_targetFlags & SPELL_TARGET_TYPE::TARGET_FLAG_LOCATION_MASK) == SPELL_TARGET_TYPE::TARGET_FLAG_LOCATION_MASK) {
            missile->m_position = data->m_sourcePos;
            missile->m_impactPos = data->m_destPos;
            missile->m_transportGuid = data->m_destTarget;
        } else if (data->m_targetFlags & SPELL_TARGET_TYPE::TARGET_FLAG_DEST_LOCATION) {
            missile->m_impactPos = data->m_destPos;
            missile->m_transportGuid = data->m_destTarget;
        } else if (data->m_targetFlags & SPELL_TARGET_TYPE::TARGET_FLAG_SOURCE_LOCATION) {
            missile->m_impactPos = data->m_sourcePos;
            missile->m_transportGuid = data->m_sourceTarget;
        } else {
            if (!targets->m_count) {
                missile->DeleteSelf();
                return;
            }

            missile->m_targetGuid = targets->m_data[0];
            missile->m_attachmentID = attachment;
            missile->m_attachOffset = offset;
            CGObject_C* object = ClntObjMgrObjectPtr(targets->m_data[0], TYPE_OBJECT, __FILE__, __LINE__);

            if (object) {
                missile->m_impactPos = object->GetPosition();
            }

            goto targetsDone;
        }

        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
        missile->m_attachmentID = MODEL_ATTACHMENT_ID::ATTACH_NONE;

        if (hasOffset) {
            C44Matrix matrix = unit.State().m_vehiclePassenger ? unit->GetModelMatrix() : unit->GetMatrix();
            matrix.d0 = 0.0f;
            matrix.d1 = 0.0f;
            matrix.d2 = 0.0f;
            C3Vector rotated = offset * matrix;
            missile->m_impactPos.x = missile->m_impactPos.x + rotated.x;
            missile->m_impactPos.y = rotated.y + missile->m_impactPos.y;
            missile->m_impactPos.z = rotated.z + missile->m_impactPos.z;
        }
    }

targetsDone:
    uint32_t multiTarget = spell.m_attributesExD & SPELL_ATTR4::SPELL_ATTR4_BOUNCY_CHAIN_MISSILES;

    if (!*target && targets->m_count) {
        if (!multiTarget && !(data->m_targetFlags & SPELL_TARGET_TYPE::TARGET_FLAG_LOCATION_MASK)) {
            missile->m_flags &= ~MISSILE_FLAGS::MISSILE_FLAG_BOUNCING;
            goto flagsDone;
        }

        missile->m_targets.Set(targets->m_count, reinterpret_cast<const uint64_t*>(targets->m_data));

        if (missReasons && missReasons->m_count) {
            missile->m_targetHitResults.Set(missReasons->m_count, missReasons->m_data);
        }

        if (reflectResults && reflectResults->m_count) {
            missile->m_targetMissReasons.Set(reflectResults->m_count, reflectResults->m_data);
        }
    }

    if (multiTarget) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_BOUNCING;
    } else {
        missile->m_flags &= ~MISSILE_FLAGS::MISSILE_FLAG_BOUNCING;
    }

flagsDone:
    missile->m_currentTarget = 0;
    int32_t missileCount = 1;

    if (spellVisual && spellVisual->m_missileMotion) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_MOTION_SCRIPT_SETUP_MASK;
        missile->InstallMotionScriptFunction(spellVisual->m_missileMotion);
        SpellMissileMotionRec* motion = g_spellMissileMotionDB.GetRecord(spellVisual->m_missileMotion);

        if (motion && motion->m_missileCount >= 1) {
            missileCount = motion->m_missileCount;
        }
    }

    missile->m_castTime = OsGetAsyncTimeMs();
    missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
    unit.State().m_spells.m_lastMissileTime = missile->m_castTime;

    if (data->m_castFlags & PendingSpellCastData::CastFlags::CAST_HAS_TRAJECTORY) {
        missile->m_pitch = data->m_elevation;
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_TRAJECTORY_SETUP_MASK;
        missile->m_trajectorySpeed = data->m_missileSpeed;
        missile->m_arrivalTime = delay + missile->m_castTime;
    }

    if ((Units::IsLocalClientControlled(unit)) || (unit->m_obj->m_guid == CGPetInfo::GetPet(0) && !unit.Fields().unitFieldCharmedby)) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_LOCAL_COLLISION_DETECTION;
    }

    missile->m_missileCount = missileCount;

    if (missileCount > 1) {
        missile->m_missileIndex = 0;

        for (int32_t i = 1; i < missileCount; i++) {
            missile = CMissile::CopyMissile(missile);
            missile->m_missileIndex = i;
            missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
        }
    }

    if (rec->m_flags & SPELL_VISUAL_FLAG_FIRE_ALL_MISSILES_INSTANTLY) {
        C3Vector position = Units::GetMissileFirePosition(unit);
        Units::ReleaseMissiles(unit, position);
    }
}

void Units::CreateMissile(Unit unit, const SpellCastTargetPoint* point, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, const SpellVisualRec* rec, int32_t spellId, uint32_t delay) {
    STORM_ASSERT(rec);

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return;
    }

    float scale = 1.0f;
    CM2Model* model = nullptr;

    if (unit.State().m_spells.m_precastMissileModel && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED)) {
        unit.State().m_spells.m_precastMissileModel->m_refCount++;
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
        model = unit.State().m_spells.m_precastMissileModel;
        SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

        if (effectName && *effectName->m_fileName) {
            scale = effectName->m_scale;
        }
    } else if (rec->m_missileModel) {
        switch (rec->m_missileModel) {
            case SPELL_MISSILE_MODEL_AMMUNITION_5:
            case SPELL_MISSILE_MODEL_AMMUNITION:
                model = Units::CreateItemModel(unit, ammoDisplayId, ammoInventoryType, nullptr);
                break;

            case SPELL_MISSILE_MODEL_RANGED:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_RANGED, &scale);
                break;

            case SPELL_MISSILE_MODEL_OFFHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, &scale);
                break;

            case SPELL_MISSILE_MODEL_MAINHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, &scale);
                break;

            default: {
                SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

                if (effectName && *effectName->m_fileName) {
                    model = World::s_m2Scene->CreateModel(effectName->m_fileName, M2_MODEL_CREATE_FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL);
                    scale = effectName->m_scale;
                }

                break;
            }
        }
    } else if (ammoDisplayId) {
        ItemDisplayInfoRec displayRec;

        if (g_itemDisplayInfoDB.GetRecord(ammoDisplayId, &displayRec)) {
            model = CCharacterComponent::MakeAmmoModel(unit->m_worldModel, &displayRec, ammoInventoryType);
        }
    }

    if (!model) {
        model = World::s_m2Scene->CreateModel("Spells\\ErrorCube.mdx", 0);
    }

    AnimationDataRec* animation = g_animationDataDB.GetRecord(Units::GetCurrentTorsoAnimId(unit));

    if (animation && (animation->m_behaviorID == ANIM_ATTACK_RIFLE || animation->m_behaviorID == ANIM_LOAD_RIFLE || animation->m_behaviorID == ANIM_HOLD_RIFLE)) {
        model->SetFadeAlpha(0.0f);
    }

    CMissile* missile = CMissile::NewMissile();
    missile->m_model = model;
    missile->m_caster = unit->m_obj->m_guid;
    missile->m_targetGuid = WOWGUID();
    missile->m_spellID = spell.m_ID;
    missile->m_castID = data->m_castCount;
    missile->m_speed = spell.m_speed;
    missile->m_baseSpeed = spell.m_speed;
    missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
    missile->m_hitResult = MISS_NONE;
    missile->m_missReason = MISS_NONE;

    if (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && (item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_BOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_THROWN)) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_ATTACH_ON_HIT;
        }
    }

    missile->m_scale = scale;
    missile->m_soundKitID = rec->m_missileSound;
    const SpellVisualRec* spellVisual = GetSpellVisual(&spell);

    if (spellVisual) {
        float height = spellVisual->m_missileFollowGroundHeight * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (height <= MISSILE_MIN_HEIGHT) {
            height = MISSILE_MIN_HEIGHT;
        }

        missile->m_groundOffset = height;
        float rate = spellVisual->m_missileFollowGroundDropSpeed * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (rate <= MISSILE_MIN_GROUND_DROP_SPEED) {
            rate = MISSILE_MIN_GROUND_DROP_SPEED;
        }

        missile->m_followGroundRate = rate;
        float approach = SPELL_VISUAL_GROUND_PARAMETER_SCALE * spellVisual->m_missileFollowGroundApproach;

        if (approach < 0.0f) {
            approach = 0.0f;
        } else if (approach >= 1.0f) {
            approach = 1.0f;
        }

        missile->m_followGroundStart = approach;
        missile->m_motionFlags = spellVisual->m_missileFollowGroundFlags;

        if (spellVisual->m_missileFollowGroundFlags & SPELL_VISUAL_FOLLOW_GROUND_ENABLED) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_GROUND_FOLLOW_SETUP_MASK;
        }
    }

    C3Vector offset(rec->m_missileImpactOffset[0], -rec->m_missileImpactOffset[1], rec->m_missileImpactOffset[2]);
    bool hasOffset = 0.0f != offset.x || 0.0f != offset.y || offset.z != 0.0f;
    missile->m_impactPos = point->m_position;
    missile->m_transportGuid = point->m_transport;
    missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
    missile->m_attachmentID = MODEL_ATTACHMENT_ID::ATTACH_NONE;

    if (hasOffset) {
        C44Matrix matrix = unit.State().m_vehiclePassenger ? unit->GetModelMatrix() : unit->GetMatrix();
        matrix.d0 = 0.0f;
        matrix.d1 = 0.0f;
        matrix.d2 = 0.0f;
        C3Vector rotated = offset * matrix;
        missile->m_impactPos.x = missile->m_impactPos.x + rotated.x;
        missile->m_impactPos.y = rotated.y + missile->m_impactPos.y;
        missile->m_impactPos.z = rotated.z + missile->m_impactPos.z;
    }

    missile->m_flags &= ~MISSILE_FLAGS::MISSILE_FLAG_BOUNCING;
    missile->m_currentTarget = 0;
    int32_t missileCount = 1;

    if (spellVisual && spellVisual->m_missileMotion) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_MOTION_SCRIPT_SETUP_MASK;
        missile->InstallMotionScriptFunction(spellVisual->m_missileMotion);
        SpellMissileMotionRec* motion = g_spellMissileMotionDB.GetRecord(spellVisual->m_missileMotion);

        if (motion && motion->m_missileCount >= 1) {
            missileCount = motion->m_missileCount;
        }
    }

    missile->m_castTime = OsGetAsyncTimeMs();
    missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
    unit.State().m_spells.m_lastMissileTime = missile->m_castTime;

    if (data->m_castFlags & PendingSpellCastData::CastFlags::CAST_HAS_TRAJECTORY) {
        missile->m_pitch = data->m_elevation;
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_TRAJECTORY_SETUP_MASK;
        missile->m_trajectorySpeed = data->m_missileSpeed;
        missile->m_arrivalTime = delay + missile->m_castTime;
    }

    if ((Units::IsLocalClientControlled(unit)) || (unit->m_obj->m_guid == CGPetInfo::GetPet(0) && !unit.Fields().unitFieldCharmedby)) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_LOCAL_COLLISION_DETECTION;
    }

    missile->m_missileCount = missileCount;

    if (missileCount > 1) {
        missile->m_missileIndex = 0;

        for (int32_t i = 1; i < missileCount; i++) {
            missile = CMissile::CopyMissile(missile);
            missile->m_missileIndex = i;
            missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
        }
    }

    if (rec->m_flags & SPELL_VISUAL_FLAG_FIRE_ALL_MISSILES_INSTANTLY) {
        C3Vector position = Units::GetMissileFirePosition(unit);
        Units::ReleaseMissiles(unit, position);
    }
}

void Units::CreateMissile(Unit unit, const TSStackArray<SpellCastTargetPoint>* points, PendingSpellCastData* data, uint32_t ammoDisplayId, uint32_t ammoInventoryType, const SpellVisualRec* rec, int32_t spellId, uint32_t delay) {
    STORM_ASSERT(rec);

    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return;
    }

    float scale = 1.0f;
    CM2Model* model = nullptr;

    if (unit.State().m_spells.m_precastMissileModel && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED)) {
        unit.State().m_spells.m_precastMissileModel->m_refCount++;
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;
        model = unit.State().m_spells.m_precastMissileModel;
        SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

        if (effectName && *effectName->m_fileName) {
            scale = effectName->m_scale;
        }
    } else if (rec->m_missileModel) {
        switch (rec->m_missileModel) {
            case SPELL_MISSILE_MODEL_AMMUNITION_5:
            case SPELL_MISSILE_MODEL_AMMUNITION:
                model = Units::CreateItemModel(unit, ammoDisplayId, ammoInventoryType, nullptr);
                break;

            case SPELL_MISSILE_MODEL_RANGED:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_RANGED, &scale);
                break;

            case SPELL_MISSILE_MODEL_OFFHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, &scale);
                break;

            case SPELL_MISSILE_MODEL_MAINHAND:
                model = Units::CreateItemModel(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, &scale);
                break;

            default: {
                SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(rec->m_missileModel);

                if (effectName && *effectName->m_fileName) {
                    model = World::s_m2Scene->CreateModel(effectName->m_fileName, M2_MODEL_CREATE_FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL);
                    scale = effectName->m_scale;
                }

                break;
            }
        }
    } else if (ammoDisplayId) {
        ItemDisplayInfoRec displayRec;

        if (g_itemDisplayInfoDB.GetRecord(ammoDisplayId, &displayRec)) {
            model = CCharacterComponent::MakeAmmoModel(unit->m_worldModel, &displayRec, ammoInventoryType);
        }
    }

    if (!model) {
        model = World::s_m2Scene->CreateModel("Spells\\ErrorCube.mdx", 0);
    }

    AnimationDataRec* animation = g_animationDataDB.GetRecord(Units::GetCurrentTorsoAnimId(unit));

    if (animation && (animation->m_behaviorID == ANIM_ATTACK_RIFLE || animation->m_behaviorID == ANIM_LOAD_RIFLE || animation->m_behaviorID == ANIM_HOLD_RIFLE)) {
        model->SetFadeAlpha(0.0f);
    }

    CMissile* missile = CMissile::NewMissile();
    missile->m_model = model;
    missile->m_caster = unit->m_obj->m_guid;
    missile->m_targetGuid = WOWGUID();
    missile->m_spellID = spell.m_ID;
    missile->m_castID = data->m_castCount;
    missile->m_speed = spell.m_speed;
    missile->m_baseSpeed = spell.m_speed;
    missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
    missile->m_hitResult = MISS_NONE;
    missile->m_missReason = MISS_NONE;

    if (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if (item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && (item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_BOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW || item->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_THROWN)) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_ATTACH_ON_HIT;
        }
    }

    missile->m_scale = scale;
    missile->m_soundKitID = rec->m_missileSound;
    const SpellVisualRec* spellVisual = GetSpellVisual(&spell);

    if (spellVisual) {
        float height = spellVisual->m_missileFollowGroundHeight * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (height <= MISSILE_MIN_HEIGHT) {
            height = MISSILE_MIN_HEIGHT;
        }

        missile->m_groundOffset = height;
        float rate = spellVisual->m_missileFollowGroundDropSpeed * SPELL_VISUAL_GROUND_PARAMETER_SCALE;

        if (rate <= MISSILE_MIN_GROUND_DROP_SPEED) {
            rate = MISSILE_MIN_GROUND_DROP_SPEED;
        }

        missile->m_followGroundRate = rate;
        float approach = SPELL_VISUAL_GROUND_PARAMETER_SCALE * spellVisual->m_missileFollowGroundApproach;

        if (approach < 0.0f) {
            approach = 0.0f;
        } else if (approach >= 1.0f) {
            approach = 1.0f;
        }

        missile->m_followGroundStart = approach;
        missile->m_motionFlags = spellVisual->m_missileFollowGroundFlags;

        if (spellVisual->m_missileFollowGroundFlags & SPELL_VISUAL_FOLLOW_GROUND_ENABLED) {
            missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_GROUND_FOLLOW_SETUP_MASK;
        }
    }

    int32_t attachment = (rec->m_flags & SPELL_VISUAL_FLAG_RAW_ATTACHMENT_IDS) ? rec->m_missileDestinationAttachment : s_effectAttachmentIds[rec->m_missileDestinationAttachment];
    missile->m_impactPos = points->m_data[0].m_position;
    missile->m_transportGuid = points->m_data[0].m_transport;
    missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_HIT;
    missile->m_attachmentID = attachment;
    missile->m_attachOffset = C3Vector(rec->m_missileImpactOffset[0], -rec->m_missileImpactOffset[1], rec->m_missileImpactOffset[2]);
    missile->m_targetPoints.Set(points->m_count, points->m_data);
    missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_BOUNCING;
    missile->m_currentTarget = 0;
    int32_t missileCount = 1;

    if (spellVisual && spellVisual->m_missileMotion) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_MOTION_SCRIPT_SETUP_MASK;
        missile->InstallMotionScriptFunction(spellVisual->m_missileMotion);
        SpellMissileMotionRec* motion = g_spellMissileMotionDB.GetRecord(spellVisual->m_missileMotion);

        if (motion && motion->m_missileCount >= 1) {
            missileCount = motion->m_missileCount;
        }
    }

    missile->m_castTime = OsGetAsyncTimeMs();
    missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
    unit.State().m_spells.m_lastMissileTime = missile->m_castTime;

    if (data->m_castFlags & PendingSpellCastData::CastFlags::CAST_HAS_TRAJECTORY) {
        missile->m_pitch = data->m_elevation;
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_TRAJECTORY_SETUP_MASK;
        missile->m_trajectorySpeed = data->m_missileSpeed;
        missile->m_arrivalTime = delay + missile->m_castTime;
    }

    if ((Units::IsLocalClientControlled(unit)) || (unit->m_obj->m_guid == CGPetInfo::GetPet(0) && !unit.Fields().unitFieldCharmedby)) {
        missile->m_flags |= MISSILE_FLAGS::MISSILE_FLAG_LOCAL_COLLISION_DETECTION;
    }

    missile->m_missileCount = missileCount;

    if (missileCount > 1) {
        missile->m_missileIndex = 0;

        for (int32_t i = 1; i < missileCount; i++) {
            missile = CMissile::CopyMissile(missile);
            missile->m_missileIndex = i;
            missile->SetReadyToFire(&Units::MakeEffects(unit).m_missileList);
        }
    }

    if (rec->m_flags & SPELL_VISUAL_FLAG_FIRE_ALL_MISSILES_INSTANTLY) {
        C3Vector position = Units::GetMissileFirePosition(unit);
        Units::ReleaseMissiles(unit, position);
    }
}

void Units::ChatBubbleRemove(Unit unit) {
    if (unit.State().m_chatBubble) {
        CGChatBubbleFrame::Remove(unit.State().m_chatBubble);
        unit.State().m_chatBubble = nullptr;
    }
}

void Units::ChatBubbleShow(Unit unit, int32_t type, const char* text) {
    if (unit.State().m_namePlate || !text || !*text || !unit->m_worldObject) {
        return;
    }

    switch (type) {
        case CHAT_MSG_SAY:
        case CHAT_MSG_PARTY:
        case CHAT_MSG_YELL:
        case CHAT_MSG_MONSTER_SAY:
        case CHAT_MSG_MONSTER_YELL:
        case CHAT_MSG_PARTY_LEADER: {
            CVar* cvar = (type == CHAT_MSG_PARTY || type == CHAT_MSG_PARTY_LEADER) ? g_chatBubblesPartyCVar : g_chatBubblesCVar;

            if (!cvar->m_intValue) {
                return;
            }

            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            if (!player) {
                return;
            }

            C3Vector delta = unit->GetPosition() - player->GetPosition();

            if (delta.y * delta.y + delta.z * delta.z + delta.x * delta.x <= 625.0f) {
                CImVector color = CGChat::GetChatColor(type);
                Units::ChatBubbleRemove(unit);
                unit.State().m_chatBubble = CGChatBubbleFrame::GetNewChatBubble(CGWorldFrame::GetActive());
                WOWGUID guid = unit->m_obj->m_guid;
                unit.State().m_chatBubble->Initialize(guid, text, color);
            }

            break;
        }

        default:
            break;
    }
}

uint32_t Units::GetPortraitDisplayId(Unit unit) {
    uint32_t displayId = unit.State().m_appearance->m_displayId;

    if (!displayId || unit.Fields().unitFieldNativedisplayid != unit.Fields().unitFieldDisplayid) {
        return unit.Fields().unitFieldDisplayid;
    }

    return displayId;
}

bool Units::IsTracked(Unit unit) {
    return CGMinimapFrame::s_trackingInfo && CGMinimapFrame::s_trackingInfo->m_type == TRACKING_TYPE::TRACKING_TYPE_NPC_FLAGS && (unit.Fields().unitNpcFlags & CGMinimapFrame::s_trackingInfo->m_npcFlags);
}

BOOL IsUnarmedAnim(uint32_t animId) {
    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);
    int32_t behavior = rec ? rec->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_ATTACK_UNARMED:
        case ANIM_PARRY_UNARMED:
        case ANIM_READY_UNARMED:
        case ANIM_ATTACK_UNARMED_OFF:
        case ANIM_SPECIAL_UNARMED:
            return TRUE;

        default:
            return FALSE;
    }
}

void Units::ClearWeaponTrail(Unit unit, int32_t hand) {
    if (unit.State().m_weapons.m_weaponTrails[hand]) {
        WeaponTrailClose(unit.State().m_weapons.m_weaponTrails[hand]);
        unit.State().m_weapons.m_weaponTrails[hand] = nullptr;
    }
}

BOOL Units::IsPlayingUnarmedAnim(Unit unit) {
    uint32_t sequence = INVALID_ANIMATION;

    if (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        if (unit.State().m_animation.m_splitBone == -1 || (sequence = unit->m_worldModel->GetBoneSequenceId(unit.State().m_animation.m_splitBone)) == INVALID_ANIMATION) {
            sequence = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
        }
    }

    return IsUnarmedAnim(sequence) || (IsMeleeAttackAnim(sequence) && !Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false));
}

void Units::AddHandItem(Unit unit, int32_t hand) {
    if ((unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::NO_ATTACHED_WEAPONS) || !unit->m_worldModel) {
        return;
    }

    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);

    if (!item) {
        return;
    }

    ItemDisplayInfoRec displayRec;

    if (!Units::GetVirtualItemDisplayRec(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), displayRec)) {
        return;
    }

    SHEATHE_TYPE sheatheType = static_cast<SHEATHE_TYPE>(item->m_sheatheType);
    bool sheathed;

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        sheathed = hand != 2;
    } else if (hand == 1 && Units::IsPlayingUnarmedAnim(unit)) {
        sheathed = Units::ResolveSheathState(unit.State().m_appearance->m_sheatheState, Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false), item) == WEAPONMODE_SHEATHEDMODE;
    } else {
        sheathed = unit.State().m_appearance->m_sheatheState == WEAPONMODE_SHEATHEDMODE;
    }

    bool shield = item->m_inventoryType == INVTYPE_SHIELD;
    bool ranged = item->m_inventoryType == INVTYPE_RANGEDRIGHT || item->m_inventoryType == INVTYPE_THROWN;
    uint32_t attachId;
    INVENTORY_SLOTS invSlot;
    bool mainHand;

    if (hand == 0) {
        const CGUnitVirtualItem* mainItem;

        if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) && (mainItem = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true)) && mainItem->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            return;
        }

        attachId = MODEL_ATTACHMENT_ID::ATTACH_HANDR;
        invSlot = INVSLOT_MAINHAND;
        mainHand = true;
    } else if (hand == 1) {
        const CGUnitVirtualItem* offItem;

        if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) {
            Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

            if (!Units::IsDisarmed(unit, 0) && (offItem = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true)) && offItem->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
                return;
            }
        }

        if (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND) {
            return;
        }

        const CGUnitVirtualItem* mainItem;

        if (!(unit->m_obj->m_type & TYPE_PLAYER) && (mainItem = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false)) && mainItem->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            uint8_t subclass = mainItem->m_subclassID;

            if (subclass == ITEM_SUBCLASS_WEAPON_AXE2 || subclass == ITEM_SUBCLASS_WEAPON_MACE2 || subclass == ITEM_SUBCLASS_WEAPON_SWORD2 || subclass == ITEM_SUBCLASS_WEAPON_STAFF
                || subclass == ITEM_SUBCLASS_WEAPON_EXOTIC2 || subclass == ITEM_SUBCLASS_WEAPON_POLEARM || subclass == ITEM_SUBCLASS_WEAPON_SPEAR || subclass == ITEM_SUBCLASS_WEAPON_FISHING_POLE) {
                return;
            }
        }

        attachId = MODEL_ATTACHMENT_ID::ATTACH_HANDL;
        invSlot = INVSLOT_OFFHAND;
        mainHand = false;
    } else {
        if (unit.State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE) {
            CCharacterComponent::RemoveHandItem(unit->m_worldModel, INVSLOT_RANGED, SHEATHE_NONE, false);
            return;
        }

        if (!Units::IsDisarmed(unit, !ranged)) {
            Units::ShowRangedWeapon(unit, false, nullptr);
        }

        return;
    }

    CM2Model* model = nullptr;

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
        for (CM2Model* attached = unit->m_worldModel->m_attachList; attached; attached = attached->m_attachNext) {
            if (attached->m_attachmentId == attachId) {
                attached->m_refCount++;
                model = attached;
                attached->DetachFromParent();
                break;
            }
        }
    }

    MODEL_ATTACHMENT_ID link = CCharacterComponent::AddHandItem(unit->m_worldModel, &displayRec, invSlot, sheatheType, sheathed, shield, ranged, 0);

    if (unit.State().m_appearance->m_characterComponent) {
        unit.State().m_appearance->m_characterComponent->SetItemSlotUsingAttachSlot(ITEMSLOT_NONE, link);
    }

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        MODEL_ATTACHMENT_ID visualLink = sheathed ? CCharacterComponent::GetSheatheLink(static_cast<SHEATHE_TYPE>(item->m_sheatheType), mainHand) : static_cast<MODEL_ATTACHMENT_ID>(attachId);
        static_cast<CGPlayer_C*>(unit.Object())->UpdateHandItemVisual(visualLink, hand);
    }

    if (model) {
        STORM_ASSERT(model->GetParent() == NULL);
        model->AttachToParent(unit->m_worldModel, attachId, nullptr, 0);
        model->Release();
    }
}

Unit Units::GetVehicleUnit(Unit unit) {
    return unit.State().m_vehiclePassenger ? unit.State().m_vehiclePassenger->GetVehicleUnit() : nullptr;
}

float Units::GetMeleeChanceToCrit(Unit unit) {
    float base = GetGameTableValue(GAME_TABLE_CHANCE_TO_MELEE_CRIT_BASE, 0, unit.Fields().classId - 1);
    float ratio = GetGameTableValue(GAME_TABLE_CHANCE_TO_MELEE_CRIT, unit.Fields().unitFieldLevel - 1, unit.Fields().classId - 1);

    if (ratio == 0.0f) {
        return 0.0f;
    }

    int32_t agility = Units::GetEffectiveStat(unit, STAT_AGILITY);
    return (ratio * agility + base) * 100.0f;
}

double Units::GetHealthModifier(Unit unit) {
    if (unit.Fields().unitFieldPetnumber) {
        Unit owner = Unit::From(ClntObjMgrObjectPtr(unit.Fields().unitFieldCreatedby, TYPE_PLAYER, __FILE__, __LINE__));

        if (owner && owner.Fields().classId == CLASS_HUNTER) {
            return 1.0;
        }
    }

    WOWGUID none = WOWGUID();
    CreatureStats_C* stats = g_creatureDBCache.GetRecord(unit->m_obj->m_entryID, none, nullptr, nullptr, false);

    if (stats) {
        return stats->m_hpModifier;
    }

    return 0.0;
}

double Units::GetPowerModifier(Unit unit) {
    if (unit.Fields().unitFieldPetnumber) {
        Unit owner = Unit::From(ClntObjMgrObjectPtr(unit.Fields().unitFieldCreatedby, TYPE_PLAYER, __FILE__, __LINE__));

        if (owner && owner.Fields().classId == CLASS_HUNTER) {
            return 1.0;
        }
    }

    WOWGUID none = WOWGUID();
    CreatureStats_C* stats = g_creatureDBCache.GetRecord(unit->m_obj->m_entryID, none, nullptr, nullptr, false);

    if (stats) {
        return stats->m_mpModifier;
    }

    return 0.0;
}

float Units::GetManaRegenRateFromSpirit(Unit unit) {
    int32_t spirit = Units::GetEffectiveStat(unit, STAT_SPIRIT);
    int32_t intellect = Units::GetEffectiveStat(unit, STAT_INTELLECT);
    return GetGameTableValue(GAME_TABLE_REGEN_MP_PER_SPIRIT, unit.Fields().unitFieldLevel - 1, unit.Fields().classId - 1) * sqrt(static_cast<double>(intellect)) * spirit;
}

float Units::GetHealthRegenRateFromSpirit(Unit unit) {
    int32_t spirit = Units::GetEffectiveStat(unit, STAT_SPIRIT);
    int32_t baseSpirit = spirit <= s_baseSpiritRegenCap ? spirit : s_baseSpiritRegenCap;
    int32_t classIndex = unit.Fields().classId - 1;
    int32_t levelIndex = unit.Fields().unitFieldLevel - 1;
    float baseRatio = GetGameTableValue(GAME_TABLE_OCT_REGEN_HP, levelIndex, classIndex);
    float ratio = GetGameTableValue(GAME_TABLE_REGEN_HP_PER_SPIRIT, levelIndex, classIndex);
    return ratio * (spirit - baseSpirit) + baseSpirit * baseRatio;
}

void Units::UpdateUnitNameText(Unit unit) {
    if (unit->m_nameDesc) {
        PlayerNameTriggerNameRegenerate(unit->m_nameDesc);
    }

    if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
        namePlate->UpdateNameDisplay(unit);
    }
}

void NameQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    Unit unit = Unit::Find(guid);

    if (!unit) {
        return;
    }

    Units::DestroyNamePlate(unit);
    CGGameUI::UnitNameUpdate(guid);

    TotemInfo* totem = CGGameUI::GetTotemInfo(guid);

    if (totem) {
        totem->m_name = Units::GetUnitName(unit, nullptr, 1);
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_TOTEM_UPDATE, "%d", totem->m_slot + 1);
    }
}

int32_t Units::UpdateObjectNameStringForUnit(Unit unit, int32_t flags, char* buffer, uint32_t size, BOOL resolveMirrorImage) {
    if (resolveMirrorImage && Units::HasAuraEffect(unit, SPELL_AURA_INITIALIZE_IMAGES)) {
        SpellRec spellRec;

        for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
            AuraData* aura = Units::GetAura(unit, i);

            if (!g_spellDB.GetRecord(aura->m_spellId, &spellRec)) {
                continue;
            }

            for (int32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
                if (spellRec.m_effectAura[effect] != SPELL_AURA_INITIALIZE_IMAGES || !(aura->m_flags & (1 << effect))) {
                    continue;
                }

                Unit creator = Unit::Find(aura->m_creator);

                if (creator) {
                    return Units::UpdateObjectNameStringForUnit(creator, flags, buffer, size, 0);
                }
            }
        }
    }

    char afkText[32] = {};
    char dndText[32] = {};
    char gmText[32] = {};
    char devText[32] = {};
    Units::GetAFKText(unit, afkText, sizeof(afkText));
    Units::GetDNDText(unit, dndText, sizeof(dndText));
    Units::GetGMText(unit, gmText, sizeof(gmText));
    Units::GetDevText(unit, devText, sizeof(devText));

    char titleText[1024] = {};
    char guildText[100] = {};
    char subNameText[1024] = {};
    char summonedText[1024] = {};
    char foreignText[8] = {};

    int32_t lines = 0;
    Units::GetUnitChosenTitle(unit, titleText, sizeof(titleText), (flags & OBJECT_NAME_PLAYER_PVP_TITLE) != 0, &lines);

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        if (flags & OBJECT_NAME_PLAYER_GUILD) {
            const char* guildName = static_cast<CGPlayer_C*>(unit.Object())->GetPlayerGuildNameText();

            if (guildName && *guildName) {
                SStrPrintf(guildText, sizeof(guildText), "\n<%s>", guildName);
                lines++;
            }
        }

        const char* realm = nullptr;
        Units::GetUnitName(unit, &realm, 1);

        if (realm && *realm && unit->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
            SStrPrintf(foreignText, sizeof(foreignText), FrameScript_GetFormat("FOREIGN_SERVER_LABEL", -1, GENDER_NOT_APPLICABLE));
        }
    } else {
        const CreatureStats_C* stats = unit.State().m_stats;

        if (stats && *stats->m_subName) {
            const char* subName = stats->m_subName;

            if (!unit.Fields().unitFieldPetnumber && subName && *subName) {
                SStrPrintf(subNameText, sizeof(subNameText), "\n<%s>", subName);
                lines++;
            }
        }

        char summonedBy[128] = {};
        CGTooltip::GetSummonedByString(unit, summonedBy, sizeof(summonedBy));

        if (summonedBy[0]) {
            SStrPrintf(summonedText, sizeof(summonedText), "\n<%s>", summonedBy);
            lines++;
        }
    }

    SStrPrintf(buffer, size, "%s%s%s%s%s%s%s%s%s", afkText, dndText, gmText, devText, titleText, guildText, subNameText, summonedText, foreignText);

    return lines;
}

static void ObjectNameCacheCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
}

const char* GetObjectNameFromGuid(const WOWGUID& guid) {
    const char* name = nullptr;

    if (guid.IsPlayer()) {
        NameCache* record = g_nameDBCache.GetRecord(guid.m_guid, guid, ObjectNameCacheCallback, nullptr, true);

        if (record) {
            record->FullName(s_objectNameBuffers[s_objectNameIndex], sizeof(s_objectNameBuffers[0]));
            name = s_objectNameBuffers[s_objectNameIndex++];

            if (s_objectNameIndex >= 2) {
                s_objectNameIndex = 0;
            }
        }
    } else {
        uint64_t type = guid.GetType();

        if (type == WOWGUID_TYPE_CREATURE || type == WOWGUID_TYPE_VEHICLE) {
            Unit unit = Unit::Find(guid);

            if (unit) {
                name = Units::GetUnitName(unit, nullptr, 1);
            } else {
                CreatureStats_C* stats = g_creatureDBCache.GetRecord(guid.GetEntry(), guid, ObjectNameCacheCallback, nullptr, true);

                if (stats) {
                    name = stats->m_name[0];
                }
            }
        } else if (type == WOWGUID_TYPE_PET) {
            PetNameCache* pet = g_petNameCache.GetRecord(guid.GetEntry(), guid, ObjectNameCacheCallback, nullptr, true);

            if (pet) {
                name = pet->m_name;
            }
        } else if (type == WOWGUID_TYPE_GAMEOBJECT) {
            GameObjectStats_C* stats = g_gameObjectDBCache.GetRecord(guid.GetEntry(), guid, ObjectNameCacheCallback, nullptr, true);

            if (stats) {
                name = stats->GetName(0);
            }
        }
    }

    if (!name || !*name) {
        name = FrameScript_GetText("UNKNOWNOBJECT", -1, GENDER_NOT_APPLICABLE);
    }

    if (!name || !*name) {
        return "UKNOWNOBJECT";
    }

    return name;
}

static bool GetNamePlateScreenPos(Unit unit, CGWorldFrame* worldFrame, C3Vector* screen) {
    C3Vector position = unit->GetNamePosition();
    position.z = position.z + 0.6666667f;
    return worldFrame->GetScreenCoordinates(position, screen, nullptr);
}

static float NamePlateScreenCenterDistanceSquared(C3Vector position) {
    static C3Vector s_screenCenter(0.4f, 0.3f, 0.0f);

    C3Vector delta(position.x - s_screenCenter.x, position.y - s_screenCenter.y, position.z - s_screenCenter.z);
    C2Vector delta2(delta);

    return delta2.x * delta2.x + delta2.y * delta2.y;
}

void Units::ClearNamePlateFocus() {
    if (Units::s_namePlateFocus) {
        Units::s_namePlateFocus->OnLoseFocus();
    }

    Units::s_namePlateFocus = nullptr;
}

void Units::NamePlateUpdateRaidTarget(Unit unit) {
    if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
        namePlate->UpdateRaidTargetDisplay(GetRaidTargetIndexFromGuid(unit->m_obj->m_guid));
    }
}

void Units::RecreateNamePlate(Unit unit) {
    if (unit->m_nameDesc) {
        PlayerNameDelete(unit->m_nameDesc);
    }

    WOWGUID guid = unit->m_obj->m_guid;
    unit->m_nameDesc = PlayerNameCreate(guid);
}

CGNamePlateFrame* CGNamePlateFrame::GetNewNameplateFrame(CSimpleFrame* parent) {
    CGNamePlateFrame* frame = s_unusedNamePlates.Head();

    if (!frame) {
        void* data = CGNamePlateFrame::Alloc(sizeof(CGNamePlateFrame));
        return data ? new (data) CGNamePlateFrame(parent) : nullptr;
    }

    s_unusedNamePlates.UnlinkNode(frame);

    return frame;
}

static void NamePlateSort(CGNamePlateFrame* frame) {
    s_namePlates.UnlinkNode(frame);

    float distance = NamePlateScreenCenterDistanceSquared(frame->m_position);

    for (CGNamePlateFrame* node = s_namePlates.Head(); node; node = s_namePlates.Next(node)) {
        if (NamePlateScreenCenterDistanceSquared(node->m_position) <= distance) {
            s_namePlates.LinkNode(frame, TSLIST_LINK_BEFORE, node);
            return;
        }
    }

    s_namePlates.LinkToTail(frame);
}

void Units::NamePlateAddOrUpdate(Unit unit, const C3Vector& position, CGWorldFrame* worldFrame) {
    STORM_ASSERT(worldFrame);

    CGNamePlateFrame* frame = Units::GetNamePlateFrame(unit);

    if (!frame) {
        frame = CGNamePlateFrame::GetNewNameplateFrame(worldFrame);
        Units::MakeNamePlate(unit, frame);
        frame->Initialize(unit);
        frame->Show();
        frame->m_position = position;
        NamePlateSort(frame);
        worldFrame->SetNamePlateUpdate();

        Units::ChatBubbleRemove(unit);

        Units::UpdateSpellCastBars(unit, FrameTime::s_curTimeMs);
        unit->ObjectNameVisibilityChanged();
        return;
    }

    if (Units::s_namePlateFlags & NAMEPLATE_FLAG_UPDATE_LEVELS) {
        frame->UpdateLevelDisplay(unit);
    }

    if (Units::s_namePlateFlags & NAMEPLATE_FLAG_UPDATE_COLOR) {
        frame->UpdateColorDisplay(unit);
    }

    C3Vector oldPosition = frame->m_position;
    C3Vector delta(position.x - oldPosition.x, position.y - oldPosition.y, position.z - oldPosition.z);
    C2Vector delta2(delta);

    if ((Units::s_namePlateFlags & NAMEPLATE_FLAG_RESORT_ALL) || delta2.y * delta2.y + delta2.x * delta2.x != 0.0f) {
        frame->m_position = position;
        NamePlateSort(frame);
        worldFrame->SetNamePlateUpdate();
    }
}

void Units::UnitNameplatesReposition(CGWorldFrame* worldFrame) {
    CGNamePlateFrame* frame = s_namePlates.Head();

    while (frame) {
        CGNamePlateFrame* next = s_namePlates.Next(frame);

        if (s_cvNameplateAllowOverlap && s_cvNameplateAllowOverlap->m_intValue) {
            C3Vector position = frame->m_position;
            frame->SetPoint(FRAMEPOINT_TOP, worldFrame, FRAMEPOINT_BOTTOMLEFT, position.x, position.y, 1);
            frame->SetFrameDepth(position.z - worldFrame->m_layoutDepth, true);
        } else {
            C3Vector position = frame->m_position;
            SmartScreenRectPositionFrame(SRECTGRID_NAMEPLATES, frame, worldFrame, position, 0);
        }

        frame = next;
    }

    CLayoutFrame::ResizePending();
}

void Units::CancelOpenStable(Unit unit) {
    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !Units::HasAuraEffect(unit, SPELL_AURA_OPEN_STABLE)) {
        return;
    }

    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        if (!(Units::GetAura(unit, i)->m_flags & AURA_FLAG_CANCELABLE)) {
            continue;
        }

        if (!g_spellDB.GetRecord(Units::GetAura(unit, i)->m_spellId, &spell)) {
            continue;
        }

        for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
            if (spell.m_effectAura[j] == SPELL_AURA_OPEN_STABLE) {
                Spell_C_CancelAura(&spell, unit, -1);
            }
        }
    }
}

void Units::CancelShapeshiftForMount(Unit unit) {
    if (Units::IsShapeShifted(unit)) {
        Units::CancelShapeshift(unit);
    }

    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || unit.Fields().unitFieldNativedisplayid == unit.Fields().unitFieldDisplayid) {
        return;
    }

    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        AuraData& aura = unit.State().m_auras->m_data[i];

        if (!(aura.m_flags & AURA_FLAG_CANCELABLE) || !g_spellDB.GetRecord(aura.m_spellId, &spell)) {
            continue;
        }

        for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
            if (spell.m_effectAura[effect] != SPELL_AURA_MOD_SHAPESHIFT) {
                continue;
            }

            SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(spell.m_effectMiscValue[effect]);

            if (!form) {
                continue;
            }

            for (uint32_t d = 0; d < NUM_SHAPESHIFT_DISPLAY_IDS; d++) {
                if (!form->m_creatureDisplayID[d]) {
                    continue;
                }

                const CreatureDisplayRow* display = CreatureLooks::FindDisplay(form->m_creatureDisplayID[d]);
                const CreatureModelRow* model = display ? CreatureLooks::ModelOf(*display) : nullptr;

                if (model && static_cast<int32_t>(model->flags) >= 0) {
                    Spell_C_CancelAura(&spell, unit, -1);
                    break;
                }
            }
        }
    }
}

void Units::NamePlateClearAll() {
    CGNamePlateFrame* frame = s_namePlates.Head();

    while (frame) {
        CGNamePlateFrame* next = s_namePlates.Next(frame);
        Unit unit = Unit::Find(frame->m_guid);

        if (unit) {
            Units::DestroyNamePlate(unit);
        }

        frame = next;
    }
}

void Units::SetNamePlateFocus(const C2Vector& position) {
    if (CGInputControl::GetActive()->m_flags & INPUT_FREE_LOOK_MASK) {
        return;
    }

    CGNamePlateFrame* focus = nullptr;

    for (CGNamePlateFrame* frame = s_namePlates.Head(); frame; frame = s_namePlates.Next(frame)) {
        if (frame->m_guid == CGGameUI::m_lockedTarget) {
            continue;
        }

        if (!frame->PtInFrameRect(position)) {
            continue;
        }

        if (!focus || focus->m_position.z > frame->m_position.z) {
            focus = frame;
        }
    }

    if (focus == Units::s_namePlateFocus) {
        return;
    }

    if (Units::s_namePlateFocus) {
        Units::s_namePlateFocus->OnLoseFocus();
    }

    Units::s_namePlateFocus = focus;

    if (focus) {
        focus->OnGainFocus();
    }
}

BOOL Units::ShouldShowNamePlate(Unit unit, CGWorldFrame* worldFrame, C3Vector* position) {
    if (unit.Fields().unitFieldHealth <= 0) {
        return FALSE;
    }

    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) {
        return FALSE;
    }

    if (!unit->m_worldObject || !World::QueryObjectVisible(unit->m_worldObject)) {
        return FALSE;
    }

    if (!CGGameUI::m_visible) {
        return FALSE;
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (!camera) {
        return FALSE;
    }

    Unit target = Unit::Find(camera->m_targetGUID);

    if (!target || target == unit) {
        return FALSE;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return FALSE;
    }

    bool friendly;

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        friendly = Units::CanCooperate(player, unit);
    } else {
        friendly = !Units::CanAttack(player, unit);
    }

    if (!friendly && (unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP)) {
        return FALSE;
    }

    if (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_NAME_PLATE)) {
        return FALSE;
    }

    if (!g_nameplateShowEnemiesCVar->m_intValue && !friendly) {
        return FALSE;
    }

    if (!g_nameplateShowFriendsCVar->m_intValue && friendly) {
        return FALSE;
    }

    if (Units::GetCreatureType(unit) == CREATURE_TYPE_CRITTER) {
        return FALSE;
    }

    if (Units::GetCreatureType(unit) == CREATURE_TYPE_NON_COMBAT_PET) {
        return FALSE;
    }

    if (unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) {
        WOWGUID guid = unit->m_obj->m_guid;

        if (!CGGameUI::IsRaidMemberOrPet(guid)) {
            return FALSE;
        }
    }

    Unit owner = Unit::Find(*Units::GetOwnerGUID(unit));

    if (owner && (owner->m_obj->m_type & TYPE_PLAYER)) {
        if (Units::HasCreator(unit) && !Units::HasSummoner(unit) && (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_NPC)) {
            return FALSE;
        }

        if (Units::GetCreatureType(unit) == CREATURE_TYPE_TOTEM) {
            if (friendly ? !g_nameplateShowFriendlyTotemsCVar->m_intValue : !g_nameplateShowEnemyTotemsCVar->m_intValue) {
                return FALSE;
            }
        } else if (Units::GetCreatorGuid(unit)) {
            if (friendly ? !g_nameplateShowFriendlyGuardiansCVar->m_intValue : !g_nameplateShowEnemyGuardiansCVar->m_intValue) {
                return FALSE;
            }
        } else if (friendly ? !g_nameplateShowFriendlyPetsCVar->m_intValue : !g_nameplateShowEnemyPetsCVar->m_intValue) {
            return FALSE;
        }
    }

    if ((unit->m_obj->m_type & TYPE_PLAYER) && !friendly && !Units::CanAttack(player, unit)) {
        return FALSE;
    }

    if (!World::QueryObjectVisible(unit->m_worldObject) || !GetNamePlateScreenPos(unit, worldFrame, position)) {
        return FALSE;
    }

    MapRec* map = g_mapDB.GetRecord(CGGameUI::m_iCurrentMapID);

    if (!map || map->m_instanceType != MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD) {
        C3Vector delta = unit->GetPosition() - target->GetPosition();

        if (delta.y * delta.y + delta.x * delta.x + delta.z * delta.z > MAX_NAMEPLATE_DIST_SQUARED) {
            return FALSE;
        }
    }

    return TRUE;
}

void Units::AddWorldHonorGainText(Unit unit, int32_t honor, int32_t pvpRank, const char* victimName) {
    char text[64];
    memset(text, 0, sizeof(text));
    const char* label;

    if (honor <= 0) {
        label = FrameScript_GetText("DK", -1, GENDER_NOT_APPLICABLE);

        if (!label || !*label) {
            label = "DK";
        }
    } else {
        label = FrameScript_GetText("HK", -1, GENDER_NOT_APPLICABLE);

        if (!label || !*label) {
            label = "HK";
        }
    }

    SStrPrintf(text, sizeof(text), "%s: %s", label, victimName);
    PlayerNameCreateText(unit->m_nameDesc, WT_HONORGAIN, text, nullptr, &pvpRank);
}

void Units::AddWorldHealingText(Unit unit, const WOWGUID& source, int32_t amount, const SpellRec* spell, bool crit, int32_t unused6) {
    bool isPlayer;

    if (!amount || unit->m_obj->m_guid == Units::s_activeMover || !IsOwnedByActivePlayer(source, &isPlayer) || !g_combatHealingCVar->m_intValue) {
        return;
    }

    char text[32];
    SStrPrintf(text, sizeof(text), "+%d", amount);

    if (isPlayer) {
        PlayerNameCreateText(unit->m_nameDesc, crit ? WT_CRIT_HEAL : WT_HEAL, text, nullptr, nullptr);
    }
}

float Units::GetHeightAboveGround(Unit unit) {
    C3Vector start = unit->GetPosition();
    C3Vector end = start;
    start.z += 1.0f;
    end.z -= 1.0f;
    C3Vector hit = end;
    float distance = 1.0f;
    World::Intersect(start, end, &hit, &distance, WORLD_QUERY_COLLISION_MASK, nullptr);

    return start.z - hit.z;
}

void Units::RemoveChannelEffects(Unit unit, int32_t spellId) {
    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        if (unit.State().m_auras->m_handItemSpellIds[i] == static_cast<uint32_t>(spellId)) {
            return;
        }
    }

    CEffect* effect = unit->m_effectList;

    while (effect) {
        CEffect* current = effect;
        effect = effect->m_next;

        if (current->m_spellId == static_cast<uint32_t>(spellId) && (current->m_flags & (CEffect::EFFECT_FLAGS::EFFECT_PRECAST | CEffect::EFFECT_FLAGS::EFFECT_AURA_ANIMATION | CEffect::EFFECT_FLAGS::EFFECT_USE_SUPPLIED_POSITION))) {
            current->MoveToDestroyList();
        }
    }
}

void Units::StartSwimming(Unit unit, uint32_t time, int32_t spline) {
    if (unit->m_obj->m_guid == Units::s_activeMover) {
        unit.State().m_movement->OnSwimStartLocal(time);
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_SWIMMING);
    } else if (spline || (unit.State().m_movement->m_spline && !(unit.State().m_movement->m_spline->flags & SPLINEFLAG_NO_SPLINE))) {
        unit.State().m_movement->OnSplineStartSwim();
    } else {
        unit.State().m_movement->OnSwimStart(time);
    }
}

void Units::StopSwimming(Unit unit, uint32_t time, int32_t spline) {
    if (unit->m_obj->m_guid == Units::s_activeMover) {
        unit.State().m_movement->OnSwimStopLocal(time);
    } else if (spline || (unit.State().m_movement->m_spline && !(unit.State().m_movement->m_spline->flags & SPLINEFLAG_NO_SPLINE))) {
        unit.State().m_movement->OnSplineStopSwim();
    } else {
        unit.State().m_movement->OnSwimStop(time);
    }
}

void Units::UpdateSwimmingStatus(Unit unit, uint32_t time, int32_t spline) {
    if (unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_DISABLE_GRAVITY) {
        return;
    }

    int32_t liquidType;
    float height;
    int32_t liquidFlags;
    int32_t inLiquid = World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &height, &liquidFlags);
    float depth = 0.0f;

    if (inLiquid) {
        depth = height - unit->GetPosition().z;
    }

    BOOL canSwim = Units::CanSwim(unit) && !unit->GetTransportGUID();
    float swimDepth = unit.State().m_movement->m_collisionHeight * 0.75f;
    float exitDepth = swimDepth - 0.027777778f;
    uint32_t flags = unit.State().m_movement->m_flags;

    if (flags & MOVEMENTFLAG_SWIMMING) {
        if ((flags & MOVEMENTFLAG_ASCENDING) && depth - swimDepth <= 0.33333334f && Units::IsActiveMover(unit)) {
            Units::TryJumpOrAscend(unit, time);
        }

        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) && (!inLiquid || exitDepth > depth || !canSwim)) {
            Units::StopSwimming(unit, time, spline);
        }
    } else {
        if (swimDepth < depth && canSwim && !unit.State().m_movement->IsJumpingUp()) {
            Units::StartSwimming(unit, time, spline);
        }

        if ((unit.State().m_movement->m_collisionHeight * 0.4f < depth) != (unit.State().m_movement->m_collisionHeight * 0.4f < unit.State().m_water.m_swimDepth)) {
            C3Vector position = unit->GetPosition();
            Units::PlaySplashSound(unit, &position);
            Units::CreateRipple(unit, RIPPLE_TRIGGER_UNKNOWN_201);
        }

        unit.State().m_water.m_swimDepth = depth;
    }

    uint32_t wasSwimming = unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING;

    if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING) || (swimDepth < depth && canSwim)) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING;
    } else {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING;
    }

    if (Units::IsActivePlayer(unit) && wasSwimming != (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING)) {
        CGSpellBook::UpdateUsable();
    }
}

void Units::UpdateFlightStatus(Unit unit, uint32_t time) {
    uint32_t flags = unit.State().m_movement->m_flags;

    if (!(flags & MOVEMENTFLAG_CAN_FLY)) {
        return;
    }

    if (!(flags & MOVEMENTFLAG_FLYING)) {
        if (!unit.State().m_movement->IsJumpingUp() && (unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING) && Units::IsActiveMover(unit) && Units::GetHeightAboveGround(unit) >= 1.5f) {
            unit.State().m_movement->OnFlightLocal(time, 1);
            Units::s_flightStatusTime = time;
        }

        return;
    }

    static uint32_t s_nextFlightSoundTime = time + 2000;

    if (static_cast<int32_t>(time - s_nextFlightSoundTime) >= 0) {
        float bound;

        if (CMap::QueryFlightBounds(unit->GetPosition(), &bound)) {
            float collisionHeight = unit.State().m_movement->m_collisionHeight;

            if (bound - 2.0f < unit->GetPosition().z + collisionHeight) {
                if (!Units::GetVehicleRec(unit) || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                    Units::PlayBaseAnimation(unit, ANIM_SWIM_BACKWARDS, ANIM_PLAY_FLAGS::PLAY_NONE);
                    Units::PlayWoundAnimKit(unit, 0);
                }

                const CreatureSoundDataRec* sound = Units::IsMounted(unit) ? unit.State().m_appearance->m_soundDataOverride : Units::GetSoundData(unit);

                if (sound) {
                    C3Vector position = unit->GetPosition();

                    if (Units::IsActivePlayer(unit)) {
                        static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");

                        int32_t atCharacter = s_listenerAtCharacter->m_intValue;
                        SE2SoundKitProperties properties;
                        properties.ResetToDefaults();
                        properties.m_volumeScale = atCharacter ? 0.65f : 1.0f;
                        properties.m_priority = SI2_PRIORITY_OBJECT;
                        SI2::PlaySoundKit(sound->m_soundExertionID, atCharacter ? nullptr : &position, nullptr, &properties, 0, nullptr, 1, 0);
                    } else {
                        SI2::PlaySoundKit(sound->m_soundExertionID, &position, nullptr, nullptr, 0, nullptr, 1, 0);
                    }
                }

                s_nextFlightSoundTime = time + 2000;
            }
        }
    }

    if (time - Units::s_flightStatusTime > 2000 && unit->m_obj->m_guid == Units::s_activeMover && Units::GetHeightAboveGround(unit) < 1.5f && (!(unit->m_obj->m_type & TYPE_PLAYER) || !static_cast<CGPlayer_C*>(unit.Object())->IsCommentatorUberOrInArena())) {
        unit.State().m_movement->OnFlightLocal(time, 0);
    }
}

void Units::SetWeaponTrail(Unit unit, CM2Model* model, uint32_t hand) {
    if (hand > 1) {
        return;
    }

    if (unit.State().m_weapons.m_weaponTrails[hand]) {
        WeaponTrailClose(unit.State().m_weapons.m_weaponTrails[hand]);
    }

    unit.State().m_weapons.m_weaponTrails[hand] = nullptr;
    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), false);

    if (!item) {
        return;
    }

    uint32_t link = unit.Fields().sheatheState ? (hand != 0 ? MODEL_ATTACHMENT_ID::ATTACH_HANDL : MODEL_ATTACHMENT_ID::ATTACH_HANDR) : CCharacterComponent::GetSheatheLink(static_cast<SHEATHE_TYPE>(item->m_sheatheType), hand == 0);

    for (CM2Model* attached = model->m_attachList; attached; attached = attached->m_attachNext) {
        if (attached->m_attachmentId == link) {
            unit.State().m_weapons.m_weaponTrails[hand] = WeaponTrailCreate(attached);
            return;
        }
    }
}

float Units::GetScaledModelScale(Unit unit, const CreatureDisplayRow* displayInfo, const CreatureModelRow* modelData, float* modelScale) {
    float scale = unit->GetScale();

    if (scale < 1.0f) {
        scale = 1.0f;
    }

    float model = Units::GetModelScale(unit, displayInfo, modelData);

    if (modelScale) {
        *modelScale = model;
    }

    return model * scale;
}

int32_t Units::UpdateUnitCollisionBox(Unit unit, int32_t skipFitCheck, BOOL force) {
    if (unit->m_obj->m_type & TYPE_PLAYER) {
        return static_cast<CGPlayer_C*>(unit.Object())->UpdateUnitCollisionBox(skipFitCheck, force);
    }

    const CreatureDisplayRow* displayInfo;

    if (!unit.State().m_stats || !(unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_USE_MODEL_COLLISION_SIZE) || !(displayInfo = CreatureLooks::FindDisplay(unit.Fields().unitFieldNativedisplayid))) {
        unit.State().m_movement->SetCollisionBox(0.6666667f, 2.0277777f, 1.0f, 1.0f, 0);
        return 1;
    }

    float width;
    float height;
    float scale;
    float modelScale;
    const CreatureModelRow* modelData = CreatureLooks::ModelOf(*displayInfo);

    if (modelData) {
        float objectScale = unit->GetScale();

        if (objectScale < 1.0f) {
            objectScale = 1.0f;
        }

        modelScale = Units::GetModelScale(unit, unit.Fields().unitFieldNativedisplayid);
        scale = modelScale * objectScale;
        height = modelData->collisionHeight;
        width = modelData->collisionWidth;
    } else {
        modelScale = 1.0f;
        scale = 1.0f;
        height = 2.0277777f;
        width = 0.6666667f;
    }

    unit.State().m_movement->SetCollisionBox(width, height, scale, modelScale, 0);
    return 1;
}

void Units::UpdateMountTransitionModel(Unit unit) {
    if (!Units::Mount(unit).m_transitionObject || !Units::Effects(unit).m_mountTransitionEffect || !Units::Effects(unit).m_mountTransitionEffect->m_model) {
        return;
    }

    C3Vector position = { 0.0f, 0.0f, 0.0f };
    C3Vector up = { 0.0f, 0.0f, 0.0f };
    C44Matrix inverse;
    float facing;
    SpellVisualsGetMountTransitionPosAndNormal(Units::Mount(unit).m_transitionObject, &position, &up, &facing);

    C44Matrix world = unit->m_worldModel->m_worldTransform;
    inverse = world.AffineInverse(unit->GetTrueScale());

    Units::Effects(unit).m_mountTransitionEffect->m_model->SetWorldTransform(position, facing, unit->GetTrueScale(), up, CM2Model::USE_MODEL_ALIGNMENT);

    C44Matrix transform = Units::Effects(unit).m_mountTransitionEffect->m_model->m_worldTransform;
    CM2Model* model = Units::Effects(unit).m_mountTransitionEffect->m_model;
    model->SetWorldTransform(transform * inverse);

    if (model->m_attachParent) {
        model->m_runtimeFlags |= M2_FLAGS::M2_ATTACHED_DRAW_ENABLED;
    } else {
        model->m_runtimeFlags |= M2_FLAGS::M2_DRAW_ENABLED;
    }

    if (model->m_attachParent) {
        model->m_runtimeFlags |= M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED;
    } else {
        model->m_runtimeFlags |= M2_FLAGS::M2_PARTICLES_ENABLED;
    }

    float alpha = unit->m_worldModel->m_fadeAlpha;
    Units::Effects(unit).m_mountTransitionEffect->m_model->SetFadeAlpha(SpellVisualsGetMountTransitionAlpha(Units::Mount(unit).m_transitionObject) * alpha);
}

static BOOL IsArenaOpponent(const WOWGUID& guid) {
    for (int32_t i = 0; i < MAX_ARENA_ENEMIES; i++) {
        if (CGBattlefieldInfo::m_arenaOpponents[i] == guid) {
            return TRUE;
        }
    }

    return FALSE;
}

void Units::UpdateScriptRegistration(Unit unit) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));
    uint32_t flags = SCRIPT_REGISTRATION_NONE;

    if (Units::IsActivePlayer(unit)) {
        flags = SCRIPT_REGISTRATION_PLAYER;
    }

    if (player) {
        const WOWGUID& pet = player->Fields().unitFieldCharm.m_guid ? player->Fields().unitFieldCharm : player->Fields().unitFieldSummon;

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

    if (IsArenaOpponent(guid)) {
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

void Units::CreateOrDestroyObjectEffectManager(Unit unit) {
    int32_t displayId = Units::Mount(unit).m_displayId;

    if (!displayId) {
        displayId = unit.State().m_appearance->m_displayId;

        if (!displayId || unit.Fields().unitFieldNativedisplayid != unit.Fields().unitFieldDisplayid) {
            displayId = unit.Fields().unitFieldDisplayid;
        }
    }

    const CreatureDisplayRow* displayInfo = CreatureLooks::Stock(CreatureLooks::FindDisplay(displayId));
    int32_t packageId = displayInfo ? displayInfo->objectEffectPackageId : 0;

    if (unit->m_effectManager && unit->m_effectManager->m_packageId != packageId) {
        unit.State().m_animation.m_animEffectStates[0] = OBJECT_EFFECT_STATE_INVALID;
        unit.State().m_animation.m_animEffectStates[1] = OBJECT_EFFECT_STATE_INVALID;
        unit.State().m_animation.m_animEffectStates[2] = OBJECT_EFFECT_STATE_INVALID;
        delete unit->m_effectManager;
        unit->m_effectManager = nullptr;
    }

    if (!packageId || unit->m_effectManager) {
        return;
    }

    void* mem = SMemAlloc(sizeof(CObjectEffectManager), __FILE__, __LINE__, 0);
    unit->m_effectManager = mem ? new (mem) CObjectEffectManager() : nullptr;

    if (unit->m_effectManager->Init(displayInfo->objectEffectPackageId, unit.Object())) {
        unit.State().m_animation.m_animEffectStates[0] = OBJECT_EFFECT_STATE_INVALID;
        unit.State().m_animation.m_animEffectStates[1] = OBJECT_EFFECT_STATE_INVALID;
        unit.State().m_animation.m_animEffectStates[2] = OBJECT_EFFECT_STATE_INVALID;
        Units::UpdateObjectEffectMovementStates(unit);
    } else {
        delete unit->m_effectManager;
        unit->m_effectManager = nullptr;
    }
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
    uint32_t changes = CGPlayer_C::BuildPartyMemberStatsChanges(&oldState, &newState);
    CGPlayer_C::DispatchPartyMemberStatsChanges(newState.m_guid, changes, &oldState, &newState);
}

void Units::CreateProceduralEffect(Unit unit, const SpellRec* spell, const SpellVisualRec* visual, const SpellVisualKitRec* kit, int32_t expireTime, uint32_t flags, WOWGUID guid) {
    uint32_t spellId = spell ? spell->m_ID : 0;

    for (uint32_t i = 0; i < NUM_SPELL_VISUAL_CHAR_PROCS; i++) {
        float param0 = kit->m_charParamZero[i];
        float param1 = kit->m_charParamOne[i];
        float param2 = kit->m_charParamTwo[i];
        float param3 = kit->m_charParamThree[i];

        switch (kit->m_charProc[i]) {
            case SPELL_VISUAL_CHAR_PROC_CHAIN_LIGHTNING:
            case SPELL_VISUAL_CHAR_PROC_CHAIN_LIGHTNING_12: {
                void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                WOWGUID self = unit->m_obj->m_guid;
                effect->AddLightning(expireTime, spellId, kit, &self, flags & (CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND | CEffect::EFFECT_FLAGS::EFFECT_SOUND_ONLY | CEffect::EFFECT_FLAGS::EFFECT_DETACHED_SOUND));
                effect->Release();

                WOWGUID source = WOWGUID();
                Unit target = unit;
                const WOWGUID* targets;
                uint32_t count;

                if ((flags & CEffect::EFFECT_FLAGS::EFFECT_AURA_ANIMATION) && guid && guid != unit->m_obj->m_guid) {
                    target = Unit::Find(guid);

                    if (!target) {
                        break;
                    }

                    source = unit->m_obj->m_guid;
                    targets = &source;
                    count = 1;
                } else if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_CHAIN_SPELL_LOCATION) {
                    targets = nullptr;
                    count = 0;
                } else if (spellId == unit.Fields().unitChannelSpell && unit.Fields().unitFieldChannelObject && unit.State().m_spells.m_chainSpellTargets.Count() <= 1) {
                    targets = &unit.Fields().unitFieldChannelObject;
                    count = 1;
                } else {
                    if (!unit.State().m_spells.m_chainSpellTargets.Count()) {
                        unit.State().m_spells.m_chainSpellTargets.SetCount(0);
                        break;
                    }

                    targets = unit.State().m_spells.m_chainSpellTargets.m_data;
                    count = unit.State().m_spells.m_chainSpellTargets.Count();
                }

                const C3Vector* location = (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_CHAIN_SPELL_LOCATION) ? &unit.State().m_spells.m_chainSpellLocation : nullptr;
                SpellVisualsCreateChainLightning(target, effect, static_cast<int32_t>(param0), param2 != 0.0f, param3 != 0.0f, spellId, targets, count, effect->m_lightning, 12, location, unit.State().m_spells.m_lightningSequence);
                unit.State().m_spells.m_chainSpellTargets.SetCount(0);

                if ((unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_CHAIN_SPELL_LOCATION) && spell && visual && visual->m_impactAreaKit != kit->m_ID) {
                    SpellVisualKitRec* areaKit = g_spellVisualKitDB.GetRecord(visual->m_impactAreaKit);
                    C3Vector position = unit.State().m_spells.m_chainSpellLocation;

                    if (areaKit) {
                        PlaySpellVisuaKitData data(spell, areaKit, SPELL_VISUAL_KIT_AT_POSITION);
                        data.m_position = &position;
                        data.m_playAnim = FALSE;
                        data.m_lightningAttachment = unit.State().m_spells.m_lightningSequence;
                        unit->PlaySpellVisualKit(data);
                    }
                }

                unit.State().m_spells.m_lightningSequence += 2;
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_COLOR_TINT: {
                if (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_HARMFUL_VERTEX_COLORING) && SpellRec::IsHelpfulOrHarmful(spell) == SPELL_DISPOSITION_HARMFUL) {
                    break;
                }

                Units::ReleaseEffectsBySpell(unit, spellId);
                void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                effect->m_spellId = spellId;
                *reinterpret_cast<uint32_t*>(&effect->m_color) = static_cast<int32_t>(param0) | 0xFF000000;
                effect->LinkTo(&Units::MakeEffects(unit).m_procEffects);
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_ECLIPSE: {
                CImVector color;
                *reinterpret_cast<uint32_t*>(&color) = static_cast<uint32_t>(static_cast<int64_t>(param0)) | 0xFF000000;
                SpellVisualsHandleEclipse(color, param1, spell);
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_WEAPON_TRAIL: {
                unit.State().m_weapons.m_pendingWeaponTrailColor = (static_cast<int32_t>(param3) << 24) | static_cast<int32_t>(param0);
                unit.State().m_weapons.m_pendingWeaponTrailDuration = static_cast<int32_t>(param2);
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_FREEZE_ANIMATION: {
                void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                WOWGUID self = unit->m_obj->m_guid;
                effect->CreateProceduralEffectImpl(expireTime, param0, spellId, kit, &self, flags & (CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND | CEffect::EFFECT_FLAGS::EFFECT_SOUND_ONLY | CEffect::EFFECT_FLAGS::EFFECT_DETACHED_SOUND));
                effect->Release();
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_FLASH_COLOR: {
                if (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_HARMFUL_VERTEX_COLORING) && SpellRec::IsHelpfulOrHarmful(spell) == SPELL_DISPOSITION_HARMFUL) {
                    break;
                }

                uint32_t color = static_cast<int32_t>(param0) | 0xFF000000;
                int32_t duration = FloatToInt64(param2 * 1000.0f);
                int32_t delay = FloatToInt64(param1 * 1000.0f);

                // A flash that starts when the clock of the frames reads 0 is none.
                if (!FrameTime::s_curTimeMs) {
                    Units::ReleaseTint(unit);
                    break;
                }

                UnitTint& tint = Units::MakeTint(unit);
                tint.m_flashStartTime = FrameTime::s_curTimeMs;
                tint.m_flashColor = CImVector(static_cast<uint8_t>(color), static_cast<uint8_t>(color >> 8), static_cast<uint8_t>(color >> 16), static_cast<uint8_t>(color >> 24));
                tint.m_flashDelay = delay;
                tint.m_flashDuration = duration;
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_ALPHA: {
                Units::ReleaseAurasBySpell(unit, spellId);

                if (param0 >= 0.0f && param0 <= 1.0f) {
                    void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                    CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                    effect->m_spellId = spellId;
                    effect->m_alpha = param0;
                    effect->m_kitRec = kit;

                    if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::IGNORE_PARENT_EFFECTIVE_ALPHA) {
                        effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_IGNORE_PARENT_EFFECTIVE_ALPHA;
                    }

                    unit->m_fade->m_skipMountAlpha = (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::SKIP_MOUNT_ALPHA) != 0;
                    effect->m_fadeTime = FloatToInt64(param2 * 1000.0f);
                    effect->LinkTo(&Units::MakeEffects(unit).m_auraEffects);
                }

                Units::ApplyModelFade(unit);
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_PROCEDURAL_FADE: {
                uint8_t alpha = static_cast<uint8_t>(FloatToInt64(unit->GetBaseAlpha() * param0));
                int32_t endAlpha = FloatToInt64(param2);
                int32_t hold = FloatToInt64(param3);
                int32_t type = FloatToInt64(param1);
                Units::StartProceduralFade(unit, alpha, type, 500, hold, endAlpha);
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_MOUNT_TRANSITION: {
                if (Units::IsMounted(unit) || Units::Mount(unit).m_model) {
                    break;
                }

                void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                WOWGUID self = unit->m_obj->m_guid;
                effect->AddMountTransition(spellId, kit, &self);
                effect->m_flags |= flags & (CEffect::EFFECT_FLAGS::EFFECT_PRECAST | CEffect::EFFECT_FLAGS::EFFECT_SET_SPECIAL_IDLE);
                effect->Release();
                break;
            }

            case SPELL_VISUAL_CHAR_PROC_ITEM_VISUAL: {
                void* mem = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
                CEffect* effect = mem ? new (mem) CEffect() : nullptr;
                WOWGUID self = unit->m_obj->m_guid;
                effect->InitProceduralEffect(expireTime, static_cast<int32_t>(param1), spellId, kit, &self, flags);
                effect->Release();
                break;
            }

            default: {
                break;
            }
        }
    }
}

static void CritterDisplayCacheCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
}

BOOL Units::IsHostileCritter(Unit unit) {
    if (Units::GetCreatureType(unit) != CREATURE_TYPE_HUMANOID) {
        return FALSE;
    }

    if (Units::IsActivePlayer(unit)) {
        return FALSE;
    }

    if (!(GetVisibleAuraEffectFlags() & AURA_CHANGE_MODEL_HOSTILE_PLAYERS_ONLY)) {
        return TRUE;
    }

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

        if (!player || Units::IsHatedTowards(player, unit)) {
            return TRUE;
        }
    }

    return FALSE;
}

void Units::UpdateCritterDisplay(Unit unit) {
    if (!Units::IsHostileCritter(unit)) {
        if (unit.State().m_appearance->m_displayId) {
            unit.State().m_appearance->m_critterDisplayCreatureId = 0;
            unit.State().m_appearance->m_displayId = 0;
            unit->UpdateDisplayInfo(0);
        }

        return;
    }

    if (!GetVisibleAuraEffectDisplay() || GetVisibleAuraEffectDisplay() == unit.State().m_appearance->m_critterDisplayCreatureId) {
        ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__);

        if (!GetVisibleAuraEffectDisplay() && unit.State().m_appearance->m_critterDisplayCreatureId) {
            unit.State().m_appearance->m_critterDisplayCreatureId = 0;
            unit.State().m_appearance->m_displayId = 0;
            unit->UpdateDisplayInfo(0);
        }

        return;
    }

    WOWGUID guid = unit->m_obj->m_guid;
    CreatureStats_C* stats = g_creatureDBCache.GetRecord(GetVisibleAuraEffectDisplay(), guid, CritterDisplayCacheCallback, nullptr, true);

    if (!stats) {
        return;
    }

    uint32_t numDisplayIDs = (stats->m_displayId[3] != 0) + (stats->m_displayId[2] != 0) + (stats->m_displayId[1] != 0) + (stats->m_displayId[0] != 0);

    if (!numDisplayIDs) {
        return;
    }

    uint32_t displayIDIndex = static_cast<uint32_t>(rand()) % numDisplayIDs;
    STORM_ASSERT(displayIDIndex < numDisplayIDs);
    unit.State().m_appearance->m_critterDisplayCreatureId = GetVisibleAuraEffectDisplay();
    unit.State().m_appearance->m_displayId = stats->m_displayId[displayIDIndex];
    unit->UpdateDisplayInfo(0);
}

static BOOL IsWeaponAnimBehavior(uint32_t animId) {
    AnimationDataRec* animation = g_animationDataDB.GetRecord(animId);
    int32_t behavior = animation ? animation->m_behaviorID : ANIM_COUNT;

    switch (behavior) {
        case ANIM_ATTACK_UNARMED:
        case ANIM_PARRY_UNARMED:
        case ANIM_READY_UNARMED:
        case ANIM_ATTACK_UNARMED_OFF:
        case ANIM_SPECIAL_UNARMED:
            return TRUE;

        default:
            return FALSE;
    }
}

bool Units::IsPlayingWeaponAnim(Unit unit) {
    uint32_t sequence;

    if (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        if (unit.State().m_animation.m_splitBone == -1 || (sequence = unit->m_worldModel->GetBoneSequenceId(unit.State().m_animation.m_splitBone)) == INVALID_ANIMATION) {
            sequence = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
        }
    } else {
        sequence = INVALID_ANIMATION;
    }

    if (IsWeaponAnimBehavior(sequence)) {
        return true;
    }

    return IsMeleeAttackAnim(sequence) && !Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
}

void Units::DropTargetOnDeath(Unit unit) {
    if (unit->m_obj->m_guid != CGGameUI::m_lockedTarget) {
        return;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player && player->State().m_fight.m_combat.m_attacking) {
        player->SetCombatMode();
    }

    Spell_C_CancelAutoRepeat(true);

    if (unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) {
        WOWGUID guid = unit->m_obj->m_guid;

        if (CGGameUI::IsRaidMemberOrPet(guid)) {
            return;
        }
    }

    CGGameUI::Target(WOWGUID());
}

void Units::HandlePendingTrackEvents(Unit unit) {
    STORM_ASSERT(Units::IsActiveMover(unit));

    if (s_pendingAttackTarget) {
        if (ClntObjMgrObjectPtr(s_pendingAttackTarget, TYPE_UNIT, __FILE__, __LINE__) && Units::IsActivePlayer(unit)) {
            static_cast<CGPlayer_C*>(unit.Object())->CombatModeEnter(s_pendingAttackTarget, 0, 0);
        }

        s_pendingAttackTarget = WOWGUID();
    } else if (s_pendingLootTarget) {
        Unit other = Unit::Find(s_pendingLootTarget);

        if (other && Units::IsActivePlayer(unit)) {
            static_cast<CGPlayer_C*>(unit.Object())->LootUnit(other, false);
        }

        s_pendingLootTarget = WOWGUID();
    } else if (s_pendingUseObject) {
        if (GameObject gameObject = GameObject::Find(s_pendingUseObject)) {
            GameObjects::Use(gameObject);
        }

        s_pendingUseObject = WOWGUID();
    } else if (s_pendingSkinTarget) {
        // A creature, or the body of a player.
        CGObject_C* body = ClntObjMgrObjectPtr(s_pendingSkinTarget, TYPE_OBJECT, __FILE__, __LINE__);

        if (body && Units::IsActivePlayer(unit)) {
            static_cast<CGPlayer_C*>(unit.Object())->HandleSkinning(body, false, false);
        }

        s_pendingSkinTarget = WOWGUID();
    } else if (s_pendingInteractTarget) {
        Unit other = Unit::Find(s_pendingInteractTarget);

        if (other && Units::IsActivePlayer(unit)) {
            static_cast<CGPlayer_C*>(unit.Object())->HandleOnRightClick(other, false);
        }

        s_pendingInteractTarget = WOWGUID();
    }
}

void Units::DestroyUnitMount(Unit unit, int32_t doNotUpdateAnim) {
    if (!Units::Mount(unit).m_model) {
        return;
    }

    CM2Model* parent = unit->m_worldModel->m_attachParent;

    if (parent) {
        CM2Model* grandParent = parent->m_attachParent;
        uint32_t attachmentId = parent->m_attachmentId;
        unit->m_worldModel->m_runtimeFlags ^= (unit->m_worldModel->m_runtimeFlags ^ parent->m_runtimeFlags) & M2_FLAGS::M2_IGNORE_PARENT_EMISSIVE;
        unit->m_worldModel->DetachFromParent();

        if (grandParent) {
            unit->m_worldModel->AttachToParent(grandParent, attachmentId, nullptr, 0);
        }
    }

    CM2Model* mount = Units::Mount(unit).m_model;
    unit->m_worldModel->SetDiffuseTint(C3Vector(mount->m_diffuseTintR, mount->m_diffuseTintG, mount->m_diffuseTintB));
    Units::SetMountModel(unit, nullptr);
    Units::SetKeyBoneSequence(unit, unit->m_worldModel, M2_KEY_BONE_NONE, ANIM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 0, 1, 0);
    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RESET_ON_MOUNT_REMOVAL;
    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    Units::UpdateSelectionRadius(unit);
    unit->UpdateEffectAttachments();
    unit.State().m_appearance->m_soundDataOverride = nullptr;

    if (unit->m_obj->m_guid == CGWorldFrame::GetActiveCamera()->m_targetGUID) {
        CGGameUI::ResetCamera(unit->m_obj->m_guid);
    }

    Units::PlayDismountSound(unit);

    if (doNotUpdateAnim) {
        Units::UpdateUnitCollisionBox(unit, 1, 0);
    }

    if (unit->GetObjectModel()->IsLoaded(0, 0)) {
        Units::InitWheels(unit);
    } else {
        unit.State().m_wheels.m_wheelMask = 0;
    }

    Units::UpdateObjectEffectAnimationStates(unit);
    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
}

void Units::CreateUnitMount(Unit unit, BOOL force, int32_t updateCollisionBox) {
    unit.State().m_wheels.m_wheelMask = 0;

    if (!Units::Mount(unit).m_model) {
        const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(Units::Mount(unit).m_displayId);

        if (!displayInfo) {
            return;
        }

        const CreatureModelRow* modelData = CreatureLooks::ModelOf(*displayInfo);

        if (!modelData) {
            return;
        }

        unit.State().m_mountScale = displayInfo->modelScale;
        CM2Model* mountModel = World::s_m2Scene->CreateModel(modelData->modelName, 0);
        STORM_ASSERT(mountModel);
        mountModel->SetSequenceCallback(&Units::MountAnimEndCallback, unit->m_obj->m_guid.m_guid);
        mountModel->SetEventCallback(&Units::AnimEventCallback, unit->m_obj->m_guid.m_guid);
        C44Matrix transform = unit->m_worldModel->m_worldTransform;
        mountModel->SetWorldTransform(transform);
        CCharacterComponent::ApplyMonsterGeosets(mountModel, displayInfo);
        CCharacterComponent::ReplaceMonsterSkin(mountModel, displayInfo, modelData);
        Units::SetMountModel(unit, mountModel);
        mountModel->Release();
        UnitMount& mount = Units::MakeMount(unit);
        const CreatureModelRow* stockModel = CreatureLooks::Stock(displayInfo, modelData);
        mount.m_footprintTextureId = stockModel ? stockModel->footprintTextureId : 0;
        mount.m_footprintLength = modelData->footprintTextureWidth * 0.027777778f;
        mount.m_footprintWidth = 0.027777778f * modelData->footprintTextureLength;
        unit.State().m_appearance->m_soundDataOverride = Units::GetMountSoundDataRec(unit);
        Units::Mount(unit).m_model->m_runtimeFlags ^= (Units::Mount(unit).m_model->m_runtimeFlags ^ unit->m_worldModel->m_runtimeFlags) & M2_FLAGS::M2_IGNORE_PARENT_EMISSIVE;
        unit->m_worldModel->m_runtimeFlags &= ~M2_FLAGS::M2_IGNORE_PARENT_EMISSIVE;
        CM2Model* parent = unit->m_worldModel->m_attachParent;
        uint32_t attachmentId = unit->m_worldModel->m_attachmentId;

        if (parent) {
            unit->m_worldModel->DetachFromParent();
        }

        unit->m_worldModel->AttachToParent(Units::Mount(unit).m_model, MODEL_ATTACHMENT_ID::ATTACH_SHIELD, nullptr, 0);

        if (parent) {
            Units::Mount(unit).m_model->AttachToParent(parent, attachmentId, nullptr, 0);
        }

        Units::SetKeyBoneSequence(unit, unit->m_worldModel, M2_KEY_BONE_NONE, Units::Mount(unit).m_animBehaviorId, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
        C44Matrix scale(1.0f / unit.State().m_mountScale);
        unit->m_worldModel->SetWorldTransform(scale);
        mountModel->SetDiffuseTint(C3Vector(unit->m_worldModel->m_diffuseTintR, unit->m_worldModel->m_diffuseTintG, unit->m_worldModel->m_diffuseTintB));
        unit->m_worldModel->SetFadeAlpha(1.0f);
        unit->m_worldModel->SetDiffuseTint(C3Vector(1.0f, 1.0f, 1.0f));
        unit->m_worldModel->SetEmissiveTint(C3Vector(0.0f, 0.0f, 0.0f));

        if ((unit->m_obj->m_type & TYPE_PLAYER) && updateCollisionBox && !static_cast<CGPlayer_C*>(unit.Object())->UpdateMountedCollisionBox(modelData->mountHeight, force)) {
            Units::Dismount(unit);
        }
    }

    CEffect* effect = Units::Effects(unit).m_mountTransitionEffect;

    if (effect && !(effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_DESTROY_PENDING)) {
        effect->MoveToDestroyList();
    }

    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_MOUNT;
    Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);

    if (unit->m_obj->m_guid == CGWorldFrame::GetActiveCamera()->m_targetGUID) {
        CGGameUI::ResetCamera(unit->m_obj->m_guid);
    }

    Units::UpdateObjectEffectAnimationStates(unit);
}

void Units::MountAnimEndCallback(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    Unit unit = Unit::Find(WOWGUID{ param });

    if (!unit) {
        return;
    }

    if (Units::Mount(unit).m_model && unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->IsBoneAnimPlaying(boneId)) {
        unit.State().m_vehicle->BoneAnimEndHandler(model, boneId, sequenceId, interrupted, time);
    } else {
        Units::MountAnimEndHandler(unit, model, boneId, sequenceId, interrupted, time);
    }
}

void Units::MountAnimEndHandler(Unit unit, CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time) {
    if (unit.State().m_animation.m_awaitingEndAnimId == static_cast<int32_t>(sequenceId)) {
        unit.State().m_animation.m_awaitingEndAnimId = INVALID_ANIMATION;
    }

    if (sequenceId == ANIM_LIFT_OFF || sequenceId == ANIM_LAND) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_LIFT_OFF_OR_LAND;
    }

    if (sequenceId == ANIM_KNOCKDOWN) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_KNOCKDOWN;
    } else if (sequenceId == ANIM_JUMP_START) {
        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_START;
    }

    if (interrupted) {
        if (sequenceId == ANIM_JUMP_END || sequenceId == ANIM_JUMP_LAND_RUN) {
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_JUMP_LANDING;
        }

        return;
    }

    unit.State().m_animation.m_animFlags = (unit.State().m_animation.m_animFlags & ~(UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_TORSO | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_BASE)) | UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_MOUNT;
    Units::OnBaseAnimEnd(unit, model, boneId, sequenceId);
    unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_ALL;
}

void Units::PostShutdown() {
    CMissile::Destroy();
    CGNamePlateFrame* plate = s_unusedNamePlates.Head();

    while (!s_unusedNamePlates.IsEnd(plate)) {
        CGNamePlateFrame* next = s_unusedNamePlates.RawNext(plate);
        s_unusedNamePlates.UnlinkNode(plate);
        delete plate;
        plate = next;
    }

    Units::s_lastNPCSoundGUID = WOWGUID();
    CVehicle_C::UninitSystem();
    CVehiclePassenger_C::UninitSystem();
    CVehicleCamera_C::UninitSystem();
    Units::ShutdownMissileTrajectorySystem();
}

// Squared camera distances past which a footstep leaves no footprint (50 yards) or no
// liquid/terrain particles (25 yards). Names inferred.
static const float FOOTPRINT_MAX_DIST_SQ = 2500.0f;
static const float FOOTSTEP_PARTICLE_MAX_DIST_SQ = 625.0f;

void Units::FootstepAnimEventHit(Unit unit, const C3Vector* position, int32_t left) {
    if (unit.Fields().unitFieldPetnumber || (unit.State().m_movement->m_flags & MOVEMENTFLAG_HOVER) || (unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP) || unit->GetTransportGUID()) {
        return;
    }

    if ((unit->m_obj->m_type & TYPE_PLAYER) && (static_cast<CGPlayer_C*>(unit.Object())->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) {
        return;
    }

    const C3Vector& cameraPos = CGWorldFrame::GetActiveCamera()->m_position;
    float dx = position->x - cameraPos.x;
    float dy = position->y - cameraPos.y;
    float dz = position->z - cameraPos.z;
    float distanceSquared = dx * dx + (dy * dy + dz * dz);

    if (distanceSquared > FOOTPRINT_MAX_DIST_SQ) {
        return;
    }

    STORM_ASSERT(unit.State().m_appearance->m_modelData);

    if ((CWorld::enables & Enables::Enable_Footprints) && !(unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::NO_FOOTPRINT_TRAIL_TEXTURES)) {
        float size[2];
        size[0] = 0.0f;
        size[1] = 0.0f;
        int32_t textureId;
        Units::GetFootprintInfo(unit, &textureId, size);
        WOWGUID guid = unit->m_obj->m_guid;
        BOOL activePlayer = guid == ClntObjMgrGetActivePlayer();
        World::NewFootprint(textureId, size, position, unit->GetFacing(), left == 0, unit.State().m_steps.m_terrainTypeId, activePlayer);
    }

    const CreatureModelRow* stockModel = CreatureLooks::Stock(unit.State().m_appearance->m_displayInfo, unit.State().m_appearance->m_modelData);

    if (stockModel && stockModel->footstepShakeSize) {
        CGWorldFrame::GetActiveCamera()->AddShakeById(stockModel->footstepShakeSize, position);
    }

#if defined(WOWDECOMP_ASSERTIONS)
    if (distanceSquared <= FOOTSTEP_PARTICLE_MAX_DIST_SQ) {
        STORM_ASSERT(Units::s_showFootPrintParticles);
    }
#endif

    if (distanceSquared > FOOTSTEP_PARTICLE_MAX_DIST_SQ || (unit.State().m_movement->m_flags & MOVEMENTFLAG_BACKWARD) || (unit.State().m_appearance->m_modelData->flags & CreatureModelDataRec::MODEL_FLAGS::NO_FOOTPRINT_PARTICLES) || !Units::s_showFootPrintParticles->m_intValue) {
        return;
    }

    int32_t liquidType;
    float liquidHeight;
    int32_t liquidFlags;

    if (World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &liquidHeight, &liquidFlags)) {
        int32_t flag8;
        int32_t flag9;
        World::QueryObjectLiquidFlags(unit->m_worldObject, &flag8, &flag9);

        if (!flag9) {
            return;
        }

        float depth = liquidHeight - unit->GetPosition().z;

        if (unit.State().m_movement->m_collisionHeight * 0.5f <= depth) {
            return;
        }

        C3Vector splash;
        splash.x = position->x;
        splash.y = position->y;
        splash.z = depth + position->z;
        CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
        WOWGUID owner = unit->m_obj->m_guid;
        // The boolean selects water run (0) or water walk (1).
        effect->AddSpecialByPosition(!Units::IsRunning(unit), splash, &owner, (CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME | CEffect::EFFECT_FLAGS::EFFECT_SCALE_TO_TARGET), CGObject_C::EffectOnceHandler);
        effect->Release();
        return;
    }

    TerrainTypeRec* terrain = g_terrainTypeDB.GetRecord(unit.State().m_steps.m_terrainTypeId);

    if (!terrain) {
        return;
    }

    SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(Units::IsRunning(unit) ? terrain->m_FootstepSprayWalk : terrain->m_FootstepSprayRun);

    if (!effectName) {
        return;
    }

    C3Vector effectPosition = *position;

    if (unit->GetTransportGUID()) {
        C44Matrix transport;
        MovementGetTransportMtxX(WOWGUID{ unit->GetTransportGUID() }, &transport, unit->m_obj->m_guid, __FILE__, __LINE__);
        effectPosition *= transport.AffineInverse();
    }

    CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
    WOWGUID owner = unit->m_obj->m_guid;
    effect->InitFromUnit(effectPosition, OsGetAsyncTimeMs(), 0, nullptr, effectName, &owner, (CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME | CEffect::EFFECT_FLAGS::EFFECT_SCALE_TO_TARGET), CGObject_C::EffectOnceHandler, 0, nullptr, WOWGUID{ unit->GetTransportGUID() });
    effect->Release();
}

BOOL IsSpecialIdleAnim(uint32_t animId) {
    if (IsSpellCastAnim(animId)) {
        return TRUE;
    }

    AnimationDataRec* rec = g_animationDataDB.GetRecord(animId);

    if (rec && rec->m_behaviorID == ANIM_ATTACK_THROWN) {
        return TRUE;
    }

    rec = g_animationDataDB.GetRecord(animId);

    if (rec && rec->m_behaviorID == ANIM_ATTACK_BOW) {
        return TRUE;
    }

    return GetAnimBehaviorId(animId) == ANIM_ATTACK_RIFLE;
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

int32_t Units::OverrideMissileFirePos(Unit unit, C3Vector* position, const SpellRec* spell) {
    if (!unit->m_worldModel || !unit->m_worldModel->IsLoaded(0, 0)) {
        return 0;
    }

    const SpellVisualRec* visual = GetSpellVisual(spell);

    if (!visual) {
        return 0;
    }

    C3Vector offset;

    if (visual->m_missileAttachment == -1) {
        if (0.0f == visual->m_missileCastOffset[0] && 0.0f == visual->m_missileCastOffset[1] && 0.0f == visual->m_missileCastOffset[2]) {
            return 0;
        }

        CM2Model* model = unit->m_worldModel;

        if (model && model->IsLoaded(0, 0) && model->HasAttachment(s_effectAttachmentIds[12])) {
            offset.x = visual->m_missileCastOffset[0];
            offset.y = -visual->m_missileCastOffset[1];
            offset.z = visual->m_missileCastOffset[2];
            *position = Units::GetAttachmentPosition(unit, s_effectAttachmentIds[12], &offset);
            return 1;
        }

        C44Matrix matrix = unit->GetModelMatrix();
        matrix.d0 = 0.0f;
        matrix.d1 = 0.0f;
        matrix.d2 = 0.0f;
        offset.x = visual->m_missileCastOffset[0];
        offset.y = -visual->m_missileCastOffset[1];
        offset.z = visual->m_missileCastOffset[2];
        C3Vector rotated = offset * matrix;
        *position = unit->GetModelPosition() + rotated;
        return 1;
    }

    int32_t raw = visual->m_flags & SPELL_VISUAL_FLAG_RAW_ATTACHMENT_IDS;

    if (!Units::HasAttachmentForEffect(unit, visual->m_missileAttachment, raw)) {
        return 0;
    }

    offset.x = visual->m_missileCastOffset[0];
    offset.y = -visual->m_missileCastOffset[1];
    offset.z = visual->m_missileCastOffset[2];
    *position = Units::GetAttachmentPositionForEffect(unit, visual->m_missileAttachment, offset, raw);
    return 1;
}

CM2Model* Units::CreateItemModel(Unit unit, uint32_t displayId, uint32_t inventoryType, float* scale) {
    if (scale) {
        *scale = 1.0f;
    }

    const char* path;

    switch (inventoryType) {
        case INVTYPE_HEAD:
            path = "Item\\ObjectComponents\\Head\\";
            break;
        case INVTYPE_SHOULDERS:
            path = "Item\\ObjectComponents\\Shoulder\\";
            break;
        case INVTYPE_SHIELD:
            path = "Item\\ObjectComponents\\Shield\\";
            break;
        case INVTYPE_AMMO:
            path = "Item\\ObjectComponents\\Ammo\\";
            break;
        case INVTYPE_QUIVER:
            path = "Item\\ObjectComponents\\Quiver\\";
            break;
        default:
            path = "Item\\ObjectComponents\\Weapon\\";
            break;
    }

    ItemDisplayInfoRec rec;

    if (!g_itemDisplayInfoDB.GetRecord(displayId, &rec)) {
        return nullptr;
    }

    uint32_t index;

    if (*rec.m_modelName[0]) {
        index = 0;
    } else if (*rec.m_modelName[1]) {
        index = 1;
    } else {
        return nullptr;
    }

    char fileName[260];

    if (inventoryType == INVTYPE_HEAD) {
        int32_t sex = unit.State().m_appearance->m_displayInfoExtra ? unit.State().m_appearance->m_displayInfoExtra->sexId : unit.Fields().sex;
        ChrRacesRec* race = g_chrRacesDB.GetRecord(sex);

        if (!race) {
            return nullptr;
        }

        SStrPrintf(fileName, sizeof(fileName), "%s%s_%s%s.mdx", path, rec.m_modelName[index], race->m_ClientPrefix, s_genderSuffix[sex]);
    } else {
        SStrPrintf(fileName, sizeof(fileName), "%s%s", path, rec.m_modelName[index]);
    }

    CM2Model* model = World::s_m2Scene->CreateModel(fileName, 0);

    if (!model) {
        return nullptr;
    }

    if (*rec.m_modelTexture[index]) {
        SStrPrintf(fileName, sizeof(fileName), "%s%s", path, rec.m_modelTexture[index]);
        CStatus status;
        HTEXTURE texture = CreateTexture(fileName, &status);

        if (texture) {
            model->ReplaceTexture(M2TEX_OBJECT_SKIN, texture);
            HandleClose(reinterpret_cast<HOBJECT>(texture));
        }
    }

    CCharacterComponent::ComponentUtilAddItemVisual(model, rec.m_itemVisual);
    CM2Model* worldModel = unit->m_worldModel;

    if (scale && worldModel && worldModel->IsLoaded(0, 0)) {
        uint32_t attachId;

        switch (inventoryType) {
            case INVTYPE_HEAD:
                attachId = MODEL_ATTACHMENT_ID::ATTACH_HELM;
                break;
            case INVTYPE_SHIELD:
                attachId = MODEL_ATTACHMENT_ID::ATTACH_SHIELD;
                break;
            case INVTYPE_WEAPONOFFHAND:
                attachId = MODEL_ATTACHMENT_ID::ATTACH_HANDL;
                break;
            case INVTYPE_AMMO:
            case INVTYPE_THROWN:
                attachId = MODEL_ATTACHMENT_ID::ATTACH_NONE;
                break;
            default:
                attachId = MODEL_ATTACHMENT_ID::ATTACH_HANDR;
                break;
        }

        if (worldModel->HasAttachment(attachId)) {
            C44Matrix transform = worldModel->GetAttachmentWorldTransform(attachId);
            *scale = sqrtf(transform.a1 * transform.a1 + transform.a2 * transform.a2 + transform.a0 * transform.a0);
        }
    }

    return model;
}

UnitBloodRec* Units::GetBloodRecord(Unit unit) {
    if (!unit.State().m_appearance->m_bloodRec) {
        return nullptr;
    }

    return g_unitBloodDB.GetRecord(unit.State().m_appearance->m_bloodRec->m_Violencelevel[ViolenceGetLevel()]);
}

void Units::OnVirtualItemChanged(Unit unit, VIRTUAL_MONSTER_SLOT slot, int32_t oldItemId) {
    ItemRec* oldRec = g_itemDB.GetRecord(oldItemId);
    ItemRec* rec = g_itemDB.GetRecord(unit.Fields().unitVirtualItemSlotId[slot]);
    unit.State().m_weapons.m_virtualItemDisplayId[slot] = rec ? rec->m_displayInfoID : 0;
    CGUnitVirtualItem item;
    item.m_pad[0] = 0;
    item.m_pad[1] = 0;

    if (rec) {
        item.m_classID = static_cast<uint8_t>(rec->m_classID);
        item.m_subclassID = static_cast<uint8_t>(rec->m_subclassID);
        item.m_soundOverrideSubclassID = static_cast<uint8_t>(rec->m_soundOverrideSubclassID);
        item.m_material = static_cast<uint8_t>(rec->m_material);
        item.m_inventoryType = static_cast<uint8_t>(rec->m_inventoryType);
        item.m_sheatheType = static_cast<uint8_t>(rec->m_sheatheType);
    } else {
        item.m_classID = 0;
        item.m_subclassID = 0;
        item.m_soundOverrideSubclassID = 0;
        item.m_material = 0;
        item.m_inventoryType = INVTYPE_NON_EQUIP;
        item.m_sheatheType = 0;
    }

    unit.State().m_weapons.m_virtualItem[slot] = item;
    SHEATHE_TYPE sheatheType = static_cast<SHEATHE_TYPE>(oldRec ? oldRec->m_sheatheType : 0);
    // The ranged item of a unit has no place in a hand: nothing is taken off or put on for it.
    INVENTORY_SLOTS invSlot = static_cast<size_t>(slot) < std::size(s_virtualItemInvSlots) ? s_virtualItemInvSlots[slot] : INVSLOT_NONE;
    CCharacterComponent::RemoveHandItem(unit->m_worldModel, invSlot, sheatheType, false);

    if (slot == VIRTUAL_MONSTER_SLOT_OFFHAND) {
        CCharacterComponent::RemoveHandItem(unit->m_worldModel, s_virtualItemInvSlots[1], sheatheType, true);
    }

    const CGUnitVirtualItem* current = Units::GetVirtualItem(unit, slot, false);
    ItemDisplayInfoRec displayRec;

    if (current && Units::GetVirtualItemDisplayRec(unit, slot, displayRec)) {
        MODEL_ATTACHMENT_ID link = CCharacterComponent::AddHandItem(unit->m_worldModel, &displayRec, invSlot, static_cast<SHEATHE_TYPE>(current->m_sheatheType), unit.State().m_appearance->m_sheatheState == WEAPONMODE_SHEATHEDMODE, current->m_inventoryType == INVTYPE_SHIELD, false, 0);

        if (unit.State().m_appearance->m_characterComponent) {
            unit.State().m_appearance->m_characterComponent->SetItemSlotUsingAttachSlot(ITEMSLOT_NONE, link);
        }

        Units::SetWeaponTrail(unit, unit->m_worldModel, slot);
    }
}

void Units::CancelShapeshift(Unit unit) {
    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || unit.State().m_appearance->m_shapeshiftSuppressed) {
        return;
    }

    if (!unit.Fields().shapeshiftForm) {
        return;
    }

    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        AuraData* aura = Units::GetAura(unit, i);

        if (!(aura->m_flags & AURA_FLAG_CANCELABLE) || !g_spellDB.GetRecord(Units::GetAura(unit, i)->m_spellId, &spell)) {
            continue;
        }

        for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
            if (spell.m_effectAura[j] == SPELL_AURA_MOD_SHAPESHIFT && spell.m_effectMiscValue[j] == static_cast<int32_t>(Units::GetShapeshiftForm(unit))) {
                Spell_C_CancelAura(&spell, unit, -1);
            }
        }
    }
}

void Units::ComputeSmoothedSwimMatrix(Unit unit, C44Matrix* matrix, float elapsed, int32_t flying) {
    if (elapsed < 0.011111111f) {
        elapsed = 0.011111111f;
    } else if (elapsed >= 0.05f) {
        elapsed = 0.05f;
    }

    uint32_t moveFlags = unit.State().m_movement->m_flags;
    float pitch;

    if (moveFlags & MOVEMENTFLAG_MOVE_MASK) {
        uint32_t flags = unit.State().m_movement->m_flags;

        if (flags & MOVEMENTFLAG_ASCENDING) {
            pitch = 0.78539819f;
        } else if (flags & MOVEMENTFLAG_DESCENDING) {
            pitch = -0.78539819f;
        } else {
            pitch = unit.State().m_movement->GetPitch();
        }
    } else {
        pitch = 0.0f;
    }

    float basePitch = 0.0f;
    float targetPitch = pitch;

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_MASK) {
        targetPitch = 0.0f;
    } else {
        basePitch = pitch;
    }

    if ((moveFlags & MOVEMENTFLAG_BACKWARD) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_ASCEND_DESCEND_MASK)) {
        targetPitch = basePitch * -1.0f;
    }

    float facing = unit->GetRenderFacing();
    float facingDelta = facing - unit.State().m_facing->m_smoothFacing;
    unit.State().m_facing->m_smoothFacing = facing;

    if (facingDelta > PI) {
        facingDelta = facingDelta - TWO_PI;
    } else if (facingDelta < -PI) {
        facingDelta = facingDelta + TWO_PI;
    }

    float pitchDelta = targetPitch - unit.State().m_facing->m_smoothSwimPitch;

    if (fabs(pitchDelta) >= 0.01f) {
        if (pitchDelta > PI) {
            pitchDelta = pitchDelta - TWO_PI;
        } else if (pitchDelta < -PI) {
            pitchDelta = pitchDelta + TWO_PI;
        }

        float rate = elapsed * 12.566371f;

        if (rate < 0.0f) {
            rate = 0.0f;
        } else if (rate >= 1.0f) {
            rate = 1.0f;
        }

        float smoothed = pitchDelta * rate + unit.State().m_facing->m_smoothSwimPitch;
        unit.State().m_facing->m_smoothSwimPitch = smoothed;

        if (smoothed > PI) {
            unit.State().m_facing->m_smoothSwimPitch = smoothed - TWO_PI;
        } else if (smoothed < -PI) {
            unit.State().m_facing->m_smoothSwimPitch = smoothed + TWO_PI;
        }
    } else {
        unit.State().m_facing->m_smoothSwimPitch = targetPitch;
    }

    float targetRoll;

    if (flying) {
        targetRoll = facingDelta / elapsed * -0.15f;
        float rollDelta = targetRoll - unit.State().m_facing->m_smoothSwimRoll;
        float rate = elapsed * HALF_PI;

        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK)) {
            rate = rate * 4.0f;
        }

        if (rate < 0.0f) {
            rate = 0.0f;
        } else if (rate >= 1.0f) {
            rate = 1.0f;
        }

        float roll = rollDelta * rate + unit.State().m_facing->m_smoothSwimRoll;

        if (roll < -0.78539819f) {
            unit.State().m_facing->m_smoothSwimRoll = -0.78539819f;
        } else if (roll >= 0.78539819f) {
            unit.State().m_facing->m_smoothSwimRoll = 0.78539819f;
        } else {
            unit.State().m_facing->m_smoothSwimRoll = roll;
        }
    } else {
        targetRoll = 0.0f;
    }

    if (fabs(facingDelta) > HALF_PI) {
        unit.State().m_clientFlags2 |= UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_FACING;
    }

    if (unit.State().m_clientFlags2 & UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_FACING) {
        float yawDelta = facing - unit.State().m_facing->m_smoothFacingTarget;

        if (yawDelta > PI) {
            yawDelta = yawDelta - TWO_PI;
        } else if (yawDelta < -PI) {
            yawDelta = yawDelta + TWO_PI;
        }

        float rate = elapsed * 12.566371f;
        float clamped = 0.0f;

        if (rate >= 0.0f) {
            clamped = rate;

            if (rate >= 1.0f) {
                clamped = 1.0f;
            }
        }

        unit.State().m_facing->m_smoothFacingTarget = CMath::normalizeangle0to2pi_(clamped * yawDelta + unit.State().m_facing->m_smoothFacingTarget);
    } else {
        unit.State().m_facing->m_smoothFacingTarget = facing;
    }

    C33Matrix rotation;
    rotation.FromEulerAnglesZYX(-(TWO_PI - unit.State().m_facing->m_smoothFacingTarget), TWO_PI - unit.State().m_facing->m_smoothSwimPitch, unit.State().m_facing->m_smoothSwimRoll);
    matrix->a0 = rotation.a0;
    matrix->a1 = rotation.a1;
    matrix->a2 = rotation.a2;
    matrix->a3 = 0.0f;
    matrix->b0 = rotation.b0;
    matrix->b1 = rotation.b1;
    matrix->b2 = rotation.b2;
    matrix->b3 = 0.0f;
    matrix->c0 = rotation.c0;
    matrix->c1 = rotation.c1;
    matrix->c2 = rotation.c2;
    matrix->c3 = 0.0f;
    matrix->d0 = 0.0f;
    matrix->d1 = 0.0f;
    matrix->d2 = 0.0f;
    matrix->d3 = 1.0f;
    matrix->Scale(unit->GetTrueScale());
    C3Vector position = unit->GetPosition();
    matrix->d0 = position.x;
    matrix->d1 = position.y;
    matrix->d2 = position.z;
    uint32_t flags = unit.State().m_clientFlags2 & ~UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SWIM_SMOOTHING;
    flags |= fabs(unit.State().m_facing->m_smoothSwimPitch - targetPitch) > 0.01f ? UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_PITCH : 0;
    unit.State().m_clientFlags2 = flags;
    flags |= fabs(unit.State().m_facing->m_smoothSwimRoll - targetRoll) <= 0.01f ? 0 : UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_ROLL;
    unit.State().m_clientFlags2 = flags;

    if (fabs(unit.State().m_facing->m_smoothFacingTarget - facing) <= 0.01f) {
        unit.State().m_clientFlags2 = flags;
    } else {
        unit.State().m_clientFlags2 = flags | UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_FACING;
    }
}

static int32_t UnpackAndProcessOpcodes(CDataStore* msg, uint32_t time, int32_t compressed) {
    MessageNesting nesting;

    if (!nesting.Allowed()) {
        msg->m_read = msg->m_size;
        return 1;
    }

    uint32_t origSize = msg->read<uint32_t>();
    std::vector<uint8_t> unpacked;
    std::span<const uint8_t> data;

    if (compressed) {
        std::optional<std::vector<uint8_t>> whole = SCompUnpackAnnounced(msg->bytes(msg->remaining()), origSize, MAX_UNPACKED_MESSAGES);

        if (!whole) {
            return 1;
        }

        unpacked = std::move(*whole);
        data = unpacked;
    } else {
        data = msg->bytes(msg->remaining());
    }

    // The store only reads these bytes.
    CDataStore stream(const_cast<uint8_t*>(data.data()), static_cast<uint32_t>(data.size()));

    // A message that claims more bytes than are left ends the list.
    while (!stream.failed() && stream.remaining()) {
        uint8_t length = stream.read<uint8_t>();
        std::span<const uint8_t> message = stream.bytes(length);

        if (stream.failed()) {
            break;
        }

        CDataStore packet(const_cast<uint8_t*>(message.data()), static_cast<uint32_t>(message.size()));
        ClientServices::Connection()->ProcessMessage(time, &packet, 0);
    }

    return 1;
}

BOOL Packet_SMSG_COMPRESSED_MOVES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return UnpackAndProcessOpcodes(msg, time, 1);
}

BOOL Packet_SMSG_MULTIPLE_MOVES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return UnpackAndProcessOpcodes(msg, time, 0);
}

BOOL Packet_SMSG_PRE_RESURRECT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    CMissile::ClearInFlightMissilesWithTarget(guid);
    return TRUE;
}

void Units::NPCFlagChanged(Unit unit, uint32_t oldNPCFlags) {
    uint32_t npcFlags = unit.Fields().unitNpcFlags;
    uint32_t changedNpcFlags = oldNPCFlags ^ npcFlags;

    if ((changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GOSSIP) && !(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GOSSIP) && CGGossipInfo::s_gossip == unit->m_obj->m_guid) {
        CGGossipInfo::SetGossip(WOWGUID());
    }

    if (changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_QUEST_GIVER) {
        unit->RefreshInteractIcon();

        if (!(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_QUEST_GIVER) && CGQuestInfo::m_npc == unit->m_obj->m_guid) {
            CGQuestInfo::QuestGiverFinished(0, 0, 0);
        }
    }

    if (changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER) {
        unit->RefreshInteractIcon();

        if (!(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER) && CGTaxiMap::m_unit == unit->m_obj->m_guid) {
            CGTaxiMap::CloseMap();
        }
    }

    if ((changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TRAINER) && !(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TRAINER) && CGClassTrainer::m_trainer == unit->m_obj->m_guid) {
        CGClassTrainer::SetTrainer(WOWGUID(), TRAINER_TYPE_GENERAL);
    }

    if ((changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_BANKER) && !(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_BANKER) && CGBankInfo::m_banker == unit->m_obj->m_guid) {
        CGBankInfo::SetBanker(WOWGUID());
    }

    if ((changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GUILD_BANKER) && !(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GUILD_BANKER) && CGGuildBankInfo::m_banker == unit->m_obj->m_guid) {
        CGGuildBankInfo::SetGuildBanker(WOWGUID());
    }

    if ((changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_MAILBOX) && !(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_MAILBOX) && CGMailInfo::m_object == unit->m_obj->m_guid) {
        CGPlayer_C::TalkToMailbox(WOWGUID());
    }
}

void Units::OnMountDisplayChanged(Unit unit, int32_t displayId) {
    int32_t current = Units::Mount(unit).m_displayId;

    if (displayId == current) {
        return;
    }

    if (!displayId && unit.State().m_vehicle && unit.State().m_vehicle->m_passengers.Head()) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
        return;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;

    if (current) {
        Units::DestroyUnitMount(unit, displayId == 0);
    }

    BOOL wasMounted = Units::Mount(unit).m_displayId == 0;
    Units::SetMountDisplayId(unit, displayId);

    if (displayId) {
        bool noTransition = Units::Mount(unit).m_transitionObject == nullptr;
        Units::CreateUnitMount(unit, 0, wasMounted);

        if (noTransition) {
            void* memory = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
            CEffect* effect = memory ? new (memory) CEffect() : nullptr;
            WOWGUID guid = unit->m_obj->m_guid;
            effect->AddSpecialEffect(SPECIALEFFECT_MOUNTPOOF, guid, CGObject_C::EffectOnceHandler);
            effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME;
            effect->Release();
        }
    }

    Units::CheckLoopSound(unit);
    unit->UpdateInteractIconAttach();
    PlayerNameTriggerNameRegenerate(unit->m_nameDesc);
    Units::CreateOrDestroyObjectEffectManager(unit);
}

void Units::Dismount(Unit unit) {
    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI)) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_CANCEL_MOUNT_AURA));
    msg.Finalize();
    ClientServices::Send2(&msg);

    if (!Units::Mount(unit).m_displayId) {
        return;
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_passengers.Head()) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
        return;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
    Units::DestroyUnitMount(unit, 1);
    Units::SetMountDisplayId(unit, 0);
    Units::CheckLoopSound(unit);
    unit->UpdateInteractIconAttach();
    PlayerNameTriggerNameRegenerate(unit->m_nameDesc);
    Units::CreateOrDestroyObjectEffectManager(unit);
}

BOOL Packet_SMSG_DISMOUNT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (!unit || !Units::Mount(unit).m_displayId) {
        return TRUE;
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_passengers.Head()) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
        return TRUE;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING;
    Units::DestroyUnitMount(unit, 1);
    Units::SetMountDisplayId(unit, 0);
    Units::CheckLoopSound(unit);
    unit->UpdateInteractIconAttach();
    PlayerNameTriggerNameRegenerate(unit->m_nameDesc);
    Units::CreateOrDestroyObjectEffectManager(unit);
    return TRUE;
}

void Units::SetDeferredClientControl(WOWGUID guid, uint8_t state) {
    if (!Units::s_deferredClientControlUpdateGUID || Units::s_deferredClientControlUpdateGUID == guid || !Units::s_deferredClientControlUpdateState || state) {
        Units::s_deferredClientControlUpdateGUID = guid;
        Units::s_deferredClientControlUpdateState = state;
    }
}

BOOL Packet_SMSG_CLIENT_CONTROL_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    uint8_t state;
    *msg >> guid;
    msg->Get(state);
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::ExecuteClientControlUpdate(unit, guid, state);
    } else {
        Units::SetDeferredClientControl(guid, state);
    }

    return TRUE;
}

BOOL Packet_SMSG_CANCEL_AUTO_REPEAT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_CANCEL_AUTO_REPEAT);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        if (Units::IsActivePlayer(unit)) {
            Spell_C_CancelAutoRepeat(false);
        }

        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT;
        Units::CancelRangedMode(unit);
    }

    return TRUE;
}

void Units::UpdateUnitNameColor(Unit unit) {
    PlayerNameTriggerColorUpdate(unit->m_nameDesc);

    if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
        namePlate->UpdateColorDisplay(unit);
    }
}

BOOL Units::CanPlayEmoteAnim(Unit unit) {
    if (Units::IsDeadOrAttachmentDying(unit) || Units::IsDeadOrGhost(unit) || Units::GetClientStandState(unit) == UNIT_SUBMERGED) {
        return FALSE;
    }

    uint32_t flags = unit.State().m_movement->m_flags;

    if ((flags & MOVEMENTFLAG_FALLING) && (flags & MOVEMENTFLAG_FALLING_FAR)) {
        return FALSE;
    }

    if (Units::IsJumping(unit) || !(flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
        return FALSE;
    }

    if (Units::IsLooting(unit) && Units::ShouldKneelForLoot(unit)) {
        return FALSE;
    }

    if (unit.Fields().unitChannelSpell || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING) || Units::IsInMelee(unit) || Units::CanPlayTurnAnim(unit)) {
        return FALSE;
    }

    if (unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE && (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT)) {
        return FALSE;
    }

    return (Units::GetClientStandState(unit) == UNIT_STANDING) && (unit.State().m_animation.m_animStandState == UNIT_STANDING);
}

int32_t Units::GetAbilitySkillLine(Unit unit, int32_t spellId) {
    SkillLineAbilityRec* ability = Units::LookupAbility(unit, spellId);
    return ability ? ability->m_skillLine : 0;
}

static void __stdcall EnableTrackingPitch(uint32_t time, float pitch) {
    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_PITCH, 1, time, 0);
}

static void __stdcall DisableTrackingPitch(uint32_t time) {
    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_PITCH, 0, time, 0);
}

bool Units::CanMoveTo(Unit unit, int32_t action, const C3Vector& position) {
    if (!s_clickToMoveActions[action].m_enabled || 0.0f == s_clickToMoveActions[action].m_stopDistanceSq) {
        return true;
    }

    C3Vector current = unit->GetPosition();
    float dx = position.x - current.x;
    float dy = position.y - current.y;
    float dz = position.z - current.z;

    if (dx * dx + dz * dz + dy * dy < s_clickToMoveActions[action].m_stopDistanceSq) {
        return true;
    }

    CGGameUI::DisplayError(ERR_AUTOFOLLOW_TOO_FAR);
    return false;
}

void Units::TrackingStopMove(Unit unit, uint32_t time) {
    if ((unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_FORCE_MOVEMENT) || Units::IsVehicleCurrentlyUnstoppable(unit)) {
        return;
    }

    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_MOVE, 0, time, 0);

    if (CGInputControl::GetActive()->CanControl(unit) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK)) {
        Units::s_trackingFlags |= TRACKING_FLAG_SELF_MOVE;
        unit.State().m_movement->OnMoveStopLocal(time);
        CGInputControl::GetActive()->UpdateMoveStopped();
        Units::s_trackingFlags &= ~TRACKING_FLAG_SELF_MOVE;
    }
}

bool Units::GetInteractDistanceOfAction(Unit unit, int32_t action, const WOWGUID& guid, float* distance) {
    if (!s_clickToMoveActions[action].m_enabled || s_clickToMoveActions[action].m_ignoreInteractRange) {
        return true;
    }

    float minRange;
    float maxRange;

    switch (action) {
        case TRACKTYPE_FOLLOW:
            *distance = s_trackingFollowDistanceSq;
            return true;

        case TRACKTYPE_MOVE:
            *distance = s_trackingTerrainDistanceSq;
            return true;

        case TRACKTYPE_INTERACT: {
            Unit other = Unit::Find(guid);

            if (other) {
                float range = other.Fields().unitFieldCombatreach * 0.5f + 2.0f;
                *distance = range * range;
            } else {
                *distance = s_trackingDefaultInteractDistanceSq;
            }

            return true;
        }

        case TRACKTYPE_LOOT:
        case TRACKTYPE_ATTACK: {
            Unit other = Unit::Find(guid);
            float range = other ? Units::GetMeleeRange(unit, other) - MELEE_COMBAT_REACH_OFFSET : MELEE_RANGE_MIN;
            *distance = range * range;
            return true;
        }

        case TRACKTYPE_USE_OBJECT:
            *distance = s_trackingObjectRange * s_trackingObjectRange;
            return true;

        case TRACKTYPE_SKIN: {
            CGObject_C* body = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

            if (!body) {
                return false;
            }

            int32_t spellId = CGSpellBook::GetSkinningSpell(body);

            if (!spellId) {
                return false;
            }

            Spell_C::GetSpellRange(unit, spellId, &minRange, &maxRange, body);
            break;
        }

        case TRACKTYPE_RANGED_ATTACK: {
            Unit other = Unit::Find(guid);

            if (!other) {
                return false;
            }

            Spell_C::GetSpellRange(unit, CGSpellBook::m_autoRangedSpell, &minRange, &maxRange, other.Object());
            break;
        }

        default:
            return false;
    }

    float range = maxRange * 0.9f;
    *distance = range * range;
    return true;
}

bool CGPlayer_C::ClickToMove(int32_t type, const WOWGUID* guid, const C3Vector* position, float facing) {
    if (this->m_obj->m_guid == Units::s_activeMover && Units::s_trackingType != TRACKTYPE_NONE) {
        if (Units::s_trackingType == TRACKTYPE_FOLLOW) {
            FrameScript_SignalEvent(SCRIPT_EVENT_AUTOFOLLOW_END, nullptr);
        }

        OsGetAsyncTimeMs();
        Units::s_unknown_CA11D0 = 0.0f;
        Units::s_trackingGUID = WOWGUID();
        Units::s_trackingFlags = Units::TRACKING_FLAG_NONE;
        Units::s_trackingStuckCount = 0;
        Units::s_trackingType = TRACKTYPE_NONE;
    }

    if (!Units::CanMoveTo(this, type, *position)) {
        return false;
    }

    STORM_ASSERT((type >= 0) && (type < TRACKTYPE_NUMTRACKTYPES));

    if (!Units::GetInteractDistanceOfAction(this, type, *guid, &s_trackingInteractDistanceSq)) {
        return false;
    }

    Units::s_trackingType = type;
    s_trackingLastTime = OsGetAsyncTimeMs();
    s_trackingStartPosition = this->State().m_movement->GetPosition(this->GetPosition());
    Units::s_trackingDirection = facing;
    Units::s_trackingGUID = *guid;
    Units::s_trackingPosition = *position;
    s_trackingTurnRate = (this->State().m_movement->m_moveFlags2 & MOVEFLAG2_FULL_SPEED_TURNING) ? this->State().m_movement->m_turnRate : PI;
    Units::s_trackingStuckCount = 0;
    s_trackingInteractDistance = CMath::sqrt_(s_trackingInteractDistanceSq);
    Units::s_unknown_CA11D0 = 0.0f;

    if (0.0f == s_forcedRunSpeed) {
        s_forcedRunSpeed = this->State().m_movement->m_runSpeed;
    }

    if ((Units::GetClientStandState(this) != UNIT_STANDING) && (this->m_obj->m_type & TYPE_PLAYER)) {
        this->ChangeStandState(UNIT_STANDING);
    }

    return true;
}

bool Units::IsValidFollowTarget(Unit unit, Unit otherUnit) {
    if (otherUnit == unit || !(otherUnit->m_obj->m_type & TYPE_PLAYER) || otherUnit.Fields().unitFieldCharmedby) {
        return false;
    }

    FactionTemplateRec* faction = g_factionTemplateDB.GetRecord(unit.Fields().unitFieldFactiontemplate);
    FactionTemplateRec* other = g_factionTemplateDB.GetRecord(otherUnit.Fields().unitFieldFactiontemplate);

    if (faction && other && faction->m_factionGroup != other->m_factionGroup) {
        return false;
    }

    return !Units::CanAttack(unit, otherUnit);
}

void Units::HandleTrackingMoveThreshold(Unit unit) {
    switch (Units::s_trackingType) {
        case TRACKTYPE_MOVE:
            Units::ClearTrackingTarget(unit, true, true);
            break;

        case TRACKTYPE_INTERACT:
            s_pendingInteractTarget = Units::s_trackingGUID;
            Units::ClearTrackingTarget(unit, true, true);
            break;

        case TRACKTYPE_LOOT:
            s_pendingLootTarget = Units::s_trackingGUID;
            Units::ClearTrackingTarget(unit, true, true);
            break;

        case TRACKTYPE_USE_OBJECT:
            s_pendingUseObject = Units::s_trackingGUID;
            Units::ClearTrackingTarget(unit, true, true);
            break;

        case TRACKTYPE_SKIN:
            s_pendingSkinTarget = Units::s_trackingGUID;
            Units::ClearTrackingTarget(unit, true, true);
            break;

        case TRACKTYPE_ATTACK:
        case TRACKTYPE_RANGED_ATTACK:
            s_pendingAttackTarget = Units::s_trackingGUID;
            Units::ClearTrackingTarget(unit, true, true);
            break;

        default:
            Units::TrackingStopMove(unit, OsGetAsyncTimeMs());
            break;
    }
}

bool Units::SetTrackingTarget(Unit unit, const WOWGUID& target, int32_t type) {
    if (target == unit->m_obj->m_guid || unit->m_obj->m_guid != Units::s_activeMover) {
        return false;
    }

    CGObject_C* object = ClntObjMgrObjectPtr(target, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        return false;
    }

    Unit other = Unit::From(object);

    switch (type) {
        case TRACKTYPE_SPELLPRECAST:
        case TRACKTYPE_SPELLCHANNEL:
        case TRACKTYPE_INTERACT:
            if (!(object->m_obj->m_type & TYPE_UNIT)) {
                return false;
            }

            break;

        case TRACKTYPE_FOLLOW:
            if (!Units::IsValidFollowTarget(unit, other)) {
                CGGameUI::DisplayError(ERR_INVALID_FOLLOW_TARGET);
                return false;
            }

            if (unit.Fields().unitFieldHealth <= 0) {
                CGGameUI::DisplayError(ERR_PLAYER_DEAD);
                return false;
            }

            if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) {
                CGGameUI::DisplayError(ERR_GENERIC_STUNNED);
                return false;
            }

            if (unit.Fields().unitChannelSpell) {
                CGGameUI::DisplayError(ERR_TOOBUSYTOFOLLOW);
                return false;
            }

            break;

        case TRACKTYPE_LOOT:
        case TRACKTYPE_SKIN:
            if (!(object->m_obj->m_type & TYPE_CORPSE) && (!(object->m_obj->m_type & TYPE_UNIT) || other.Fields().unitFieldHealth > 0)) {
                return false;
            }

            break;

        default:
            return false;
    }

    if (unit.Fields().unitFieldHealth <= 0) {
        return false;
    }

    C3Vector position = object->GetPosition();

    if (!static_cast<CGPlayer_C*>(unit.Object())->ClickToMove(type, &target, &position, 0.0f)) {
        return false;
    }

    if (type == TRACKTYPE_FOLLOW) {
        FrameScript_SignalEvent(SCRIPT_EVENT_AUTOFOLLOW_BEGIN, "%s", Units::GetUnitName(other, nullptr, 1));
    }

    return true;
}

bool CGPlayer_C::CTMFace(float facing) {
    if (!Units::CanAutoInteract(this)) {
        return false;
    }

    C3Vector position = C3Vector();
    WOWGUID guid = WOWGUID();
    return this->ClickToMove(TRACKTYPE_FACE, &guid, &position, facing);
}

bool CGPlayer_C::CTMClickTerrain(const C3Vector& position) {
    if (!Units::CanAutoInteract(this)) {
        return false;
    }

    WOWGUID guid = WOWGUID();
    return this->ClickToMove(TRACKTYPE_MOVE, &guid, &position, 0.0f);
}

bool CGPlayer_C::CTMInteractGO(const WOWGUID& guid, float range) {
    if (!Units::CanAutoInteract(this)) {
        return false;
    }

    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_GAMEOBJECT, __FILE__, __LINE__);

    if (!object) {
        return false;
    }

    C3Vector position = object->GetPosition();

    if (!this->ClickToMove(TRACKTYPE_USE_OBJECT, &guid, &position, 0.0f)) {
        return false;
    }

    s_trackingObjectRange = range * 0.9f;
    return true;
}

void Units::TrackingStartMove(Unit unit, uint32_t time) {
    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_MOVE, 1, time, 0);

    if (CGInputControl::GetActive()->CanControl(unit)) {
        Units::s_trackingFlags |= TRACKING_FLAG_SELF_MOVE;
        Units::OnMoveStartLocal(unit, time, 1);
        Units::s_trackingFlags &= ~TRACKING_FLAG_SELF_MOVE;
    }
}

void Units::TrackingSetPitch(Unit unit, uint32_t time, float pitch) {
    if (CGInputControl::GetActive()->CanControl(unit)) {
        Units::s_trackingFlags |= TRACKING_FLAG_SELF_MOVE;
        Units::OnSetPitchLocal(unit, time, pitch);
        Units::s_trackingFlags &= ~TRACKING_FLAG_SELF_MOVE;
    }
}

bool CGPlayer_C::CTMAttackUnit(Unit unit) {
    int32_t modalSpell = 0;
    float range = unit.Fields().unitFieldCombatreach + this->Fields().unitFieldCombatreach + MELEE_COMBAT_REACH_OFFSET;

    if (range < MELEE_RANGE_MIN) {
        range = MELEE_RANGE_MIN;
    }

    C3Vector target = unit->GetPosition();
    C3Vector position = this->GetPosition();
    float dz = position.z - target.z;
    float dy = position.y - target.y;
    float dx = position.x - target.x;

    if (range * range > dx * dx + (dy * dy + dz * dz)) {
        C3Vector current = this->GetPosition();
        return this->CTMFace(CalculateFacingTo(&current, &target));
    }

    if (this->Fields().unitFieldHealth <= 0 || this->m_obj->m_guid != Units::s_activeMover || !g_cvAutoInteract->m_intValue) {
        return false;
    }

    CAaBox box;
    box.b = target;
    box.t = target;

    static World::FacetData s_facets;

    s_facets.facets.SetCount(0);
    s_facets.facetIds.m_count = 0;

    if (World::GetFacets(&box, &s_facets, WORLD_QUERY_COLLISION_MASK, nullptr) && s_facets.facets.m_count) {
        const C4Plane& plane = s_facets.facets.m_data[0].plane;
        target.z = -((plane.n.y * target.y + plane.n.x * target.x + plane.d) / plane.n.z);
    }

    if (Units::IsActivePlayer(this)) {
        modalSpell = GetModalNextSpell();
    }

    WOWGUID guid = unit->m_obj->m_guid;
    return this->ClickToMove(modalSpell != 0 ? TRACKTYPE_RANGED_ATTACK : TRACKTYPE_ATTACK, &guid, &target, 0.0f);
}

void Units::SetTrackingDirection(Unit unit, const C3Vector& direction) {
    if (!Units::CanAutoInteract(unit)) {
        return;
    }

    C3Vector none = C3Vector();

    if (!Units::CanMoveTo(unit, TRACKTYPE_MOVE_DIRECTION, none)) {
        return;
    }

    C3Vector dir = direction;
    float scale = 1.0f / CMath::sqrt_(dir.y * dir.y + dir.x * dir.x + dir.z * dir.z);
    dir.x *= scale;
    dir.y *= scale;
    dir.z *= scale;

    bool flying = (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) != 0;
    float up = fabs((dir.x + dir.y) * 0.0f + dir.z);

    if (flying) {
        float pitch = 0.0f;

        if (up > 0.86602f) {
            pitch = CopySign(HALF_PI, dir.z);
        } else if (up > 0.17364f) {
            pitch = asin(dir.z);
        }

        Units::OnSetPitchLocal(unit, OsGetAsyncTimeMs(), pitch);
    }

    C3Vector current = unit->GetPosition();
    C3Vector target;
    target.x = current.x + dir.x;
    target.y = current.y + dir.y;
    target.z = current.z + dir.z;

    C3Vector position = unit->GetPosition();
    float facing = CalculateFacingTo(&position, &target);
    C3Vector zero = C3Vector();
    WOWGUID guid = WOWGUID();
    static_cast<CGPlayer_C*>(unit.Object())->ClickToMove(TRACKTYPE_MOVE_DIRECTION, &guid, &zero, facing);
}

bool Units::HandleTrackingPitch(Unit unit, float targetZ, float z, float pitch, float maxStep, uint32_t time, bool* overshoot) {
    int32_t liquidType;
    int32_t liquidFlags;

    if (z < targetZ && World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &targetZ, &liquidFlags) && targetZ > z && fabs(targetZ - z - unit.State().m_movement->m_collisionHeight * 0.75f) < 0.001f) {
        if (0.0f != Units::GetPitch(unit)) {
            EnableTrackingPitch(time, 0.0f);
            Units::TrackingSetPitch(unit, time, 0.0f);
        }

        return false;
    }

    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_PITCH, 1, time, 0);

    float current = unit.State().m_movement->GetPitch();

    if (fabs(pitch - current) < 0.001f) {
        return false;
    }

    float newPitch = pitch;

    if (pitch <= current) {
        float step = current - maxStep;

        if (step > newPitch) {
            newPitch = step;
        }
    } else {
        float step = current + maxStep;

        if (step < newPitch) {
            newPitch = step;
        }
    }

    Units::TrackingSetPitch(unit, time, newPitch);
    *overshoot = fabs(newPitch - pitch) > 0.39269909f;
    return true;
}

void Units::TrackingSetTurn(Unit unit, uint32_t time, float facing) {
    STORM_ASSERT(Units::IsActiveMover(unit));

    if (CGInputControl::GetActive()->CanControl(unit)) {
        Units::s_trackingFlags |= TRACKING_FLAG_SELF_MOVE;
        Units::OnSetRawFacingLocal(unit, time, unit.State().m_movement->GetRawFacing(facing));
        Units::s_trackingFlags &= ~TRACKING_FLAG_SELF_MOVE;
    }
}

bool Units::HandleTrackingFacing(Unit unit, float facing, float maxTurn, uint32_t time) {
    Units::s_trackingFacing = facing;
    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_TURN, 1, time, 0);

    float delta = CMath::normalizeangle0to2pi_(facing - unit->GetFacing());

    if (fabs(delta) < 0.001f || fabs(delta - TWO_PI) < 0.001f) {
        return false;
    }

    CMovementShared* movement = unit.State().m_movement;

    if (movement->m_moveFlags2 & MOVEFLAG2_FULL_SPEED_TURNING) {
        s_trackingTurnRate = movement->m_turnRate;
    } else if (PI == s_trackingTurnRate) {
        s_trackingTurnRate = (delta <= 2.0943952f || delta >= 4.1887903f ? 800.0f : 1200.0f) * DEG_TO_RAD;
    }

    float turn = delta <= PI ? delta : TWO_PI - delta;

    if (maxTurn <= turn) {
        turn = maxTurn;
    }

    float newFacing = delta <= PI ? unit->GetFacing() + turn : unit->GetFacing() - turn;
    Units::TrackingSetTurn(unit, time, CMath::normalizeangle0to2pi_(newFacing));
    return true;
}

void Units::HandleTracking(Unit unit, float drunkness, float turnOffset) {
    C3Vector target = C3Vector();
    bool useTarget = true;
    bool stuck = false;

    switch (Units::s_trackingType) {
        case TRACKTYPE_FACE:
        case TRACKTYPE_MOVE_DIRECTION:
            useTarget = false;
            break;

        case TRACKTYPE_MOVE:
        case TRACKTYPE_ATTACK:
            target = unit.State().m_movement->GetPosition(Units::s_trackingPosition);
            break;

        default: {
            CGObject_C* object = ClntObjMgrObjectPtr(Units::s_trackingGUID, TYPE_OBJECT, __FILE__, __LINE__);

            if (!object) {
                Units::ClearTrackingTarget(unit, false, true);
                return;
            }

            if (object->m_obj->m_type & TYPE_UNIT) {
                Unit other = Unit::From(object);

                if ((other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) || (other.Fields().unitFieldHealth <= 0 && Units::s_trackingType != TRACKTYPE_SKIN && Units::s_trackingType != TRACKTYPE_LOOT)) {
                    Units::ClearTrackingTarget(unit, false, true);
                    return;
                }
            }

            target = object->GetPosition();
            break;
        }
    }

    C3Vector position = unit->GetPosition();
    C3Vector start = unit.State().m_movement->GetPosition(s_trackingStartPosition);
    s_trackingStartPosition = unit->GetRawPosition();

    float dx = position.x - target.x;
    float dy = position.y - target.y;
    float dz = position.z - target.z;
    float distSq2 = dx * dx + dy * dy;
    float distSq3 = dz * dz + distSq2;
    float distSq = ((unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) || (Units::GetCanFly(unit))) ? distSq3 : distSq2;

    if (s_clickToMoveActions[Units::s_trackingType].m_enabled && 0.0f != s_clickToMoveActions[Units::s_trackingType].m_stopDistanceSq && !(distSq < s_clickToMoveActions[Units::s_trackingType].m_stopDistanceSq)) {
        Units::ClearTrackingTarget(unit, false, true);
        return;
    }

    float speedScale = unit.State().m_movement->GetBaseSpeed(0) * 0.14285715f < 1.0f ? 1.0f : unit.State().m_movement->GetBaseSpeed(0) * 0.14285715f;

    if (s_clickToMoveActions[Units::s_trackingType].m_enabled && (Units::s_trackingFlags & TRACKING_FLAG_FACING_REACHED)) {
        switch (Units::s_trackingType) {
            case TRACKTYPE_FACE:
            case TRACKTYPE_FOLLOW:
            case TRACKTYPE_INTERACT:
            case TRACKTYPE_MOVE_DIRECTION:
                break;

            default: {
                float sx = start.x - target.x;
                float sy = start.y - target.y;
                float sz = start.z - target.z;

                if (sx * sx + sy * sy + sz * sz < distSq3) {
                    stuck = true;

                    if (++Units::s_trackingStuckCount >= 5) {
                        Units::ClearTrackingTarget(unit, false, true);
                        return;
                    }
                }

                break;
            }
        }
    }

    uint32_t time = OsGetAsyncTimeMs();
    float elapsed = fabs(static_cast<float>(time - s_trackingLastTime)) * 0.001f;
    s_trackingLastTime = time;

    float facingTo = CMath::normalizeangle0to2pi_(useTarget ? CalculateFacingTo(&position, &target) : Units::s_trackingDirection);
    float desired = facingTo;
    bool moving = false;

    if (drunkness > 0.0f) {
        moving = true;

        if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK) && (Units::s_trackingFlags & TRACKING_FLAG_FACING_REACHED)) {
            desired = unit->GetFacing() + turnOffset;
        }
    }

    bool turning = Units::HandleTrackingFacing(unit, desired, static_cast<float>(fmod(static_cast<double>(s_trackingTurnRate * elapsed), 6.283185307179586)), time);

    if (!turning) {
        CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_TURN, 0, time, 0);

        if (Units::s_trackingType == TRACKTYPE_FACE) {
            Units::ClearTrackingTarget(unit, false, true);
            return;
        }

        Units::s_trackingFlags |= TRACKING_FLAG_FACING_REACHED;
    } else if (moving && Units::s_trackingType == TRACKTYPE_FOLLOW && CRandom::ufloat_(g_rndSeed) * drunkness < 0.07f) {
        Units::s_trackingFlags &= ~TRACKING_FLAG_FACING_REACHED;
    }

    bool overshoot = false;
    float pitchStep = static_cast<float>(fmod(static_cast<double>(elapsed * PI), 6.283185307179586));
    bool pitching = false;
    uint32_t moveFlags = unit.State().m_movement->m_flags;

    if ((moveFlags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && useTarget && s_trackingStuckDistanceSq < distSq3) {
        float pitch;

        if (moving && (moveFlags & MOVEMENTFLAG_MOVE_MASK) && (Units::s_trackingFlags & TRACKING_FLAG_PITCH_REACHED)) {
            pitch = Units::GetPitch(unit) + turnOffset;
        } else {
            pitch = Units::ComputeTrackingElevationAngle(target, position);
        }

        pitching = Units::HandleTrackingPitch(unit, target.z, position.z, pitch, pitchStep, time, &overshoot);

        if (!pitching) {
            DisableTrackingPitch(time);
            Units::s_trackingFlags |= TRACKING_FLAG_PITCH_REACHED;
        }
    }

    if (!s_clickToMoveActions[Units::s_trackingType].m_enabled) {
        return;
    }

    if (moving && (Units::s_trackingFlags & TRACKING_FLAG_FACING_REACHED)) {
        float diff = CMath::normalizeangle0to2pi_(facingTo - unit->GetFacing());

        if (diff > 2.7925267f && diff < 3.8397243f) {
            Units::ClearTrackingTarget(unit, false, true);
            return;
        }
    }

    if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK) && !turning && !pitching && s_clickToMoveActions[Units::s_trackingType].m_detectStuck) {
        float mx = position.x - start.x;
        float my = position.y - start.y;
        float mz = position.z - start.z;

        if (mx * mx + my * my + mz * mz < s_trackingStuckDistanceSq) {
            stuck = true;

            if (++Units::s_trackingStuckCount >= 5) {
                Units::ClearTrackingTarget(unit, false, true);
                return;
            }
        }
    }

    if (!s_clickToMoveActions[Units::s_trackingType].m_ignoreInteractRange) {
        float range = s_trackingInteractDistance;

        if (Units::s_trackingType == TRACKTYPE_MOVE) {
            range = (unit.State().m_movement->GetBaseSpeed(0) * 0.14285715f < 1.0f ? 1.0f : unit.State().m_movement->GetBaseSpeed(0) * 0.14285715f) * range;
        }

        if (!(range * range < distSq)) {
            Units::HandleTrackingMoveThreshold(unit);
            return;
        }
    }

    if (!stuck) {
        Units::s_trackingStuckCount = 0;
    }

    static float s_flightAngleCos = cos(0.7853981852531433);

    if (!pitching && useTarget && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && (Units::GetCanFly(unit))) {
        C3Vector dir;
        dir.x = target.x - position.x;
        dir.y = target.y - position.y;
        dir.z = target.z - position.z;

        if (dir.SquaredMag() > 2.0f) {
            dir.Normalize();

            if (fabs((dir.y + dir.x) * 0.0f + dir.z) > s_flightAngleCos) {
                unit.State().m_movement->OnFlightLocal(time, 1);
                Units::s_flightStatusTime = time;
                return;
            }
        }
    }

    float speed;

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_WALKING) {
        speed = unit.State().m_movement->m_walkSpeed;
    } else {
        speed = unit.State().m_movement->m_runSpeed;
    }

    BOOL canMove = (!pitching || !overshoot) && Units::CanMove(unit) && Units::IsActiveMover(unit) && unit.Fields().unitFieldHealth > 0 && !Units::IsOnSpline(unit) && !Units::AnimSuppressesMovement(unit);

    if (canMove == static_cast<int32_t>(unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK)) {
        return;
    }

    if (!canMove) {
        Units::TrackingStopMove(unit, time);
        return;
    }

    float scale = speed * 0.14285715f;

    if (scale < 1.0f) {
        scale = 1.0f;
    }

    scale *= TRACKMOVE_THRESHOLD_DISTANCE;

    if (Units::s_trackingType != TRACKTYPE_FOLLOW || scale * scale <= distSq3) {
        Units::TrackingStartMove(unit, time);
    }
}

void UnitBase::RenderTargetSelection(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (!CGGameUI::m_visible) {
        return;
    }

    C3Vector position = unit->GetModelPosition();
    float radius = unit.State().m_selectionRadius;
    CAaBox box;
    box.b.x = position.x - radius;
    box.b.y = position.y - radius;
    box.b.z = position.z - radius;
    box.t.x = position.x + radius;
    box.t.y = position.y + radius;
    box.t.z = position.z + radius;

    CImVector color;
    *reinterpret_cast<uint32_t*>(&color) = 0;
    unit->GetSelectionHighlightColor(&color);

    C44Matrix matrix;
    CGObject_C::BuildSelectionRotMatrix(&matrix, &position);
    g_theGxDevicePtr->RsPush();
    int32_t states = CGObject_C::SetCircleRenderStates();

    if (states) {
        ProjectTex::Render2d(box, color, &matrix, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_DOODADS, 0.4f);
    }

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT) {
        CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();
        uint32_t now = FrameTime::s_curTimeMs;
        uint32_t start = player->m_combatModeTime;
        uint32_t end = start + CGPlayer_C::GetCombatModeFlashDuration();

        if (static_cast<int32_t>(now - start) >= 0 && static_cast<int32_t>(now - end) < 0) {
            float t = static_cast<float>(static_cast<int32_t>(now - start)) / CGPlayer_C::GetCombatModeFlashDuration();
            float shrink = (1.0f - t) * ((1.0f - t) * (1.0f - t));
            float grow = (1.6f * radius + 2.3f - radius) * shrink;
            float fade = 1.0f - shrink;

            if (t > 0.5f) {
                float half = t - 0.5f + t - 0.5f;
                fade = (1.0f - half * half) * fade;
            }

            color.a = static_cast<uint8_t>(fade * color.a);
            C3Vector amount(grow, grow, grow);
            box.Expand(amount);

            if (states) {
                ProjectTex::Render2d(box, color, &matrix, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_DOODADS, 0.4f);
            }
        }
    }

    g_theGxDevicePtr->RsPop();
}

void UnitBase::RenderPetTargetSelection(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();
    const WOWGUID& petGuid = player->Fields().unitFieldCharm ? player->Fields().unitFieldCharm : player->Fields().unitFieldSummon;
    Unit pet = Unit::Find(petGuid);

    if (!pet) {
        return;
    }

    uint32_t elapsed = FrameTime::s_curTimeMs - pet.State().m_fight.m_targetChangeTime;

    if (static_cast<int32_t>(elapsed) < 0 || static_cast<int32_t>(elapsed - 1000) >= 0) {
        return;
    }

    C3Vector position = unit->GetModelPosition();
    float radius = unit.State().m_selectionRadius;
    float t = elapsed * 0.001f;
    CImVector color;
    *reinterpret_cast<uint32_t*>(&color) = 0xFF605FFF;
    float size = radius + (1.0f - t) * ((1.0f - t) * (1.0f - t)) * (radius * 1.5f + 2.3f - radius);

    if (t > 0.75f) {
        float x = (t - 0.75f) * 4.0f;
        color.a = static_cast<uint8_t>((1.0f - x * x) * 255.0f);
    } else if (t < 0.25f) {
        float x = t * 4.0f;
        color.a = static_cast<uint8_t>(x * x * 255.0f);
    }

    C3Vector amount(size, size, size + size);
    CAaBox box;
    box.b = position;
    box.t = position;
    box.Expand(amount);

    C44Matrix matrix;
    CGObject_C::BuildSelectionRotMatrix(&matrix, &position);
    g_theGxDevicePtr->RsPush();

    if (CGObject_C::SetCircleRenderStates()) {
        ProjectTex::Render2d(box, color, &matrix, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_DOODADS, 0.4f);
    }

    g_theGxDevicePtr->RsPop();
}

void UnitBase::OnSpecialMountAnim(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    Units::PlayBaseAnimation(unit, ANIM_MOUNT_SPECIAL, ANIM_PLAY_FLAGS::PLAY_NONE);
}

const SpellVisualRec* UnitBase::GetAppropriateSpellVisual(const CGObject_C& object, const SpellRec* spellRec, SpellVisualRec& visual, int32_t visualId, int32_t lowViolenceVisualId) {
    Unit unit = Unit::Of(object);

    STORM_ASSERT(spellRec);

    int32_t id = visualId;
    const SpellVisualRec* weapon = nullptr;
    const SpellVisualRec* base;
    const SpellVisualRec* primary = nullptr;

    // A spell of a newer visual is played from its own rows: neither an other visual nor the one of the weapon.
    if (NewerVisuals::Of(spellRec)) {
        return nullptr;
    }

    if (visualId) {
        if (ViolenceGetLevel() < VIOLENCELEVEL_HIGH && lowViolenceVisualId) {
            id = lowViolenceVisualId;
        }

        base = g_spellVisualDB.GetRecord(id);
        primary = GetSpellVisual(spellRec);
    } else {
        base = GetSpellVisual(spellRec);
    }

    if (spellRec->m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        uint32_t displayId = Units::GetVirtualItemDisplayID(unit, VIRTUAL_MONSTER_SLOT_RANGED);
        ItemDisplayInfoRec itemRec;

        if (g_itemDisplayInfoDB.GetRecord(displayId, &itemRec) && itemRec.m_spellVisualID) {
            weapon = g_spellVisualDB.GetRecord(itemRec.m_spellVisualID);
        }
    }

    if (base) {
        visual = *base;

        if (primary) {
            visual.m_precastKit = primary->m_precastKit;
            visual.m_castKit = primary->m_castKit;
            visual.m_impactKit = primary->m_impactKit;
            visual.m_casterImpactKit = primary->m_casterImpactKit;
            visual.m_targetImpactKit = primary->m_targetImpactKit;
        }
    } else {
        if (!weapon) {
            return nullptr;
        }

        memset(&visual, 0, sizeof(visual));
    }

    if (weapon) {
        if (!visual.m_precastKit) {
            visual.m_precastKit = weapon->m_precastKit;
        }

        if (!visual.m_castKit) {
            visual.m_castKit = weapon->m_castKit;
        }

        if (!visual.m_impactKit) {
            visual.m_impactKit = weapon->m_impactKit;
        }

        if (!visual.m_casterImpactKit) {
            visual.m_casterImpactKit = weapon->m_casterImpactKit;
        }

        if (!visual.m_targetImpactKit) {
            visual.m_targetImpactKit = weapon->m_targetImpactKit;
        }

        if (!visual.m_hasMissile && weapon->m_hasMissile) {
            visual.m_hasMissile = 1;
            visual.m_missileModel = weapon->m_missileModel;
        }

        if (!visual.m_missileAttachment) {
            visual.m_missileAttachment = weapon->m_missileAttachment;
        }

        if (!visual.m_missileDestinationAttachment) {
            visual.m_missileDestinationAttachment = weapon->m_missileDestinationAttachment;
        }

        if (!visual.m_missileFollowGroundHeight) {
            visual.m_missileFollowGroundHeight = weapon->m_missileFollowGroundHeight;
        }

        if (!visual.m_missileFollowGroundDropSpeed) {
            visual.m_missileFollowGroundDropSpeed = weapon->m_missileFollowGroundDropSpeed;
        }

        if (!visual.m_missileFollowGroundApproach) {
            visual.m_missileFollowGroundApproach = weapon->m_missileFollowGroundApproach;
        }

        if (!visual.m_missileFollowGroundFlags) {
            visual.m_missileFollowGroundFlags = weapon->m_missileFollowGroundFlags;
        }

        if (!visual.m_missileMotion) {
            visual.m_missileMotion = weapon->m_missileMotion;
        }

        if (!visual.m_missileSound) {
            visual.m_missileSound = weapon->m_missileSound;
        }

        if (!visual.m_animEventSoundID) {
            visual.m_animEventSoundID = weapon->m_animEventSoundID;
        }
    }

    return &visual;
}

void UnitBase::ConnectToLightningThisFrame(CGObject_C& object, uint32_t spellId, int32_t attachment) {
    Unit unit = Unit::Of(object);

    ObjectBase::ConnectToLightningThisFrame(object, spellId, attachment);

    SpellRec spellRec;
    spellRec.m_ID = 0;

    for (uint32_t i = 0; i < Units::Effects(unit).m_delayedSpellVisualKits.m_count; i++) {
        DelayedSpellVisualKit* delayed = &Units::Effects(unit).m_delayedSpellVisualKits.m_data[i];

        if (!(delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::IN_USE) || delayed->m_activationType != DelayedSpellVisualKit::ACTIVATION_TYPE::WAIT_FOR_BEAM || delayed->m_spellId != static_cast<int32_t>(spellId) || delayed->m_lightningAttachment != attachment) {
            continue;
        }

        if (spellRec.m_ID || g_spellDB.GetRecord(spellId, &spellRec)) {
            SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(delayed->m_kitId);

            if (kit) {
                PlaySpellVisuaKitData data(&spellRec, kit, delayed->m_kitType);

                if (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::HAS_POSITION) {
                    data.m_position = &delayed->m_position;
                    data.m_transportGUID = delayed->m_targetGuid;
                }

                data.m_harmful = (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::HARMFUL) != 0;
                data.m_playAnim = (delayed->m_flags & DelayedSpellVisualKit::DELAY_FLAGS::PLAY_ANIM) != 0;
                data.m_skipBeamWait = TRUE;
                data.m_lightningAttachment = delayed->m_lightningAttachment;
                unit->PlaySpellVisualKit(data);
            }
        }

        Units::Effects(unit).m_delayedSpellVisualKits.m_data[i].m_flags &= ~DelayedSpellVisualKit::DELAY_FLAGS::IN_USE;
    }
}

BOOL Packet_SMSG_PLAYER_VEHICLE_DATA(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    uint32_t vehicleId;
    msg->Get(vehicleId);

    Unit unit = Unit::Find(guid);

    if (unit) {
        if (vehicleId) {
            Units::CreateVehicleData(unit, nullptr, vehicleId);
        } else {
            Units::DestroyVehicleData(unit, 1);
        }
    }

    return TRUE;
}

void Units::MountTransitionSetCharacterTransform(Unit unit, float elapsed) {
    if (SpellVisualsGetMountTransitionHeight(Units::Mount(unit).m_transitionObject) == 0.0f) {
        ObjectBase::Animate(*unit, elapsed);
        return;
    }

    C3Vector normal = unit.State().m_movement->GetGroundNormal();

    if (normal.z >= 0.35721236f) {
        float dx = unit.State().m_steps.m_groundNormal.x - normal.x;
        float dy = unit.State().m_steps.m_groundNormal.y - normal.y;
        float dz = unit.State().m_steps.m_groundNormal.z - normal.z;
        float decay = static_cast<float>(pow(0.0018f, elapsed));
        unit.State().m_steps.m_groundNormal.x = dx * decay + normal.x;
        unit.State().m_steps.m_groundNormal.y = dy * decay + normal.y;
        unit.State().m_steps.m_groundNormal.z = dz * decay + normal.z;
    }

    CM2Model* mountModel = Units::Effects(unit).m_mountTransitionEffect->m_model;

    mountModel->EnsureInitialized();

    uint32_t modelFlags = mountModel->m_shared->Model().flags;
    CM2Model* model = unit->GetObjectModel();

    if (model) {
        model->SetWorldTransform(unit->GetPosition(), unit->GetRenderFacing(), unit->GetTrueScale(), unit.State().m_steps.m_groundNormal, modelFlags & (ModelData::F_TILT_X | ModelData::F_TILT_Y));
    }

    C44Matrix transform = unit->GetObjectModel()->m_worldTransform;
    C3Vector jump(0.0f, 0.0f, 0.0f);
    SpellVisualsComputeMountTransitionJumpVec(Units::Mount(unit).m_transitionObject, &jump);
    transform.d0 = transform.d0 + jump.x;
    transform.d1 = transform.d1 + jump.y;
    transform.d2 = transform.d2 + jump.z;

    CM2Model* objectModel = unit->GetObjectModel();
    objectModel->SetWorldTransform(transform);

    if (Units::Effects(unit).m_mountTransitionEffect) {
        Units::SetMountTransitionSpellId(unit, Units::Effects(unit).m_mountTransitionEffect->m_spellId);
    }
}

void Units::AttachPrecastMissileModel(Unit unit, const SpellVisualRec* visual, uint8_t castCount) {
    CM2Model* precast = unit.State().m_spells.m_precastMissileModel;

    if (precast) {
        if (precast->m_attachParent) {
            precast->DetachFromParent();
        }

        unit.State().m_spells.m_precastMissileModel->Release();
        unit.State().m_spells.m_precastMissileModel = nullptr;
        unit.State().m_spells.m_precastCastCount = 0;
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_PRECAST_MISSILE_MODEL_USED;

    if (!visual || visual->m_missileAttachment == -1) {
        return;
    }

    int32_t raw = visual->m_flags & SPELL_VISUAL_FLAG_RAW_ATTACHMENT_IDS;

    if (!unit->GetObjectModel() || !unit->GetObjectModel()->IsLoaded(0, 0) || !Units::HasAttachmentForEffect(unit, visual->m_missileAttachment, raw)) {
        return;
    }

    SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(visual->m_missileModel);

    if (!effectName || !*effectName->m_fileName) {
        return;
    }

    uint32_t attachId = raw ? visual->m_missileAttachment : s_effectAttachmentIds[visual->m_missileAttachment];
    unit.State().m_spells.m_precastMissileModel = World::s_m2Scene->CreateModel(effectName->m_fileName, M2_MODEL_CREATE_FLAG_TEXTURE_PRIORITY_AND_DEFERRED_CANCEL);
    C44Matrix world = unit->GetObjectModel()->m_worldTransform;
    C3Vector position;
    position.x = 0.0f;
    position.y = 0.0f;
    position.z = 0.0f;
    float scale = effectName->m_scale / CMath::sqrt_(world.a1 * world.a1 + world.a2 * world.a2 + world.a0 * world.a0);
    unit.State().m_spells.m_precastMissileModel->SetWorldTransform(position, -HALF_PI, scale);
    unit.State().m_spells.m_precastMissileModel->AttachToParent(unit->GetObjectModel(), attachId, nullptr, 0);
    unit.State().m_spells.m_precastCastCount = castCount;
}

bool Units::CheckSelfResurrect(Unit unit) {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player || !Units::HasAuraEffect(unit, SPELL_AURA_PREVENT_RESURRECTION)) {
        return true;
    }

    SpellRec spell;

    if (g_spellDB.GetRecord(player->m_player->m_playerSelfResSpell, &spell) && (spell.m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_BYPASS_NO_RESURRECT_AURA)) {
        return true;
    }

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        if (!g_spellDB.GetRecord(unit.State().m_auras->m_data[i].m_spellId, &spell)) {
            continue;
        }

        for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
            if (spell.m_effectAura[effect] == SPELL_AURA_PREVENT_RESURRECTION) {
                char buffer[1024];
                GetCustomSpellFailedString(buffer, sizeof(buffer), spell.m_effectMiscValue[effect]);
                return false;
            }
        }
    }

    return true;
}

void Units::CheckApplyPeriodicClientTriggers(Unit unit) {
    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        if (!g_spellDB.GetRecord(unit.State().m_auras->m_data[i].m_spellId, &spell)) {
            continue;
        }

        for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
            if (spell.m_effectAura[effect] == SPELL_AURA_PERIODIC_TRIGGER_SPELL_FROM_CLIENT) {
                int32_t period = spell.m_effectAuraPeriod[effect];
                Spell_C_ModifySpellValue(&spell, period, SPELLMOD_ACTIVATION_TIME);
                Spell_C_AddPeriodicClientTrigger(unit->m_obj->m_guid, spell.m_ID, spell.m_effectTriggerSpell[effect], period);
            }
        }
    }
}

void Units::HandleScaleUpdate(Unit unit, float scale) {
    BOOL growing = unit->GetScale() <= scale;
    int32_t mountDisplayId = unit.Fields().unitFieldMountdisplayid;
    int32_t updated = 0;

    if (mountDisplayId <= 0 || !(unit->m_obj->m_type & TYPE_PLAYER)) {
        updated = Units::UpdateUnitCollisionBox(unit, growing, 0);
    } else {
        const CreatureDisplayRow* displayRec = CreatureLooks::FindDisplay(mountDisplayId);

        if (displayRec) {
            const CreatureModelRow* modelRec = CreatureLooks::ModelOf(*displayRec);

            if (modelRec) {
                updated = static_cast<CGPlayer_C*>(unit.Object())->UpdateMountedCollisionBox(modelRec->mountHeight, growing);
            }
        }
    }

    if (!updated) {
        STORM_ASSERT(Units::IsActivePlayer(unit));

        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_CANCEL_GROWTH_AURA));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    unit->UpdateInteractIconScale();
    Units::UpdateSelectionRadius(unit);
    unit->UpdateEffectAttachments();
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

void Units::OnReceiveMirrorImageDataFromServer(Unit unit, CDataStore* msg) {
    ComponentData data;
    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MIRROR_IMAGE_DATA_PENDING;

    if (!unit->m_worldModel || !unit->m_worldModel->IsLoaded(0, 0)) {
        return;
    }

    uint32_t displayId;
    msg->Get(displayId);

    if (displayId != unit.Fields().unitFieldDisplayid) {
        msg->m_read = msg->m_size;
        return;
    }

    uint8_t value;
    msg->Get(value);
    data.preferences.m_raceID = value;

    if (value) {
        msg->Get(value);
        data.preferences.m_sexID = value;
        msg->Get(value);
        data.preferences.m_classId = value;
        msg->Get(value);
        data.preferences.m_skinID = value;
        msg->Get(value);
        data.preferences.m_faceId = value;
        msg->Get(value);
        data.preferences.m_hairStyleId = value;
        msg->Get(value);
        data.preferences.m_hairColorId = value;
        msg->Get(value);
        data.preferences.m_facialHairId = value;

        uint32_t guildId;
        msg->Get(guildId);

        // The race and the sex are indexes into the tables of the looks of characters.
        if (msg->failed() || !g_chrRacesDB.GetRecord(data.preferences.m_raceID) || data.preferences.m_sexID >= UNITSEX_NONE) {
            msg->m_read = msg->m_size;
            return;
        }

        unit.State().m_appearance->m_characterComponent = CCharacterComponent::AllocComponent();
        data.model2 = unit->m_worldModel;
        data.body = unit.State().m_appearance->m_modelData;
        data.flags ^= (data.flags ^ (static_cast<uint32_t>(Units::IsActivePlayer(unit)) << ComponentData::DATA_BITS::HIGH_RESOLUTION_BIT_INDEX)) & ComponentData::DATA_FLAGS::HIGH_RESOLUTION;
        STORM_ASSERT(data.model2);
        data.model2->m_refCount++;
        CCharacterComponent::ValidateComponentData(&data, COMPONENT_CONTEXT_1);
        unit.State().m_appearance->m_characterComponent->Init(&data, nullptr);

        uint32_t itemDisplayId;

        msg->Get(itemDisplayId);

        if (itemDisplayId) {
            unit.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_HEAD, itemDisplayId, 0);
        }

        msg->Get(itemDisplayId);

        if (itemDisplayId) {
            unit.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_SHOULDER, itemDisplayId, 0);
        }

        msg->Get(itemDisplayId);

        if (itemDisplayId) {
            unit.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_BODY, itemDisplayId, 0);
        }

        msg->Get(itemDisplayId);

        if (itemDisplayId) {
            unit.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_CHEST, itemDisplayId, 0);
        }

        msg->Get(itemDisplayId);

        if (itemDisplayId) {
            unit.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_WAIST, itemDisplayId, 0);
        }

        msg->Get(itemDisplayId);

        if (itemDisplayId) {
            unit.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_LEGS, itemDisplayId, 0);
        }

        msg->Get(itemDisplayId);

        if (itemDisplayId) {
            unit.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_FEET, itemDisplayId, 0);
        }

        msg->Get(itemDisplayId);

        if (itemDisplayId) {
            unit.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_WRIST, itemDisplayId, 0);
        }

        msg->Get(itemDisplayId);

        if (itemDisplayId) {
            unit.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_HAND, itemDisplayId, 0);
        }

        msg->Get(itemDisplayId);

        if (itemDisplayId) {
            unit.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_BACK, itemDisplayId, 0);
        }

        msg->Get(itemDisplayId);

        if (itemDisplayId) {
            unit.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_TABARD, itemDisplayId, 0);
            ItemDisplayInfoRec itemRec;
            int32_t emblemStyle;
            int32_t emblemColor;
            int32_t borderStyle;
            int32_t borderColor;
            int32_t background;

            if (g_itemDisplayInfoDB.GetRecord(itemDisplayId, &itemRec) && (itemRec.m_flags & ItemDisplayInfoRec::DISPLAY_FLAGS::GUILD_TABARD) && GuildGetGuildTabard(unit->m_obj->m_guid, guildId, Units::ApplyGuildTabard, unit.Object(), emblemStyle, emblemColor, borderStyle, borderColor, background)) {
                unit.State().m_appearance->m_characterComponent->ApplyGuildColor(emblemStyle, emblemColor, borderStyle, borderColor, background);
            }
        }
    } else if (unit.State().m_appearance->m_displayInfoExtra) {
        if (!data.SetCreature(*unit.State().m_appearance->m_displayInfoExtra)) {
            return;
        }

        unit.State().m_appearance->m_characterComponent = CCharacterComponent::AllocComponent();
        data.preferences.m_classId = 0;
        data.model2 = unit->m_worldModel;
        data.body = unit.State().m_appearance->m_modelData;
        STORM_ASSERT(data.model2);
        data.model2->m_refCount++;
        unit.State().m_appearance->m_characterComponent->Init(&data, nullptr);

        if (unit.State().m_appearance->m_characterComponent && unit.State().m_appearance->m_displayInfoExtra) {
            for (uint32_t i = 0; i < CreatureExtraRow::ITEMS; i++) {
                int32_t itemDisplay = unit.State().m_appearance->m_displayInfoExtra->items[i];

                if (itemDisplay) {
                    unit.State().m_appearance->m_characterComponent->AddItem(static_cast<ITEM_SLOT>(i), itemDisplay, 0);
                }
            }
        }
    }

    Units::AddHandItem(unit, 0);
    Units::AddHandItem(unit, 1);
    Units::AddHandItem(unit, 2);
    Units::ApplyComponentItemsFromEffects(unit);
    WOWGUID guid = unit->m_obj->m_guid;
    CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_ALL);
    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING;
}

CM2Model* Units::CreateItemModel(Unit unit, uint32_t hand, float* scale) {
    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand), true);

    if (!item) {
        return nullptr;
    }

    return Units::CreateItemModel(unit, Units::GetVirtualItemDisplayID(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand)), item->m_inventoryType, scale);
}

BOOL Packet_SMSG_MIRRORIMAGE_DATA(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_MIRRORIMAGE_DATA);

    WOWGUID guid;
    msg->Get(guid.m_guid);
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::OnReceiveMirrorImageDataFromServer(unit, msg);
    }

    return TRUE;
}

void Units::OnFlag2Changed(Unit unit, uint32_t oldFlags) {
    uint32_t flags = unit.Fields().unitFieldFlags2;
    uint32_t changed = oldFlags ^ flags;

    if (changed & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) {
        if (flags & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) {
            if (unit->m_obj->m_guid == Units::s_activeMover) {
                CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 0);
            }

            Units::CheckLoopSound(unit);
            Units::OnAiReaction(unit, AI_REACTION_SOUND_DEATH);
            Units::PlayDeathAnimation(unit, 1);
        } else {
            Units::CheckLoopSound(unit);
            Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
        }
    }

    if ((changed & UNIT_FLAGS2::UNIT_FLAG2_COMPREHEND_LANGUAGES) && Units::IsActivePlayer(unit)) {
        CGChat::UpdateLanguages();
    }

    if ((changed & UNIT_FLAGS2::UNIT_FLAG2_MIRROR_IMAGE) && !(flags & UNIT_FLAGS2::UNIT_FLAG2_MIRROR_IMAGE)) {
        unit->UpdateDisplayInfo(1);
    }

    if (changed & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND) {
        const CGUnitVirtualItem* offHand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true);

        if (offHand) {
            bool hide = false;

            if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED)) {
                Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

                if (!Units::IsDisarmed(unit, 0)) {
                    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true);

                    if (item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
                        hide = true;
                    }
                }
            }

            if (!hide && (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND)) {
                hide = true;
            }

            if (hide && unit.State().m_appearance->m_sheatheState <= WEAPONMODE_NORMALMODE) {
                CCharacterComponent::RemoveHandItem(unit->m_worldModel, INVSLOT_OFFHAND, static_cast<SHEATHE_TYPE>(unit.State().m_appearance->m_sheatheState ? 0 : offHand->m_sheatheType), offHand->m_inventoryType == INVTYPE_SHIELD);
            } else {
                Units::AddHandItem(unit, 1);
            }
        }

        if (Units::IsActivePlayer(unit)) {
            CGSpellBook::UpdateUsable();
        }
    }

    if (changed & UNIT_FLAGS2::UNIT_FLAG2_DISARM_RANGED) {
        if ((unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_RANGED) && unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
            const CGUnitVirtualItem* ranged = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, true);

            if (ranged) {
                if (ranged->m_inventoryType == INVTYPE_RANGEDRIGHT || ranged->m_inventoryType == INVTYPE_THROWN) {
                    unit->m_worldModel->DetachAllChildrenById(MODEL_ATTACHMENT_ID::ATTACH_HANDR);
                } else {
                    unit->m_worldModel->DetachAllChildrenById(MODEL_ATTACHMENT_ID::ATTACH_HANDL);
                }
            }
        } else {
            Units::AddHandItem(unit, 2);
        }

        if (Units::IsActivePlayer(unit)) {
            CGSpellBook::UpdateUsable();
        }
    }

    if ((changed & UNIT_FLAGS2::UNIT_FLAG2_FORCE_MOVEMENT) && unit->m_obj->m_guid == Units::s_activeMover) {
        CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
    }
}

void Units::ShowPlayerPVPHonorGained(Unit unit, WOWGUID victim, int32_t rank, int32_t honor) {
    CGChat::LogHonorGain(unit, victim, rank, honor);
}

CVar* Units::s_showFootPrintParticles;

CVar* Units::s_cvPathingDistTolerance;

void Units::ClientInitialize() {
    Units::s_showFootPrintParticles = CVar::Register("showfootprintparticles", "toggles rendering of footprint particles", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, 1, false, nullptr, false);
    Units::s_cvPathingDistTolerance = CVar::Register("pathDistTol", "Sets acceptable distance from pathing destination in yards", CVAR_FLAGS::CVAR_NONE, "1", nullptr, 4, false, nullptr, false);
}
