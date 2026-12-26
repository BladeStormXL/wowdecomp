#include "game/entities/corpses/Corpses.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitReactions.h"
#include "game/data/tables/CreatureLooks.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/services/SysMessage.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CAaBox.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/CreatureDisplayInfoRec.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/entities/effects/CDrawBowString.h"
#include "game/world/shadows/ProjectTex.h"
#include "game/ui/character-select/ComponentData.h"
#include "game/entities/effects/Effect_C.h"
#include "game/ecs/Ecs.h"
#include "game/entities/items/Items.h"
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerLoot.h"
#include "game/entities/players/PlayerStance.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/unit-frames/PortraitButton.h"
#include "game/world/World.h"
#include <memory>

Corpse Corpse::Find(WOWGUID guid) {
    return Corpse::From(ClntObjMgrObjectPtr(guid, TYPE_CORPSE, __FILE__, __LINE__));
}

Corpse Corpse::From(CGObject_C* object) {
    return object && object->m_behaviour == &Corpses::g_behaviour ? Corpse(object) : Corpse();
}

// The same two for what is only asked of the object.
static const CGCorpseData& FieldsOf(const CGObject_C& object) {
    return static_cast<const CorpseFields*>(object.m_obj)->m_corpse;
}

static const CorpseState& StateOf(const CGObject_C& object) {
    return static_cast<const CorpseState&>(*object.m_state);
}

// What the player chose. A corpse does not say its class.
static CharacterPreferences PreferencesOf(const CGCorpseData& fields) {
    CharacterPreferences preferences = {};
    preferences.m_raceID = fields.Race();
    preferences.m_sexID = fields.Sex();
    preferences.m_skinID = fields.m_corpseFieldBytes1[3];
    preferences.m_faceId = fields.m_corpseFieldBytes2[0];
    preferences.m_hairStyleId = fields.m_corpseFieldBytes2[1];
    preferences.m_hairColorId = fields.m_corpseFieldBytes2[2];
    preferences.m_facialHairId = fields.m_corpseFieldBytes2[3];
    return preferences;
}

// The model of who it was, or null. The choices of a player may ask for another body than the usual one.
static const CreatureModelRow* ModelRowOf(const CGCorpseData& fields, const CreatureDisplayRow& display) {
    const CreatureModelRow* model = CreatureLooks::ModelOf(display);
    const bool player = model && fields.m_corpseFieldOwner && (model->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL);
    return player ? CharacterChoices::BodyOf(fields.m_corpseFieldOwner.m_guid, PreferencesOf(fields), model) : model;
}

// ---- What hangs on it

static void ShowLootEffect(Corpse corpse) {
    CM2Model*& lootEffect = corpse.State().m_lootEffect;

    if (lootEffect) {
        return;
    }

    const SpellVisualEffectNameRec* effect = GetSpecialSpellVisualEffectNameRec(SPECIALEFFECT_LOOTART);
    CM2Model* model = corpse.Object()->m_worldModel;
    lootEffect = model->m_scene->CreateModel(effect->m_fileName, 0);

    if (lootEffect) {
        lootEffect->AttachToParent(model, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, nullptr, 0);
    }
}

static void RemoveLootEffect(Corpse corpse) {
    CM2Model*& lootEffect = corpse.State().m_lootEffect;

    if (!lootEffect) {
        return;
    }

    if (lootEffect->m_attachParent) {
        lootEffect->DetachFromParent();
    }

    lootEffect->Release();
    lootEffect = nullptr;
}

static void GuildTabardCallback(int32_t guildID, const WOWGUID& guid, void* param, bool success);

static void ApplyGuildColor(Corpse corpse, bool request) {
    CCharacterComponent* component = corpse.State().m_component;

    if (!component) {
        return;
    }

    const CGCorpseData& fields = corpse.Fields();
    int32_t emblemStyle;
    int32_t emblemColor;
    int32_t borderStyle;
    int32_t borderColor;
    int32_t background;

    if (GuildGetGuildTabard(fields.m_corpseFieldOwner, fields.m_corpseFieldGuild, nullptr, nullptr, emblemStyle, emblemColor, borderStyle, borderColor, background)) {
        component->ApplyGuildColor(emblemStyle, emblemColor, borderStyle, borderColor, background);
    } else if (request) {
        GuildGetGuildTabard(fields.m_corpseFieldOwner, fields.m_corpseFieldGuild, &GuildTabardCallback, new WOWGUID(corpse.Guid()), emblemStyle, emblemColor, borderStyle, borderColor, background);
    }
}

static void GuildTabardCallback(int32_t guildID, const WOWGUID& guid, void* param, bool success) {
    std::unique_ptr<WOWGUID> corpseGuid(static_cast<WOWGUID*>(param));

    if (Corpse corpse = Corpse::Find(*corpseGuid)) {
        ApplyGuildColor(corpse, false);
    }
}

static void FreeComponent(CorpseState& state) {
    if (state.m_component) {
        CCharacterComponent::FreeComponent(state.m_component);
        state.m_component = nullptr;
    }
}

// ---- What changes on it

static void OnFlagChanged(Corpse corpse) {
    CGObject_C* object = corpse.Object();
    RemoveLootEffect(corpse);
    object->Fadeout();
    STORM_ASSERT(corpse.Fields().IsBones());
    FreeComponent(corpse.State());
    corpse.State().m_groundNormalKnown = false;
    const char* fileName;

    if (!object->GetModelFileName(&fileName)) {
        return;
    }

    CM2Model* model = World::s_m2Scene->CreateModel(fileName, 0);
    object->SetModel(model);

    if (corpse.Fields().IsLootable()) {
        ShowLootEffect(corpse);
    }

    if (model) {
        model->Release();
    }

    object->AddWorldObject();
}

static void OnDynamicFlagChanged(Corpse corpse, uint32_t oldFlags) {
    const bool lootable = corpse.Fields().IsLootable();

    if (lootable == ((oldFlags & CORPSE_DYNAMIC_FLAGS::CORPSE_DFLAG_LOOTABLE) != 0)) {
        return;
    }

    if (lootable) {
        ShowLootEffect(corpse);
    } else {
        RemoveLootEffect(corpse);
    }
}

static int32_t FlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);
    Corpse corpse = Corpse::Find(guid);
    STORM_ASSERT(corpse);

    if (corpse) {
        OnFlagChanged(corpse);
    }

    return 1;
}

static int32_t DynamicFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);
    Corpse corpse = Corpse::Find(guid);
    STORM_ASSERT(corpse);

    if (corpse) {
        OnDynamicFlagChanged(corpse, *static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

void Corpses::Initialize() {
    ClntObjMgrSetTypeMirrorHandler(ID_CORPSE, offsetof(CGCorpseData, m_corpseFieldFlags), sizeof(uint32_t), FlagUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_CORPSE, offsetof(CGCorpseData, m_corpseFieldDynamicFlags), sizeof(uint32_t), DynamicFlagUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
}

// ---- Its life

void Corpses::Born(CGObject_C* object, const CClientObjCreate& create) {
    const auto& status = create.move.status;
    CorpseState* state = new CorpseState(status.transportGuid, status.transportPosition, object->m_obj->m_guid);
    state->m_place.SetRawFacing(status.transportFacing);
    AttachObjectBox(*object, Ecs::BOX_CORPSE, state);
    object->m_state = state;
    object->m_place = &state->m_place;
    object->m_behaviour = &g_behaviour;
}

void Corpses::Dying(Corpse corpse) {
    CGObject_C* object = corpse.Object();
    CorpseState* state = &corpse.State();
    FreeComponent(*state);
    RemoveLootEffect(corpse);
    state->m_place.m_link.Unlink();

    // From here on the object is a corpse for nobody, and it is nowhere.
    object->m_behaviour = &g_commonBehaviour;
    object->m_state = nullptr;
    object->m_place = nullptr;

    // The entity frees the box once the destructor of the object is done. An object without entity has none: it goes now.
    if (!object->m_entity) {
        delete state;
    }
}

// The one the character left behind, which it can come back to.
static bool IsOwn(Corpse corpse) {
    return !corpse.Fields().IsBones() && corpse.Fields().m_corpseFieldOwner == ClntObjMgrGetActivePlayer();
}

static void LieDown(CM2Model* model, bool drowned) {
    model->SetBoneSequence(M2_KEY_BONE_NONE, drowned ? ANIM_DROWNED : ANIM_DEAD, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
}

static void Remake(CCharacterComponent& component);

// It shows the choices of its player.
static CharacterSubject SubjectOf(Corpse corpse) {
    const WOWGUID owner = corpse.Fields().m_corpseFieldOwner;
    return owner ? CharacterSubject{ CharacterSubject::Kind::Copy, owner.m_guid, corpse.Object(), &Remake } : CharacterSubject();
}

// The skin of who it was. A creature has the one of its display.
static void MakeSkin(Corpse corpse) {
    CGObject_C* object = corpse.Object();
    const CGCorpseData& fields = corpse.Fields();
    CM2Model* model = object->m_worldModel;
    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(fields.m_corpseFieldDisplayId);
    const CreatureModelRow* modelData = displayInfo ? ModelRowOf(fields, *displayInfo) : nullptr;

    if (fields.IsBones()) {
        return;
    }

    if (modelData && !(modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL)) {
        CCharacterComponent::ReplaceMonsterSkin(model, displayInfo, modelData);
        return;
    }

    CCharacterComponent* component = CCharacterComponent::AllocComponent();
    corpse.State().m_component = component;

    ComponentData data;
    data.preferences = PreferencesOf(fields);
    data.subject = SubjectOf(corpse);
    data.model2 = model;
    data.body = modelData;
    model->m_refCount++;

    if (fields.m_corpseFieldOwner == ClntObjMgrGetActivePlayer()) {
        data.flags |= ComponentData::DATA_FLAGS::HIGH_RESOLUTION;
    } else {
        data.flags &= ~ComponentData::DATA_FLAGS::HIGH_RESOLUTION;
    }

    component->Init(&data, nullptr);
}

static void Dress(Corpse corpse) {
    const CGCorpseData& fields = corpse.Fields();
    CCharacterComponent* component = corpse.State().m_component;

    if (!component) {
        return;
    }

    for (uint32_t slot = 0; slot <= EQUIPPED_LAST; slot++) {
        const INVENTORY_SLOTS place = static_cast<INVENTORY_SLOTS>(slot);
        // The display of the item, the kind of its place in the high byte.
        const uint32_t displayId = fields.m_corpseFieldItem[slot] & 0xFFFFFF;
        ItemDisplayInfoRec rec;
        // A newer body wears what only the newer files have too.
        const bool isKnown = g_itemDisplayInfoDB.GetRecord(displayId, &rec);

        if (!displayId || place == INVSLOT_RANGED) {
            continue;
        }

        if (place == INVSLOT_MAINHAND || place == INVSLOT_OFFHAND) {
            if (Item item = isKnown ? Item::Find(WOWGUID{ fields.m_corpseFieldItem[slot] }) : Item()) {
                bool shield = Items::GetInventoryType(item) == INVTYPE_SHIELD;
                CCharacterComponent::AddHandItem(corpse.Object()->m_worldModel, &rec, place, Items::GetSheatheType(item), false, shield, false, 0);
            }

            continue;
        }

        if ((place == INVSLOT_HEAD && (fields.m_corpseFieldFlags & CORPSE_FIELD_FLAGS::CORPSE_FIELD_FLAG_HIDE_HELM)) || (place == INVSLOT_BACK && (fields.m_corpseFieldFlags & CORPSE_FIELD_FLAGS::CORPSE_FIELD_FLAG_HIDE_CLOAK))) {
            continue;
        }

        component->AddItemBySlot(place, displayId, 0);

        if (isKnown && place == INVSLOT_TABARD && (rec.m_flags & ItemDisplayInfoRec::DISPLAY_FLAGS::GUILD_TABARD)) {
            ApplyGuildColor(corpse, true);
        }
    }
}

// The choices of the player ask for another body: the model is made again.
static void Remake(CCharacterComponent& component) {
    Corpse corpse = Corpse::From(static_cast<CGObject_C*>(component.m_data.subject.owner));
    CGObject_C* object = corpse.Object();
    const char* fileName;
    CM2Model* model = object->GetModelFileName(&fileName) ? World::s_m2Scene->CreateModel(fileName, 0) : nullptr;

    if (!model) {
        return;
    }

    RemoveLootEffect(corpse);
    FreeComponent(corpse.State());

    if (object->m_worldObject) {
        World::ObjectDestroy(object->m_worldObject);
        object->m_worldObject = nullptr;
    }

    object->SetModel(model);
    model->Release();
    object->AddWorldObject();
    corpse.State().m_groundNormalKnown = false;
    MakeSkin(corpse);
    LieDown(object->m_worldModel, corpse.State().m_drowned);
    Dress(corpse);

    if (corpse.Fields().IsLootable()) {
        ShowLootEffect(corpse);
    }

    if (corpse.State().m_component) {
        corpse.State().m_component->RenderPrep(1);
    }
}

void Corpses::PostInit(Corpse corpse, uint32_t time, const CClientObjCreate& create, bool reenable) {
    CGObject_C* object = corpse.Object();
    CorpseState& state = corpse.State();
    state.m_place.PostInit(create.move.status.position);

    if (!state.m_place.GetTransportGUID()) {
        state.m_place.SetRawFacing(create.move.status.facing);
    }

    object->PostInit(time, create, reenable);
    MakeSkin(corpse);

    C3Vector position = object->GetPosition();
    int32_t liquidType;
    float height;
    int32_t liquidFlags;
    state.m_drowned = World::QueryObjectLiquid(object->m_worldObject, &liquidType, &height, &liquidFlags) && height - position.z > 0.6666667f;
    LieDown(object->m_worldModel, state.m_drowned);
    Dress(corpse);

    if (corpse.Fields().IsLootable()) {
        ShowLootEffect(corpse);
    }

    if (IsOwn(corpse)) {
        CGGameUI::SetActiveCorpse(corpse.Guid());
    }
}

static void Disable(CGObject_C& object) {
    ObjectBase::Disable(object);
    Corpse corpse = Corpse::From(&object);
    corpse.State().m_place.m_link.Unlink();

    if (CCharacterComponent* component = corpse.State().m_component) {
        component->Follow({});
    }

    if (IsOwn(corpse)) {
        CGGameUI::SetActiveCorpse(WOWGUID());
    }

    RemoveLootEffect(corpse);
}

static void Reenable(CGObject_C& object) {
    ObjectBase::Reenable(object);
    Corpse corpse = Corpse::From(&object);
    corpse.State().m_groundNormalKnown = false;

    if (corpse.Fields().IsLootable()) {
        ShowLootEffect(corpse);
    }

    if (object.m_worldModel) {
        object.AddWorldObject();
    }

    if (CCharacterComponent* component = corpse.State().m_component) {
        component->Follow(SubjectOf(corpse));
    }

    if (IsOwn(corpse)) {
        CGGameUI::SetActiveCorpse(corpse.Guid());
    }
}

static void PostReenable(CGObject_C& object) {
    object.m_place->Reenable();
    ObjectBase::PostReenable(object);
}

// ---- How it shows

uint32_t Corpses::GetFactionTemplate(Corpse corpse) {
    ChrRacesRec* rec = g_chrRacesDB.GetRecord(corpse.Fields().Race());

    return rec ? rec->m_factionID : 0;
}

const char* Corpses::GetPortraitTexture(Corpse corpse) {
    uint32_t displayId = corpse.Fields().m_corpseFieldDisplayId;
    const CreatureDisplayRow* rec = displayId ? CreatureLooks::FindDisplay(displayId) : nullptr;

    return rec ? rec->portraitTextureName : nullptr;
}

static BOOL ShouldFadeout(CGObject_C& object) {
    CCharacterComponent* component = StateOf(object).m_component;

    return !component || (TextureIsReadyNow(component->GetBaseTexture()) && component->RenderPrep(0));
}

static float GetDisplayScale(const CGCorpseData& fields) {
    const CreatureDisplayRow* display = CreatureLooks::FindDisplay(fields.m_corpseFieldDisplayId);
    const CreatureModelRow* model = display ? CreatureLooks::ModelOf(*display) : nullptr;

    return model ? model->modelScale * display->modelScale : 1.0f;
}

static float GetTrueScale(const CGObject_C& object) {
    return GetDisplayScale(FieldsOf(object)) * object.m_scaleModifier * object.m_scale;
}

static BOOL CanHighlight(const CGObject_C& object) {
    const CGCorpseData& fields = FieldsOf(object);

    return !fields.IsBones() || fields.IsLootable();
}

static void ModelLoaded(CGObject_C& object, CM2Model* model) {
    STORM_ASSERT(model == object.GetModel());

    ObjectBase::ModelLoaded(object, model);
    CorpseState& state = Corpse::From(&object).State();
    LieDown(model, state.m_drowned);
    state.m_selectionRadius = model->GetBoundingSphere().r * 0.5f;
}

static int32_t GetModelFileName(const CGObject_C& object, const char** name) {
    static char s_modelName[260];
    const CGCorpseData& fields = FieldsOf(object);

    if (fields.IsBones()) {
        ChrRacesRec* race = g_chrRacesDB.GetRecord(fields.Race());

        if (!race) {
            return 0;
        }

        SStrPrintf(s_modelName, sizeof(s_modelName), "World\\Generic\\PassiveDoodads\\DeathSkeletons\\%s%sDeathSkeleton.mdx", race->m_clientFileString, s_sexNames[fields.Sex()]);
        *name = s_modelName;
        return 1;
    }

    const CreatureDisplayRow* display = CreatureLooks::FindDisplay(fields.m_corpseFieldDisplayId);

    if (!display) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_MODELS, "INVALIDPLAYERDISPLAYID|%d|%d|%d", fields.m_corpseFieldDisplayId, fields.Race(), fields.Sex());
        return 0;
    }

    const CreatureModelRow* model = ModelRowOf(fields, *display);

    if (!model) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_MODELS, "INVALIDPLAYERMODELRECORD|%d|%d|%d", display->modelId, fields.Race(), fields.Sex());
        return 0;
    }

    *name = model->modelName;
    return *name != nullptr;
}

static void ShouldRender(CGObject_C& object, uint32_t flags, int32_t& render, int32_t& hidden) {
    ObjectBase::ShouldRender(object, flags, render, hidden);
    const CorpseState& state = StateOf(object);

    if (render || hidden) {
        if (state.m_component) {
            state.m_component->Prep();
        }
    } else if ((state.m_drowned && FieldsOf(object).IsBones()) || (state.m_component && !state.m_component->RenderPrep(0))) {
        hidden = 1;
    }
}

static void RenderTargetSelection(const CGObject_C& object) {
    C3Vector position = object.GetPosition();
    float size = object.GetTrueScale() * StateOf(object).m_selectionRadius;

    if (size > 10.0f) {
        size = 10.0f;
    }

    CAaBox box;
    box.t.x = position.x + size;
    box.t.y = position.y + size;
    box.t.z = size + size + position.z;
    box.b.x = position.x - size;
    box.b.y = position.y - size;
    box.b.z = position.z - (size + size);
    C44Matrix matrix;
    CGObject_C::BuildSelectionRotMatrix(&matrix, &position);
    g_theGxDevicePtr->RsPush();

    if (CGObject_C::SetCircleRenderStates()) {
        ProjectTex::Render2d(box, s_deadSelectionColor, &matrix, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_NONE, 0.4f);
    }

    g_theGxDevicePtr->RsPop();
}

// The mean of the ground under it that looks up. Looked for once, again when it comes back or changes model.
static C3Vector GetGroundNormal(CGObject_C& object) {
    CorpseState& state = Corpse::From(&object).State();

    if (!state.m_groundNormalKnown && object.GetObjectModel() && object.GetObjectModel()->IsLoaded(0, 0)) {
        static World::FacetData s_facets;
        CAaBox box = object.GetObjectModel()->GetBoundingBox();
        float scale = object.GetScale();
        float height = (box.t.z - box.b.z) * scale;
        box *= scale;
        box += object.GetPosition();
        box.b.z -= height * 0.5f;

        if (World::GetFacets(&box, &s_facets, WORLD_QUERY_COLLISION_MASK, nullptr) && s_facets.facets.Count()) {
            float x = 0.0f;
            float y = 0.0f;
            float z = 0.0f;
            uint32_t count = 0;

            for (uint32_t i = 0; i < s_facets.facets.Count(); i++) {
                const C3Vector& normal = s_facets.facets[i].plane.n;

                if (normal.z > 0.0f) {
                    count++;
                    x += normal.x;
                    y += normal.y;
                    z += normal.z;
                }
            }

            if (count) {
                float inverse = 1.0f / count;
                state.m_groundNormal = C3Vector(x * inverse, y * inverse, z * inverse);
            }
        }

        state.m_groundNormalKnown = true;
    }

    return state.m_groundNormal;
}

static int32_t Animate(CGObject_C& object, float elapsed) {
    for (CEffect* effect = object.m_effectList; effect;) {
        CEffect* next = effect->m_next;
        effect->EffectUpdate();
        effect = next;
    }

    if (CM2Model* model = object.GetObjectModel()) {
        C3Vector up = GetGroundNormal(object);
        model->SetWorldTransform(object.GetPosition(), object.GetRenderFacing(), object.GetTrueScale(), up, CM2Model::USE_MODEL_ALIGNMENT);
    }

    return 1;
}

// ---- A click

static void OnRightClick(CGObject_C& object) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    Corpse corpse = Corpse::From(&object);

    if ((Units::Mount(player).m_displayId <= 0 || (player.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING)) && corpse.Fields().IsLootable()) {
        if (player->m_obj->m_guid != Units::s_activeMover) {
            return;
        }

        if (Units::GetClientStandState(player) != UNIT_STANDING) {
            if (!Units::CanAutoStand(player)) {
                CGGameUI::DisplayError(ERR_LOOT_NOTSTANDING);
                return;
            }

            Players::ChangeStandState(player, UNIT_STANDING);
        }

        Players::SetAutoLoot(player, CGGameUI::IsAutoLooting());
        Players::LootCorpse(player, corpse, Units::CanAutoInteract(player));
    } else if (corpse.Fields().IsSkinnable() && CGSpellBook::GetSkinningSpell(&object) && !Units::CanAssist(player, corpse)) {
        Players::HandleSkinning(player, &object, Units::CanAutoInteract(player), true);
    }
}

constinit const ObjectBehaviour Corpses::g_behaviour = {
    .m_disable = &Disable,
    .m_reenable = &Reenable,
    .m_postReenable = &PostReenable,
    .m_shouldFadeout = &ShouldFadeout,
    .m_getTrueScale = &GetTrueScale,
    .m_getModelFileName = &GetModelFileName,
    .m_modelLoaded = &ModelLoaded,
    .m_animate = &Animate,
    .m_shouldRender = &ShouldRender,
    .m_canHighlight = &CanHighlight,
    .m_renderTargetSelection = &RenderTargetSelection,
    .m_onRightClick = &OnRightClick,
};
