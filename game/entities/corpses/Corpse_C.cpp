#include "game/data/tables/CreatureLooks.h"
#include "game/entities/corpses/Corpse_C.h"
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
#include "game/entities/items/Item_C.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/unit-frames/PortraitButton.h"
#include "game/world/World.h"

static void GuildTabardCallback(int32_t guildID, const WOWGUID& guid, void* param, bool success) {
    WOWGUID* corpseGuid = static_cast<WOWGUID*>(param);
    CGCorpse_C* corpse = static_cast<CGCorpse_C*>(ClntObjMgrObjectPtr(*corpseGuid, TYPE_CORPSE, __FILE__, __LINE__));

    if (corpse) {
        corpse->ApplyGuildColor(0);
    }

    delete corpseGuid;
}

void CGCorpse_C::SetStorage(uint32_t* storage, uint32_t* saved) {
    this->CGObject_C::SetStorage(storage, saved);
    this->m_corpse = reinterpret_cast<CGCorpseData*>(storage + OBJECT_END);
    this->m_corpseMirror = saved + CGObject::TotalFieldsSaved();
}

CGCorpse_C::CGCorpse_C(uint32_t time, const CClientObjCreate& create) : CGObject_C(time, create), m_passenger(create.move.status.transportGuid, create.move.status.transportPosition, this->m_obj->m_guid), m_component(nullptr), m_groundNormal(0.0f, 0.0f, 1.0f), m_corpseFlags(CGCorpse_C::RUNTIME_FLAGS::NONE), m_selectionRadius(0.0f), m_lootEffect(nullptr) {
    this->m_passenger.SetRawFacing(create.move.status.transportFacing);
}

void CGCorpse_C::ApplyGuildColor(int32_t request) {
    if (!this->m_component) {
        return;
    }

    int32_t emblemStyle;
    int32_t emblemColor;
    int32_t borderStyle;
    int32_t borderColor;
    int32_t background;

    if (GuildGetGuildTabard(this->m_corpse->m_corpseFieldOwner, this->m_corpse->m_corpseFieldGuild, nullptr, nullptr, emblemStyle, emblemColor, borderStyle, borderColor, background)) {
        this->m_component->ApplyGuildColor(emblemStyle, emblemColor, borderStyle, borderColor, background);
    } else if (request) {
        WOWGUID* corpseGuid = new (SMemAlloc(sizeof(WOWGUID), __FILE__, __LINE__, 0)) WOWGUID(this->m_obj->m_guid);
        GuildGetGuildTabard(this->m_corpse->m_corpseFieldOwner, this->m_corpse->m_corpseFieldGuild, &GuildTabardCallback, corpseGuid, emblemStyle, emblemColor, borderStyle, borderColor, background);
    }
}

CharacterPreferences CGCorpse_C::GetPreferences() const {
    CharacterPreferences preferences = {};
    preferences.m_raceID = this->m_corpse->m_corpseFieldBytes1[1];
    preferences.m_sexID = this->m_corpse->m_corpseFieldBytes1[2];
    preferences.m_skinID = this->m_corpse->m_corpseFieldBytes1[3];
    preferences.m_faceId = this->m_corpse->m_corpseFieldBytes2[0];
    preferences.m_hairStyleId = this->m_corpse->m_corpseFieldBytes2[1];
    preferences.m_hairColorId = this->m_corpse->m_corpseFieldBytes2[2];
    preferences.m_facialHairId = this->m_corpse->m_corpseFieldBytes2[3];
    return preferences;
}

const CreatureModelRow* CGCorpse_C::GetModelRow(const CreatureDisplayRow& display) const {
    const CreatureModelRow* model = CreatureLooks::ModelOf(display);
    return model && this->m_corpse->m_corpseFieldOwner && (model->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL) ? CharacterChoices::BodyOf(this->m_corpse->m_corpseFieldOwner.m_guid, this->GetPreferences(), model) : model;
}

void CGCorpse_C::Remake(CCharacterComponent& component) {
    CGCorpse_C* corpse = static_cast<CGCorpse_C*>(component.m_data.subject.owner);
    const char* fileName;

    CM2Model* model = corpse->GetModelFileName(&fileName) ? World::s_m2Scene->CreateModel(fileName, 0) : nullptr;

    if (!model) {
        return;
    }

    CCharacterComponent::FreeComponent(corpse->m_component);
    corpse->m_component = nullptr;

    if (corpse->m_worldObject) {
        World::ObjectDestroy(corpse->m_worldObject);
        corpse->m_worldObject = nullptr;
    }

    corpse->SetModel(model);
    model->Release();
    corpse->AddWorldObject();
    corpse->Dress();

    if (corpse->m_lootEffect) {
        if (corpse->m_lootEffect->m_attachParent) {
            corpse->m_lootEffect->DetachFromParent();
        }

        corpse->m_lootEffect->AttachToParent(corpse->m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, nullptr, 0);
    }

    if (corpse->m_component) {
        corpse->m_component->RenderPrep(1);
    }
}

void CGCorpse_C::Dress() {
    CM2Model* model = this->m_worldModel;
    BOOL useComponent = 1;
    const CreatureDisplayRow* displayInfo = CreatureLooks::FindDisplay(this->m_corpse->m_corpseFieldDisplayId);
    const CreatureModelRow* modelData = nullptr;

    if (displayInfo) {
        modelData = this->GetModelRow(*displayInfo);

        if (modelData && !(modelData->flags & CreatureModelDataRec::MODEL_FLAGS::IS_PLAYER_MODEL)) {
            useComponent = 0;
        }
    }

    if (!this->IsClaimed()) {
        if (useComponent) {
            this->m_component = CCharacterComponent::AllocComponent();

            ComponentData data;
            data.preferences = this->GetPreferences();
            if (this->m_corpse->m_corpseFieldOwner) {
                data.subject = { CharacterSubject::Kind::Copy, this->m_corpse->m_corpseFieldOwner.m_guid, this, &CGCorpse_C::Remake };
            }

            data.model2 = model;

            uint32_t activePlayer = this->m_corpse->m_corpseFieldOwner == ClntObjMgrGetActivePlayer();
            model->m_refCount++;
            data.flags ^= (data.flags ^ (activePlayer << ComponentData::DATA_BITS::HIGH_RESOLUTION_BIT_INDEX)) & ComponentData::DATA_FLAGS::HIGH_RESOLUTION;

            this->m_component->Init(&data, nullptr);
        } else {
            STORM_ASSERT(displayInfo && modelData);
            CCharacterComponent::ReplaceMonsterSkin(model, displayInfo, modelData);
        }
    }

    CMapEntity* entity = this->m_worldObject;
    C3Vector position = this->GetPosition();
    int32_t liquidType;
    float height;
    int32_t liquidFlags;

    if (World::QueryObjectLiquid(entity, &liquidType, &height, &liquidFlags) && height - position.z > 0.6666667f) {
        this->m_corpseFlags |= CGCorpse_C::RUNTIME_FLAGS::DROWNED_POSE;
        model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_DROWNED, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    } else {
        this->m_corpseFlags &= ~CGCorpse_C::RUNTIME_FLAGS::DROWNED_POSE;
        model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_DEAD, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }

    if (this->m_component) {
        for (uint32_t slot = 0; slot <= EQUIPPED_LAST; slot++) {
            ItemDisplayInfoRec rec;

            if (!g_itemDisplayInfoDB.GetRecord(this->m_corpse->m_corpseFieldItem[slot] & 0xFFFFFF, &rec) || slot == INVSLOT_RANGED) {
                continue;
            }

            if (slot == INVSLOT_MAINHAND || slot == INVSLOT_OFFHAND) {
                CGItem_C* item = static_cast<CGItem_C*>(ClntObjMgrObjectPtr(WOWGUID{ this->m_corpse->m_corpseFieldItem[slot] }, TYPE_ITEM, __FILE__, __LINE__));

                if (item) {
                    CM2Model* worldModel = this->m_worldModel;
                    bool shield = item->GetInventoryType() == INVTYPE_SHIELD;
                    CCharacterComponent::AddHandItem(worldModel, &rec, static_cast<INVENTORY_SLOTS>(slot), item->GetSheatheType(), false, shield, false, 0);
                }

                continue;
            }

            if (slot == INVSLOT_HEAD) {
                if (this->m_corpse->m_corpseFieldFlags & CORPSE_FIELD_FLAGS::CORPSE_FIELD_FLAG_HIDE_HELM) {
                    continue;
                }
            } else if (slot == INVSLOT_BACK && (this->m_corpse->m_corpseFieldFlags & CORPSE_FIELD_FLAGS::CORPSE_FIELD_FLAG_HIDE_CLOAK)) {
                continue;
            }

            this->m_component->AddItemBySlot(static_cast<INVENTORY_SLOTS>(slot), rec.m_ID, 0);

            if (slot == INVSLOT_TABARD && (rec.m_flags & ItemDisplayInfoRec::DISPLAY_FLAGS::GUILD_TABARD)) {
                this->ApplyGuildColor(1);
            }
        }
    }
}

void CGCorpse_C::PostInit(uint32_t time, const CClientObjCreate& create, bool reenable) {
    this->m_passenger.PostInit(create.move.status.position);

    if (!this->GetTransportGUID()) {
        this->m_passenger.SetRawFacing(create.move.status.facing);
    }

    this->CGObject_C::PostInit(time, create, reenable);
    this->Dress();

    if ((this->CanBeLooted()) && !this->m_lootEffect) {
        const SpellVisualEffectNameRec* effect = GetSpecialSpellVisualEffectNameRec(SPECIALEFFECT_LOOTART);
        this->m_lootEffect = this->m_worldModel->m_scene->CreateModel(effect->m_fileName, 0);

        if (this->m_lootEffect) {
            this->m_lootEffect->AttachToParent(this->m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, nullptr, 0);
        }
    }

    if (!this->IsClaimed() && this->m_corpse->m_corpseFieldOwner == ClntObjMgrGetActivePlayer()) {
        CGGameUI::SetActiveCorpse(this->m_obj->m_guid);
    }
}

CGCorpse_C::~CGCorpse_C() {
    if (this->m_component) {
        CCharacterComponent::FreeComponent(this->m_component);
    }

    if (this->m_lootEffect) {
        if (this->m_lootEffect->m_attachParent) {
            this->m_lootEffect->DetachFromParent();
        }

        this->m_lootEffect->Release();
        this->m_lootEffect = nullptr;
    }
}

const char* CGCorpse_C::GetPortraitTexture() const {
    uint32_t displayId = this->m_corpse->m_corpseFieldDisplayId;

    if (!displayId) {
        return nullptr;
    }

    const CreatureDisplayRow* rec = CreatureLooks::FindDisplay(displayId);

    return rec ? rec->portraitTextureName : nullptr;
}

BOOL CGCorpse_C::ShouldFadeout() {
    return !this->m_component || (TextureIsReadyNow(this->m_component->GetBaseTexture()) && this->m_component->RenderPrep(0));
}

BOOL CGCorpse_C::CanBeLooted() const {
    return this->m_corpse->m_corpseFieldDynamicFlags & CORPSE_DYNAMIC_FLAGS::CORPSE_DFLAG_LOOTABLE;
}

uint32_t CGCorpse_C::GetFactionTemplate() const {
    ChrRacesRec* rec = g_chrRacesDB.GetRecord(this->m_corpse->m_corpseFieldBytes1[1]);

    return rec ? rec->m_factionID : 0;
}

float CGCorpse_C::GetDisplayScale() const {
    const CreatureDisplayRow* displayRec = CreatureLooks::FindDisplay(this->m_corpse->m_corpseFieldDisplayId);

    if (displayRec) {
        const CreatureModelRow* modelRec = CreatureLooks::ModelOf(*displayRec);

        if (modelRec) {
            return modelRec->modelScale * displayRec->modelScale;
        }
    }

    return 1.0f;
}

float CGCorpse_C::GetTrueScale() const {
    return this->GetDisplayScale() * this->m_scaleModifier * this->m_scale;
}

BOOL CGCorpse_C::CanHighlight() const {
    return !this->IsClaimed() || (this->CanBeLooted());
}

void CGCorpse_C::Initialize() {
    ClntObjMgrSetTypeMirrorHandler(ID_CORPSE, offsetof(CGCorpseData, m_corpseFieldFlags), sizeof(uint32_t), CorpseFlagUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_CORPSE, offsetof(CGCorpseData, m_corpseFieldDynamicFlags), sizeof(uint32_t), CorpseDynamicFlagUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
}

void CGCorpse_C::ShowLootEffect() {
    if (this->m_lootEffect) {
        return;
    }

    const SpellVisualEffectNameRec* effect = GetSpecialSpellVisualEffectNameRec(SPECIALEFFECT_LOOTART);
    this->m_lootEffect = this->m_worldModel->m_scene->CreateModel(effect->m_fileName, 0);

    if (this->m_lootEffect) {
        this->m_lootEffect->AttachToParent(this->m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, nullptr, 0);
    }
}

void CGCorpse_C::OnFlagChanged(uint32_t oldFlags) {
    if (this->m_lootEffect) {
        if (this->m_lootEffect->m_attachParent) {
            this->m_lootEffect->DetachFromParent();
        }

        this->m_lootEffect->Release();
        this->m_lootEffect = nullptr;
    }

    this->Fadeout();
    STORM_ASSERT(IsClaimed());

    if (this->m_component) {
        CCharacterComponent::FreeComponent(this->m_component);
        this->m_component = nullptr;
    }

    this->m_corpseFlags &= ~CGCorpse_C::RUNTIME_FLAGS::GROUND_NORMAL_CACHED;
    const char* fileName;

    if (!this->GetModelFileName(&fileName)) {
        return;
    }

    CM2Model* model = World::s_m2Scene->CreateModel(fileName, 0);
    this->SetModel(model);

    if (this->CanBeLooted()) {
        this->ShowLootEffect();
    }

    if (model) {
        model->Release();
    }

    this->AddWorldObject();
}

void CGCorpse_C::OnDynamicFlagChanged(uint32_t oldFlags) {
    if (!((static_cast<uint8_t>(oldFlags) ^ this->m_corpse->m_corpseFieldDynamicFlags) & CORPSE_DYNAMIC_FLAGS::CORPSE_DFLAG_LOOTABLE)) {
        return;
    }

    if (this->CanBeLooted()) {
        this->ShowLootEffect();
        return;
    }

    if (this->m_lootEffect) {
        if (this->m_lootEffect->m_attachParent) {
            this->m_lootEffect->DetachFromParent();
        }

        this->m_lootEffect->Release();
        this->m_lootEffect = nullptr;
    }
}

int32_t CGCorpse_C::CorpseFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);
    CGCorpse_C* corpsePtr = static_cast<CGCorpse_C*>(ClntObjMgrObjectPtr(guid, TYPE_CORPSE, __FILE__, __LINE__));
    STORM_ASSERT(corpsePtr);

    if (corpsePtr) {
        corpsePtr->OnFlagChanged(*static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

int32_t CGCorpse_C::CorpseDynamicFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);
    CGCorpse_C* corpsePtr = static_cast<CGCorpse_C*>(ClntObjMgrObjectPtr(guid, TYPE_CORPSE, __FILE__, __LINE__));
    STORM_ASSERT(corpsePtr);

    if (corpsePtr) {
        corpsePtr->OnDynamicFlagChanged(*static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

C3Vector CGCorpse_C::GetPosition() const {
    return this->m_passenger.GetPosition(this->m_passenger.m_position);
}

C3Vector CGCorpse_C::GetRawPosition() const {
    return this->m_passenger.m_position;
}

uint64_t CGCorpse_C::GetTransportGUID() const {
    return this->m_passenger.GetTransportGUID().m_guid;
}

float CGCorpse_C::GetFacing() const {
    return this->m_passenger.GetFacing();
}

void CGCorpse_C::ModelLoaded(CM2Model* model) {
    STORM_ASSERT(model == GetModel());

    this->CGObject_C::ModelLoaded(model);

    if (this->m_corpseFlags & CGCorpse_C::RUNTIME_FLAGS::DROWNED_POSE) {
        model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_DROWNED, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    } else {
        model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_DEAD, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }

    this->m_selectionRadius = model->GetBoundingSphere().r * 0.5f;
}

void CGCorpse_C::PostReenable() {
    this->m_passenger.Reenable();
    CGObject_C::PostReenable();
}

int32_t CGCorpse_C::GetModelFileName(const char** name) const {
    static char s_modelName[260];

    if (this->IsClaimed()) {
        ChrRacesRec* race = g_chrRacesDB.GetRecord(this->m_corpse->m_corpseFieldBytes1[1]);

        if (!race) {
            return 0;
        }

        SStrPrintf(s_modelName, sizeof(s_modelName), "World\\Generic\\PassiveDoodads\\DeathSkeletons\\%s%sDeathSkeleton.mdx", race->m_clientFileString, s_sexNames[this->m_corpse->m_corpseFieldBytes1[2]]);
        *name = s_modelName;
        return 1;
    }

    uint32_t displayId = this->m_corpse->m_corpseFieldDisplayId;
    const CreatureDisplayRow* display = CreatureLooks::FindDisplay(displayId);

    if (!display) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_MODELS, "INVALIDPLAYERDISPLAYID|%d|%d|%d", displayId, this->m_corpse->m_corpseFieldBytes1[1], this->m_corpse->m_corpseFieldBytes1[2]);
        return 0;
    }

    const CreatureModelRow* model = this->GetModelRow(*display);

    if (!model) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_MODELS, "INVALIDPLAYERMODELRECORD|%d|%d|%d", display->modelId, this->m_corpse->m_corpseFieldBytes1[1], this->m_corpse->m_corpseFieldBytes1[2]);
        return 0;
    }

    *name = model->modelName;
    return *name != nullptr;
}

void CGCorpse_C::ShouldRender(uint32_t flags, int32_t& render, int32_t& hidden) {
    CGObject_C::ShouldRender(flags, render, hidden);

    if (render || hidden) {
        if (this->m_component) {
            this->m_component->Prep();
        }
    } else if (((this->m_corpseFlags & CGCorpse_C::RUNTIME_FLAGS::DROWNED_POSE) && this->IsClaimed()) || (this->m_component && !this->m_component->RenderPrep(0))) {
        hidden = 1;
    }
}

void CGCorpse_C::Disable() {
    CGObject_C::Disable();
    this->m_passenger.m_link.Unlink();

    if (!this->IsClaimed() && this->m_corpse->m_corpseFieldOwner == ClntObjMgrGetActivePlayer()) {
        CGGameUI::SetActiveCorpse(WOWGUID());
    }

    if (this->m_lootEffect) {
        if (this->m_lootEffect->m_attachParent) {
            this->m_lootEffect->DetachFromParent();
        }

        this->m_lootEffect->Release();
        this->m_lootEffect = nullptr;
    }
}

void CGCorpse_C::Reenable() {
    CGObject_C::Reenable();
    this->m_corpseFlags &= ~CGCorpse_C::RUNTIME_FLAGS::GROUND_NORMAL_CACHED;

    if (this->CanBeLooted()) {
        this->ShowLootEffect();
    }

    if (this->m_worldModel) {
        this->AddWorldObject();
    }

    if (!this->IsClaimed() && this->m_corpse->m_corpseFieldOwner == ClntObjMgrGetActivePlayer()) {
        CGGameUI::SetActiveCorpse(this->m_obj->m_guid);
    }
}

void CGCorpse_C::OnRightClick() {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    if ((player->Mount().m_displayId <= 0 || (player->m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING)) && (this->CanBeLooted())) {
        if (player->m_obj->m_guid != CGUnit_C::s_activeMover) {
            return;
        }

        if ((player->GetClientStandState() != UNIT_STANDING)) {
            if (!player->CanAutoStand()) {
                CGGameUI::DisplayError(ERR_LOOT_NOTSTANDING);
                return;
            }

            player->ChangeStandState(UNIT_STANDING);
        }

        player->SetAutoLoot(CGGameUI::IsAutoLooting());
        player->LootCorpse(this, player->CanAutoInteract());
    } else if ((this->m_corpse->m_corpseFieldFlags & CORPSE_FIELD_FLAGS::CORPSE_FIELD_FLAG_SKINNABLE) && CGSpellBook::GetSkinningSpell(this) && !player->CanAssist(this)) {
        player->HandleSkinning(this, player->CanAutoInteract(), true);
    }
}

void CGCorpse_C::RenderTargetSelection() const {
    C3Vector position = this->GetPosition();
    float size = this->GetTrueScale() * this->m_selectionRadius;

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
    C3Vector center = this->GetPosition();
    CGObject_C::BuildSelectionRotMatrix(&matrix, &center);
    g_theGxDevicePtr->RsPush();

    if (CGObject_C::SetCircleRenderStates()) {
        ProjectTex::Render2d(box, s_deadSelectionColor, &matrix, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_NONE, 0.4f);
    }

    g_theGxDevicePtr->RsPop();
}

C3Vector CGCorpse_C::GetGroundNormal() {
    if (!(this->m_corpseFlags & CGCorpse_C::RUNTIME_FLAGS::GROUND_NORMAL_CACHED) && this->GetObjectModel() && this->GetObjectModel()->IsLoaded(0, 0)) {
        static World::FacetData s_facets;
        CAaBox box = this->GetObjectModel()->GetBoundingBox();
        float scale = this->GetScale();
        float height = (box.t.z - box.b.z) * scale;
        box *= scale;
        box += this->GetPosition();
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
                this->m_groundNormal = C3Vector(x * inverse, y * inverse, z * inverse);
            }
        }

        this->m_corpseFlags |= CGCorpse_C::RUNTIME_FLAGS::GROUND_NORMAL_CACHED;
    }

    return this->m_groundNormal;
}

int32_t CGCorpse_C::Animate(float elapsed) {
    for (CEffect* effect = this->m_effectList; effect; ) {
        CEffect* next = effect->m_next;
        effect->EffectUpdate();
        effect = next;
    }

    CM2Model* model = this->GetObjectModel();

    if (model) {
        C3Vector up = this->GetGroundNormal();
        model->SetWorldTransform(this->GetPosition(), this->GetRenderFacing(), this->GetTrueScale(), up, CM2Model::USE_MODEL_ALIGNMENT);
    }

    return 1;
}
