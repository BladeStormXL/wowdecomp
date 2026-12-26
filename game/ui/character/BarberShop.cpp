#include "game/ui/character/BarberShop.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/data/dbc/tables.h"
#include "game/data/Types.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/framework/Types.h"
#include "engine/base/CDataStore.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ui/framework/GameUI.h"
#include "game/network/client-services/ClientServices.h"
#include "game/data/dbc/DBClient.h"
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/PlayerGuild.h"
#include "game/entities/players/PlayerItems.h"
#include "game/entities/players/PlayerLook.h"
#include "game/entities/players/PlayerStance.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/players/Player.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/appearance/Types.h"
#include "game/data/records/BarberShopStyleRec.h"
#include "game/entities/items/VisibleItem_C.h"
#include "game/entities/units/Unit.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/camera/Camera.h"
#include "game/spells/Spell_C.h"
#include "engine/models/M2Model.h"
#include "game/network/Types.h"
#include "engine/math/cmath.h"
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lua.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "engine/ui/xml/LoadXML.h"

uint8_t CGBarberShop::m_barberShopEnabled;

uint8_t CGBarberShop::m_helmHidden;

int32_t CGBarberShop::m_prevView = CGCamera::VIEW_THIRD_PERSON_D;

float CGBarberShop::m_minCameraDistance = 1.0f;

uint8_t CGBarberShop::m_initialized;

uint8_t CGBarberShop::m_resetPortrait;

STYLEREC* CGBarberShop::m_currentHairStyle;

STYLEREC* CGBarberShop::m_currentFacialStyle;

STYLEREC* CGBarberShop::m_currentSkinColor;

TSHashTable<USEABLESTYLE, HASHKEY_NONE> CGBarberShop::m_useableStyles;

float CGBarberShop::GetMinCameraDistance() {
    return CGBarberShop::m_minCameraDistance;
}

const BarberShopStyleRec* CGBarberShop::GetCurrentStyle(BARBER_SHOP_STYLE_TYPE type) {
    switch (type) {
        case BARBER_SHOP_HAIR_STYLE:
            return CGBarberShop::m_currentHairStyle->m_rec;
        case BARBER_SHOP_FACIAL_HAIR:
            return CGBarberShop::m_currentFacialStyle->m_rec;
        case BARBER_SHOP_SKIN_COLOR:
            return CGBarberShop::m_currentSkinColor->m_rec;
    }

    return nullptr;
}

void CGBarberShop::AppearanceApplied() {
    Script_SendUniqueSignal(SCRIPT_EVENT_BARBER_SHOP_APPEARANCE_APPLIED);
    CGBarberShop::m_resetPortrait = 1;
}

int32_t Packet_SMSG_BARBER_SHOP_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t result = CGBarberShop::APPLY_RESULT::BARBER_RESULT_NOT_READ;
    msg->Get(result);

    switch (result) {
        case CGBarberShop::APPLY_RESULT::BARBER_SUCCESS:
            FrameScript_SignalEvent(SCRIPT_EVENT_BARBER_SHOP_SUCCESS, nullptr);
            break;
        case CGBarberShop::APPLY_RESULT::BARBER_UI_NOT_ENOUGH_MONEY_1:
        case CGBarberShop::APPLY_RESULT::BARBER_UI_NOT_ENOUGH_MONEY_3:
            CGGameUI::DisplayError(ERR_NOT_ENOUGH_MONEY);
            break;
        case CGBarberShop::APPLY_RESULT::BARBER_UI_NOT_SITTING:
            CGGameUI::DisplayError(ERR_NOT_BARBER_SITTING);
            break;
        default:
            break;
    }

    return 1;
}

void CGBarberShop::Reset() {
    if (!CGBarberShop::m_barberShopEnabled) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player || !player.State().m_appearance->m_characterComponent) {
        return;
    }

    HASHKEY_NONE key;

    while (player.PlayerData().hairStyleID != CGBarberShop::m_currentHairStyle->m_rec->m_data) {
        STYLEREC* style = CGBarberShop::m_currentHairStyle;
        USEABLESTYLE* useable = CGBarberShop::m_useableStyles.Ptr(style->m_rec->m_type, key);
        STYLEREC* next = style->Next();

        if (!next) {
            next = useable->m_styles.Head();
        }

        CGBarberShop::m_currentHairStyle = next;
    }

    while (player.PlayerData().facialHairStyleID != CGBarberShop::m_currentFacialStyle->m_rec->m_data) {
        STYLEREC* style = CGBarberShop::m_currentFacialStyle;
        USEABLESTYLE* useable = CGBarberShop::m_useableStyles.Ptr(style->m_rec->m_type, key);
        STYLEREC* next = style->Next();

        if (!next) {
            next = useable->m_styles.Head();
        }

        CGBarberShop::m_currentFacialStyle = next;
    }

    CGBarberShop::ResetAppearance();
}

int32_t CGBarberShop::Packet_SMSG_ENABLE_BARBER_SHOP(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return 1;
    }

    CCharacterComponent* component = player.State().m_appearance->m_characterComponent;

    if (!component) {
        return 1;
    }

    if (!(player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM)) {
        if (Units::CanEquipItemsInThisForm(player)) {
            component->RemoveItemBySlot(INVSLOT_HEAD);
        }

        CGBarberShop::m_helmHidden = 1;
    }

    component->RemoveItemBySlot(INVSLOT_SHOULDER);
    VisibleItem_C* offhand = const_cast<VisibleItem_C*>(Players::GetVisibleItem(player, INVSLOT_OFFHAND));

    if (offhand->GetDisplayID() && offhand->GetInventoryType() == INVTYPE_SHIELD) {
        const CGUnitVirtualItem* ranged = Units::GetVirtualItem(player, VIRTUAL_MONSTER_SLOT_RANGED, false);

        if ((!ranged || (ranged->m_inventoryType != INVTYPE_RANGEDRIGHT && ranged->m_inventoryType != INVTYPE_THROWN)) && player.Fields().sheatheState == WEAPONMODE_RANGEDMODE) {
            CM2Model* attached = nullptr;

            for (CM2Model* child = player->m_worldModel->m_attachList; child; child = child->m_attachNext) {
                if (child->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_HANDL) {
                    child->m_refCount++;
                    attached = child;
                    attached->DetachFromParent();
                    break;
                }
            }

            CCharacterComponent::RemoveHandItem(attached, INVSLOT_OFFHAND, offhand->GetSheatheType(), offhand->GetInventoryType() == INVTYPE_SHIELD);

            if (attached) {
                attached->AttachToParent(attached, MODEL_ATTACHMENT_ID::ATTACH_HANDL, nullptr, 0);
                attached->Release();
            }
        } else {
            CM2Model* model = player->m_worldModel;
            CCharacterComponent::RemoveHandItem(model, INVSLOT_OFFHAND, offhand->GetSheatheType(), offhand->GetInventoryType() == INVTYPE_SHIELD);
        }
    }

    component->AddItemBySlot(INVSLOT_TABARD, 54559, 0);
    CGBarberShop::m_currentHairStyle = CGBarberShop::GetStyle(BARBER_SHOP_HAIR_STYLE, player.Fields().raceID, player.PlayerData().sex, player.PlayerData().hairStyleID);
    STORM_ASSERT(m_currentHairStyle);
    CGBarberShop::m_currentFacialStyle = CGBarberShop::GetStyle(BARBER_SHOP_FACIAL_HAIR, player.Fields().raceID, player.PlayerData().sex, player.PlayerData().facialHairStyleID);
    STORM_ASSERT(m_currentFacialStyle);
    CGBarberShop::m_currentSkinColor = CGBarberShop::GetStyle(BARBER_SHOP_SKIN_COLOR, player.Fields().raceID, player.PlayerData().sex, component->m_data.preferences.m_skinID);
    CGBarberShop::m_barberShopEnabled = 1;
    FrameScript_SignalEvent(SCRIPT_EVENT_BARBER_SHOP_OPEN, nullptr);
    CGBarberShop::m_minCameraDistance = 1.0f;
    M2SequenceInfo info;
    info.m_bounds.b = C3Vector();
    info.m_bounds.t = C3Vector();
    info.m_center = C3Vector();
    info.m_radius = 0.0f;
    CM2Model* model = player->m_worldModel;

    if (model && model->IsLoaded(0, 0)) {
        model->GetSequenceInfo(Units::GetCurrentTorsoAnimId(player), 0, info);
        CGBarberShop::m_minCameraDistance = info.m_radius;
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera) {
        CGBarberShop::m_prevView = camera->m_viewIndex;
        float distance;

        if (player.Fields().raceID == RACE_GNOME) {
            distance = CGBarberShop::m_minCameraDistance * 3.0f;
        } else {
            distance = CGBarberShop::m_minCameraDistance + CGBarberShop::m_minCameraDistance;
        }

        camera->BarberShopSetView(distance, PI, 0.0f);
    }

    return 1;
}

void CGBarberShop::SetNextBarberShopStyle(BARBER_SHOP_STYLE_TYPE type, bool backward) {
    if (!CGBarberShop::m_barberShopEnabled) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    CCharacterComponent* component = player.State().m_appearance->m_characterComponent;

    if (!component) {
        return;
    }

    switch (type) {
        case BARBER_SHOP_HAIR_STYLE:
            if (!backward) {
                component->SetNextHairStyle(COMPONENT_CONTEXT_1);
            } else {
                component->SetPrevHairStyle(COMPONENT_CONTEXT_1);
            }

            CGBarberShop::m_currentHairStyle = CGBarberShop::GetStyle(BARBER_SHOP_HAIR_STYLE, player.Fields().raceID, player.Fields().sex, component->m_data.preferences.m_hairStyleId);
            STORM_ASSERT(m_currentHairStyle);
            break;
        case BARBER_SHOP_HAIR_COLOR:
            if (!backward) {
                component->SetNextHairColor(COMPONENT_CONTEXT_1);
            } else {
                component->SetPrevHairColor(COMPONENT_CONTEXT_1);
            }

            break;
        case BARBER_SHOP_FACIAL_HAIR:
            if (!backward) {
                component->SetNextFacialFeature(COMPONENT_CONTEXT_1);
            } else {
                component->SetPrevFacialFeature(COMPONENT_CONTEXT_1);
            }

            CGBarberShop::m_currentFacialStyle = CGBarberShop::GetStyle(BARBER_SHOP_FACIAL_HAIR, player.Fields().raceID, player.Fields().sex, component->m_data.preferences.m_facialHairId);
            STORM_ASSERT(m_currentFacialStyle);
            break;
        case BARBER_SHOP_SKIN_COLOR:
            if (!backward) {
                component->SetNextSkin(COMPONENT_CONTEXT_1);
            } else {
                component->SetPrevSkin(COMPONENT_CONTEXT_1);
            }

            CGBarberShop::m_currentSkinColor = CGBarberShop::GetStyle(BARBER_SHOP_SKIN_COLOR, player.Fields().raceID, player.Fields().sex, component->m_data.preferences.m_skinID);
            break;
        default:
            break;
    }

    component->m_data.model2->IsDrawable(1, 1);
    component->RenderPrep(1);
}

void CGBarberShop::InitializeGame() {
    ClientServices::SetMessageHandler(SMSG_ENABLE_BARBER_SHOP, Packet_SMSG_ENABLE_BARBER_SHOP, nullptr);
    ClientServices::SetMessageHandler(SMSG_BARBER_SHOP_RESULT, Packet_SMSG_BARBER_SHOP_RESULT, nullptr);
    CGBarberShop::m_initialized = 0;
}

STYLEREC* CGBarberShop::GetStyle(BARBER_SHOP_STYLE_TYPE type, int32_t race, int32_t sex, int32_t data) {
    HASHKEY_NONE key;
    USEABLESTYLE* useable = CGBarberShop::m_useableStyles.Ptr(type, key);

    if (!useable) {
        return nullptr;
    }

    for (STYLEREC* style = useable->m_styles.Head(); !useable->m_styles.IsEnd(style); style = useable->m_styles.RawNext(style)) {
        const BarberShopStyleRec* rec = style->m_rec;

        if (rec->m_race == race && (rec->m_sex == sex || rec->m_sex == -1) && rec->m_data == data) {
            return style;
        }
    }

    return nullptr;
}

void CGBarberShop::EnterWorld() {
    if (CGBarberShop::m_initialized) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();
    int32_t race = player.Fields().raceID;
    int32_t sex = player.PlayerData().sex;

    for (int32_t i = 0; i < g_barberShopStyleDB.GetNumRecords(); i++) {
        BarberShopStyleRec* rec = g_barberShopStyleDB.GetRecordByIndex(i);

        if (!rec || rec->m_race != race || (rec->m_sex != sex && rec->m_sex != -1)) {
            continue;
        }

        HASHKEY_NONE key;
        USEABLESTYLE* useable = CGBarberShop::m_useableStyles.Ptr(rec->m_type, key);

        if (!useable) {
            useable = CGBarberShop::m_useableStyles.New(rec->m_type, key, 0, 0);
        }

        STYLEREC* style = useable->m_styles.NewNode(TSLIST_LINK_BEFORE, 0, 0);
        style->m_rec = rec;
    }

    CGBarberShop::m_currentHairStyle = CGBarberShop::GetStyle(BARBER_SHOP_HAIR_STYLE, player.Fields().raceID, player.PlayerData().sex, player.PlayerData().hairStyleID);
    CGBarberShop::m_currentFacialStyle = CGBarberShop::GetStyle(BARBER_SHOP_FACIAL_HAIR, player.Fields().raceID, player.PlayerData().sex, player.PlayerData().facialHairStyleID);
    CGBarberShop::m_currentSkinColor = CGBarberShop::GetStyle(BARBER_SHOP_SKIN_COLOR, player.Fields().raceID, player.PlayerData().sex, player.PlayerData().skinID);
}

void CGBarberShop::ResetAppearance() {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    CCharacterComponent* component = player.State().m_appearance->m_characterComponent;

    if (!component) {
        return;
    }

    component->SetHairStyle(player.PlayerData().hairStyleID, nullptr);
    component->SetHairColor(player.PlayerData().hairColorID, true, nullptr);
    component->SetBeardStyle(player.PlayerData().facialHairStyleID, true, nullptr);
    component->SetSkinColor(player.PlayerData().skinID, true, true, nullptr);
    component->m_data.model2->IsDrawable(1, 1);
}

bool CGBarberShop::IsCurrentStyle(BARBER_SHOP_STYLE_TYPE type) {
    Player player = ClntObjMgrGetActivePlayerObj();
    CCharacterComponent* component = player.State().m_appearance->m_characterComponent;

    if (!component) {
        return true;
    }

    switch (type) {
        case BARBER_SHOP_HAIR_STYLE:
            return player.PlayerData().hairStyleID == CGBarberShop::m_currentHairStyle->m_rec->m_data;
        case BARBER_SHOP_HAIR_COLOR:
            return player.PlayerData().hairColorID == component->m_data.preferences.m_hairColorId;
        case BARBER_SHOP_FACIAL_HAIR:
            return player.PlayerData().facialHairStyleID == CGBarberShop::m_currentFacialStyle->m_rec->m_data;
        case BARBER_SHOP_SKIN_COLOR:
            return player.PlayerData().skinID == component->m_data.preferences.m_skinID;
        default:
            return false;
    }
}

void CGBarberShop::DisableBarberShop() {
    if (!CGBarberShop::m_barberShopEnabled) {
        return;
    }

    CGBarberShop::m_barberShopEnabled = 0;
    FrameScript_SignalEvent(SCRIPT_EVENT_BARBER_SHOP_CLOSE, nullptr);
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera) {
        camera->SetView(CGBarberShop::m_prevView, CGCamera::VIEW_BLEND_SMOOTH, CGCamera::VIEW_TRANSITION_NONE);
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    Players::ChangeStandState(player, UNIT_STANDING);
    CCharacterComponent* component = player.State().m_appearance->m_characterComponent;

    if (!component || player.Fields().unitFieldDisplayid != player.Fields().unitFieldNativedisplayid) {
        return;
    }

    CGBarberShop::ResetAppearance();

    if (CGBarberShop::m_helmHidden) {
        VisibleItem_C* head = const_cast<VisibleItem_C*>(Players::GetVisibleItem(player, INVSLOT_HEAD));

        if (head && head->GetDisplayID() && Units::CanEquipItemsInThisForm(player)) {
            component->AddItemBySlot(INVSLOT_HEAD, head->GetDisplayID(), 0);
        }

        CGBarberShop::m_helmHidden = 0;
    }

    VisibleItem_C* shoulder = const_cast<VisibleItem_C*>(Players::GetVisibleItem(player, INVSLOT_SHOULDER));

    if (shoulder->GetDisplayID()) {
        component->AddItemBySlot(INVSLOT_SHOULDER, shoulder->GetDisplayID(), 0);
    }

    VisibleItem_C* offhand = const_cast<VisibleItem_C*>(Players::GetVisibleItem(player, INVSLOT_OFFHAND));

    if (offhand->GetDisplayID() && offhand->GetInventoryType() == INVTYPE_SHIELD) {
        Players::EquipVisibleItem(player, offhand, INVSLOT_OFFHAND);
    }

    VisibleItem_C* tabard = const_cast<VisibleItem_C*>(Players::GetVisibleItem(player, INVSLOT_TABARD));

    if (tabard && tabard->GetDisplayID()) {
        Players::LoadGuildTextures(player, tabard->GetDisplayID());
    } else {
        component->RemoveItemBySlot(INVSLOT_TABARD);
    }

    if (CGBarberShop::m_resetPortrait) {
        WOWGUID guid = ClntObjMgrGetActivePlayer();
        CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_ALL);
        CGBarberShop::m_resetPortrait = 0;
    }
}

int32_t CGBarberShop::GetTotalCost() {
    if (!CGBarberShop::m_barberShopEnabled) {
        return 0;
    }

    int32_t cost = 0;
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player.State().m_appearance->m_characterComponent) {
        return 0;
    }

    float base = GetGameTableValue(GAME_TABLE_BARBER_SHOP_COST_BASE, player.Fields().unitFieldLevel - 1, 0);
    int32_t baseCost = static_cast<int32_t>(base);

    if (!CGBarberShop::IsCurrentStyle(BARBER_SHOP_HAIR_STYLE)) {
        float value = baseCost * CGBarberShop::m_currentHairStyle->m_rec->m_costModifier;
        cost = static_cast<int32_t>(value);
    } else if (!CGBarberShop::IsCurrentStyle(BARBER_SHOP_HAIR_COLOR)) {
        float value = baseCost * 0.5f;
        cost = static_cast<int32_t>(value);
    }

    if (!CGBarberShop::IsCurrentStyle(BARBER_SHOP_FACIAL_HAIR)) {
        float value = baseCost * CGBarberShop::m_currentFacialStyle->m_rec->m_costModifier;
        cost += static_cast<int32_t>(value);
    }

    if (!CGBarberShop::IsCurrentStyle(BARBER_SHOP_SKIN_COLOR)) {
        float value = baseCost * CGBarberShop::m_currentSkinColor->m_rec->m_costModifier;
        cost += static_cast<int32_t>(value);
    }

    return cost;
}

void CGBarberShop::ApplyAppearanceChange() {
    if (!CGBarberShop::m_barberShopEnabled) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    CCharacterComponent* component = player.State().m_appearance->m_characterComponent;

    if (!component) {
        return;
    }

    if (player.PlayerData().hairColorID == component->m_data.preferences.m_hairColorId && player.PlayerData().hairStyleID == CGBarberShop::m_currentHairStyle->m_rec->m_data && player.PlayerData().facialHairStyleID == CGBarberShop::m_currentFacialStyle->m_rec->m_data && (!CGBarberShop::m_currentSkinColor || player.PlayerData().skinID == CGBarberShop::m_currentSkinColor->m_rec->m_data)) {
        return;
    }

    uint32_t coinage = Players::GetCoinage(player);

    if (static_cast<uint32_t>(CGBarberShop::GetTotalCost()) > coinage) {
        CGGameUI::DisplayError(ERR_NOT_ENOUGH_MONEY);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_ALTER_APPEARANCE));
    msg.Put(static_cast<uint32_t>(CGBarberShop::m_currentHairStyle->m_rec->m_id));
    msg.Put(static_cast<uint32_t>(component->m_data.preferences.m_hairColorId));
    msg.Put(static_cast<uint32_t>(CGBarberShop::m_currentFacialStyle->m_rec->m_id));

    if (CGBarberShop::m_currentSkinColor) {
        msg.Put(static_cast<uint32_t>(CGBarberShop::m_currentSkinColor->m_rec->m_id));
    } else {
        msg.Put(static_cast<uint32_t>(0));
    }

    msg.Finalize();
    ClientServices::SendPacket(&msg);
}

void CGBarberShop::ShutdownGame() {
    CGBarberShop::m_initialized = 0;
    CGBarberShop::m_useableStyles.InternalClear(0);
    ClientServices::ClearMessageHandler(SMSG_ENABLE_BARBER_SHOP);
    ClientServices::ClearMessageHandler(SMSG_BARBER_SHOP_RESULT);
}

USEABLESTYLE::~USEABLESTYLE() {
    this->m_styles.Clear();
}

static int32_t Script_CanAlterSkin(lua_State* L) {
    lua_pushboolean(L, CGBarberShop::HasSkinColorStyle());
    return 1;
}

static int32_t Script_GetBarberShopStyleInfo(lua_State* L) {
    if (!CGBarberShop::IsEnabled()) {
        return 0;
    }

    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetBarberShopInfo(type)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;

    if (index > BARBER_SHOP_SKIN_COLOR) {
        return 0;
    }

    if (index == BARBER_SHOP_SKIN_COLOR && !CGBarberShop::HasSkinColorStyle()) {
        return 0;
    }

    int32_t cost;

    if (index == BARBER_SHOP_HAIR_COLOR) {
        lua_pushnil(L);
        lua_pushnil(L);
        float value = GetGameTableValue(GAME_TABLE_BARBER_SHOP_COST_BASE, ClntObjMgrGetActivePlayerObj().Fields().unitFieldLevel - 1, 0) * 0.5f;
        cost = static_cast<int32_t>(value);
    } else {
        const BarberShopStyleRec* style = CGBarberShop::GetCurrentStyle(static_cast<BARBER_SHOP_STYLE_TYPE>(index));
        lua_pushstring(L, style->m_displayName);
        lua_pushstring(L, style->m_description);
        float value = GetGameTableValue(GAME_TABLE_BARBER_SHOP_COST_BASE, ClntObjMgrGetActivePlayerObj().Fields().unitFieldLevel - 1, 0) * style->m_costModifier;
        cost = static_cast<int32_t>(value);
    }

    lua_pushinteger(L, cost);

    if (CGBarberShop::IsCurrentStyle(static_cast<BARBER_SHOP_STYLE_TYPE>(index))) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 4;
}

static int32_t Script_GetBarberShopTotalCost(lua_State* L) {
    lua_pushinteger(L, CGBarberShop::GetTotalCost());
    return 1;
}

static int32_t Script_CancelBarberShop(lua_State* L) {
    CGBarberShop::DisableBarberShop();
    return 0;
}

static int32_t Script_ApplyBarberShopStyle(lua_State* L) {
    CGBarberShop::ApplyAppearanceChange();
    return 0;
}

static int32_t Script_BarberShopReset(lua_State* L) {
    CGBarberShop::Reset();
    return 1;
}

static int32_t Script_SetNextBarberShopStyle(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SetNextBarberShopStyle(type[, backward])");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;

    if (index <= BARBER_SHOP_SKIN_COLOR && (index != BARBER_SHOP_SKIN_COLOR || CGBarberShop::HasSkinColorStyle())) {
        bool backward = StringToBOOL(L, 2, 0) != 0;
        CGBarberShop::SetNextBarberShopStyle(static_cast<BARBER_SHOP_STYLE_TYPE>(index), backward);
    }

    return 0;
}

static int32_t Script_GetHairCustomization(lua_State* L) {
    lua_pushstring(L, Players::GetHairCustomizationName());
    return 1;
}

static int32_t Script_GetFacialHairCustomization(lua_State* L) {
    lua_pushstring(L, Players::GetFacialHairCustomizationName());
    return 1;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "GetBarberShopStyleInfo", &Script_GetBarberShopStyleInfo },
    { "SetNextBarberShopStyle", &Script_SetNextBarberShopStyle },
    { "GetBarberShopTotalCost", &Script_GetBarberShopTotalCost },
    { "ApplyBarberShopStyle", &Script_ApplyBarberShopStyle },
    { "CancelBarberShop", &Script_CancelBarberShop },
    { "GetHairCustomization", &Script_GetHairCustomization },
    { "GetFacialHairCustomization", &Script_GetFacialHairCustomization },
    { "BarberShopReset", &Script_BarberShopReset },
    { "CanAlterSkin", &Script_CanAlterSkin },
};

void CGBarberShop::RegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void CGBarberShop::UnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
