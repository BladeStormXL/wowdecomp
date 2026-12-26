#include "game/data/db2/CreatureLooks.h"
#include "game/data/db2/Animations.h"
#include "game/sound/UnitSound_C.h"
#include "game/data/Types.h"
#include "game/ecs/Ecs.h"
#include "engine/console/ConsoleVar.h"
#include "engine/models/M2Model.h"
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/math/crandom.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/dbc/DBClient.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/UnitCombat_C.h"
#include <cstdint>
#include <windows.h>
#include "engine/base/Types.h"
#include "engine/math/C3Vector.h"
#include "game/data/cache/CreatureStats.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/framework/GameUI.h"
#include "game/world/time/FrameTime.h"
#include "game/world/World.h"

WOWGUID Units::s_lastNPCSoundGUID;

int32_t Units::s_lastNPCSoundCount;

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

static const uint32_t s_unitSoundChance[NUM_UNITSOUNDTYPES] = { 70, 100, 60, 100, 100, 40, 100, 100, 100, 100, 100, 100, 100, 0 };

static CVar* s_cvFootstepSounds;

static uint32_t s_lastStandSoundTime;

static TSFixedArray<DEATTHUDSOUNDINFO> s_deathThudSounds[5];

static const float s_attachmentHeights[MODEL_ATTACHMENT_ID::NUM_ATTACH_SLOTS] = { 1.0f, 1.0f, 1.0f, 1.5f, 1.5f, 1.8f, 1.8f, 0.5f, 0.5f, 1.0f, 1.0f, 2.0f, 1.5f, 1.0f, 1.0f, 1.0f, 1.0f, 2.0f, 2.5f, 0.0f, 2.0f, 1.5f, 1.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 3.0f, 1.5f, 1.5f, 1.0f, 1.0f, 1.5f, 1.0f, 1.0f, 2.5f, 1.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };

static float s_emoteSoundHeight = 2.0f;

inline DEATTHUDSOUNDINFO::DEATTHUDSOUNDINFO() : landSound(0), waterSound(0) {
}

static void UnitSoundLoadDeathThuds() {
    int32_t maxSoundId = g_terrainTypeSoundsDB.GetMaxID();

    for (int32_t i = 0; i < 5; i++) {
        s_deathThudSounds[i].SetCount(maxSoundId + 1);
    }

    for (int32_t i = g_deathThudLookupsDB.GetNumRecords(); i; ) {
        i--;
        DeathThudLookupsRec* rec = g_deathThudLookupsDB.GetRecordByIndex(i);

        if (static_cast<uint32_t>(rec->m_SizeClass) < 5 && rec->m_TerrainTypeSoundID <= maxSoundId) {
            s_deathThudSounds[rec->m_SizeClass].m_data[rec->m_TerrainTypeSoundID].landSound = rec->m_SoundEntryID;
            s_deathThudSounds[rec->m_SizeClass].m_data[rec->m_TerrainTypeSoundID].waterSound = rec->m_SoundEntryIDWater;
        }
    }
}

void Units::SetImpactKitEffect(Unit unit, bool offhand, const ATTACKROUNDINFO* info, const C3Vector* position) {
    Unit attacker = Unit::Find(info->attacker);
    const CGUnitVirtualItem* weapon = attacker
        ? Units::GetAttackingWeapon(attacker, (info->hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_OFFHAND) ? COMBAT_OFFHAND : COMBAT_MAINHAND, false)
        : nullptr;
    const CGUnitVirtualItem* parry = Units::GetParryingItem(unit, offhand);

    if (parry) {
        int32_t self = Units::s_activeMover == info->attacker || Units::s_activeMover == info->victim;
        SI2::PlayParrySound(weapon, parry, info->hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL, position, self);
    }
}

void UnitSoundInitialize() {
    UnitSoundLoadDeathThuds();

    s_cvFootstepSounds = CVar::Register("FootstepSounds", nullptr, CVAR_FLAGS::CVAR_NONE, "1", nullptr, 5, false, nullptr, false);
    s_lastStandSoundTime = FrameTime::s_curTimeMs;

    for (int32_t i = 0; i < g_soundEntriesDB.GetNumRecords(); i++) {
        SoundEntriesRec* rec = g_soundEntriesDB.GetRecordByIndex(i);

        if (!SStrCmp(rec->m_name, "SpiritWolf (DONOTRENAME)", STORM_MAX_STR)) {
            Units::s_dismountSoundKitId = rec->m_ID;
            return;
        }
    }
}

void UnitSoundShutdown() {
    for (int32_t i = 0; i < 5; i++) {
        s_deathThudSounds[i].Clear();
    }
}

int32_t GetSoundID(const CreatureSoundDataRec* soundData, UNITSOUNDTYPE soundType) {
    if (!soundData) {
        return 0;
    }

    switch (soundType) {
        case UNITSOUNDTYPE_EXERTION:
            return soundData->m_soundExertionID;
        case UNITSOUNDTYPE_EXERTIONCRITICAL:
            return soundData->m_soundExertionCriticalID;
        case UNITSOUNDTYPE_INJURY:
        case UNITSOUNDTYPE_INJURY_FALL:
            return soundData->m_soundInjuryID;
        case UNITSOUNDTYPE_INJURYCRITICAL:
            return soundData->m_soundInjuryCriticalID;
        case UNITSOUNDTYPE_STUN:
            return soundData->m_soundStunID;
        case UNITSOUNDTYPE_STAND:
            return soundData->m_soundStandID;
        case UNITSOUNDTYPE_WINGFLAP:
            return soundData->m_soundWingFlapID;
        case UNITSOUNDTYPE_ALERT:
            return soundData->m_soundAlertID;
        case UNITSOUNDTYPE_INJURYCRUSHINGBLOW:
            return soundData->m_soundInjuryCrushingBlowID;
        case UNITSOUNDTYPE_WINGGLIDE:
            return soundData->m_soundWingGlideID;
        case UNITSOUNDTYPE_JUMPSTART:
            return soundData->m_soundJumpStartID;
        case UNITSOUNDTYPE_JUMPEND:
            return soundData->m_soundJumpEndID;
        default:
            return 0;
    }
}

int32_t CheckUnitSoundTimer(UNITSOUNDTYPE soundType) {
    if (soundType == UNITSOUNDTYPE_STAND) {
        if (static_cast<int32_t>(FrameTime::s_curTimeMs - s_lastStandSoundTime - 10000) < 0) {
            return 0;
        }

        s_lastStandSoundTime = FrameTime::s_curTimeMs;
    }

    return 1;
}

void Units::PlayFidgetSound(Unit unit, uint32_t fidgetNumber) {
    const CreatureSoundDataRec* soundData = Units::GetSoundData(unit);

    if (!soundData || fidgetNumber >= 5) {
        return;
    }

    int32_t soundKitId = soundData->m_soundFidget[fidgetNumber];

    if (!soundKitId) {
        return;
    }

    C3Vector position = unit->GetPosition();
    position.z += 2.0f;
    SI2::PlaySoundKit(soundKitId, &position, nullptr, nullptr, 0, nullptr, 1, 0);
}

void Units::PlayDeathThud(Unit unit) {
    C3Vector position = unit->GetPosition();
    int32_t liquidType;
    float liquidLevel;
    int32_t liquidFlags;
    int32_t inLiquid = World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &liquidLevel, &liquidFlags);

    if (inLiquid && liquidLevel - position.z > 2.0f) {
        return;
    }

    uint32_t size = Units::GetUnitSize(unit);

    if (size >= 5) {
        return;
    }

    TerrainTypeRec* terrainType = g_terrainTypeDB.GetRecord(unit.State().m_steps.m_terrainTypeId);

    if (!terrainType || terrainType->m_SoundID >= static_cast<int32_t>(s_deathThudSounds[size].m_count)) {
        return;
    }

    DEATTHUDSOUNDINFO* info = &s_deathThudSounds[size].m_data[terrainType->m_SoundID];
    int32_t soundKitId = inLiquid ? info->waterSound : info->landSound;

    if (!soundKitId) {
        int32_t defaults[5] = { 907, 912, 917, 922, 927 };
        soundKitId = defaults[size];
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "INVALID DEATH THUD SOUND: DEFAULTING TO ID %d", soundKitId);
    }

    SI2::PlaySoundKit(soundKitId, &position, nullptr, nullptr, 0, nullptr, 1, 0);
}

void Units::HandlePlayStandSound(Unit unit, uint32_t eventId, int32_t unused3) {
    switch (eventId) {
        case M2_EVENT_ID::PlayFidgetSound1_FD1:
            Units::PlayFidgetSound(unit, 0);
            break;
        case M2_EVENT_ID::PlayFidgetSound2_FD2:
            Units::PlayFidgetSound(unit, 1);
            break;
        case M2_EVENT_ID::PlayFidgetSound3_FD3:
            Units::PlayFidgetSound(unit, 2);
            break;
        case M2_EVENT_ID::PlayFidgetSound4_FD4:
            Units::PlayFidgetSound(unit, 3);
            break;
        case M2_EVENT_ID::PlayFidgetSound5_FD5:
            Units::PlayFidgetSound(unit, 4);
            break;
        case M2_EVENT_ID::FidgetSound6_FD6:
        case M2_EVENT_ID::FidgetSound7_FD7:
        case M2_EVENT_ID::FidgetSound8_FD8:
        case M2_EVENT_ID::FidgetSound9_FD9:
            Units::GetSoundData(unit);
            break;
        case M2_EVENT_ID::PlayStandSound_FDX:
            Units::PlayStandSound(unit);
            break;
    }
}

void Units::HandleFootfallAnimEvent(Unit unit, const C3Vector& position) {
    if ((unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP) || (unit.State().m_movement->m_flags & MOVEMENTFLAG_HOVER)) {
        return;
    }

    if (Units::IsInVehicle(unit)) {
        return;
    }

    if ((unit->m_obj->m_type & TYPE_PLAYER) && (Player::From(unit).PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) {
        return;
    }

    Units::PlayFoleySound(unit);

    const CreatureSoundDataRec* soundData = Units::GetSoundData(unit);

    if (soundData && soundData->m_soundFootstepID && s_cvFootstepSounds && s_cvFootstepSounds->m_intValue) {
        SI2::PlayFootstepSound(soundData->m_soundFootstepID, &position, unit.State().m_steps.m_terrainTypeId, Units::IsSplashing(unit, position), Units::GetUnitSize(unit) >= 3, unit);
    }
}

void UnitBase::PlayUnitSound(CGObject_C& object, UNITSOUNDTYPE soundType, BOOL force) {
    Unit unit = Unit::Of(object);

#if defined(WOWDECOMP_ASSERTIONS)
    if (!force) {
        STORM_ASSERT(soundType < NUM_UNITSOUNDTYPES);
    }
#endif

    if (!force && CRandom::dice_(101, g_rndSeed) > s_unitSoundChance[soundType]) {
        return;
    }

    if (soundType == UNITSOUNDTYPE_STAND) {
        if (static_cast<int32_t>(FrameTime::s_curTimeMs - s_lastStandSoundTime - 10000) < 0) {
            return;
        }

        s_lastStandSoundTime = FrameTime::s_curTimeMs;
    }

    int32_t soundKitId = GetSoundID(Units::GetSoundData(unit), soundType);

    if (!soundKitId) {
        return;
    }

    C3Vector position = unit->GetPosition();

    if (Units::s_activeMover == unit->m_obj->m_guid || Units::IsActivePlayer(unit)) {
        static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");

        int32_t listenerAtCharacter = s_listenerAtCharacter->m_intValue;
        SE2SoundKitProperties properties;
        properties.ResetToDefaults();
        properties.m_group = Units::GetUnitSoundKitIndex(unit, soundType);

        if (listenerAtCharacter) {
            properties.m_volumeScale = 0.65f;
        }

        properties.m_priority = SI2_PRIORITY_OBJECT;
        SI2::PlaySoundKit(soundKitId, listenerAtCharacter ? nullptr : &position, nullptr, &properties, 0, nullptr, 1, 0);
    } else {
        SE2SoundKitProperties properties;
        properties.ResetToDefaults();

        if (soundType == UNITSOUNDTYPE_WINGFLAP) {
            properties.m_maxAudibleBehavior = SE2_MAX_AUDIBLE_MUTE;
        }

        properties.m_group = Units::GetUnitSoundKitIndex(unit, soundType);
        SI2::PlaySoundKit(soundKitId, &position, nullptr, &properties, 0, nullptr, 1, 0);
    }
}

UnitSound& Units::MakeSound(Unit unit) {
    if (!unit.State().m_sound) {
        unit.State().m_sound = new UnitSound();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_SOUND, unit.State().m_sound);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return *unit.State().m_sound;
}

void Units::ReleaseSoundIfSilent(Unit unit) {
    if (!unit.State().m_sound || !unit.State().m_sound->IsSilent()) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_SOUND);
    } else {
        delete unit.State().m_sound;
    }

    unit.State().m_sound = nullptr;
}

void Units::KillCreatureLoopSound(Unit unit) {
    if (unit.State().m_sound) {
        SI2::StopSound(&unit.State().m_sound->m_loop, 0, 0.5f, 1);
        Units::ReleaseSoundIfSilent(unit);
    }
}

bool Units::GetWeaponSwingType(Unit unit, bool offhand, WEAPONSWING_SOUNDTYPES* swingType) {
    if (!Units::GetVirtualItemDisplayID(unit, static_cast<VIRTUAL_MONSTER_SLOT>(offhand == false))) {
        *swingType = WEAPONSWING_LIGHT;
        return true;
    }

    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(offhand == false), false);

    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        return false;
    }

    const ItemSubClassRec* subClass = SDBItemSubclassGetSubClassRec(ITEM_CLASS::ITEM_CLASS_WEAPON, item->m_subclassID);

    if (subClass) {
        *swingType = subClass->m_WeaponSwingSize;
    }

    return subClass != nullptr;
}

void Units::PlayStandSound(Unit unit) {
    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        Units::PlayUnitSound(unit, UNITSOUNDTYPE_STAND, 0);
    }
}

void Units::PlaySplashSound(Unit unit, const C3Vector* position) {
    static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");

    int32_t activeMover;
    int32_t listenerAtCharacter;

    if (Units::s_activeMover != unit->m_obj->m_guid) {
        activeMover = 0;
        listenerAtCharacter = 0;
    } else {
        activeMover = 1;
        listenerAtCharacter = s_listenerAtCharacter->m_intValue ? 1 : 0;
    }

    SE2SoundKitProperties properties;
    properties.ResetToDefaults();

    if (activeMover) {
        properties.m_priority = SI2_PRIORITY_OBJECT;

        if (listenerAtCharacter) {
            properties.m_volumeScale = 0.65f;
        }
    }

    properties.m_group = SI2_SOUND_GROUP_SPLASH;
    SI2::PlaySoundKit(unit.State().m_water.m_splashSoundKitId, listenerAtCharacter ? nullptr : position, nullptr, &properties, 0, nullptr, 1, 0);
}

int32_t Units::GetNewNPCSoundCount(Unit unit, int32_t count, int32_t* soundKitId, int32_t* soundIndex) {
    if (!unit.State().m_appearance->m_displayInfo) {
        return -1;
    }

    const CreatureDisplayRow* stockDisplay = CreatureLooks::Stock(unit.State().m_appearance->m_displayInfo);
    NPCSoundsRec* sounds = g_npcSoundsDB.GetRecord(stockDisplay ? stockDisplay->npcSoundId : 0);

    if (!sounds || !sounds->m_SoundID[NPCSOUND_HELLO]) {
        return -1;
    }

    if (count < 5) {
        *soundKitId = sounds->m_SoundID[NPCSOUND_HELLO];
        *soundIndex = -1;
        return count + 1;
    }

    if (count - 5 < SI2::GetNumSoundsInSoundKit(sounds->m_SoundID[NPCSOUND_PISSED])) {
        *soundIndex = count - 5;
        *soundKitId = sounds->m_SoundID[NPCSOUND_PISSED];
        return count + 1;
    }

    *soundKitId = sounds->m_SoundID[NPCSOUND_HELLO];
    *soundIndex = -1;
    return 0;
}

void Units::PlayAISound(Unit unit, int32_t soundKitId) {
    UnitSound& sound = Units::MakeSound(unit);
    SI2::StopSound(&sound.m_npc, 1, -1.0f, 1);

    static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");

    if (Units::s_activeMover == unit->m_obj->m_guid && s_listenerAtCharacter->m_intValue) {
        SE2SoundKitProperties properties;
        properties.ResetToDefaults();
        properties.m_volumeScale = 0.65f;
        properties.m_priority = SI2_PRIORITY_OBJECT;
        SI2::PlaySoundKit(soundKitId, nullptr, &sound.m_ai, &properties, 0, nullptr, 1, 0);
    } else {
        C3Vector position = unit->GetPosition();
        SI2::PlaySoundKit(soundKitId, &position, &sound.m_ai, nullptr, 0, nullptr, 1, 0);
        SI2::AttachToObject(&sound.m_ai, unit->m_obj->m_guid);
    }

    Units::ReleaseSoundIfSilent(unit);
}

void Units::PlayEmoteStateSound(Unit unit, const C3Vector* position) {
    const EmoteRow* emote = Emotes::Find(unit.Fields().unitNpcEmotestate);

    if (emote && Emotes::ProcedureOf(*emote) == EMOTESPECPROC_EMOTESTATEHANDLER) {
        int32_t sound = Emotes::SoundOf(*emote);

        // A newer row without a sound is silent; the older sound only stands for one that is not in the files.
        if (sound && sound != Emotes::StockSoundOf(*emote) && !SI2::SoundKitExists(sound)) {
            sound = Emotes::StockSoundOf(*emote);
        }

        SI2::PlaySoundKit(sound, position, nullptr, nullptr, 0, nullptr, 1, 0);
    }
}

C3Vector Units::GetAttachmentPosition(Unit unit, uint32_t attachId, const C3Vector* offset) {
    CM2Model* model = unit->m_worldModel;

    if (model && model->IsLoaded(0, 0) && model->HasAttachment(attachId)) {
        if (!offset || (offset->x == 0.0f && offset->y == 0.0f && offset->z == 0.0f)) {
            return model->GetAttachmentPosition(attachId);
        }

        return *offset * model->GetAttachmentWorldTransform(attachId);
    }

    C3Vector position(0.0f, 0.0f, 0.0f);

    if (offset) {
        position = *offset;
    }

    if (attachId <= (MODEL_ATTACHMENT_ID::NUM_ATTACH_SLOTS - 1)) {
        position.z = s_attachmentHeights[attachId] + position.z;
    }

    if (!offset || (offset->x == 0.0f && offset->y == 0.0f && offset->z == 0.0f)) {
        C3Vector base = unit.State().m_vehiclePassenger ? unit->GetModelPosition() : unit->GetPosition();
        position.x = base.x + position.x;
        position.y = base.y + position.y;
        position.z = base.z + position.z;
    } else {
        position *= unit.State().m_vehiclePassenger ? unit->GetModelMatrix() : unit->GetMatrix();
    }

    return position;
}

void Units::PlayTextEmoteSound(Unit unit, uint32_t emote, uint32_t emoteNum) {
    CVar* cvar = CVar::Lookup("Sound_EnableEmoteSounds");

    if (!cvar || !cvar->m_intValue) {
        return;
    }

    if (!Units::IsActivePlayer(unit)) {
        WOWGUID guid = unit->m_obj->m_guid;

        if (!CGGameUI::IsInParty(guid)) {
            return;
        }
    }

    int32_t soundKitId = SI2::GetTextEmoteSoundID(emote, Units::GetDisplayRace(unit), Units::GetVoiceSex(unit));

    if (Units::IsShapeShifted(unit)) {
        SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(unit));

        if (form && (form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_SUPPRESS_TEXT_EMOTE_SOUND)) {
            return;
        }
    }

    Units::PlayEmoteSound(unit, soundKitId, false, emoteNum);
}

int32_t CreatureSoundDataGetFidgetSound(const CreatureSoundDataRec* rec, uint32_t index) {
    if (rec && index < 5) {
        return rec->m_soundFidget[index];
    }

    return 0;
}

float CreatureSoundDataGetFidgetDelayMin(const CreatureSoundDataRec* rec) {
    if (rec) {
        return rec->m_fidgetDelaySeconds.l;
    }

    return 0.0f;
}

float CreatureSoundDataGetFidgetDelayMax(const CreatureSoundDataRec* rec) {
    if (rec) {
        return rec->m_fidgetDelaySeconds.h;
    }

    return 0.0f;
}

uint32_t UnitBase::GetImpactType(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (unit.State().m_appearance->m_soundData && unit.State().m_appearance->m_soundData->m_creatureImpactType < 4) {
        return Units::s_impactTypes[unit.State().m_appearance->m_soundData->m_creatureImpactType];
    }

    return 0;
}

void UnitBase::PlayFoleySound(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    STORM_ASSERT(unit.State().m_appearance->m_modelData);

    static CVar* s_enableArmorFoley = CVar::Lookup("Sound_EnableArmorFoleySoundForOthers");

    if (s_enableArmorFoley && s_enableArmorFoley->m_intValue) {
        C3Vector position = unit->GetPosition();
        const CreatureModelRow* stockModel = CreatureLooks::Stock(unit.State().m_appearance->m_displayInfo, unit.State().m_appearance->m_modelData);
        SI2::PlayFoleySound(stockModel ? stockModel->foleyMaterialId : 0, &position, 0);
    }
}

void Units::CheckLoopSound(Unit unit) {
    const CreatureSoundDataRec* soundData = Units::GetSoundData(unit);

    if (unit.Fields().unitFieldHealth > 0 && !(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) && soundData && soundData->m_loopSoundID && !(unit.State().m_sound && SI2::IsPlaying(&unit.State().m_sound->m_loop))) {
        C3Vector position = unit->GetPosition();

        if (SI2::IsTooCloseToExistingSoundKit(soundData->m_loopSoundID, &position)) {
            return;
        }

        SE2SoundKitProperties properties;
        properties.ResetToDefaults();
        properties.m_loopMode = SE2_LOOP_MODE_LOOPING;
        properties.m_maxAudibleBehavior = SE2_MAX_AUDIBLE_MUTE;
        properties.m_streaming = true;
        UnitSound& sound = Units::MakeSound(unit);
        SI2::PlaySoundKit(soundData->m_loopSoundID, &position, &sound.m_loop, &properties, 0, nullptr, 1, 0);
        SI2::AttachToObject(&sound.m_loop, unit->m_obj->m_guid);
        Units::ReleaseSoundIfSilent(unit);
        return;
    }

    Units::KillCreatureLoopSound(unit);
}

SI2_SOUND_GROUP Units::GetUnitSoundKitIndex(Unit unit, UNITSOUNDTYPE soundType) {
    switch (soundType) {
        case UNITSOUNDTYPE_EXERTION:
        case UNITSOUNDTYPE_EXERTIONCRITICAL:
            return (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_MORE_AUDIBLE)) ? SI2_SOUND_GROUP_MORE_AUDIBLE_EXERTION : SI2_SOUND_GROUP_EXERTION;

        case UNITSOUNDTYPE_INJURY:
        case UNITSOUNDTYPE_INJURYCRITICAL:
        case UNITSOUNDTYPE_INJURYCRUSHINGBLOW:
            return (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_MORE_AUDIBLE)) ? SI2_SOUND_GROUP_MORE_AUDIBLE_INJURY : SI2_SOUND_GROUP_INJURY;

        default:
            return SI2_SOUND_GROUP_SFX;
    }
}

void Units::PlayEmoteSound(Unit unit, int32_t soundKitId, bool checkCVars, int32_t fileIndex) {
    if ((unit->m_obj->m_type & TYPE_PLAYER) && unit.Fields().unitFieldHealth <= 0) {
        return;
    }

    if (checkCVars) {
        static CVar* s_enableEmoteSounds = CVar::Lookup("Sound_EnableEmoteSounds");

        if (!s_enableEmoteSounds || !s_enableEmoteSounds->m_intValue) {
            return;
        }

        static CVar* s_enablePetSounds = CVar::Lookup("Sound_EnablePetSounds");

        if (s_enablePetSounds && !s_enablePetSounds->m_intValue && unit.Fields().unitFieldPetnumber) {
            return;
        }
    }

    static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");
    int32_t listenerAtCharacter = s_listenerAtCharacter->m_intValue;
    int32_t local;
    int32_t atCharacter;

    if (Units::s_activeMover != unit->m_obj->m_guid && !Units::IsActivePlayer(unit)) {
        local = 0;
        atCharacter = 0;
    } else {
        local = 1;
        atCharacter = listenerAtCharacter ? 1 : 0;
    }

    if ((unit->m_obj->m_type & TYPE_PLAYER) && Player::From(unit).State().m_dancing.m_dance) {
        return;
    }

    C3Vector position;
    CM2Model* model = unit->m_worldModel;

    if (model && model->IsLoaded(0, 0) && model->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_BREATH)) {
        position = model->GetAttachmentPosition(MODEL_ATTACHMENT_ID::ATTACH_BREATH);
    } else {
        C3Vector offset(0.0f, 0.0f, s_emoteSoundHeight);
        C3Vector base = unit.State().m_vehiclePassenger ? unit->GetModelPosition() : unit->GetPosition();
        position = base + offset;
    }

    SE2SoundKitProperties properties;
    properties.ResetToDefaults();
    properties.m_fileIndex = fileIndex;
    properties.m_suppressorMode = SE2_SUPPRESSOR_MODE_HONOR;

    if (local) {
        properties.m_priority = SI2_PRIORITY_OBJECT;

        if (atCharacter) {
            properties.m_volumeScale = 0.65f;
        }
    }

    if (soundKitId != SOUND_ENTRY_ID_CLAP && unit.Fields().classId == CLASS_DEATH_KNIGHT) {
        properties.m_useDspChain = 1;
        SI2::DK_GetPlayerFilterName(unit, properties.m_dspChainName, sizeof(properties.m_dspChainName));
    }

    UnitSound& sound = Units::MakeSound(unit);
    SI2::PlaySoundKit(soundKitId, atCharacter ? nullptr : &position, &sound.m_reaction, &properties, 0, nullptr, 1, 0);

    if (!atCharacter) {
        SI2::AttachToObject(&sound.m_reaction, unit->m_obj->m_guid);
    }

    Units::ReleaseSoundIfSilent(unit);
}

void Units::PlayDismountSound(Unit unit) {
    static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");

    int32_t activeMover;
    int32_t listenerAtCharacter;

    if (Units::s_activeMover != unit->m_obj->m_guid) {
        activeMover = 0;
        listenerAtCharacter = 0;
    } else {
        activeMover = 1;
        listenerAtCharacter = s_listenerAtCharacter->m_intValue ? 1 : 0;
    }

    C3Vector position = unit->GetPosition();

    SE2SoundKitProperties properties;
    properties.ResetToDefaults();

    if (activeMover) {
        properties.m_priority = SI2_PRIORITY_OBJECT;

        if (listenerAtCharacter) {
            properties.m_volumeScale = 0.65f;
        }
    }

    SI2::PlaySoundKit(Units::s_dismountSoundKitId, listenerAtCharacter ? nullptr : &position, nullptr, &properties, 0, nullptr, 1, 0);
}

void Units::OnAiReaction(Unit unit, int32_t reaction) {
    if (reaction == AI_REACTION_SOUND_DEATH && unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_DEATH_SCREAM)) {
        return;
    }

    if (!unit.State().m_appearance->m_soundData || (unit.State().m_sound && SI2::IsPlaying(&unit.State().m_sound->m_ai))) {
        return;
    }

    if (unit.State().m_sound && SI2::IsPlaying(&unit.State().m_sound->m_npc) && reaction <= static_cast<int32_t>(unit.State().m_sound->m_reactionPriority)) {
        return;
    }

    // The priority is read only while the sound plays, so it has no use without the box.
    if (unit.State().m_sound) {
        unit.State().m_sound->m_reactionPriority = reaction;
    }

    static CVar* s_enablePetSounds = CVar::Lookup("Sound_EnablePetSounds");
    int32_t soundKitId;

    switch (reaction) {
    case AI_REACTION_SOUND_AGGRO:
        if (s_enablePetSounds && !s_enablePetSounds->m_intValue && unit.Fields().unitFieldPetnumber) {
            return;
        }

        soundKitId = unit.State().m_appearance->m_soundData->m_soundAggroID;
        break;

    case AI_REACTION_SOUND_PET_ORDER:
        if (s_enablePetSounds && !s_enablePetSounds->m_intValue && unit.Fields().unitFieldPetnumber) {
            return;
        }

        soundKitId = unit.State().m_appearance->m_soundData->m_soundPetOrderID;
        break;

    case AI_REACTION_SOUND_PET_ATTACK:
        if (s_enablePetSounds && !s_enablePetSounds->m_intValue && unit.Fields().unitFieldPetnumber) {
            return;
        }

        soundKitId = unit.State().m_appearance->m_soundData->m_soundPetAttackID;
        break;

    case AI_REACTION_SOUND_DEATH:
        soundKitId = unit.State().m_appearance->m_soundData->m_soundDeathID;
        break;

    default:
        return;
    }

    C3Vector position = Units::GetAttachmentPosition(unit, MODEL_ATTACHMENT_ID::ATTACH_BREATH, nullptr);
    static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");
    int32_t activeMover;
    int32_t listenerAtCharacter;

    if (Units::s_activeMover == unit->m_obj->m_guid) {
        activeMover = 1;
        listenerAtCharacter = s_listenerAtCharacter->m_intValue ? 1 : 0;
    } else {
        activeMover = 0;
        listenerAtCharacter = 0;
    }

    SE2SoundKitProperties properties;
    properties.ResetToDefaults();

    if (activeMover) {
        properties.m_priority = SI2_PRIORITY_OBJECT;
        Unit player = ClntObjMgrGetActivePlayerObj();

        if (player && player.Fields().classId == CLASS_DEATH_KNIGHT) {
            properties.m_useDspChain = 1;
            SI2::DK_GetPlayerFilterName(player, properties.m_dspChainName, sizeof(properties.m_dspChainName));
        }

        if (listenerAtCharacter) {
            properties.m_volumeScale = 0.65f;
        }
    }

    UnitSound& sound = Units::MakeSound(unit);
    sound.m_reactionPriority = reaction;
    SI2::PlaySoundKit(soundKitId, listenerAtCharacter ? nullptr : &position, &sound.m_npc, &properties, 0, nullptr, 1, 0);
    Units::ReleaseSoundIfSilent(unit);
}
