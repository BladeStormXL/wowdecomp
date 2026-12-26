#include "game/entities/players/PlayerLook.h"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/math/C3Vector.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/models/M2Model.h"
#include "engine/services/SysMessage.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/ItemRec.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/items/VisibleItem_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerBehaviour.h"
#include "game/entities/players/PlayerCombat.h"
#include "game/entities/players/PlayerGuild.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/abilities/TalentInfo.h"
#include "game/ui/abilities/TradeSkillFrame.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/character/PaperDollInfoFrame.h"
#include "game/ui/framework/GameUI.h"

InspectData* Players::s_inspectData;

static InspectItem s_emptyInspectItem;

uint32_t GetDisplayIdFromRaceAndGender(uint32_t race, uint32_t sex) {
    STORM_ASSERT_FATAL(sex < UNITSEX_LAST);

    ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(race);

    if (!raceRec) {
        return 0;
    }

    switch (sex) {
        case UNITSEX_MALE: {
            return raceRec->m_MaleDisplayId;
        }

        case UNITSEX_FEMALE: {
            return raceRec->m_FemaleDisplayId;
        }

        default: {
            return 0;
        }
    }
}

const CreatureModelRow* GetModelDataRec(uint32_t race, uint32_t sex) {
    STORM_ASSERT_FATAL(sex < UNITSEX_LAST);

    uint32_t displayID = GetDisplayIdFromRaceAndGender(race, sex);

    if (!displayID) {
        return nullptr;
    }

    const CreatureDisplayRow* displayRec = CreatureLooks::FindDisplay(displayID);

    if (!displayRec) {
        DebugLog("Error, unknown displayInfo %d specified for player race %d sex %d!", displayID, race, sex);
    }

    const CreatureModelRow* modelRec = CreatureLooks::ModelOf(*displayRec);

    if (!modelRec) {
        DebugLog("Error, unknown model record %d specified for player race %d sex %d!", displayRec->modelId, race, sex);
    }

    return modelRec;
}

const char* Players::GetHairCustomizationName() {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        ChrRacesRec* rec = g_chrRacesDB.GetRecord(player.Fields().raceID);

        if (rec) {
            return rec->m_hairCustomization;
        }
    }

    return "NORMAL";
}

const char* Players::GetFacialHairCustomizationName() {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        ChrRacesRec* rec = g_chrRacesDB.GetRecord(player.Fields().raceID);

        if (rec) {
            return rec->m_facialHairCustomization[player.PlayerData().sex];
        }
    }

    return "NORMAL";
}

InspectItem* Players::GetInspectedItem(Player player, int32_t slot) {
    if (Players::s_inspectData && Players::s_inspectData->m_guid == player->m_obj->m_guid) {
        if (slot < 0) {
            return nullptr;
        }

        if (static_cast<uint32_t>(slot) < 19) {
            return &Players::s_inspectData->m_items[slot];
        }
    }

    if (slot < 0 || static_cast<uint32_t>(slot) >= 19) {
        return nullptr;
    }

    VisibleItem_C* visible = &player.PlayerData().playerVisibleItems[slot];

    if (!visible) {
        return nullptr;
    }

    memset(&s_emptyInspectItem, 0, sizeof(s_emptyInspectItem));
    s_emptyInspectItem.m_itemId = abs(visible->m_itemId);
    s_emptyInspectItem.m_enchants[0] = visible->m_enchantment[0];
    s_emptyInspectItem.m_enchants[1] = visible->m_enchantment[1];

    if (visible->m_itemId <= 0) {
        s_emptyInspectItem.m_flags |= InspectItem::FLAGS::USABLE;
    }

    return &s_emptyInspectItem;
}

void Players::HideHelm(Player player) {
    if (Units::CanEquipItemsInThisForm(player) && player.State().m_appearance->m_characterComponent) {
        player.State().m_appearance->m_characterComponent->RemoveItemBySlot(INVSLOT_HEAD);
    }

    if (!(player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) && Units::IsActivePlayer(player)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SHOWING_HELM));
        msg.Put(static_cast<uint8_t>(0));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    Units::ApplyComponentItemsFromEffects(player);
}

void Players::HideCloak(Player player) {
    if (Units::CanEquipItemsInThisForm(player) && player.State().m_appearance->m_characterComponent) {
        player.State().m_appearance->m_characterComponent->RemoveItemBySlot(INVSLOT_BACK);
    }

    if (!(player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_CLOAK) && Units::IsActivePlayer(player)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SHOWING_CLOAK));
        msg.Put(static_cast<uint8_t>(0));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }
}

static void ReadInspectItems(CDataStore* msg) {
    if (!Players::s_inspectData) {
        return;
    }

    memset(Players::s_inspectData->m_items, 0, sizeof(Players::s_inspectData->m_items));
    uint32_t mask = 0;
    msg->Get(mask);

    for (uint32_t i = EQUIPPED_FIRST; i <= EQUIPPED_LAST; i++, mask >>= 1) {
        if (!(mask & 1)) {
            continue;
        }

        InspectItem* item = &Players::s_inspectData->m_items[i];
        int32_t itemId = 0;
        msg->Get(reinterpret_cast<uint32_t&>(itemId));

        if (itemId < 0) {
            item->m_flags |= InspectItem::FLAGS::USABLE;
            itemId = -itemId;
        }

        item->m_itemId = itemId;
        uint16_t enchantMask = 0;
        msg->Get(enchantMask);
        // The mask has 16 bits and an item fewer places: the enchants past them are read and dropped.
        for (uint32_t bits = enchantMask, place = 0; bits; bits >>= 1, place++) {
            if (bits & 1) {
                uint16_t enchantId = 0;
                msg->Get(enchantId);

                if (place < std::size(item->m_enchants)) {
                    item->m_enchants[place] = enchantId;
                }
            }
        }

        uint16_t randomPropertiesId = 0;
        msg->Get(randomPropertiesId);
        item->m_randomPropertiesId = randomPropertiesId;
        SmartGUID creator;
        *msg >> creator;
        item->m_creator = creator;
        uint32_t seed = 0;
        msg->Get(seed);
        item->m_propertySeed = seed;
    }
}

int32_t Packet_SMSG_INSPECT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;

    if (guid == CGCharacterInfo::m_inspectTarget) {
        ReadInspectItems(msg);
    } else {
        msg->m_read = msg->m_size;
    }

    return 1;
}

int32_t Packet_SMSG_INSPECT_TALENT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;

    if (guid == CGCharacterInfo::m_inspectTarget) {
        CGTalentInfo_Inspect::UpdateTalentData(msg);
        FrameScript_SignalEvent(SCRIPT_EVENT_INSPECT_TALENT_READY, nullptr);

        if (!Players::s_inspectData) {
            Players::s_inspectData = static_cast<InspectData*>(SMemAlloc(sizeof(InspectData), __FILE__, __LINE__, 0));
        }

        Players::s_inspectData->m_guid = guid;
        ReadInspectItems(msg);
    }

    return 1;
}

void Players::UpdateObjComponentVisualsSlot(Player player, const VisibleItem_C* item, int32_t slot) {
    VIRTUAL_MONSTER_SLOT hand;

    if (slot == INVSLOT_MAINHAND) {
        hand = VIRTUAL_MONSTER_SLOT_MAINHAND;
    } else if (slot == INVSLOT_OFFHAND) {
        hand = VIRTUAL_MONSTER_SLOT_OFFHAND;
    } else {
        return;
    }

    const CGUnitVirtualItem* virtualItem = Units::GetVirtualItem(player, hand, false);

    if (!virtualItem) {
        return;
    }

    SHEATHE_TYPE sheatheType = static_cast<SHEATHE_TYPE>(virtualItem->m_sheatheType);

    if (player.State().m_appearance->m_sheatheState) {
        if (slot == INVSLOT_MAINHAND) {
            Players::UpdateObjComponentVisuals(player, item, CCharacterComponent::GetSheatheLink(sheatheType, true));
            Players::UpdateObjComponentVisuals(player, item, MODEL_ATTACHMENT_ID::ATTACH_HANDR);
        } else if (const_cast<VisibleItem_C*>(item)->GetInventoryType() == INVTYPE_SHIELD) {
            Players::UpdateObjComponentVisuals(player, item, MODEL_ATTACHMENT_ID::ATTACH_SHIELD);
        } else {
            Players::UpdateObjComponentVisuals(player, item, CCharacterComponent::GetSheatheLink(sheatheType, false));
            Players::UpdateObjComponentVisuals(player, item, MODEL_ATTACHMENT_ID::ATTACH_HANDL);
        }
    } else {
        MODEL_ATTACHMENT_ID link = CCharacterComponent::GetSheatheLink(sheatheType, slot == INVSLOT_MAINHAND);
        Players::UpdateObjComponentVisuals(player, item, slot == INVSLOT_MAINHAND ? MODEL_ATTACHMENT_ID::ATTACH_HANDR : MODEL_ATTACHMENT_ID::ATTACH_HANDL);
        Players::UpdateObjComponentVisuals(player, item, link);
    }
}

uint32_t Players::GetEquippedItemDisplayId(Player player) {
    int32_t ammo = Units::IsActivePlayer(player) ? player.PlayerData().m_playerAmmoId : 0;
    ItemRec* rec = g_itemDB.GetRecord(ammo);
    return rec ? rec->m_displayInfoID : 0;
}

void Players::EquipVisibleItem(Player player, const VisibleItem_C* item, int32_t slot) {
    if (!item || !abs(item->m_itemId) || static_cast<int32_t>(const_cast<VisibleItem_C*>(item)->GetDisplayID()) <= 0) {
        return;
    }

    switch (slot) {
        case INVSLOT_MAINHAND:
            Units::AddHandItem(player, 0);
            Units::SetWeaponTrail(player, player->m_worldModel, 0);
            return;

        case INVSLOT_OFFHAND:
            Units::AddHandItem(player, 1);
            Units::SetWeaponTrail(player, player->m_worldModel, 1);
            return;

        case INVSLOT_RANGED:
            Units::AddHandItem(player, 2);
            Units::SetWeaponTrail(player, player->m_worldModel, 2);
            return;

        default:
            break;
    }

    if (!player.State().m_appearance->m_characterComponent || !Units::CanEquipItemsInThisForm(player) || (Players::IsXRayVisionActive() && Units::UsesNpcBakedTexture(player))) {
        return;
    }

    if (slot == INVSLOT_TABARD) {
        Players::LoadGuildTextures(player, const_cast<VisibleItem_C*>(item)->GetDisplayID());
        return;
    }

    if ((slot == INVSLOT_HEAD && (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM)) || (slot == INVSLOT_BACK && (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_CLOAK))) {
        return;
    }

    player.State().m_appearance->m_characterComponent->AddItemBySlot(static_cast<INVENTORY_SLOTS>(slot), const_cast<VisibleItem_C*>(item)->GetDisplayID(), 0);
}

int32_t Players::RefreshVisibleItems(Player player) {
    if (!Units::CanEquipItemsInThisForm(player)) {
        return 0;
    }

    if (!player->GetBag()) {
        return 1;
    }

    for (uint32_t slot = 0; slot <= EQUIPPED_LAST; slot++) {
        VisibleItem_C* item = &player.PlayerData().playerVisibleItems[slot];

        if (abs(item->m_itemId) && item->m_itemId <= 0) {
            switch (slot) {
                case INVSLOT_MAINHAND:
                    if (player.State().m_appearance->m_sheatheState <= WEAPONMODE_NORMALMODE) {
                        CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_MAINHAND, SHEATHE_NONE, false);
                    }

                    break;

                case INVSLOT_OFFHAND:
                    if (player.State().m_appearance->m_sheatheState <= WEAPONMODE_NORMALMODE) {
                        CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_OFFHAND, SHEATHE_NONE, false);
                        CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_OFFHAND, SHEATHE_NONE, true);
                    }

                    break;

                case INVSLOT_RANGED:
                    if (player.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE || !player.State().m_appearance->m_sheatheState) {
                        CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_RANGED, SHEATHE_NONE, false);
                    }

                    if (player.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
                        CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_OFFHAND, SHEATHE_NONE, false);
                        CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_MAINHAND, SHEATHE_NONE, false);
                    }

                    break;

                default:
                    if (player.State().m_appearance->m_characterComponent) {
                        player.State().m_appearance->m_characterComponent->RemoveItemBySlot(static_cast<INVENTORY_SLOTS>(slot));
                    }

                    break;
            }
        }

        Players::EquipVisibleItem(player, item, slot);

        if (!item->m_itemId && slot == INVSLOT_MAINHAND) {
            CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_MAINHAND, SHEATHE_NONE, false);
            CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_MAINHAND, SHEATHE_MAINHAND, false);
            CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_MAINHAND, SHEATHE_BACK, false);
            CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_MAINHAND, SHEATHE_HIP, false);
        }
    }

    return 1;
}

void Players::ShowHelm(Player player) {
    VisibleItem_C* head = &player.PlayerData().playerVisibleItems[INVSLOT_HEAD];

    if (head && head->GetDisplayID() && Units::CanEquipItemsInThisForm(player) && player.State().m_appearance->m_characterComponent) {
        player.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_HEAD, head->GetDisplayID(), 0);
    }

    if ((player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) && Units::IsActivePlayer(player)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SHOWING_HELM));
        msg.Put(static_cast<uint8_t>(1));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    Units::ApplyComponentItemsFromEffects(player);
}

void Players::ShowCloak(Player player) {
    VisibleItem_C* back = &player.PlayerData().playerVisibleItems[INVSLOT_BACK];

    if (back && back->GetDisplayID() && Units::CanEquipItemsInThisForm(player) && player.State().m_appearance->m_characterComponent) {
        player.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_BACK, back->GetDisplayID(), 0);
    }

    if ((player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_CLOAK) && Units::IsActivePlayer(player)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SHOWING_CLOAK));
        msg.Put(static_cast<uint8_t>(1));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }
}

void Players::UpdateHandItemVisual(Player player, MODEL_ATTACHMENT_ID link, int32_t hand) {
    uint32_t slot;

    if (hand == 0) {
        slot = 15;
    } else if (hand == 1) {
        slot = 16;
    } else {
        return;
    }

    VisibleItem_C* item = &player.PlayerData().playerVisibleItems[slot];

    if (item && abs(item->m_itemId)) {
        Players::UpdateObjComponentVisuals(player, item, link);
    }
}

void Players::UpdateInventoryComponent(Player player, INVENTORY_SLOTS slot, const VisibleItem_C* oldItem) {
    VisibleItem_C* item = nullptr;

    if (!oldItem || slot > EQUIPPED_LAST || !(item = &player.PlayerData().playerVisibleItems[slot])) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    VisibleItem_C* old = const_cast<VisibleItem_C*>(oldItem);

    if (abs(old->m_itemId) == abs(item->m_itemId) && (old->m_itemId > 0) == (item->m_itemId > 0)) {
        Players::UpdateObjComponentVisualsSlot(player, item, slot);
        return;
    }

    CGTradeSkillInfo::RefreshList(0);
    CGCharacterInfo::UpdateInventoryAlerts();

    if (Units::IsActivePlayer(player)) {
        CGActionBar::UpdateUsable();
        CGActionBar::UpdateItem(abs(old->m_itemId));
        CGActionBar::UpdateItem(abs(item->m_itemId));

        switch (slot) {
            case INVSLOT_MAINHAND:
                SignalPlayerAttackEvent(0);
                CGSpellBook::UpdateSpells(0, 0, 0);
                break;

            case INVSLOT_OFFHAND:
                SignalPlayerAttackEvent(1);
                break;

            case INVSLOT_RANGED:
                FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_RANGED_ATTACK_POWER, "%s", "player");
                CGSpellBook::UpdateSpells(0, 0, 0);
                break;

            default:
                break;
        }
    }

    const CGUnitVirtualItem* rangedItem = Units::GetVirtualItem(player, VIRTUAL_MONSTER_SLOT_RANGED, false);
    bool thrown = rangedItem && (rangedItem->m_inventoryType == INVTYPE_RANGEDRIGHT || rangedItem->m_inventoryType == INVTYPE_THROWN);
    CM2Model* detached = nullptr;

    switch (slot) {
        case INVSLOT_MAINHAND:
            Units::ClearWeaponTrail(player, 0);

            if (!thrown || player.State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE) {
                CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_MAINHAND, old->GetSheatheType(), false);
                break;
            }

            for (CM2Model* attached = player->m_worldModel->m_attachList; attached; attached = attached->m_attachNext) {
                if (attached->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_HANDR) {
                    attached->m_refCount++;
                    detached = attached;
                    attached->DetachFromParent();
                    break;
                }
            }

            CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_MAINHAND, old->GetSheatheType(), false);

            if (detached) {
                detached->AttachToParent(player->m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_HANDR, nullptr, 0);
                detached->Release();
            }

            break;

        case INVSLOT_OFFHAND:
            Units::ClearWeaponTrail(player, 1);

            if (thrown || player.State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE) {
                CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_OFFHAND, old->GetSheatheType(), old->GetInventoryType() == INVTYPE_SHIELD);
                break;
            }

            for (CM2Model* attached = player->m_worldModel->m_attachList; attached; attached = attached->m_attachNext) {
                if (attached->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_HANDL) {
                    attached->m_refCount++;
                    detached = attached;
                    attached->DetachFromParent();
                    break;
                }
            }

            CCharacterComponent::RemoveHandItem(player->m_worldModel, INVSLOT_OFFHAND, old->GetSheatheType(), old->GetInventoryType() == INVTYPE_SHIELD);

            if (detached) {
                detached->AttachToParent(player->m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_HANDL, nullptr, 0);
                detached->Release();
            }

            break;

        case INVSLOT_RANGED:
            if (player.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
                uint32_t inventoryType = old->GetInventoryType();
                player->m_worldModel->DetachAllChildrenById(inventoryType == INVTYPE_RANGEDRIGHT || inventoryType == INVTYPE_THROWN ? MODEL_ATTACHMENT_ID::ATTACH_HANDR : MODEL_ATTACHMENT_ID::ATTACH_HANDL);
            }

            if (player.State().m_appearance->m_characterComponent) {
                player.State().m_appearance->m_characterComponent->RemoveItem(ITEMSLOT_11);
            }

            if (!player.State().m_appearance->m_rangedWeaponModel) {
                goto applyEffects;
            }

            if (player.State().m_appearance->m_sheatheState != WEAPONMODE_RANGEDMODE) {
                if (player.State().m_appearance->m_rangedWeaponModel->m_attachParent) {
                    player.State().m_appearance->m_rangedWeaponModel->DetachFromParent();
                }

                player.State().m_appearance->m_rangedWeaponModel->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_20;
                player.State().m_appearance->m_rangedWeaponModel->m_drawCallback = nullptr;
                player.State().m_appearance->m_rangedWeaponModel->m_drawArg = nullptr;
                player.State().m_appearance->m_rangedWeaponModel->Release();
                player.State().m_appearance->m_rangedWeaponModel = nullptr;
                goto applyEffects;
            }

            break;

        default:
            if (Units::CanEquipItemsInThisForm(player) && player.State().m_appearance->m_characterComponent) {
                player.State().m_appearance->m_characterComponent->RemoveItemBySlot(slot);
            }

            break;
    }

    Players::EquipVisibleItem(player, item, slot);

applyEffects:
    Units::ApplyComponentItemsFromEffects(player);

    if (player.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE && slot == INVSLOT_RANGED) {
        Units::SetSheatheState(player, WEAPONMODE_RANGEDMODE, FALSE, FALSE);
        Units::UpdateBaseAnimation(player, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }

    CGGameUI::UnitModelUpdate(player->m_obj->m_guid, UI_MODEL_UPDATE_ALL);
}

int32_t Players::UpdateMountedCollisionBox(Player player, float mountHeight, BOOL force) {
    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(player.Fields().unitFieldNativedisplayid);
    const CreatureModelRow* modelData = displayInfo ? CreatureLooks::ModelOf(*displayInfo) : nullptr;

    if (!modelData) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    float modelScale;
    float scale = Units::GetScaledModelScale(player, displayInfo, modelData, &modelScale);
    float height = player.State().m_mountScale * mountHeight + modelData->collisionHeight * 0.5f;

    if (height <= modelData->collisionHeight) {
        height = modelData->collisionHeight;
    } else if (!force && Units::IsActivePlayer(player)) {
        C3Vector position = player->GetPosition();
        CAaBox box(position);
        box.b.z = player.State().m_movement->m_collisionHeight + box.b.z;
        box.t.z = height * scale + box.t.z;
        box.b.x = box.b.x - player.State().m_movement->m_collisionRadius;
        box.t.x = box.t.x + player.State().m_movement->m_collisionRadius;
        box.b.y = box.b.y - player.State().m_movement->m_collisionRadius;
        box.t.y = box.t.y + player.State().m_movement->m_collisionRadius;

        if (player.State().m_movement->CollisionBoxDoesntFit(box)) {
            return 0;
        }
    }

    player.State().m_movement->SetCollisionBox(player.State().m_movement->m_collisionRadius + player.State().m_movement->m_collisionRadius, height, scale, modelScale, force);

    return 1;
}

int32_t Players::UpdateUnitCollisionBox(Player player, int32_t skipFitCheck, BOOL force) {
    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(player.Fields().unitFieldNativedisplayid);
    const CreatureModelRow* modelData = displayInfo ? CreatureLooks::ModelOf(*displayInfo) : nullptr;

    if (!modelData) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    float modelScale;
    float scale = Units::GetScaledModelScale(player, displayInfo, modelData, &modelScale);

    if (fabsf(modelData->collisionWidth) < 0.00000095367432f || fabsf(modelData->collisionHeight) < 0.00000095367432f) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_MODELS, "NOCOLLISIONBOX|%s", modelData->modelName);
        return 1;
    }

    if (CMath::fequal(scale, 0.0f)) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "ZEROSCALEUNIT|%d|%s", player->m_obj->m_entryID, Units::GetUnitName(player, nullptr, 1));
        return 1;
    }

    if (modelData->collisionWidth + 0.00000011920929f < 0.4167f) {
        SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "CreatureModelData record %d (%s) collision width is too small.", displayInfo->modelId, modelData->modelName);
    }

    if (!skipFitCheck && Units::IsActivePlayer(player) && player.State().m_movement->CollisionBoxDoesntFit(modelData->collisionWidth, modelData->collisionHeight, scale)) {
        return 0;
    }

    player.State().m_movement->SetCollisionBox(modelData->collisionWidth, modelData->collisionHeight, scale, modelScale, force);
    return 1;
}

const CGUnitVirtualItem* PlayerBase::GetVirtualItem(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, bool ignoreDisarm) {
    Player player = Player::Of(object);

    VisibleItem_C* item = nullptr;

    if (slot == VIRTUAL_MONSTER_SLOT_MAINHAND) {
        if (!ignoreDisarm && Units::IsDisarmed(player, 0)) {
            return nullptr;
        }

        item = &player.PlayerData().playerVisibleItems[INVSLOT_MAINHAND];
    } else if (slot == VIRTUAL_MONSTER_SLOT_OFFHAND) {
        if (!ignoreDisarm && Units::IsDisarmed(player, 1)) {
            return nullptr;
        }

        item = &player.PlayerData().playerVisibleItems[INVSLOT_OFFHAND];
    } else if (slot == VIRTUAL_MONSTER_SLOT_RANGED) {
        if (!ignoreDisarm && (player.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_RANGED)) {
            return nullptr;
        }

        item = &player.PlayerData().playerVisibleItems[INVSLOT_RANGED];
    }

    if ((ignoreDisarm || (item && item->m_itemId > 0)) && item && abs(item->m_itemId)) {
        CGUnitVirtualItem* virtualItem = &player.State().m_items.m_virtualItems[slot];
        virtualItem->m_classID = item->GetClassID();
        virtualItem->m_subclassID = item->GetSubtypeID();
        virtualItem->m_material = item->GetMaterial();
        virtualItem->m_inventoryType = item->GetInventoryType();
        virtualItem->m_sheatheType = item->GetSheatheType();
        virtualItem->m_soundOverrideSubclassID = item->GetSoundOverrideSubclassID();
        return virtualItem;
    }

    return nullptr;
}

uint32_t PlayerBase::GetVirtualItemDisplayID(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot) {
    Player player = Player::Of(object);

    VisibleItem_C* item;

    if (slot == VIRTUAL_MONSTER_SLOT_MAINHAND) {
        if (Units::IsDisarmed(player, 0)) {
            return 0;
        }

        item = &player.PlayerData().playerVisibleItems[INVSLOT_MAINHAND];
    } else if (slot == VIRTUAL_MONSTER_SLOT_OFFHAND) {
        if (Units::IsDisarmed(player, 1)) {
            return 0;
        }

        item = &player.PlayerData().playerVisibleItems[INVSLOT_OFFHAND];
    } else if (slot == VIRTUAL_MONSTER_SLOT_RANGED) {
        item = &player.PlayerData().playerVisibleItems[INVSLOT_RANGED];
    } else {
        return 0;
    }

    return item ? item->GetDisplayID() : 0;
}

void Players::UpdateObjComponentVisuals(Player player, const VisibleItem_C* item, MODEL_ATTACHMENT_ID link) {
    int32_t visual = const_cast<VisibleItem_C*>(item)->GetItemEnchantmentVisualID();

    if (visual == -1) {
        return;
    }

    for (CM2Model* model = player->m_worldModel->m_attachList; model; model = model->m_attachNext) {
        if (model->m_attachmentId == static_cast<uint32_t>(link)) {
            CCharacterComponent::ComponentUtilAddItemVisual(model, visual);
            CGGameUI::UnitModelUpdate(player->m_obj->m_guid, UI_MODEL_UPDATE_ALL);
            return;
        }
    }
}

int32_t PlayerBase::GetVirtualItemDisplayRec(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, ItemDisplayInfoRec& rec) {
    Player player = Player::Of(object);

    return g_itemDisplayInfoDB.GetRecord(Units::GetVirtualItemDisplayID(player, slot), &rec);
}
