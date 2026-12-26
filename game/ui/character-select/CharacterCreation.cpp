#include "game/data/tables/CreatureLooks.h"
#include "game/ui/character-select/CharacterCreation.h"
#include "game/data/Types.h"
#include <cstring>
#include "engine/event/Event.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/storm/storm.h"
#include "engine/math/crandom.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/CharBaseInfoRec.h"
#include "game/data/records/CharStartOutfitRec.h"
#include "game/data/records/ChrClassesRec.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/entities/effects/CDrawBowString.h"
#include "game/ui/character-select/CGlueLoading.h"
#include "game/ui/login/CGlueMgr.h"
#include "game/ui/character-select/CharacterSelection.h"
#include "game/ui/character-select/ComponentData.h"
#include "game/ui/character-select/CSimpleModelFFX.h"
#include "game/ui/login/Types.h"
#include "game/app/LoadingScreen.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/PlayerLook.h"
#include "game/network/login/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/network/client-services/Types.h"
#include <cstdint>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/widgets/CSimpleModel.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"
#include "game/data/records/FactionGroupRec.h"
#include "game/data/records/FactionTemplateRec.h"
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitNames.h"
#include "game/ui/character/BarberShop.h"
#include "game/ui/group/LFGInfo.h"
#include "engine/math/cmath.h"

int32_t CCharacterCreation::m_selectedClassID = CLASS_WARRIOR;

int32_t CCharacterCreation::m_existingCharacterIndex = -1;

CharacterPreferences* CCharacterCreation::m_charPreferences[22][2];

uint32_t CCharacterCreation::m_raceIndex;

CSimpleModelFFX* CCharacterCreation::m_charCustomizeFrame;

float CCharacterCreation::m_charFacing;

uint32_t CCharacterCreation::m_prevSkinIndex;

uint32_t CCharacterCreation::m_prevFaceIndex;

uint32_t CCharacterCreation::m_prevHairColorIndex;

uint32_t CCharacterCreation::m_prevHairStyleIndex;

uint32_t CCharacterCreation::m_prevFacialHairIndex;

CCharacterComponent* CCharacterCreation::m_character;

TSFixedArray<ChrClassesRec*> CCharacterCreation::m_classes;

TSGrowableArray<int32_t> CCharacterCreation::m_races;

CNameGen CCharacterCreation::m_nameGen;

void CCharacterCreation::Initialize() {
    CCharacterCreation::m_charFacing = 0.0f;
    CCharacterCreation::m_charCustomizeFrame = nullptr;
    CCharacterCreation::m_existingCharacterIndex = -1;
    memset(CCharacterCreation::m_charPreferences, 0, sizeof(CCharacterCreation::m_charPreferences));
    CCharacterCreation::m_races.m_count = 0;

    for (int32_t faction = 0; faction < 2; faction++) {
        for (int32_t i = 0; i < g_chrRacesDB.GetNumRecords(); i++) {
            ChrRacesRec* race = g_chrRacesDB.GetRecordByIndex(i);

            if (race && (race->m_flags & ChrRacesRec::RACE_FLAGS::NON_PLAYABLE)) {
                continue;
            }

            FactionTemplateRec* factionTemplate = g_factionTemplateDB.GetRecord(race->m_factionID);

            if (!factionTemplate) {
                continue;
            }

            for (int32_t j = 0; j < g_factionGroupDB.GetNumRecords(); j++) {
                FactionGroupRec* group = g_factionGroupDB.GetRecordByIndex(j);

                if (!group || !group->m_maskID || !((1 << group->m_maskID) & factionTemplate->m_factionGroup)) {
                    continue;
                }

                if (!SStrCmpI(group->m_internalName, faction == 0 ? "Alliance" : "Horde", STORM_MAX_STR)) {
                    CCharacterCreation::m_races.New(race->m_ID);
                }
            }
        }
    }
}

void CCharacterCreation::Shutdown() {
    if (CCharacterCreation::m_character) {
        CCharacterComponent::FreeComponent(CCharacterCreation::m_character);
        CCharacterCreation::m_character = nullptr;
    }

    CCharacterCreation::m_nameGen.m_names.Clear();
    CCharacterCreation::m_nameGen.m_dictionary.Clear();

    for (uint32_t i = 0; i < 22; i++) {
        for (uint32_t j = 0; j < 2; j++) {
            delete CCharacterCreation::m_charPreferences[i][j];
            CCharacterCreation::m_charPreferences[i][j] = nullptr;
        }
    }
}

int32_t CCharacterCreation::Idle(const void* data, void* param) {
    CGlueLoading::Idle(CCharacterCreation::m_character);
    return 1;
}

void CCharacterCreation::GetRandomRaceAndSex(ComponentData* data) {
    data->preferences.m_sexID = CRandom::dice_(2, g_rndSeed);

    ChrRacesRec* raceRec;

    do {
        uint32_t count = CCharacterCreation::m_races.Count();
        uint32_t index = count > 0 ? CRandom::dice_(count, g_rndSeed) : 0;
        data->preferences.m_raceID = CCharacterCreation::m_races.m_data[index];
        raceRec = g_chrRacesDB.GetRecord(data->preferences.m_raceID);
    } while (raceRec->m_requiredExpansion > ClientServices::Connection()->m_accountExpansion);
}

void CCharacterCreation::OnHide() {
    EventUnregister(EVENT_ID_IDLE, &CCharacterCreation::Idle);
    LoadingScreenMiniDisable();
}

bool IsRaceClassValid(int32_t raceID, int32_t classID) {
    for (int32_t i = 0; i < g_charBaseInfoDB.GetNumRecords(); i++) {
        CharBaseInfoRec* rec = g_charBaseInfoDB.GetRecordByIndex(i);

        if (rec && static_cast<uint8_t>(rec->m_raceID) == raceID && static_cast<uint8_t>(rec->m_classID) == classID) {
            return true;
        }
    }

    return false;
}

void CCharacterCreation::SetCharCustomizeModel(const char* modelName) {
    if (!CCharacterCreation::m_charCustomizeFrame || !modelName || !*modelName) {
        return;
    }

    if (CCharacterCreation::m_charCustomizeFrame->m_model && !SStrCmpI(modelName, CCharacterCreation::m_charCustomizeFrame->m_model->m_shared->m_fileName, STORM_MAX_STR)) {
        return;
    }

    CCharacterCreation::m_charCustomizeFrame->SetModel(modelName);
    CCharacterCreation::m_charCustomizeFrame->m_lightArray1[0].m_useFrameFog = 1;

    CM2Model* model = CCharacterCreation::m_charCustomizeFrame->m_model;

    if (model) {
        CCharacterCreation::m_charCustomizeFrame->m_lightArray1[0].m_ignoreGhostLighting = 1;
        model->m_lightingCallback = &CCharacterSelection::GenericLightingCallback;
        model->m_lightingArg = CCharacterCreation::m_charCustomizeFrame->m_lightArray1;
        model->IsDrawable(1, 1);
    }

    if (CCharacterCreation::m_charCustomizeFrame->m_model && CCharacterCreation::m_character->m_data.model2) {
        CCharacterCreation::m_character->m_data.model2->AttachToParent(CCharacterCreation::m_charCustomizeFrame->m_model, MODEL_ATTACHMENT_ID::ATTACH_SHIELD, nullptr, 0);
    }
}

void CCharacterCreation::SetCharacterFacing(float facing) {
    CCharacterCreation::m_charFacing = facing;

    if (CCharacterCreation::m_character->m_data.model2) {
        C3Vector position(0.0f, 0.0f, 0.0f);
        CCharacterCreation::m_character->m_data.model2->SetWorldTransform(position, facing, 1.0f);
    }
}

bool CCharacterCreation::IsClassAvailable(int32_t classID) {
    for (uint32_t i = 0; i < CCharacterCreation::m_classes.Count(); i++) {
        if (CCharacterCreation::m_classes.m_data[i]->m_ID == classID) {
            return true;
        }
    }

    return false;
}

void CCharacterCreation::CycleCharCustomization(CHAR_CUSTOMIZATION_TYPE type, int32_t delta) {
    if (!delta) {
        return;
    }

    switch (type) {
        case CHAR_CUSTOMIZATION_SKIN: {
            if (delta > 0) {
                CCharacterCreation::m_character->SetNextSkin(COMPONENT_CONTEXT_0);
            } else {
                CCharacterCreation::m_character->SetPrevSkin(COMPONENT_CONTEXT_0);
            }

            CCharacterCreation::m_prevSkinIndex = CCharacterCreation::m_character->m_data.preferences.m_skinID;
            CGlueLoading::StartLoad(CCharacterCreation::m_character, 1);
            return;
        }

        case CHAR_CUSTOMIZATION_FACE: {
            if (delta > 0) {
                CCharacterCreation::m_character->SetNextFace(COMPONENT_CONTEXT_0, CCharacterCreation::m_prevSkinIndex);
            } else {
                CCharacterCreation::m_character->SetPrevFace(COMPONENT_CONTEXT_0, CCharacterCreation::m_prevSkinIndex);
            }

            break;
        }

        case CHAR_CUSTOMIZATION_HAIR_STYLE: {
            if (delta > 0) {
                CCharacterCreation::m_character->SetNextHairStyle(COMPONENT_CONTEXT_0);
            } else {
                CCharacterCreation::m_character->SetPrevHairStyle(COMPONENT_CONTEXT_0);
            }

            break;
        }

        case CHAR_CUSTOMIZATION_HAIR_COLOR: {
            if (delta > 0) {
                CCharacterCreation::m_character->SetNextHairColor(COMPONENT_CONTEXT_0);
            } else {
                CCharacterCreation::m_character->SetPrevHairColor(COMPONENT_CONTEXT_0);
            }

            break;
        }

        case CHAR_CUSTOMIZATION_FACIAL_FEATURE: {
            if (delta > 0) {
                CCharacterCreation::m_character->SetNextFacialFeature(COMPONENT_CONTEXT_0);
            } else {
                CCharacterCreation::m_character->SetPrevFacialFeature(COMPONENT_CONTEXT_0);
            }

            break;
        }

        default: {
            break;
        }
    }

    CGlueLoading::StartLoad(CCharacterCreation::m_character, 1);
}

void CCharacterCreation::CreateCharacter(const char* name) {
    WOWGUID guid = WOWGUID();
    CharacterSelectionDisplay* display = nullptr;
    bool validate = true;

    if (CCharacterCreation::m_existingCharacterIndex >= 0) {
        display = CCharacterSelection::GetCharacterDisplay(CCharacterCreation::m_existingCharacterIndex);

        if (!display) {
            return;
        }

        guid = display->m_characterInfo.guid;

        if (name) {
            if (!SStrCmpI(display->m_characterInfo.name, name, STORM_MAX_STR)) {
                validate = false;
            }
        } else {
            name = display->m_characterInfo.name;
        }
    }

    if (validate) {
        int32_t result = CHAR_NAME_NO_NAME;

        if (!name || (result = ClientServices::CharacterValidateName(name)) != CHAR_NAME_SUCCESS) {
            FrameScript_SignalEvent(GLUE_EVENT_OPEN_STATUS_DIALOG, "%s%s", "OKAY", FrameScript_GetText(ClientServices::GetErrorToken(result), -1, GENDER_NOT_APPLICABLE));
            return;
        }
    }

    CHARACTER_CREATE_INFO info;
    SStrCopy(info.name, name, sizeof(info.name));
    info.raceID = static_cast<uint8_t>(CCharacterCreation::m_character->m_data.preferences.m_raceID);
    info.classID = static_cast<uint8_t>(CCharacterCreation::m_selectedClassID);
    info.sexID = static_cast<uint8_t>(CCharacterCreation::m_character->m_data.preferences.m_sexID);
    info.skinID = static_cast<uint8_t>(CCharacterCreation::m_character->m_data.preferences.m_skinID);
    info.hairColorID = static_cast<uint8_t>(CCharacterCreation::m_character->m_data.preferences.m_hairColorId);
    info.hairStyleID = static_cast<uint8_t>(CCharacterCreation::m_character->m_data.preferences.m_hairStyleId);
    info.facialHairStyleID = static_cast<uint8_t>(CCharacterCreation::m_character->m_data.preferences.m_facialHairId);
    info.faceID = static_cast<uint8_t>(CCharacterCreation::m_character->m_data.preferences.m_faceId);
    info.outfitID = 0;

    if (guid && display) {
        uint32_t flags = display->m_characterInfo.customizeFlags;

        if (flags & CHARACTER_INFO::CUSTOMIZE_FLAG_RACE_CHANGE) {
            CGlueMgr::RaceChange(guid, &info);
        } else if (flags & CHARACTER_INFO::CUSTOMIZE_FLAG_FACTION_CHANGE) {
            CGlueMgr::FactionChange(guid, &info);
        } else {
            CGlueMgr::CustomizeCharacter(guid, &info);
        }
    } else {
        CGlueMgr::CreateCharacter(&info);
    }
}

int32_t CCharacterCreation::GetExistingRaceIndex() {
    CharacterSelectionDisplay* display = CCharacterSelection::GetCharacterDisplay(CCharacterCreation::m_existingCharacterIndex);

    if (!display) {
        return -1;
    }

    for (uint32_t i = 0; i < CCharacterCreation::m_races.Count(); i++) {
        if (CCharacterCreation::m_races.m_data[i] == display->m_characterInfo.raceID) {
            return i;
        }
    }

    return -1;
}

int32_t CCharacterCreation::GetExistingClassIndex() {
    CharacterSelectionDisplay* display = CCharacterSelection::GetCharacterDisplay(CCharacterCreation::m_existingCharacterIndex);

    if (!display) {
        return -1;
    }

    for (int32_t i = 0; i < g_chrClassesDB.GetNumRecords(); i++) {
        ChrClassesRec* rec = g_chrClassesDB.GetRecordByIndex(i);

        if (rec->m_ID == display->m_characterInfo.classID) {
            return i;
        }
    }

    return -1;
}

int32_t CCharacterCreation::GetRandomClassID() {
    int32_t classes[10];
    int32_t count = 0;
    uint8_t expansion = ClientServices::Connection()->m_accountExpansion;

    for (uint32_t i = 0; i < CCharacterCreation::m_classes.Count(); i++) {
        ChrClassesRec* rec = CCharacterCreation::m_classes.m_data[i];

        if (expansion >= rec->m_requiredExpansion) {
            classes[count++] = rec->m_ID;
        }
    }

    if (count <= 0) {
        return classes[0];
    }

    return classes[CRandom::dice_(count, g_rndSeed)];
}

void CCharacterCreation::Dress() {
    if (CCharacterCreation::m_existingCharacterIndex >= 0) {
        CharacterSelectionDisplay* display = CCharacterSelection::GetCharacterDisplay(CCharacterCreation::m_existingCharacterIndex);

        if (display) {
            for (uint32_t slot = 0; slot < NUM_INVENTORY_SLOTS; slot++) {
                int32_t displayID = display->m_characterInfo.inventoryItemDisplayID[slot];
                int32_t itemVisual = display->m_characterInfo.inventoryItemVisualID[slot];

                if (!displayID) {
                    continue;
                }

                if (display->m_characterInfo.classID == CLASS_HUNTER) {
                    if (slot == INVSLOT_MAINHAND || slot == INVSLOT_OFFHAND) {
                        continue;
                    }
                } else if (slot == INVSLOT_RANGED) {
                    continue;
                }

                if (slot == INVSLOT_HEAD || ((display->m_characterInfo.flags & CharEnumFlags::CHARACTER_FLAG_HIDE_CLOAK) && slot == INVSLOT_BACK)) {
                    continue;
                }

                ItemDisplayInfoRec itemRec;
                int32_t found = g_itemDisplayInfoDB.GetRecord(displayID, &itemRec);
                int32_t visual = found && g_itemVisualsDB.GetRecord(itemRec.m_itemVisual) ? 0 : itemVisual;

                if (slot != INVSLOT_MAINHAND && slot != INVSLOT_OFFHAND && slot != INVSLOT_RANGED) {
                    CCharacterCreation::m_character->AddItemBySlot(static_cast<INVENTORY_SLOTS>(slot), displayID, visual);
                } else if (found) {
                    CCharacterComponent::AddHandItem(CCharacterCreation::m_character->m_data.model2, &itemRec, static_cast<INVENTORY_SLOTS>(slot), SHEATHE_NONE, false, display->m_characterInfo.inventoryItemType[slot] == INVTYPE_SHIELD, false, visual);
                }

                if (slot == INVSLOT_TABARD && found && (itemRec.m_flags & ItemDisplayInfoRec::DISPLAY_FLAGS::GUILD_TABARD)) {
                    int32_t emblemStyle;
                    int32_t emblemColor;
                    int32_t borderStyle;
                    int32_t borderColor;
                    int32_t background;

                    if (GuildGetGuildTabard(display->m_characterInfo.guid, display->m_characterInfo.guildID, nullptr, nullptr, emblemStyle, emblemColor, borderStyle, borderColor, background)) {
                        CCharacterCreation::m_character->ApplyGuildColor(emblemStyle, emblemColor, borderStyle, borderColor, background);
                    }
                }
            }

            return;
        }
    }

    for (uint32_t i = 0; i < NUM_ITEM_SLOT; i++) {
        CCharacterCreation::m_character->RemoveItem(static_cast<ITEM_SLOT>(i));
    }

    CCharacterComponent::RemoveHandItem(CCharacterCreation::m_character->m_data.model2, INVSLOT_MAINHAND, SHEATHE_NONE, false);
    CCharacterComponent::RemoveHandItem(CCharacterCreation::m_character->m_data.model2, INVSLOT_OFFHAND, SHEATHE_NONE, false);
    CCharacterComponent::RemoveHandItem(CCharacterCreation::m_character->m_data.model2, INVSLOT_OFFHAND, SHEATHE_NONE, true);
    CCharacterComponent::RemoveHandItem(CCharacterCreation::m_character->m_data.model2, INVSLOT_RANGED, SHEATHE_NONE, false);

    for (int32_t i = 0; i < g_charStartOutfitDB.GetNumRecords(); i++) {
        CharStartOutfitRec* outfit = g_charStartOutfitDB.GetRecordByIndex(i);

        if (static_cast<uint8_t>(outfit->m_raceID) != CCharacterCreation::m_character->m_data.preferences.m_raceID || static_cast<uint8_t>(outfit->m_classID) != CCharacterCreation::m_selectedClassID || static_cast<uint8_t>(outfit->m_sexID) != CCharacterCreation::m_character->m_data.preferences.m_sexID) {
            continue;
        }

        for (int32_t j = 0; j < NUM_CHAR_START_OUTFIT_ITEMS; j++) {
            int32_t displayID = outfit->m_DisplayItemID[j];
            int32_t type = outfit->m_InventoryType[j];

            if (displayID <= 0 || type == INVTYPE_HEAD) {
                continue;
            }

            if (CCharacterCreation::m_selectedClassID == CLASS_HUNTER) {
                switch (type) {
                    case INVTYPE_WEAPON:
                    case INVTYPE_2HWEAPON:
                    case INVTYPE_WEAPONMAINHAND:
                    case INVTYPE_WEAPONOFFHAND: {
                        continue;
                    }

                    case INVTYPE_RANGED:
                    case INVTYPE_RANGEDRIGHT: {
                        bool mainHand = type == INVTYPE_RANGEDRIGHT || type == INVTYPE_THROWN;
                        ItemDisplayInfoRec itemRec;

                        if (g_itemDisplayInfoDB.GetRecord(displayID, &itemRec)) {
                            MODEL_ATTACHMENT_ID link = CCharacterComponent::AddHandItem(CCharacterCreation::m_character->m_data.model2, &itemRec, INVSLOT_RANGED, SHEATHE_NONE, false, false, mainHand, 0);

                            if (type == INVTYPE_RANGED) {
                                for (CM2Model* attached = CCharacterCreation::m_character->m_data.model2->m_attachList; attached; attached = attached->m_attachNext) {
                                    if (attached->m_attachmentId == static_cast<uint32_t>(link)) {
                                        attached->SetLoadedCallback(&CCharacterSelection::ModelLoadedCallback, nullptr);
                                        break;
                                    }
                                }
                            }
                        }

                        break;
                    }

                    case INVTYPE_BAG: {
                        ItemDisplayInfoRec itemRec;

                        if (g_itemDisplayInfoDB.GetRecord(displayID, &itemRec) && *itemRec.m_modelName[0]) {
                            CCharacterCreation::m_character->AddItem(ITEMSLOT_11, &itemRec, 0);
                        }

                        break;
                    }

                    default: {
                        break;
                    }
                }
            }

            CCharacterCreation::m_character->AddItemByType(static_cast<INVENTORY_TYPES>(type), displayID);
        }

        return;
    }
}

/// Another body: the character is made again as it is.
static void RemakeCreated(CCharacterComponent& component) {
    if (&component == CCharacterCreation::m_character) {
        ComponentData data;
        data.SetPreferences(&component.m_data.preferences);
        CCharacterCreation::InitCharacterComponents(&data, false);
        CCharacterCreation::m_character->RenderPrep(1);
    }
}

void CCharacterCreation::InitCharacterComponents(ComponentData* data, bool randomize) {
    const CreatureModelRow* modelRec = CharacterChoices::BodyOf(CharacterChoices::CREATION, data->preferences, GetModelDataRec(data->preferences.m_raceID, data->preferences.m_sexID));

    if (!modelRec || !*modelRec->modelName) {
        return;
    }

    if (CCharacterCreation::m_character) {
        if (CCharacterCreation::m_character->m_data.model2->m_attachParent) {
            CCharacterCreation::m_character->m_data.model2->DetachFromParent();
        }

        CCharacterComponent::FreeComponent(CCharacterCreation::m_character);
    }

    CCharacterCreation::m_character = CCharacterComponent::AllocComponent();
    data->model2 = CCharacterCreation::m_charCustomizeFrame->GetScene()->CreateModel(modelRec->modelName, 0);
    data->body = modelRec;

    if (!data->model2) {
        return;
    }

    CCharacterCreation::m_charCustomizeFrame->m_lightArray2[0].m_ignoreGhostLighting = 1;
    data->model2->m_lightingCallback = &CCharacterSelection::GenericLightingCallback;
    data->model2->m_lightingArg = CCharacterCreation::m_charCustomizeFrame->m_lightArray2;
    data->model2->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_STAND, 0, 0, 1.0f, 1, 1);
    data->flags |= ComponentData::DATA_FLAGS::HIGH_RESOLUTION;

    data->subject = { CharacterSubject::Kind::Itself, CharacterChoices::CREATION, nullptr, &RemakeCreated };

    CCharacterCreation::m_character->Init(data, nullptr);

    if (randomize) {
        CCharacterCreation::m_character->SetRandomSkin(COMPONENT_CONTEXT_0);
        CCharacterCreation::m_character->SetRandomHairColor(COMPONENT_CONTEXT_0);
        CCharacterCreation::m_character->SetRandomHairStyle(COMPONENT_CONTEXT_0);
        CCharacterCreation::m_character->SetRandomFace(COMPONENT_CONTEXT_0);
        CCharacterCreation::m_character->SetRandomFacialFeature(COMPONENT_CONTEXT_0);
    }

    CCharacterCreation::m_prevSkinIndex = CCharacterCreation::m_character->m_data.preferences.m_skinID;
    CCharacterCreation::m_prevFaceIndex = CCharacterCreation::m_character->m_data.preferences.m_faceId;
    CCharacterCreation::m_prevHairColorIndex = CCharacterCreation::m_character->m_data.preferences.m_hairColorId;
    CCharacterCreation::m_prevHairStyleIndex = CCharacterCreation::m_character->m_data.preferences.m_hairStyleId;
    CCharacterCreation::m_prevFacialHairIndex = CCharacterCreation::m_character->m_data.preferences.m_facialHairId;

    CCharacterCreation::SetCharacterFacing(CCharacterCreation::m_charFacing);
    CCharacterCreation::Dress();
    CCharacterCreation::m_character->RenderPrep(0);

    if (CCharacterCreation::m_charCustomizeFrame->m_model) {
        CCharacterCreation::m_character->m_data.model2->AttachToParent(CCharacterCreation::m_charCustomizeFrame->m_model, MODEL_ATTACHMENT_ID::ATTACH_SHIELD, nullptr, 0);
    }
}

void CCharacterCreation::SetSelectedSex(uint32_t sexID) {
    if (sexID >= UNITSEX_LAST || sexID == CCharacterCreation::m_character->m_data.preferences.m_sexID) {
        return;
    }

    CharacterPreferences* preferences = CCharacterCreation::m_charPreferences[CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex]][CCharacterCreation::m_character->m_data.preferences.m_sexID];

    if (!preferences) {
        preferences = static_cast<CharacterPreferences*>(SMemAlloc(sizeof(CharacterPreferences), __FILE__, __LINE__, 0));
        CCharacterCreation::m_charPreferences[CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex]][CCharacterCreation::m_character->m_data.preferences.m_sexID] = preferences;
    }

    CCharacterCreation::m_character->GetPreferences(preferences);

    ComponentData data;
    int32_t classID = CCharacterCreation::m_selectedClassID;
    data.preferences.m_raceID = CCharacterCreation::m_character->m_data.preferences.m_raceID;
    data.preferences.m_sexID = sexID;
    data.preferences.m_classId = classID;

    if (CCharacterCreation::m_existingCharacterIndex >= 0) {
        CharacterSelectionDisplay* display = CCharacterSelection::GetCharacterDisplay(CCharacterCreation::m_existingCharacterIndex);

        if (display && display->m_characterInfo.sexID == sexID && (display->m_characterInfo.customizeFlags & CHARACTER_INFO::CUSTOMIZE_FLAG_APPEARANCE)) {
            data.preferences.m_raceID = display->m_characterInfo.raceID;
            data.preferences.m_sexID = display->m_characterInfo.sexID;
            data.preferences.m_classId = display->m_characterInfo.classID;
            data.preferences.m_skinID = display->m_characterInfo.skinColorID;
            data.preferences.m_hairStyleId = display->m_characterInfo.hairStyleID;
            data.preferences.m_hairColorId = display->m_characterInfo.hairColorID;
            data.preferences.m_facialHairId = display->m_characterInfo.facialHairStyleID;
            data.preferences.m_faceId = display->m_characterInfo.faceID;
            CCharacterCreation::InitCharacterComponents(&data, false);

            CCharacterCreation::m_nameGen.LoadNames(CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex], sexID);
            CGlueLoading::StartLoad(CCharacterCreation::m_character, 1);
            return;
        }

        classID = CCharacterCreation::m_selectedClassID;
    }

    CharacterPreferences* saved = CCharacterCreation::m_charPreferences[CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex]][sexID];

    if (saved) {
        data.SetPreferences(saved);
        data.preferences.m_classId = classID;
        CCharacterComponent::ValidateComponentData(&data, COMPONENT_CONTEXT_0);
        CCharacterCreation::InitCharacterComponents(&data, false);
    } else {
        data.preferences.m_raceID = CCharacterCreation::m_character->m_data.preferences.m_raceID;
        data.preferences.m_sexID = sexID;
        data.preferences.m_classId = classID;
        CCharacterCreation::InitCharacterComponents(&data, true);
    }

    CCharacterCreation::m_nameGen.LoadNames(CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex], sexID);
    CGlueLoading::StartLoad(CCharacterCreation::m_character, 1);
}

void CCharacterCreation::SetSelectedClass(int32_t classID) {
    if (!CCharacterCreation::IsClassAvailable(classID)) {
        return;
    }

    CCharacterCreation::m_selectedClassID = classID;

    ComponentData data;
    data.preferences.m_raceID = CCharacterCreation::m_character->m_data.preferences.m_raceID;
    data.preferences.m_sexID = CCharacterCreation::m_character->m_data.preferences.m_sexID;
    data.preferences.m_classId = classID;
    data.preferences.m_skinID = CCharacterCreation::m_character->m_data.preferences.m_skinID;
    data.preferences.m_hairStyleId = CCharacterCreation::m_character->m_data.preferences.m_hairStyleId;
    data.preferences.m_hairColorId = CCharacterCreation::m_character->m_data.preferences.m_hairColorId;
    data.preferences.m_facialHairId = CCharacterCreation::m_character->m_data.preferences.m_facialHairId;
    data.preferences.m_faceId = CCharacterCreation::m_character->m_data.preferences.m_faceId;
    CCharacterComponent::ValidateComponentData(&data, COMPONENT_CONTEXT_0);
    CCharacterCreation::InitCharacterComponents(&data, false);
    CCharacterCreation::Dress();
    CGlueLoading::StartLoad(CCharacterCreation::m_character, 1);
}

void CCharacterCreation::RandomizeCharCustomization() {
    CCharacterCreation::m_character->SetRandomSkin(COMPONENT_CONTEXT_0);
    CCharacterCreation::m_character->SetRandomFace(COMPONENT_CONTEXT_0);
    CCharacterCreation::m_character->SetRandomHairColor(COMPONENT_CONTEXT_0);
    CCharacterCreation::m_character->SetRandomHairStyle(COMPONENT_CONTEXT_0);
    CCharacterCreation::m_character->SetRandomFacialFeature(COMPONENT_CONTEXT_0);

    CCharacterCreation::m_prevSkinIndex = CCharacterCreation::m_character->m_data.preferences.m_skinID;
    CCharacterCreation::m_prevFaceIndex = CCharacterCreation::m_character->m_data.preferences.m_faceId;
    CCharacterCreation::m_prevHairColorIndex = CCharacterCreation::m_character->m_data.preferences.m_hairColorId;
    CCharacterCreation::m_prevHairStyleIndex = CCharacterCreation::m_character->m_data.preferences.m_hairStyleId;
    CCharacterCreation::m_prevFacialHairIndex = CCharacterCreation::m_character->m_data.preferences.m_facialHairId;

    CCharacterCreation::Dress();
    CGlueLoading::StartLoad(CCharacterCreation::m_character, 1);
}

void CCharacterCreation::CalcClasses(int32_t raceID) {
    uint32_t count = 0;

    for (int32_t i = 0; static_cast<uint32_t>(i) < static_cast<uint32_t>(g_charBaseInfoDB.GetNumRecords()); i++) {
        CharBaseInfoRec* rec = g_charBaseInfoDB.GetRecordByIndex(i);

        if (rec && static_cast<uint8_t>(rec->m_raceID) == raceID) {
            count++;
        }
    }

    CCharacterCreation::m_classes.SetCount(count);

    uint32_t index = 0;

    for (int32_t i = 0; i < g_charBaseInfoDB.GetNumRecords(); i++) {
        CharBaseInfoRec* rec = g_charBaseInfoDB.GetRecordByIndex(i);

        if (rec && static_cast<uint8_t>(rec->m_raceID) == raceID) {
            CCharacterCreation::m_classes.m_data[index++] = g_chrClassesDB.GetRecord(static_cast<uint8_t>(rec->m_classID));
        }
    }
}

void CCharacterCreation::ResetCharCustomizeInfo() {
    if (!CCharacterCreation::m_charCustomizeFrame) {
        return;
    }

    CCharacterCreation::m_existingCharacterIndex = -1;

    if (CCharacterCreation::m_charCustomizeFrame->m_model) {
        CCharacterCreation::m_charCustomizeFrame->m_model->DetachAllChildrenById(MODEL_ATTACHMENT_ID::ATTACH_SHIELD);
    }

    ComponentData data;
    CCharacterCreation::GetRandomRaceAndSex(&data);
    CCharacterCreation::CalcClasses(data.preferences.m_raceID);
    CCharacterCreation::InitCharacterComponents(&data, true);
    CCharacterCreation::SetSelectedClass(CCharacterCreation::GetRandomClassID());
    data.preferences.m_classId = CCharacterCreation::m_selectedClassID;

    CCharacterCreation::m_raceIndex = -1;

    for (uint32_t i = 0; i < CCharacterCreation::m_races.Count(); i++) {
        if (CCharacterCreation::m_races.m_data[i] == static_cast<int32_t>(CCharacterCreation::m_character->m_data.preferences.m_raceID)) {
            CCharacterCreation::m_raceIndex = i;
            break;
        }
    }

    CCharacterCreation::m_nameGen.LoadNames(CCharacterCreation::m_character->m_data.preferences.m_raceID, CCharacterCreation::m_character->m_data.preferences.m_sexID);
    CGlueLoading::StartLoad(CCharacterCreation::m_character, 1);
}

void CCharacterCreation::SetSelectedRace(uint32_t raceIndex) {
    if (raceIndex >= CCharacterCreation::m_races.Count() || raceIndex == CCharacterCreation::m_raceIndex) {
        return;
    }

    CharacterPreferences* preferences = CCharacterCreation::m_charPreferences[CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex]][CCharacterCreation::m_character->m_data.preferences.m_sexID];

    if (!preferences) {
        preferences = static_cast<CharacterPreferences*>(SMemAlloc(sizeof(CharacterPreferences), __FILE__, __LINE__, 0));
        CCharacterCreation::m_charPreferences[CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex]][CCharacterCreation::m_character->m_data.preferences.m_sexID] = preferences;
    }

    CCharacterCreation::m_character->GetPreferences(preferences);
    CCharacterCreation::m_raceIndex = raceIndex;

    ComponentData data;
    CharacterSelectionDisplay* display = nullptr;

    if (CCharacterCreation::m_existingCharacterIndex >= 0) {
        display = CCharacterSelection::GetCharacterDisplay(CCharacterCreation::m_existingCharacterIndex);
    }

    if (display && display->m_characterInfo.raceID == CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex] && (display->m_characterInfo.customizeFlags & CHARACTER_INFO::CUSTOMIZE_RACE_OR_FACTION_MASK)) {
        data.preferences.m_raceID = display->m_characterInfo.raceID;
        data.preferences.m_sexID = display->m_characterInfo.sexID;
        data.preferences.m_classId = display->m_characterInfo.classID;
        data.preferences.m_skinID = display->m_characterInfo.skinColorID;
        data.preferences.m_hairStyleId = display->m_characterInfo.hairStyleID;
        data.preferences.m_hairColorId = display->m_characterInfo.hairColorID;
        data.preferences.m_facialHairId = display->m_characterInfo.facialHairStyleID;
        data.preferences.m_faceId = display->m_characterInfo.faceID;
        CCharacterCreation::InitCharacterComponents(&data, false);
        CCharacterCreation::SetSelectedSex(display->m_characterInfo.sexID);
    } else {
        CharacterPreferences* saved = CCharacterCreation::m_charPreferences[CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex]][CCharacterCreation::m_character->m_data.preferences.m_sexID];

        if (saved) {
            data.SetPreferences(saved);
            CCharacterCreation::CalcClasses(data.preferences.m_raceID);

            int32_t classID = CCharacterCreation::m_selectedClassID;

            if (!IsRaceClassValid(data.preferences.m_raceID, CCharacterCreation::m_selectedClassID)) {
                classID = CCharacterCreation::GetRandomClassID();
                CCharacterCreation::m_selectedClassID = classID;
            }

            data.preferences.m_classId = classID;
            CCharacterComponent::ValidateComponentData(&data, COMPONENT_CONTEXT_0);
            CCharacterCreation::InitCharacterComponents(&data, false);
        } else {
            data.preferences.m_sexID = CCharacterCreation::m_character->m_data.preferences.m_sexID;
            data.preferences.m_raceID = CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex];
            CCharacterCreation::CalcClasses(data.preferences.m_raceID);

            if (!IsRaceClassValid(data.preferences.m_raceID, CCharacterCreation::m_selectedClassID)) {
                CCharacterCreation::SetSelectedClass(CCharacterCreation::GetRandomClassID());
            }

            data.preferences.m_classId = CCharacterCreation::m_selectedClassID;
            CCharacterCreation::InitCharacterComponents(&data, true);
        }
    }

    CCharacterCreation::m_nameGen.LoadNames(CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex], CCharacterCreation::m_character->m_data.preferences.m_sexID);
    CCharacterCreation::Dress();
    CGlueLoading::StartLoad(CCharacterCreation::m_character, 1);
}

void CCharacterCreation::SetToExistingCharacter(uint32_t index) {
    CharacterSelectionDisplay* display = CCharacterSelection::GetCharacterDisplay(index);

    if (!display) {
        return;
    }

    CCharacterCreation::m_existingCharacterIndex = index;

    ComponentData data;
    data.preferences.m_raceID = display->m_characterInfo.raceID;
    data.preferences.m_sexID = display->m_characterInfo.sexID;
    data.preferences.m_classId = display->m_characterInfo.classID;
    data.preferences.m_skinID = display->m_characterInfo.skinColorID;
    data.preferences.m_hairStyleId = display->m_characterInfo.hairStyleID;
    data.preferences.m_hairColorId = display->m_characterInfo.hairColorID;
    data.preferences.m_facialHairId = display->m_characterInfo.facialHairStyleID;
    data.preferences.m_faceId = display->m_characterInfo.faceID;
    CCharacterCreation::InitCharacterComponents(&data, false);
    CCharacterCreation::CalcClasses(data.preferences.m_raceID);
    CCharacterCreation::InitCharacterComponents(&data, false);

    CCharacterCreation::m_selectedClassID = display->m_characterInfo.classID;

    for (uint32_t i = 0; i < CCharacterCreation::m_races.Count(); i++) {
        if (CCharacterCreation::m_races.m_data[i] == display->m_characterInfo.raceID) {
            CCharacterCreation::m_raceIndex = i;
            break;
        }
    }

    CCharacterCreation::m_nameGen.LoadNames(CCharacterCreation::m_character->m_data.preferences.m_raceID, CCharacterCreation::m_character->m_data.preferences.m_sexID);
    CGlueLoading::StartLoad(CCharacterCreation::m_character, 1);
}

static int32_t Script_SetCharCustomizeFrame(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: SetCharCustomizeFrame(\"frameName\")");
        return 0;
    }

    CSimpleModelFFX* frame = static_cast<CSimpleModelFFX*>(CScriptObject::GetScriptObjectByName(lua_tolstring(L, 1, nullptr), CSimpleModel::GetObjectType()));

    if (frame) {
        CCharacterCreation::m_charCustomizeFrame = frame;
    }

    return 0;
}

static int32_t Script_IsRaceClassRestricted(lua_State* L) {
    if (!lua_isnumber(L, 1) || !lua_isnumber(L, 2)) {
        luaL_error(L, "Usage: Script_IsRaceClassRestricted(raceID, classID)");
        return 0;
    }

    int32_t raceID = static_cast<int32_t>(lua_tonumber(L, 1));
    int32_t classID = static_cast<int32_t>(lua_tonumber(L, 2));
    bool restricted;

    switch (raceID) {
        case RACE_HUMAN: {
            restricted = (CCharacterSelection::s_raceRestrictions[CCharacterSelection::RACE_RESTRICTION_HUMAN] & (1 << classID)) != 0;
            break;
        }

        case RACE_ORC: {
            restricted = (CCharacterSelection::s_raceRestrictions[CCharacterSelection::RACE_RESTRICTION_ORC] & (1 << classID)) != 0;
            break;
        }

        case RACE_DWARF: {
            restricted = (CCharacterSelection::s_raceRestrictions[CCharacterSelection::RACE_RESTRICTION_DWARF] & (1 << classID)) != 0;
            break;
        }

        case RACE_NIGHT_ELF: {
            restricted = (CCharacterSelection::s_raceRestrictions[CCharacterSelection::RACE_RESTRICTION_NIGHT_ELF] & (1 << classID)) != 0;
            break;
        }

        case RACE_UNDEAD: {
            restricted = (CCharacterSelection::s_raceRestrictions[CCharacterSelection::RACE_RESTRICTION_UNDEAD] & (1 << classID)) != 0;
            break;
        }

        case RACE_TAUREN: {
            restricted = (CCharacterSelection::s_raceRestrictions[CCharacterSelection::RACE_RESTRICTION_TAUREN] & (1 << classID)) != 0;
            break;
        }

        case RACE_GNOME: {
            restricted = (CCharacterSelection::s_raceRestrictions[CCharacterSelection::RACE_RESTRICTION_GNOME] & (1 << classID)) != 0;
            break;
        }

        case RACE_TROLL: {
            restricted = (CCharacterSelection::s_raceRestrictions[CCharacterSelection::RACE_RESTRICTION_TROLL] & (1 << classID)) != 0;
            break;
        }

        case RACE_BLOOD_ELF: {
            restricted = (CCharacterSelection::s_raceRestrictions[CCharacterSelection::RACE_RESTRICTION_BLOOD_ELF] & (1 << classID)) != 0;
            break;
        }

        case RACE_DRAENEI: {
            restricted = (CCharacterSelection::s_raceRestrictions[CCharacterSelection::RACE_RESTRICTION_DRAENEI] & (1 << classID)) != 0;
            break;
        }

        default: {
            restricted = false;
            luaL_error(L, "Script_IsRaceClassRestricted: unsupported race ID(%d)", raceID);
            break;
        }
    }

    lua_pushnumber(L, restricted);
    return 1;
}

static int32_t Script_UpdateCustomizationScene(lua_State* L) {
    CCharacterCreation::m_character->RenderPrep(0);
    return 0;
}

static int32_t Script_GetRandomName(lua_State* L) {
    char name[16];
    uint32_t length;

    do {
        CCharacterCreation::m_nameGen.GenerateName(name, 14);
        length = SStrLen(name);
    } while (length && (ClientServices::CharacterValidateName(name) != CHAR_NAME_SUCCESS || length < 4 || length > 10));

    lua_pushstring(L, name);
    return 1;
}

static int32_t Script_SetCharCustomizeBackground(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: SetCharCustomizeBackground(\"filename\")");
        return 0;
    }

    CCharacterCreation::SetCharCustomizeModel(lua_tolstring(L, 1, nullptr));
    return 0;
}

static int32_t Script_GetNameForRace(lua_State* L) {
    ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(CCharacterCreation::m_character->m_data.preferences.m_raceID);
    const char* name = Units::GetDisplayRaceNameFromRecord(raceRec, CCharacterCreation::m_character->m_data.preferences.m_sexID, nullptr);

    if (raceRec && name) {
        lua_pushstring(L, name);
        lua_pushstring(L, raceRec->m_clientFileString);
        return 2;
    }

    lua_pushnil(L);
    lua_pushnil(L);
    return 2;
}

static int32_t Script_GetFactionForRace(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetFactionForRace(index)");
        return 0;
    }

    uint32_t index = static_cast<int32_t>(lua_tonumber(L, 1)) - 1;
    int32_t raceID = index < CCharacterCreation::m_races.Count() ? CCharacterCreation::m_races.m_data[index] : 0;
    ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(raceID);

    if (raceRec) {
        FactionTemplateRec* factionTemplate = g_factionTemplateDB.GetRecord(raceRec->m_factionID);

        if (factionTemplate) {
            for (int32_t i = 0; i < g_factionGroupDB.GetNumRecords(); i++) {
                FactionGroupRec* group = g_factionGroupDB.GetRecordByIndex(i);

                if (group && group->m_maskID && ((1 << group->m_maskID) & factionTemplate->m_factionGroup)) {
                    lua_pushstring(L, group->m_name_lang);
                    lua_pushstring(L, group->m_internalName);
                    return 2;
                }
            }
        }
    }

    lua_pushnil(L);
    lua_pushnil(L);
    return 2;
}

static int32_t Script_GetAvailableClasses(lua_State* L) {
    int32_t count = g_chrClassesDB.GetNumRecords();

    for (int32_t i = 0; i < count; i++) {
        ChrClassesRec* classRec = g_chrClassesDB.GetRecordByIndex(i);
        const char* name = Units::GetDisplayClassNameFromRecord(classRec, CCharacterCreation::m_character->m_data.preferences.m_sexID, nullptr);
        bool available = ClientServices::Connection()->m_accountExpansion >= classRec->m_requiredExpansion;

        if (name) {
            lua_pushstring(L, name);
            lua_pushstring(L, classRec->m_filename);
            lua_pushnumber(L, available);
        } else {
            lua_pushnil(L);
            lua_pushnil(L);
            lua_pushnil(L);
        }
    }

    return 3 * count;
}

int32_t Script_GetHairCustomization(lua_State* L) {
    int32_t raceID = CCharacterCreation::m_raceIndex < CCharacterCreation::m_races.Count() ? CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex] : 0;
    ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(raceID);

    if (raceRec) {
        lua_pushstring(L, raceRec->m_hairCustomization);
        return 1;
    }

    lua_pushstring(L, "NORMAL");
    return 1;
}

int32_t Script_GetFacialHairCustomization(lua_State* L) {
    int32_t raceID = CCharacterCreation::m_raceIndex < CCharacterCreation::m_races.Count() ? CCharacterCreation::m_races.m_data[CCharacterCreation::m_raceIndex] : 0;
    ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(raceID);

    if (raceRec) {
        lua_pushstring(L, raceRec->m_facialHairCustomization[CCharacterCreation::m_character->m_data.preferences.m_sexID]);
        return 1;
    }

    lua_pushstring(L, "NORMAL");
    return 1;
}

static int32_t Script_GetSelectedRace(lua_State* L) {
    lua_pushnumber(L, CCharacterCreation::m_raceIndex + 1);
    return 1;
}

static int32_t Script_GetSelectedSex(lua_State* L) {
    lua_pushnumber(L, g_scriptSexIndex[CCharacterCreation::m_character->m_data.preferences.m_sexID]);
    return 1;
}

static int32_t Script_GetSelectedClass(lua_State* L) {
    int32_t classID = CCharacterCreation::m_selectedClassID;
    ChrClassesRec* classRec = g_chrClassesDB.GetRecord(classID);

    if (!classRec) {
        return 0;
    }

    lua_pushstring(L, Units::GetDisplayClassNameFromRecord(classRec, CCharacterCreation::m_character->m_data.preferences.m_sexID, nullptr));
    lua_pushstring(L, classRec->m_filename);

    int32_t index = 0;

    for (int32_t i = 0; i < g_chrClassesDB.GetNumRecords(); i++) {
        ChrClassesRec* rec = g_chrClassesDB.GetRecordByIndex(i);

        if (rec->m_ID == classID) {
            index = i;
        }
    }

    lua_pushnumber(L, index + 1);

    ROLE_FLAGS_8 roles = CGLookingForGroup::GetClassRoles(CCharacterCreation::m_selectedClassID);
    lua_pushboolean(L, roles & ROLE_FLAGS::TANK);
    lua_pushboolean(L, roles & ROLE_FLAGS::HEALER);
    lua_pushboolean(L, roles & ROLE_FLAGS::DAMAGER);
    return 6;
}

static int32_t Script_CycleCharCustomization(lua_State* L) {
    if (!lua_isnumber(L, 1) || !lua_isnumber(L, 2)) {
        luaL_error(L, "Usage: CycleCharCustomization(index, delta)");
        return 0;
    }

    CHAR_CUSTOMIZATION_TYPE type = static_cast<CHAR_CUSTOMIZATION_TYPE>(static_cast<int32_t>(lua_tonumber(L, 1)) - 1);
    int32_t delta = static_cast<int32_t>(lua_tonumber(L, 2));
    CCharacterCreation::CycleCharCustomization(type, delta);
    return 0;
}

static int32_t Script_GetCharacterCreateFacing(lua_State* L) {
    lua_pushnumber(L, CCharacterCreation::m_charFacing * RAD_TO_DEG);
    return 1;
}

static int32_t Script_SetCharacterCreateFacing(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SetCharacterCreateFacing(degrees)");
        return 0;
    }

    CCharacterCreation::SetCharacterFacing(lua_tonumber(L, 1) * DEG_TO_RAD);
    return 1;
}

static int32_t Script_CreateCharacter(lua_State* L) {
    if (lua_isstring(L, 1)) {
        lua_tolstring(L, 1, nullptr);
    }

    CCharacterCreation::CreateCharacter(lua_tolstring(L, 1, nullptr));
    return 0;
}

static int32_t Script_PaidChange_GetCurrentRaceIndex(lua_State* L) {
    lua_pushnumber(L, CCharacterCreation::GetExistingRaceIndex() + 1);
    return 1;
}

static int32_t Script_PaidChange_GetCurrentClassIndex(lua_State* L) {
    lua_pushnumber(L, CCharacterCreation::GetExistingClassIndex() + 1);
    return 1;
}

static int32_t Script_IsRaceClassValid(lua_State* L) {
    if (!lua_isnumber(L, 1) || !lua_isnumber(L, 2)) {
        luaL_error(L, "Usage: IsRaceClassValid(raceIndex, classIndex)");
        return 0;
    }

    uint32_t raceIndex = static_cast<uint32_t>(lua_tointeger(L, 1) - 1);
    int32_t classIndex = static_cast<int32_t>(lua_tointeger(L, 2) - 1);
    ChrClassesRec* classRec = g_chrClassesDB.GetRecordByIndex(classIndex);

    if (!classRec) {
        return 0;
    }

    int32_t classID = classRec->m_ID;
    int32_t raceID = raceIndex < CCharacterCreation::m_races.Count() ? CCharacterCreation::m_races.m_data[raceIndex] : 0;

    if (IsRaceClassValid(raceID, classID)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetCreateBackgroundModel(lua_State* L) {
    if (SFile::IsTrial()) {
        lua_pushstring(L, "CharacterSelect");
        return 1;
    }

    if (CCharacterCreation::m_selectedClassID == CLASS_DEATH_KNIGHT) {
        ChrClassesRec* classRec = g_chrClassesDB.GetRecord(CLASS_DEATH_KNIGHT);

        if (classRec) {
            lua_pushstring(L, classRec->m_filename);
            return 1;
        }
    } else {
        uint32_t raceID = CCharacterCreation::m_character->m_data.preferences.m_raceID;

        if (raceID == RACE_GNOME) {
            raceID = RACE_DWARF;
        } else if (raceID == RACE_TROLL) {
            raceID = RACE_ORC;
        }

        ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(raceID);

        if (raceRec) {
            lua_pushstring(L, raceRec->m_clientFileString);
            return 1;
        }
    }

    lua_pushstring(L, "");
    return 1;
}

static int32_t Script_GetAvailableRaces(lua_State* L) {
    uint32_t count = CCharacterCreation::m_races.Count();

    for (uint32_t i = 0; i < count; i++) {
        lua_pushstring(L, Units::GetDisplayRaceNameFromRecord(g_chrRacesDB.GetRecord(CCharacterCreation::m_races.m_data[i]), CCharacterCreation::m_character->m_data.preferences.m_sexID, nullptr));

        ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(CCharacterCreation::m_races.m_data[i]);
        lua_pushstring(L, raceRec ? raceRec->m_clientFileString : nullptr);

        raceRec = g_chrRacesDB.GetRecord(CCharacterCreation::m_races.m_data[i]);
        bool available = raceRec ? ClientServices::Connection()->m_accountExpansion >= raceRec->m_requiredExpansion : false;
        lua_pushnumber(L, available);
    }

    return 3 * count;
}

static int32_t Script_GetClassesForRace(lua_State* L) {
    uint32_t count = CCharacterCreation::m_classes.Count();

    for (uint32_t i = 0; i < count; i++) {
        ChrClassesRec* classRec = i < CCharacterCreation::m_classes.Count() ? CCharacterCreation::m_classes.m_data[i] : nullptr;
        const char* name = Units::GetDisplayClassNameFromRecord(classRec, CCharacterCreation::m_character->m_data.preferences.m_sexID, nullptr);
        bool available = ClientServices::Connection()->m_accountExpansion >= classRec->m_requiredExpansion;

        if (name) {
            lua_pushstring(L, name);
            lua_pushstring(L, classRec->m_filename);
            lua_pushnumber(L, available);
        } else {
            lua_pushnil(L);
            lua_pushnil(L);
            lua_pushnil(L);
        }
    }

    return 3 * count;
}

static int32_t Script_SetSelectedSex(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SetSelectedSex(index)");
        return 0;
    }

    lua_Integer sex = lua_tointeger(L, 1);

    for (uint32_t i = 0; i < 3; i++) {
        if (sex == g_scriptSexIndex[i]) {
            CCharacterCreation::SetSelectedSex(i);
        }
    }

    return 0;
}

static int32_t Script_SetSelectedClass(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SetSelectedClass(index)");
        return 0;
    }

    int32_t index = static_cast<int32_t>(lua_tonumber(L, 1)) - 1;
    ChrClassesRec* classRec = g_chrClassesDB.GetRecordByIndex(index);
    CCharacterCreation::SetSelectedClass(classRec->m_ID);
    return 0;
}

static int32_t Script_RandomizeCharCustomization(lua_State* L) {
    CCharacterCreation::RandomizeCharCustomization();
    return 0;
}

static int32_t Script_PaidChange_GetName(lua_State* L) {
    CharacterSelectionDisplay* display = CCharacterCreation::m_existingCharacterIndex >= 0 && CCharacterCreation::m_existingCharacterIndex < static_cast<int32_t>(CCharacterSelection::s_characterList.Count()) ? &CCharacterSelection::s_characterList[CCharacterCreation::m_existingCharacterIndex] : nullptr;

    if (display) {
        lua_pushstring(L, display->m_characterInfo.name);
        return 1;
    }

    lua_pushstring(L, nullptr);
    return 1;
}

static int32_t Script_ResetCharCustomize(lua_State* L) {
    CCharacterCreation::ResetCharCustomizeInfo();
    return 0;
}

static int32_t Script_SetSelectedRace(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SetSelectedRace(index)");
        return 0;
    }

    CCharacterCreation::SetSelectedRace(static_cast<uint32_t>(lua_tonumber(L, 1)) - 1);
    return 0;
}

static int32_t Script_UpdateCustomizationBackground(lua_State* L) {
    CCharacterCreation::SetSelectedRace(CCharacterCreation::m_raceIndex);
    return 0;
}

static int32_t Script_CustomizeExistingCharacter(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: CustomizeExistingCharacter(index)");
        return 0;
    }

    CCharacterCreation::SetToExistingCharacter(static_cast<uint32_t>(lua_tonumber(L, 1)) - 1);
    return 0;
}

static int32_t Script_PaidChange_GetPreviousRaceIndex(lua_State* L) {
    lua_pushnumber(L, 0.0);
    return 1;
}

static FrameScript_Method s_scriptFunctions[] = {
    { "SetCharCustomizeFrame", &Script_SetCharCustomizeFrame },
    { "SetCharCustomizeBackground", &Script_SetCharCustomizeBackground },
    { "ResetCharCustomize", &Script_ResetCharCustomize },
    { "GetNameForRace", &Script_GetNameForRace },
    { "GetFactionForRace", &Script_GetFactionForRace },
    { "GetAvailableRaces", &Script_GetAvailableRaces },
    { "GetAvailableClasses", &Script_GetAvailableClasses },
    { "GetClassesForRace", &Script_GetClassesForRace },
    { "GetHairCustomization", &Script_GetHairCustomization },
    { "GetFacialHairCustomization", &Script_GetFacialHairCustomization },
    { "GetSelectedRace", &Script_GetSelectedRace },
    { "GetSelectedSex", &Script_GetSelectedSex },
    { "GetSelectedClass", &Script_GetSelectedClass },
    { "SetSelectedRace", &Script_SetSelectedRace },
    { "SetSelectedSex", &Script_SetSelectedSex },
    { "SetSelectedClass", &Script_SetSelectedClass },
    { "UpdateCustomizationBackground", &Script_UpdateCustomizationBackground },
    { "UpdateCustomizationScene", &Script_UpdateCustomizationScene },
    { "CycleCharCustomization", &Script_CycleCharCustomization },
    { "RandomizeCharCustomization", &Script_RandomizeCharCustomization },
    { "GetCharacterCreateFacing", &Script_GetCharacterCreateFacing },
    { "SetCharacterCreateFacing", &Script_SetCharacterCreateFacing },
    { "GetRandomName", &Script_GetRandomName },
    { "CreateCharacter", &Script_CreateCharacter },
    { "CustomizeExistingCharacter", &Script_CustomizeExistingCharacter },
    { "PaidChange_GetPreviousRaceIndex", &Script_PaidChange_GetPreviousRaceIndex },
    { "PaidChange_GetCurrentRaceIndex", &Script_PaidChange_GetCurrentRaceIndex },
    { "PaidChange_GetCurrentClassIndex", &Script_PaidChange_GetCurrentClassIndex },
    { "PaidChange_GetName", &Script_PaidChange_GetName },
    { "IsRaceClassValid", &Script_IsRaceClassValid },
    { "IsRaceClassRestricted", &Script_IsRaceClassRestricted },
    { "GetCreateBackgroundModel", &Script_GetCreateBackgroundModel },
};

void CharacterCreateRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_scriptFunctions) / sizeof(s_scriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_scriptFunctions[i].name, s_scriptFunctions[i].method);
    }
}

void CharacterCreateUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_scriptFunctions) / sizeof(s_scriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_scriptFunctions[i].name);
    }
}
