#include "game/entities/units/UnitNames.h"
#include <cstdint>
#include <cstring>
#include <windows.h>
#include "engine/models/M2Model.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/GameObjectStats_C.h"
#include "game/data/db/DBClient.h"
#include "game/data/names/NameCache.h"
#include "game/data/names/PetNameCache.h"
#include "game/data/records/ChrClassesRec.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/SpellRec.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/Units.h"
#include "game/spells/SpellEnums.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/tooltips/Tooltip.h"
#include "game/ui/unit-frames/TotemInfo.h"
#include "game/ui/world-overlay/NamePlateFrame.h"
#include "game/ui/world-overlay/PlayerName.h"

static char s_objectNameBuffers[2][305];

static uint32_t s_objectNameIndex;

const char* Units::s_genderSuffix[2] = { "M", "F" };

const char* Units::GetVisibleUnitName(Unit unit, const char** realm, int32_t followOverride) {
    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE)) {
        return Units::GetUnitName(unit, realm, followOverride);
    }

    if ((unit->m_obj->m_type & TYPE_PLAYER) || (unit->m_obj->m_guid.IsVehicle() && Units::GetControllingPlayer(unit))) {
        return Units::GetUnitName(unit, realm, followOverride);
    }

    return nullptr;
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

const char* Units::GetPortraitTextureName(Unit unit) {
    if (unit.State().m_appearance->m_displayInfo) {
        return unit.State().m_appearance->m_displayInfo->portraitTextureName;
    }

    return nullptr;
}

bool Units::ShowFactionTooltip(Unit unit) {
    return !unit.State().m_stats || !(unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_FACTION_TOOLTIP);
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

void UnitBase::GetAFKText(const CGObject_C& object, char* buffer, uint32_t size) {
}

void UnitBase::GetDNDText(const CGObject_C& object, char* buffer, uint32_t size) {
}

void UnitBase::GetGMText(const CGObject_C& object, char* buffer, uint32_t size) {
}

void UnitBase::GetDevText(const CGObject_C& object, char* buffer, uint32_t size) {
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

    if (!(unit->m_obj->m_type & TYPE_PLAYER) || !showTitle || static_cast<int32_t>(static_cast<CGPlayer_C*>(unit.Object())->PlayerData().playerChosenTitle) <= 0) {
        SStrCopy(buffer, Units::GetUnitName(unit, nullptr, 1), size);
        return buffer;
    }

    CharTitlesRec* title = g_charTitlesDB.GetRecord(Units::GetRecordForTitle(static_cast<CGPlayer_C*>(unit.Object())->PlayerData().playerChosenTitle));

    if (!title) {
        return buffer;
    }

    uint32_t sex = Units::IsActivePlayer(unit) ? static_cast<CGPlayer_C*>(unit.Object())->PlayerData().sex : unit.Fields().sex;
    char format[400];

    if (sex == UNITSEX_FEMALE) {
        strcpy(format, strcmp(title->m_name1, "") ? title->m_name1 : title->m_name);
    } else {
        strcpy(format, strcmp(title->m_name, "") ? title->m_name : title->m_name1);
    }

    SStrPrintf(buffer, size, format, Units::GetUnitName(unit, nullptr, 1));

    uint8_t medal = static_cast<CGPlayer_C*>(unit.Object())->PlayerData().pvpMedal;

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

uint32_t Units::GetPortraitDisplayId(Unit unit) {
    uint32_t displayId = unit.State().m_appearance->m_displayId;

    if (!displayId || unit.Fields().unitFieldNativedisplayid != unit.Fields().unitFieldDisplayid) {
        return unit.Fields().unitFieldDisplayid;
    }

    return displayId;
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

void Units::UpdateUnitNameColor(Unit unit) {
    PlayerNameTriggerColorUpdate(unit->m_nameDesc);

    if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
        namePlate->UpdateColorDisplay(unit);
    }
}

void Units::ShowPlayerPVPHonorGained(Unit unit, WOWGUID victim, int32_t rank, int32_t honor) {
    CGChat::LogHonorGain(unit, victim, rank, honor);
}
