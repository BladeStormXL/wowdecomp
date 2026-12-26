#include "game/data/db2/CharacterLooks.h"
#include "game/data/db2/CreatureLooks.h"
#include "game/ui/model-frames/DressUpModelFrame.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/data/Types.h"
#include <new>
#include <typeinfo>
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"
#include "engine/models/M2Model.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "engine/ui/widgets/CSimpleModel.h"
#include "engine/models/M2Scene.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/records/SpellRec.h"
#include "game/spells/SpellEnums.h"
#include "game/data/cache/ItemStats.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Unit.h"
#include "game/entities/items/Items.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/PlayerItems.h"
#include "game/entities/players/PlayerSkills.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/items/VisibleItem_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/effects/CDrawBowString.h"
#include "game/ui/framework/GameUI.h"
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "game/ui/tooltips/Tooltip.h"

const char* CGDressUpModelFrame::s_objectTypeName = "DressUpModel";

int32_t CGDressUpModelFrame::s_metatable = LUA_NOREF;

int32_t CGDressUpModelFrame::s_objectType;

CDataAllocator CGDressUpModelFrame::s_dressUpModelHeap(sizeof(CGDressUpModelFrame), 5);

void CGDressUpModelFrame::operator delete(void* ptr) {
    if (ptr) {
        CGDressUpModelFrame::s_dressUpModelHeap.PutData(ptr, nullptr, 0);
    }
}

int32_t CGDressUpModelFrame::GetObjectType() {
    if (!CGDressUpModelFrame::s_objectType) {
        CGDressUpModelFrame::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CGDressUpModelFrame::s_objectType;
}

CSimpleFrame* CGDressUpModelFrame::Create(CSimpleFrame* parent) {
    STORM_ASSERT_FATAL(sizeof(CGDressUpModelFrame) <= CGDressUpModelFrame::s_dressUpModelHeap.m_bytesPerData);

    void* data = CGDressUpModelFrame::s_dressUpModelHeap.GetData(0, typeid(CGDressUpModelFrame).name(), SLOG_OBJECT);
    return data ? new (data) CGDressUpModelFrame(parent) : nullptr;
}

CGDressUpModelFrame::CGDressUpModelFrame(CSimpleFrame* parent) : CGCharacterModelBase(parent) {
    this->m_component = nullptr;
}

const char* CGDressUpModelFrame::GetObjectTypeName() {
    return CGDressUpModelFrame::s_objectTypeName;
}

int32_t CGDressUpModelFrame::GetScriptMetaTable() {
    return CGDressUpModelFrame::s_metatable;
}

CGDressUpModelFrame::~CGDressUpModelFrame() {
    if (this->m_component) {
        CCharacterComponent::FreeComponent(this->m_component);
        this->m_component = nullptr;
    }
}

bool CGDressUpModelFrame::IsA(int32_t type) {
    return type == CGDressUpModelFrame::s_objectType || type == CGCharacterModelBase::s_objectType || type == CSimpleModel::s_objectType || type == CSimpleFrame::s_objectType || type == CScriptRegion::s_objectType || type == CScriptObject::s_objectType;
}

bool CGDressUpModelFrame::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CGDressUpModelFrame::s_objectTypeName, STORM_MAX_STR) || CGCharacterModelBase::IsA(typeName);
}

void CGDressUpModelFrame::UpdateModel() {
    CGCharacterModelBase::UpdateModel();

    if (!this->m_component) {
        return;
    }

    uint32_t ready = this->m_component->RenderPrep(0) & 1;
    CM2Model* model = this->m_component->m_data.model2;

    if (model->m_attachParent) {
        model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED) | (ready << M2_BITS::M2_BIT_ATTACHED_DRAW_ENABLED);
        model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED) | (ready << M2_BITS::M2_BIT_ATTACHED_PARTICLES_ENABLED);
    } else {
        model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_DRAW_ENABLED) | (ready << M2_BITS::M2_BIT_DRAW_ENABLED);
        model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_PARTICLES_ENABLED) | (ready << M2_BITS::M2_BIT_PARTICLES_ENABLED);
    }
}

static int32_t s_mainHandItemId;

static int32_t s_offHandItemId;

static int32_t s_nextHand = 15;

void CGDressUpModelFrame::Undress() {
    if (!this->m_model) {
        return;
    }

    if (this->m_component) {
        for (uint32_t i = 0; i < 12; i++) {
            this->m_component->RemoveItem(static_cast<ITEM_SLOT>(i));
        }
    }

    if (this->m_mainHand.m_classID) {
        CCharacterComponent::RemoveHandItem(this->m_model, INVSLOT_MAINHAND, static_cast<SHEATHE_TYPE>(this->m_mainHand.m_sheatheType), this->m_mainHand.m_inventoryType == INVTYPE_SHIELD);
        this->m_mainHand.m_classID = 0;
        this->m_mainHand.m_inventoryType = INVTYPE_NON_EQUIP;
    }

    if (this->m_offHand.m_classID) {
        CCharacterComponent::RemoveHandItem(this->m_model, INVSLOT_OFFHAND, static_cast<SHEATHE_TYPE>(this->m_offHand.m_sheatheType), this->m_offHand.m_inventoryType == INVTYPE_SHIELD);
        this->m_offHand.m_classID = 0;
        this->m_offHand.m_inventoryType = INVTYPE_NON_EQUIP;
    }
}

static bool HandItemsCompatible(uint32_t mainHandType, uint32_t offHandType, bool dualWield) {
    if (mainHandType != INVTYPE_WEAPON && mainHandType != INVTYPE_WEAPONMAINHAND) {
        return mainHandType == INVTYPE_2HWEAPON && offHandType != INVTYPE_RANGED && Items::CanGoInSlot(s_mainHandItemId, 16, 0);
    }

    if (offHandType == INVTYPE_SHIELD || offHandType == INVTYPE_HOLDABLE) {
        return true;
    }

    if (offHandType != INVTYPE_WEAPON && offHandType != INVTYPE_WEAPONOFFHAND) {
        return (offHandType == INVTYPE_WEAPONMAINHAND || offHandType == INVTYPE_2HWEAPON) && Items::CanGoInSlot(s_offHandItemId, 16, 0);
    }

    return dualWield;
}

/// The model of its own look, whatever it looks like at the moment.
static const CreatureModelRow* OwnBodyOf(Unit unit) {
    const CreatureDisplayRow* display = CreatureLooks::FindDisplay(unit.Fields().unitFieldNativedisplayid);
    return display ? Units::ModelOfLook(unit, *display) : nullptr;
}

/// A row, or null when a script gave the frame the model of another file.
static const CreatureModelRow* RowOfModel(const CreatureModelRow* body, const CM2Model& model) {
    return body && CharacterLooks::IsFileOf(*body, model.m_shared->m_fileName) ? body : nullptr;
}

CM2Model* CGDressUpModelFrame::GetDuplicateUnitCharacterModel(Unit unit) {
    const CreatureModelRow* body = unit ? OwnBodyOf(unit) : nullptr;
    return body && body->modelName && *body->modelName ? this->GetScene()->CreateModel(body->modelName, 0) : nullptr;
}

void CGDressUpModelFrame::TryOn(int32_t itemId, const uint32_t* enchants, int32_t hand) {
    ItemVisualsRec* visuals = nullptr;
    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, none, nullptr, nullptr, false);

    if (stats) {
        ItemDisplayInfoRec display;

        if (g_itemDisplayInfoDB.GetRecord(stats->m_displayId, &display)) {
            visuals = g_itemVisualsDB.GetRecord(display.m_itemVisual);
        }
    }

    int32_t visual = 0;

    if (enchants && !visuals) {
        for (uint32_t i = 0; i < 12; i++) {
            SpellItemEnchantmentRec* enchant = g_spellItemEnchantmentDB.GetRecord(enchants[i]);

            if (enchant && enchant->m_itemVisual) {
                visual = enchant->m_itemVisual;
                break;
            }
        }
    }

    this->TryOnWithVisual(itemId, visual, hand);
}

static void DressUpItemCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (success) {
        static_cast<CGDressUpModelFrame*>(param)->TryOn(id, nullptr, -1);
    }
}

void CGDressUpModelFrame::TryOnWithVisual(int32_t itemId, int32_t visual, int32_t suggestedWeaponSlot) {
    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, none, DressUpItemCallback, this, false);

    if (!stats || !stats->m_displayId || !this->m_model) {
        return;
    }

    if (visual < 0) {
        visual = 0;
    }

    if ((stats->m_inventoryType == INVTYPE_NON_EQUIP)) {
        for (uint32_t i = 0; i < NUM_ITEM_SPELLS; i++) {
            if (!stats->m_spellId[i]) {
                continue;
            }

            SpellRec spell;

            if (!g_spellDB.GetRecord(stats->m_spellId[i], &spell)) {
                continue;
            }

            SpellRec learned;

            if (spell.m_effect[0] != SPELL_EFFECT_LEARN_SPELL) {
                continue;
            }

            int32_t learnedId = spell.m_effectTriggerSpell[0];

            if (!learnedId) {
                for (uint32_t j = 0; j < NUM_ITEM_SPELLS; j++) {
                    if (stats->m_spellTrigger[j] == ITEM_SPELL_TRIGGER::ITEM_SPELL_TRIGGER_LEARN_SPELL) {
                        learnedId = stats->m_spellId[j];
                        break;
                    }
                }
            }

            if (g_spellDB.GetRecord(learnedId, &learned) && learned.m_effect[0] == SPELL_EFFECT_CREATE_ITEM) {
                this->TryOn(learned.m_effectItemType[0], nullptr, -1);
                return;
            }
        }
    }

    ITEM_SLOT slot;

    switch (stats->m_inventoryType) {
        case INVTYPE_HEAD:
            slot = ITEMSLOT_HEAD;
            break;

        case INVTYPE_NECK:
        case INVTYPE_FINGER:
        case INVTYPE_TRINKET:
        case INVTYPE_RELIC:
            return;

        case INVTYPE_SHOULDERS:
            slot = ITEMSLOT_SHOULDER;
            break;

        case INVTYPE_BODY:
            slot = ITEMSLOT_SHIRT;
            break;

        case INVTYPE_CHEST:
        case INVTYPE_ROBE:
            slot = ITEMSLOT_CHEST;
            break;

        case INVTYPE_WAIST:
            slot = ITEMSLOT_BELT;
            break;

        case INVTYPE_LEGS:
            slot = ITEMSLOT_PANTS;
            break;

        case INVTYPE_FEET:
            slot = ITEMSLOT_BOOTS;
            break;

        case INVTYPE_WRISTS:
            slot = ITEMSLOT_BRACERS;
            break;

        case INVTYPE_HANDS:
            slot = ITEMSLOT_GLOVES;
            break;

        case INVTYPE_CLOAK:
            slot = ITEMSLOT_CAPE;
            break;

        case INVTYPE_TABARD: {
            if (!this->m_component) {
                return;
            }

            this->m_component->RemoveItem(ITEMSLOT_TABARD);
            this->m_component->AddItem(ITEMSLOT_TABARD, stats->m_displayId, visual);
            ItemDisplayInfoRec display;

            if (g_itemDisplayInfoDB.GetRecord(stats->m_displayId, &display) && (display.m_flags & ItemDisplayInfoRec::DISPLAY_FLAGS::GUILD_TABARD)) {
                Player player = Player::Find(this->m_unitGuid);

                if (player) {
                    int32_t emblemStyle;
                    int32_t emblemColor;
                    int32_t borderStyle;
                    int32_t borderColor;
                    int32_t background;

                    if (GuildGetGuildTabard(player->m_obj->m_guid, player.PlayerData().playerGuildid, nullptr, nullptr, emblemStyle, emblemColor, borderStyle, borderColor, background)) {
                        this->m_component->ApplyGuildColor(emblemStyle, emblemColor, borderStyle, borderColor, background);
                    }
                }
            }

            return;
        }

        case INVTYPE_WEAPON:
        case INVTYPE_SHIELD:
        case INVTYPE_RANGED:
        case INVTYPE_2HWEAPON:
        case INVTYPE_WEAPONMAINHAND:
        case INVTYPE_WEAPONOFFHAND:
        case INVTYPE_HOLDABLE:
        case INVTYPE_THROWN:
        case INVTYPE_RANGEDRIGHT: {
            Player player = nullptr;

            if (this->m_unitGuid == ClntObjMgrGetActivePlayer()) {
                player = ClntObjMgrGetActivePlayerObj();
            }

            CGUnitVirtualItem* handItem;

#if defined(WOWDECOMP_ASSERTIONS)
            if (suggestedWeaponSlot != -1) {
                STORM_ASSERT(suggestedWeaponSlot == INVSLOT_MAINHAND || suggestedWeaponSlot == INVSLOT_OFFHAND);
            }
#endif

            if (suggestedWeaponSlot == -1) {
                switch (stats->m_inventoryType) {
                    case INVTYPE_WEAPON: {
                        uint8_t mainType;

                        if (!this->m_mainHand.m_classID || ((mainType = this->m_mainHand.m_inventoryType) != INVTYPE_WEAPON && mainType != INVTYPE_WEAPONMAINHAND && mainType != INVTYPE_2HWEAPON) || !player || !Players::CanDualWield()) {
                            suggestedWeaponSlot = 15;
                            goto mainHand;
                        }

                        suggestedWeaponSlot = s_nextHand;
                        s_nextHand = (s_nextHand == 15) + 15;
                        break;
                    }

                    case INVTYPE_2HWEAPON:
                    case INVTYPE_WEAPONMAINHAND: {
                        if (!Items::CanGoInSlot(itemId, 16, 0)) {
                            suggestedWeaponSlot = 15;
                            s_nextHand = 15;
                            goto mainHand;
                        }

                        suggestedWeaponSlot = s_nextHand;
                        s_nextHand = (s_nextHand == 15) + 15;
                        break;
                    }

                    case INVTYPE_THROWN:
                    case INVTYPE_RANGEDRIGHT: {
                        suggestedWeaponSlot = 15;
                        s_nextHand = 15;
                        goto mainHand;
                    }

                    case INVTYPE_SHIELD:
                    case INVTYPE_RANGED:
                    case INVTYPE_WEAPONOFFHAND:
                    case INVTYPE_HOLDABLE: {
                        suggestedWeaponSlot = 16;
                        s_nextHand = 15;
                        goto offHand;
                    }

                    default:
                        STORM_ASSERT(!"Unhandled holdable type!");
                        return;
                }
            }

            if (suggestedWeaponSlot == 15) {
mainHand:
                s_mainHandItemId = itemId;

                if (this->m_offHand.m_classID && !HandItemsCompatible(stats->m_inventoryType, this->m_offHand.m_inventoryType, player && Players::CanDualWield())) {
                    CCharacterComponent::RemoveHandItem(this->m_model, INVSLOT_OFFHAND, static_cast<SHEATHE_TYPE>(this->m_offHand.m_sheatheType), this->m_offHand.m_inventoryType == INVTYPE_SHIELD);
                    s_offHandItemId = 0;
                }

                handItem = &this->m_mainHand;
            } else {
offHand:
                s_offHandItemId = itemId;

                if (this->m_mainHand.m_classID && !HandItemsCompatible(this->m_mainHand.m_inventoryType, stats->m_inventoryType, player && Players::CanDualWield())) {
                    CCharacterComponent::RemoveHandItem(this->m_model, INVSLOT_MAINHAND, static_cast<SHEATHE_TYPE>(this->m_mainHand.m_sheatheType), this->m_mainHand.m_inventoryType == INVTYPE_SHIELD);
                    s_mainHandItemId = 0;
                }

                handItem = &this->m_offHand;
            }

            if (handItem->m_classID) {
                CCharacterComponent::RemoveHandItem(this->m_model, static_cast<INVENTORY_SLOTS>(suggestedWeaponSlot), static_cast<SHEATHE_TYPE>(handItem->m_sheatheType), handItem->m_inventoryType == INVTYPE_SHIELD);
            }

            handItem->m_classID = static_cast<uint8_t>(stats->m_class);
            handItem->m_subclassID = static_cast<uint8_t>(stats->m_subClass);
            handItem->m_inventoryType = static_cast<uint8_t>(stats->m_inventoryType);
            handItem->m_sheatheType = static_cast<uint8_t>(stats->m_sheatheType);
            ItemDisplayInfoRec display;

            if (g_itemDisplayInfoDB.GetRecord(stats->m_displayId, &display)) {
                CCharacterComponent::AddHandItem(this->m_model, &display, static_cast<INVENTORY_SLOTS>(suggestedWeaponSlot), static_cast<SHEATHE_TYPE>(stats->m_sheatheType), false, stats->m_inventoryType == INVTYPE_SHIELD, stats->m_inventoryType == INVTYPE_RANGEDRIGHT, visual);
            }

            return;
        }

        default:
            CGGameUI::DisplayError(ERR_NOT_EQUIPPABLE);
            return;
    }

    if (this->m_component) {
        this->m_component->RemoveItem(slot);
        this->m_component->AddItem(slot, stats->m_displayId, visual);
    }
}

void CGDressUpModelFrame::TryOnItem(Item item, int32_t hand) {
    if (item) {
        int32_t itemId = item.Entry();
        this->TryOnWithVisual(itemId, Items::GetItemEnchantmentVisualID(item), hand);
    }
}

/// Another body: the model of the player is made again, with the items it had here.
static void RemakeDressUp(CCharacterComponent& component) {
    CGDressUpModelFrame* frame = static_cast<CGDressUpModelFrame*>(component.m_data.subject.owner);
    uint32_t worn[NUM_ITEM_SLOT];

    for (uint32_t slot = 0; slot < NUM_ITEM_SLOT; slot++) {
        worn[slot] = component.GetItemDisplay(static_cast<ITEM_SLOT>(slot));
    }

    // Nothing happens while the frame is hidden or the player is not ready.
    frame->RefreshUnit(frame->m_unitGuid);

    if (!frame->m_component || frame->m_component->IsNextBodyRead()) {
        return;
    }

    for (uint32_t i = 0; i < NUM_ITEM_SLOT; i++) {
        const ITEM_SLOT slot = static_cast<ITEM_SLOT>(i);

        if (worn[i] != frame->m_component->GetItemDisplay(slot)) {
            frame->m_component->RemoveItem(slot);

            if (worn[i]) {
                frame->m_component->AddItem(slot, static_cast<int32_t>(worn[i]), 0);
            }
        }
    }
}

void CGDressUpModelFrame::SetModel(CM2Model* model) {
    CSimpleModel::SetModel(model);

    if (this->m_component) {
        CCharacterComponent::FreeComponent(this->m_component);
        this->m_component = nullptr;
    }

    if (!model) {
        return;
    }

    Player player = Player::Find(this->m_unitGuid);

    if (player) {
        this->m_component = CCharacterComponent::AllocComponent();
        model->m_refCount++;
        ComponentData data;
        data.preferences.m_raceID = player.Fields().raceID;
        data.preferences.m_sexID = player.PlayerData().sex;
        data.preferences.m_classId = player.Fields().classId;
        data.preferences.m_skinID = player.PlayerData().skinID;
        data.preferences.m_faceId = player.PlayerData().faceID;
        data.preferences.m_hairStyleId = player.PlayerData().hairStyleID;
        data.preferences.m_hairColorId = player.PlayerData().hairColorID;
        data.preferences.m_facialHairId = player.PlayerData().facialHairStyleID;
        data.subject = { CharacterSubject::Kind::Copy, this->m_unitGuid.m_guid, this, &RemakeDressUp };
        data.model2 = model;
        data.body = RowOfModel(OwnBodyOf(player), *model);
        data.flags ^= (data.flags ^ (static_cast<uint32_t>(Units::IsActivePlayer(player)) << ComponentData::DATA_BITS::HIGH_RESOLUTION_BIT_INDEX)) & ComponentData::DATA_FLAGS::HIGH_RESOLUTION;
        CCharacterComponent::ValidateComponentData(&data, COMPONENT_CONTEXT_2);
        this->m_component->Init(&data, nullptr);
        s_mainHandItemId = 0;
        s_offHandItemId = 0;
        s_nextHand = 15;

        if (player->GetBag()) {
            for (uint32_t slot = 0; slot <= EQUIPPED_LAST; slot++) {
                const VisibleItem_C* item;
                int32_t hand;

                if (slot == INVSLOT_MAINHAND) {
                    item = Players::GetVisibleItem(player, 15);

                    if (!item) {
                        continue;
                    }

                    hand = 15;
                } else if (slot == INVSLOT_OFFHAND) {
                    item = Players::GetVisibleItem(player, 16);

                    if (!item) {
                        continue;
                    }

                    hand = 16;
                } else {
                    if (slot == INVSLOT_HEAD ? (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) != 0 : slot == INVSLOT_BACK ? (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_CLOAK) != 0 : slot == INVSLOT_RANGED) {
                        continue;
                    }

                    item = Players::GetVisibleItem(player, slot);

                    if (!item) {
                        continue;
                    }

                    hand = -1;
                }

                int32_t itemId = std::abs(item->m_itemId);
                this->TryOnWithVisual(itemId, const_cast<VisibleItem_C*>(item)->GetItemEnchantmentVisualID(), hand);
            }
        }

        const CGUnitVirtualItem* mainHand = Units::GetVirtualItem(player, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

        if (mainHand) {
            this->m_mainHand = *mainHand;
        } else {
            memset(&this->m_mainHand, 0, sizeof(this->m_mainHand));
        }

        const CGUnitVirtualItem* offHand = Units::GetVirtualItem(player, VIRTUAL_MONSTER_SLOT_OFFHAND, true);

        if (offHand) {
            this->m_offHand = *offHand;
        } else {
            memset(&this->m_offHand, 0, sizeof(this->m_offHand));
        }

        this->m_isNativeDisplay = player.Fields().unitFieldNativedisplayid == player.Fields().unitFieldDisplayid;
        return;
    }

    if (!this->m_creatureStats) {
        return;
    }

    const CreatureDisplayRow* display = CreatureLooks::FindDisplay(this->m_creatureStats->m_displayId[0]);

    if (!display) {
        return;
    }

    const CreatureExtraRow* extra = CreatureLooks::ExtraOf(display);

    if (!extra) {
        return;
    }

    ComponentData data;

    if (!data.SetCreature(*extra)) {
        return;
    }

    // The race and the sex of a 3.3.5 row are indexes into the tables of the looks of characters.
    if (!CreatureLooks::IsNewer(*extra) && (!g_chrRacesDB.GetRecord(extra->raceId) || extra->sexId >= UNITSEX_NONE)) {
        return;
    }

    this->m_component = CCharacterComponent::AllocComponent();
    data.preferences.m_classId = CLASS_WARRIOR;
    data.model2 = model;
    data.body = RowOfModel(CreatureLooks::ModelOf(*display), *model);
    data.model2->m_refCount++;
    this->m_component->Init(&data, nullptr);

    const auto items = CreatureLooks::ItemsOf(*extra, data.body);

    for (uint32_t i = 0; i < items.size(); i++) {
        if (items[i]) {
            this->m_component->AddItem(static_cast<ITEM_SLOT>(i), items[i], 0);
        }
    }
}

void CGDressUpModelFrame::DestroyScriptMetaTable() {
    luaL_unref(FrameScript_GetContext(), LUA_REGISTRYINDEX, CGDressUpModelFrame::s_metatable);
    CGDressUpModelFrame::s_metatable = LUA_NOREF;
}

void CGDressUpModelFrame::CreateScriptMetaTable() {
    CGDressUpModelFrame::s_metatable = FrameScript_Object::CreateScriptMetaTable(FrameScript_GetContext(), &CGDressUpModelFrame::RegisterScriptMethods);
}

static int32_t Script_Undress(lua_State* L) {
    CGDressUpModelFrame* frame = static_cast<CGDressUpModelFrame*>(FrameScript_GetObjectThis(L, CGDressUpModelFrame::GetObjectType()));
    frame->Undress();
    return 0;
}

static int32_t Script_Dress(lua_State* L) {
    CGDressUpModelFrame* frame = static_cast<CGDressUpModelFrame*>(FrameScript_GetObjectThis(L, CGDressUpModelFrame::GetObjectType()));
    frame->RefreshUnit(frame->m_unitGuid);
    return 0;
}

static int32_t Script_TryOn(lua_State* L) {
    CGDressUpModelFrame* frame = static_cast<CGDressUpModelFrame*>(FrameScript_GetObjectThis(L, CGDressUpModelFrame::GetObjectType()));

    if (lua_isnumber(L, 2)) {
        frame->TryOn(static_cast<int32_t>(lua_tonumber(L, 2)), nullptr, -1);
        return 0;
    }

    if (lua_isstring(L, 2)) {
        const char* link = lua_tolstring(L, 2, nullptr);

        if (SStrStr(link, "item:")) {
            ItemLinkInfo info;
            info.Clear();
            info.GetItemIdFromLink(link);
            frame->TryOn(info.m_itemId, info.m_enchants, -1);
            return 0;
        }

        if (SStrStr(link, "enchant:")) {
            const char* enchant = SStrStr(link, "enchant:");

            if (enchant) {
                int32_t spellId = SStrToInt(enchant + 8);

                if (spellId > 0) {
                    SpellRec spell;

                    if (g_spellDB.GetRecord(spellId, &spell) && (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_IS_TRADESKILL) && spell.m_effectItemType[0]) {
                        frame->TryOn(spell.m_effectItemType[0], nullptr, -1);
                        return 0;
                    }
                }
            }
        } else {
            Player player = ClntObjMgrGetActivePlayerObj();
            Item item = player.State().m_items.m_bag.FindItemByFullName(lua_tolstring(L, 2, nullptr), BAG_SEARCH_NONE);

            if (item) {
                frame->TryOnItem(item, -1);
                return 0;
            }
        }
    }

    CGGameUI::DisplayError(ERR_NOT_EQUIPPABLE);
    return 0;
}

static FrameScript_Method s_ScriptMethods[] = {
    { "Undress", &Script_Undress },
    { "Dress", &Script_Dress },
    { "TryOn", &Script_TryOn },
};

void CGDressUpModelFrame::RegisterScriptMethods(lua_State* L) {
    CGCharacterModelBase::RegisterScriptMethods(L);
    FrameScript_Object::FillScriptMethodTable(L, s_ScriptMethods, sizeof(s_ScriptMethods) / sizeof(s_ScriptMethods[0]));
}
