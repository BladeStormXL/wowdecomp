#include "game/ui/macros/UIMacroOptions.h"
#include "game/entities/objects/Types.h"
#include <cstring>
#include "engine/ui/widgets/CSimpleButton.h"
#include "engine/ui/frames/CSimpleTop.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/CreatureFamilyRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include <cstdint>
#include "engine/models/M2Model.h"
#include "engine/storm/stpl.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/tooltips/Tooltip.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/macros/MacroConditions.h"
#include "game/ui/macros/MacroSubstring.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/action-bars/PetInfo.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/abilities/TalentInfo.h"
#include "game/ui/input/UIBindings.h"
#include "game/ui/macros/UIMacros.h"
#include "game/ui/macros/MacroConditions.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/abilities/SpellBookFrame.h"

void InitializeMacroOptions() {
}

int32_t EvaluateExists(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    CGObject_C* object = ClntObjMgrObjectPtr(*unit, TYPE_OBJECT, __FILE__, __LINE__);
    int32_t exists = (object && object->CanBeTargetted()) || CGGameUI::IsRaidMemberOrPet(*unit);

    if (args->m_count) {
        return exists == args->m_data->ToNumber();
    }

    return exists;
}

int32_t EvaluateParty(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    int32_t party = CGPartyInfo::IsPlayerOrPetInParty(*unit);

    if (args->m_count) {
        return party == args->m_data->ToNumber();
    }

    return party;
}

int32_t EvaluateRaid(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    int32_t raid = CGPartyInfo::IsPlayerOrPetInParty(*unit) || CGRaidInfo::IsPlayerOrPetInRaid(*unit);

    if (args->m_count) {
        return raid == args->m_data->ToNumber();
    }

    return raid;
}

int32_t EvaluateFlyable(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Unit subject = Unit::Find(*unit);
    bool flyable = subject ? Units::IsInFlyableZone(subject, 1) : IsInFlyableArea() != 0;

    if (args->m_count) {
        return flyable == args->m_data->ToNumber();
    }

    return flyable;
}

int32_t EvaluateGroup(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    if (!args->m_count) {
        return CGPartyInfo::GetNumPartyMembers() || CGRaidInfo::m_numMembers;
    }

    for (uint32_t i = args->m_count; i; i--) {
        MacroSubstring& arg = args->m_data[i - 1];

        if (arg == "party") {
            return CGPartyInfo::GetNumPartyMembers() != 0;
        }

        if (arg == "raid") {
            return CGRaidInfo::m_numMembers != 0;
        }
    }

    return 0;
}

int32_t EvaluateButton(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    const char* button = CSimpleTop::s_instance->m_mouseButtonName;
    const char* macroButton = CGUIMacros::m_macroRunning;

    if (!button && !macroButton) {
        button = "LeftButton";
    }

    if (!args->m_count) {
        return 0;
    }

    for (uint32_t i = args->m_count; i; i--) {
        const MacroSubstring& arg = args->m_data[i - 1];
        char name[1024];

        if (*arg.m_start >= '0' && *arg.m_start <= '9') {
            uint32_t index = 0;

            for (const char* c = arg.m_start; c < arg.m_end && *c >= '0' && *c <= '9'; c++) {
                index = *c + 10 * index - '0';
            }

            SStrCopy(name, GetMouseButtonName(IndexToMouseButton(index)), sizeof(name));
        } else {
            uint32_t length = arg.m_end - arg.m_start;

            if (length > 1023) {
                length = 1023;
            }

            memcpy(name, arg.m_start, length);
            name[length] = '\0';
        }

        if ((button && !SStrCmpUTF8I(name, button, STORM_MAX_STR)) || (macroButton && !SStrCmpUTF8I(name, macroButton, STORM_MAX_STR))) {
            return 1;
        }
    }

    return 0;
}

int32_t EvaluateActionBar(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    if (!args->m_count) {
        return 0;
    }

    for (uint32_t i = args->m_count; i; i--) {
        const MacroSubstring& arg = args->m_data[i - 1];
        uint32_t page = 0;

        for (const char* c = arg.m_start; c < arg.m_end && *c >= '0' && *c <= '9'; c++) {
            page = *c + 10 * page - '0';
        }

        if (page == CGActionBar::m_currentPage + 1) {
            return 1;
        }
    }

    return 0;
}

int32_t EvaluateBonusBar(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    if (!args->m_count) {
        return 0;
    }

    for (uint32_t i = args->m_count; i; i--) {
        const MacroSubstring& arg = args->m_data[i - 1];
        int32_t offset = 0;

        for (const char* c = arg.m_start; c < arg.m_end && *c >= '0' && *c <= '9'; c++) {
            offset = *c + 10 * offset - '0';
        }

        if (offset == CGActionBar::GetBonusBarOffset()) {
            return 1;
        }
    }

    return 0;
}

int32_t EvaluateSpec(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    uint32_t group = CGTalentInfo::GetActiveTalentGroup(0) + 1;

    if (!args->m_count) {
        return 0;
    }

    for (uint32_t i = args->m_count; i; i--) {
        const MacroSubstring& arg = args->m_data[i - 1];
        uint32_t spec = 0;

        for (const char* c = arg.m_start; c < arg.m_end && *c >= '0' && *c <= '9'; c++) {
            spec = *c + 10 * spec - '0';
        }

        if (spec == group) {
            return 1;
        }
    }

    return 0;
}

static VehicleSeatRec* GetVehicleSeatRec(const WOWGUID* guid) {
    Unit unit = Unit::Find(*guid);

    if (unit) {
        if (!Units::HasVehicleTransport(unit)) {
            return nullptr;
        }

        WOWGUID transportGuid;
        transportGuid.m_guid = unit->GetTransportGUID();

        if (!transportGuid) {
            return nullptr;
        }

        Unit transport = Unit::Find(transportGuid);

        if (!transport || !transport.State().m_vehicle) {
            return nullptr;
        }

        return transport.State().m_vehicle->GetVehicleSeatRec(unit.State().m_movement->m_transportSeat);
    }

    CGPartyMemberState* state = CGPartyMemberStateRepository::GetState(*guid);

    if (state && state->m_vehicleSeatId > 0) {
        return g_vehicleSeatDB.GetRecord(state->m_vehicleSeatId);
    }

    return nullptr;
}

int32_t EvaluateVehicleUI(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    WOWGUID guid = ClntObjMgrGetActivePlayer();
    VehicleSeatRec* seat = GetVehicleSeatRec(&guid);

    if (seat) {
        return seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_UI;
    }

    return 0;
}

int32_t EvaluateUnitHasVehicleUI(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    VehicleSeatRec* seat = GetVehicleSeatRec(unit);

    if (seat) {
        return seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_UI;
    }

    return 0;
}

int32_t EvaluateCursor(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    if (!CSimpleTop::s_instance->m_allowProtectedActions) {
        return 0;
    }

    const char* type;

    switch (CGGameUI::m_cursorItemType) {
        case UICURSOR_ITEM:
        case UICURSOR_ACTIONBAR:
        case UICURSOR_AMMO:
        case UICURSOR_GUILDBANK_ITEM:
            type = "item";
            break;

        case UICURSOR_MONEY:
            type = "money";
            break;

        case UICURSOR_SPELL:
            type = "spell";
            break;

        case UICURSOR_MERCHANT:
            type = "merchant";
            break;

        case UICURSOR_MACRO:
            type = "macro";
            break;

        case UICURSOR_GUILDBANK_MONEY:
            type = "guildbankmoney";
            break;

        case UICURSOR_EQUIPMENT_SET:
            type = "equipmentset";
            break;

        default:
            return 0;
    }

    if (!args->m_count) {
        return 1;
    }

    for (uint32_t i = args->m_count; i; i--) {
        const MacroSubstring& arg = args->m_data[i - 1];
        char text[1024];
        uint32_t length = arg.m_end - arg.m_start;

        if (length > 1023) {
            length = 1023;
        }

        memcpy(text, arg.m_start, length);
        text[length] = '\0';

        if (!SStrCmpI(text, type, STORM_MAX_STR)) {
            return 1;
        }
    }

    return 0;
}

int32_t EvaluateCombat(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();
    int32_t combat;

    if (player && (player.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT)) {
        combat = 1;
    } else {
        Unit pet = Unit::Find(CGPetInfo::GetPet(0));
        combat = pet && (pet.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT);
    }

    if (args->m_count) {
        return combat == args->m_data->ToNumber();
    }

    return combat;
}

int32_t EvaluateHelp(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();
    Unit target = Unit::Find(*unit);
    int32_t help = player && target && Units::CanAssist(player, target, false);

    if (args->m_count) {
        return help == args->m_data->ToNumber();
    }

    return help;
}

int32_t EvaluateHarm(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();
    Unit target = Unit::Find(*unit);
    int32_t harm = player && target && Units::CanAttack(player, target);

    if (args->m_count) {
        return harm == args->m_data->ToNumber();
    }

    return harm;
}

int32_t EvaluateDead(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Unit object = Unit::Find(*unit);
    int32_t dead;

    if (object) {
        if (object.Fields().unitFieldHealth <= 0) {
            dead = 1;
        } else if ((object.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) && !CGGameUI::IsRaidMemberOrPet(object->m_obj->m_guid)) {
            dead = 1;
        } else if ((object->m_obj->m_type & TYPE_PLAYER) && (Player::From(object).PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) {
            dead = 1;
        } else {
            dead = 0;
        }
    } else {
        CGPartyMemberState* state = CGPartyMemberStateRepository::GetState(*unit);
        dead = state ? (state->m_flags & CGPartyMemberState::MEMBER_FLAG_DEAD_OR_GHOST) : 0;
    }

    if (args->m_count) {
        return dead == args->m_data->ToNumber();
    }

    return dead;
}

int32_t EvaluateIndoors(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();
    int32_t indoors = player && !Units::IsOutdoors(player);

    if (args->m_count) {
        return indoors == args->m_data->ToNumber();
    }

    return indoors;
}

int32_t EvaluateOutdoors(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();
    int32_t outdoors = player && Units::IsOutdoors(player);

    if (args->m_count) {
        return outdoors == args->m_data->ToNumber();
    }

    return outdoors;
}

int32_t EvaluateSwimming(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();
    int32_t swimming = player && (player.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING);

    if (args->m_count) {
        return swimming == args->m_data->ToNumber();
    }

    return swimming;
}

int32_t EvaluateFlying(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();
    int32_t flying = player && (player.State().m_movement->m_flags & MOVEMENTFLAG_FLYING);

    if (args->m_count) {
        return flying == args->m_data->ToNumber();
    }

    return flying;
}

int32_t EvaluateMounted(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();
    int32_t mounted = player && Units::IsMounted(player);

    if (args->m_count) {
        return mounted == args->m_data->ToNumber();
    }

    return mounted;
}

int32_t EvaluateStealth(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();
    int32_t stealth = player && (player.Fields().visFlags & UNIT_VIS_FLAG_CREEP);

    if (args->m_count) {
        return stealth == args->m_data->ToNumber();
    }

    return stealth;
}

int32_t EvaluatePet(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return 0;
    }

    const WOWGUID* petGuid = player.Fields().unitFieldCharm.m_guid ? &player.Fields().unitFieldCharm : &player.Fields().unitFieldSummon;
    Unit pet = Unit::Find(*petGuid);

    if (!pet) {
        return 0;
    }

    if (!args->m_count) {
        return 1;
    }

    char name[1024] = "";
    char family[1024] = "";
    SStrCopy(name, Units::GetUnitName(pet, nullptr, 1), sizeof(name));
    uint32_t familyId = Units::GetCreatureFamily(pet);

    if (familyId) {
        CreatureFamilyRec* rec = g_creatureFamilyDB.GetRecord(familyId);

        if (rec) {
            SStrCopy(family, rec->m_name, sizeof(family));
        }
    }

    for (uint32_t i = args->m_count; i; i--) {
        const MacroSubstring& arg = args->m_data[i - 1];
        char text[1024];
        uint32_t length = arg.m_end - arg.m_start;

        if (length > 1023) {
            length = 1023;
        }

        memcpy(text, arg.m_start, length);
        text[length] = '\0';

        if (!SStrCmpUTF8I(text, name, STORM_MAX_STR) || !SStrCmpUTF8I(text, family, STORM_MAX_STR)) {
            return 1;
        }
    }

    return 0;
}

int32_t EvaluateEquipped(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return 0;
    }

    for (uint32_t i = args->m_count; i; i--) {
        const MacroSubstring& arg = args->m_data[i - 1];
        char text[1024];
        uint32_t length = arg.m_end - arg.m_start;

        if (length > 1023) {
            length = 1023;
        }

        memcpy(text, arg.m_start, length);
        text[length] = '\0';

        int32_t inventoryType = INVTYPE_INVALID;

        for (int32_t j = 0; j < INVTYPE_COUNT; j++) {
            if (!SStrCmpI(text, s_inventoryTypeTokens[j], STORM_MAX_STR) || !SStrCmpUTF8I(text, FrameScript_GetText(s_inventoryTypeTokens[j], -1, GENDER_NOT_APPLICABLE), STORM_MAX_STR)) {
                inventoryType = j;
                break;
            }
        }

        WOWGUID container;
        uint32_t slot;
        Item item;

        if (inventoryType > INVTYPE_NON_EQUIP) {
            item = player.State().m_items.m_bag.FindItem(&CanEquipInSlotCallback, &inventoryType, container, slot, BAG_SEARCH_EQUIPMENT);
        } else {
            item = player.State().m_items.m_bag.FindItem(&FindItemClassTypeCallback, text, container, slot, BAG_SEARCH_EQUIPMENT);
        }

        if (item) {
            return 1;
        }
    }

    return 0;
}

int32_t EvaluateChanneling(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return 0;
    }

    uint32_t now = OsGetAsyncTimeMs();
    SpellRec spell;

    if (!g_spellDB.GetRecord(Units::Cast(player).m_channelSpellId, &spell) || static_cast<int32_t>(now - Units::Cast(player).m_channelEndTime) >= 0) {
        return 0;
    }

    if (!args->m_count) {
        return 1;
    }

    for (uint32_t i = args->m_count; i; i--) {
        const MacroSubstring& arg = args->m_data[i - 1];
        char text[1024];
        uint32_t length = arg.m_end - arg.m_start;

        if (length > 1023) {
            length = 1023;
        }

        memcpy(text, arg.m_start, length);
        text[length] = '\0';

        if (!SStrCmpUTF8I(text, spell.m_name_lang, STORM_MAX_STR)) {
            return 1;
        }
    }

    return 0;
}

TSHashTable<MacroConditions, HASHKEY_STR> s_macroConditions;

static const char* s_conditionNames[MacroCondition::TYPE_COUNT] = { "", "combat", "exists", "help", "harm", "party", "raid", "dead", "flyable", "indoors", "outdoors", "swimming", "flying", "mounted", "stealth", "group", "stance", "form", "pet", "modifier", "mod", "button", "btn", "actionbar", "bar", "bonusbar", "equipped", "worn", "channeling", "spec", "vehicleui", "unithasvehicleui", "cursor" };

static int32_t EvaluateNone(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    return 1;
}

static MACROCONDITIONFUNC s_conditionFuncs[MacroCondition::TYPE_COUNT] = { EvaluateNone, EvaluateCombat, EvaluateExists, EvaluateHelp, EvaluateHarm, EvaluateParty, EvaluateRaid, EvaluateDead, EvaluateFlyable, EvaluateIndoors, EvaluateOutdoors, EvaluateSwimming, EvaluateFlying, EvaluateMounted, EvaluateStealth, EvaluateGroup, EvaluateStance, EvaluateStance, EvaluatePet, EvaluateModifier, EvaluateModifier, EvaluateButton, EvaluateButton, EvaluateActionBar, EvaluateActionBar, EvaluateBonusBar, EvaluateEquipped, EvaluateEquipped, EvaluateChanneling, EvaluateSpec, EvaluateVehicleUI, EvaluateUnitHasVehicleUI, EvaluateCursor };

int32_t EvaluateMacroOptions(const char* start, const char* end, MacroSubstring* result, MacroSubstring* target) {
    if (!start) {
        return 1;
    }

    const char* cursor = start;
    const char* conditions = nullptr;
    const char* optionStart;
    int32_t matched = 0;

    while (true) {
        while (true) {
            optionStart = cursor;

            while (cursor < end && *cursor != '[' && *cursor != ';') {
                cursor++;
            }

            if (cursor >= end || *cursor == ';') {
                break;
            }

            for (conditions = cursor + 1; conditions < end && *conditions == ' '; conditions++) {
            }

            const char* close = conditions;

            while (close < end && *close != ']') {
                close++;
            }

            const char* last = close;

            while (last > conditions && last[-1] == ' ') {
                last--;
            }

            if (!matched) {
                uint32_t length = last - conditions;

                if (length > 1023) {
                    length = 1023;
                }

                char text[1024];
                memcpy(text, conditions, length);
                text[length] = '\0';
                MacroConditions* macroConditions = s_macroConditions.Ptr(text);

                if (!macroConditions) {
                    macroConditions = s_macroConditions.New(text, 0, 0);
                    macroConditions->Parse();
                }

                matched = macroConditions->Evaluate(target);
            }

            cursor = close + 1;
        }

        if (!conditions || matched) {
            break;
        }

        if (cursor >= end) {
            return 0;
        }

        conditions = nullptr;
        cursor++;
    }

    result->m_start = optionStart;

    while (result->m_start < cursor && *result->m_start == ' ') {
        result->m_start++;
    }

    result->m_end = cursor;

    while (result->m_end > result->m_start && result->m_end[-1] == ' ') {
        result->m_end--;
    }

    return 1;
}

void MacroConditions::Parse() {
    const char* text = this->m_key.m_str;
    const char* end = text + SStrLen(text);

    if (text == end) {
        return;
    }

    uint32_t count = 0;

    for (int32_t pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            this->m_conditions.SetCount(count);
            count = 0;
        }

        const char* cursor = text;

        while (cursor < end) {
            while (cursor < end && *cursor == ' ') {
                cursor++;
            }

            const char* tokenEnd = cursor;

            while (tokenEnd < end && *tokenEnd != ',') {
                tokenEnd++;
            }

            const char* next = tokenEnd + 1;

            while (tokenEnd > cursor && tokenEnd[-1] == ' ') {
                tokenEnd--;
            }

            if (tokenEnd - cursor >= 7 && !SStrCmp(cursor, "target=", 7)) {
                if (pass == 1) {
                    this->m_target.m_start = cursor + 7;

                    while (this->m_target.m_start < tokenEnd && *this->m_target.m_start == ' ') {
                        this->m_target.m_start++;
                    }

                    this->m_target.m_end = tokenEnd;

                    while (this->m_target.m_end > this->m_target.m_start && this->m_target.m_end[-1] == ' ') {
                        this->m_target.m_end--;
                    }
                }
            } else if (*cursor == '@') {
                if (pass == 1) {
                    this->m_target.m_start = cursor + 1;

                    while (this->m_target.m_start < tokenEnd && *this->m_target.m_start == ' ') {
                        this->m_target.m_start++;
                    }

                    this->m_target.m_end = tokenEnd;

                    while (this->m_target.m_end > this->m_target.m_start && this->m_target.m_end[-1] == ' ') {
                        this->m_target.m_end--;
                    }
                }
            } else {
                if (pass == 1) {
                    this->m_conditions.m_data[count].Parse(cursor, tokenEnd);
                }

                count++;
            }

            cursor = next;
        }
    }
}

int32_t MacroConditions::Evaluate(MacroSubstring* target) {
    uint32_t count = this->m_conditions.m_count;

    if (count) {
        WOWGUID unit;
        char token[32];
        uint32_t length = this->m_target.m_end - this->m_target.m_start;

        if (length > 31) {
            length = 31;
        }

        memcpy(token, this->m_target.m_start, length);
        token[length] = '\0';
        Script_GetGUIDFromToken(token, unit, true);

        for (uint32_t i = 0; i < count; i++) {
            MacroCondition* condition = &this->m_conditions.m_data[i];
            int32_t result = s_conditionFuncs[condition->m_type](&unit, &condition->m_args);

            if (condition->m_negate) {
                result = !result;
            }

            if (!result) {
                return 0;
            }
        }
    }

    *target = this->m_target;
    return 1;
}

void MacroCondition::Parse(const char* start, const char* end) {
    MacroSubstring option;
    option.m_start = nullptr;
    option.m_end = nullptr;
    const char* cursor = start;

    if (end - start <= 2 || SStrCmp(start, "no", 2)) {
        this->m_negate = 0;
    } else {
        cursor = start + 2;
        this->m_negate = 1;
    }

    option.SetText(cursor, end, ':', &cursor);
    int32_t type = 0;

    for (; type < MacroCondition::TYPE_COUNT; type++) {
        if (option == s_conditionNames[type]) {
            this->m_type = static_cast<MacroCondition::TYPE>(type);
            break;
        }
    }

    if (type == MacroCondition::TYPE_COUNT) {
        char text[1024];
        uint32_t length = option.m_end - option.m_start;

        if (length > 1023) {
            length = 1023;
        }

        memcpy(text, option.m_start, length);
        text[length] = '\0';
        CGGameUI::DisplayError(ERR_UNKNOWN_MACRO_OPTION_S, text);
        return;
    }

    if (cursor + 1 >= end) {
        return;
    }

    uint32_t count = 1;

    for (const char* c = cursor; c < end; c++) {
        if (*c == '/') {
            count++;
        }
    }

    this->m_args.SetCount(count);

    for (uint32_t i = 0; i < count; i++) {
        MacroSubstring* arg = &this->m_args.m_data[i];
        arg->m_start = cursor + 1;

        while (arg->m_start < end && *arg->m_start == ' ') {
            arg->m_start++;
        }

        arg->m_end = arg->m_start;

        while (arg->m_end < end && *arg->m_end != '/') {
            arg->m_end++;
        }

        cursor = arg->m_end;

        while (arg->m_end > arg->m_start && arg->m_end[-1] == ' ') {
            arg->m_end--;
        }
    }
}

int32_t EvaluateStance(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    uint32_t form = CGSpellBook::GetShapeshiftForm(1);

    if (!args->m_count) {
        return form != 0;
    }

    for (uint32_t i = args->m_count; i; i--) {
        const MacroSubstring& arg = args->m_data[i - 1];
        uint32_t value = 0;

        for (const char* c = arg.m_start; c < arg.m_end && *c >= '0' && *c <= '9'; c++) {
            value = *c + 10 * value - '0';
        }

        if (value == form) {
            return 1;
        }
    }

    return 0;
}

int32_t EvaluateModifier(const WOWGUID* unit, const TSGrowableArray<MacroSubstring>* args) {
    CGUIBindings* bindings = CGUIBindings::s_bindings;

    if (!args->m_count) {
        return bindings->IsModifiedClick(nullptr);
    }

    for (uint32_t i = args->m_count; i; i--) {
        const MacroSubstring& arg = args->m_data[i - 1];
        char action[1024];
        uint32_t length = arg.m_end - arg.m_start;

        if (length > 1023) {
            length = 1023;
        }

        memcpy(action, arg.m_start, length);
        action[length] = '\0';

        if (bindings->IsModifiedClick(action)) {
            return 1;
        }
    }

    return 0;
}
