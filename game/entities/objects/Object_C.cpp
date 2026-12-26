#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/ObjectBehaviour.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/ecs/Ecs.h"
#include "game/entities/items/Container.h"
#include "game/entities/objects/DynamicObject.h"
#include "game/entities/game-objects/GameObject.h"
#include "game/entities/items/Items.h"
#include "engine/math/Color.h"
#include "game/ui/input/Types.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/CGxDevice.h"
#include "game/world/shadows/ProjectTex.h"
#include "engine/base/Handle.h"
#include "engine/console/ConsoleVar.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/CImVector.h"
#include "game/data/dbc/DBClient.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/ObjectEffect.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/camera/Camera.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/time/FrameTime.h"
#include "game/world/World.h"
#include "engine/models/M2Shared.h"
#include "engine/models/data/ModelData.h"
#include "engine/math/geometry/CAaSphere.h"
#include "game/world/map/CMap.h"
#include "game/entities/corpses/Corpses.h"
#include <cstdint>
#include <windows.h>
#include "engine/base/Types.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitFrame.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitState.h"
#include "engine/services/SysMessage.h"
#include "game/ui/action-bars/PetInfo.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/ui/map/MinimapFrame.h"
#include "engine/math/cmath.h"
#include "game/spells/Spell_C.h"
#include "game/spells/SpellEnums.h"
#include <cmath>
#include "game/entities/items/Bag_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/sound/SoundInterface2.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "engine/platform/TimeManager.h"
#include "game/spells/SpellVisuals.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/movement/MovementShared.h"
#include "game/entities/movement/Passenger.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/data/records/SpellVisualKitModelAttachRec.h"
#include "game/data/records/SpellRec.h"
#include "engine/graphics/shader-effects/Types.h"

CGObject_C::InteractIcon CGObject_C::s_interactIconModelInfo[INTERACTICON_NUMITEMS] = {
    { nullptr, 1.0f, nullptr },
    { nullptr, 1.0f, "Interface\\Buttons\\TalkToMe.mdx" },
    { nullptr, 1.0f, "Interface\\Buttons\\TalkToMeQuestion_LTBlue.mdx" },
    { nullptr, 1.0f, "Interface\\Buttons\\TalkToMeBlue.mdx" },
    { nullptr, 1.0f, "Interface\\Buttons\\TalkToMe.mdx" },
    { nullptr, 1.0f, "Interface\\Buttons\\TalkToMeQuestion_Grey.mdx" },
    { nullptr, 1.0f, "Interface\\Buttons\\TalkToMeGrey.mdx" },
    { nullptr, 1.0f, "Interface\\Buttons\\TalkToMeGreen.mdx" },
    { nullptr, 1.0f, nullptr },
    { nullptr, 1.0f, "Interface\\Buttons\\TalkToMeQuestionMark.mdx" },
    { nullptr, 1.0f, "Interface\\Buttons\\TalkToMeQuestion_LTBlue.mdx" },
    { nullptr, 1.0f, "Interface\\Buttons\\TalkToMeBlue.mdx" },
};

const uint32_t CGObject_C::s_questStatusIcons[QUEST_GIVER_STATUS::QUEST_GIVER_NUMITEMS] = {
    INTERACT_ICON_NONE,
    INTERACT_ICON_GREY,
    INTERACT_ICON_TALK_TO_ME,
    INTERACT_ICON_QUESTION_LTBLUE,
    INTERACT_ICON_BLUE,
    INTERACT_ICON_QUESTION_GREY,
    INTERACT_ICON_QUESTION_LTBLUE_10,
    INTERACT_ICON_BLUE_11,
    INTERACT_ICON_TALK_TO_ME_4,
    INTERACT_ICON_QUESTION_MARK,
    INTERACT_ICON_QUESTION_MARK,
};

HTEXTURE CGObject_C::s_selectionTexture;

static void LoadInteractIcons(int32_t load) {
    for (uint32_t i = 0; i < sizeof(CGObject_C::s_interactIconModelInfo) / sizeof(CGObject_C::s_interactIconModelInfo[0]); i++) {
        CGObject_C::InteractIcon& icon = CGObject_C::s_interactIconModelInfo[i];

        if (icon.model) {
            icon.model->Release();
            icon.model = nullptr;
        }

        if (!load) {
            icon.model = nullptr;
        } else if (icon.fileName && *icon.fileName) {
            icon.model = World::s_m2Scene->CreateModel(icon.fileName, 0);
            STORM_ASSERT(CGObject_C::s_interactIconModelInfo[i].model);
        }
    }
}

static int32_t UpdateAllWorldObjectsCallback(WOWGUID guid, void* param) {
    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

    if (object) {
        object->UpdateWorldObject(0);
    }

    return 1;
}

static int32_t UpdateAllObjectEffectManagersCallback(CGObject_C* object) {
    if (object->m_effectManager) {
        object->m_effectManager->UpdateAllPlayingEffects();
    }

    return 1;
}

static int32_t ScaleUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

    if (object) {
        object->HandleScaleUpdate(*static_cast<const float*>(oldValue));
    }

    return 1;
}

void CGObject_C::ModelLoaded(CM2Model* model) {
    this->m_behaviour->m_modelLoaded(*this, model);
}

void CGObject_C::AddWorldObject() {
    if (!this->m_worldModel) {
        const char* fileName;

        if (this->GetModelFileName(&fileName)) {
            CM2Model* model = World::s_m2Scene->CreateModel(fileName, 0);

            STORM_ASSERT(model);

            if (model != this->m_worldModel) {
                this->SetModelFinish(this->SetModelStart(model));
            }

            model->Release();
        }

        if (!this->m_worldModel) {
            return;
        }
    }

    if (ClntObjMgrGetPlayerType()) {
        return;
    }

    if (this->m_worldObject) {
        SysMsgPrintf(SYSMSG_WARNING, SYSMSG_FILTER_WORLD, "OBJECTALREADYACTIVE|0x%016I64X", this->m_obj->m_guid.m_guid);
        return;
    }

    uint32_t flags = 0;

    if (this->m_obj->m_type & TYPE_GAMEOBJECT) {
        flags = (MAP_OBJECT_CREATE_FLAG_COLLIDABLE | MAP_OBJECT_CREATE_FLAG_NO_BLOB_SHADOW | MAP_OBJECT_CREATE_FLAG_LINK_MULTIPLE_WMO_GROUPS);
    } else if (this->m_obj->m_type & TYPE_DYNAMICOBJECT) {
        flags = (MAP_OBJECT_CREATE_FLAG_NO_BLOB_SHADOW | MAP_OBJECT_CREATE_FLAG_LINK_MULTIPLE_WMO_GROUPS);
    } else if (this->m_obj->m_type & TYPE_CORPSE) {
        if (Corpse::From(this).Fields().IsBones()) {
            flags = MAP_OBJECT_CREATE_FLAG_NO_BLOB_SHADOW;
        }
    } else if (this->m_obj->m_type & TYPE_UNIT) {
        Unit unit = Unit::From(this);

        if (Units::IsLinkAll(unit)) {
            flags = MAP_OBJECT_CREATE_FLAG_LINK_MULTIPLE_WMO_GROUPS;
        }

        if (Units::HasNoShadowBlob(unit)) {
            flags |= MAP_OBJECT_CREATE_FLAG_NO_BLOB_SHADOW;
        }

        flags |= MAP_OBJECT_CREATE_FLAG_USE_CHARACTER_AMBIENT;

        if (this->m_obj->m_type & TYPE_PLAYER) {
            flags |= MAP_OBJECT_CREATE_FLAG_UNKNOWN_5;
        }
    }

    this->m_worldObject = CMap::ObjectCreate(this->GetObjectModel(), CGWorldFrame::ObjectEnumProc, nullptr, this->m_obj->m_guid.m_guid, 0, flags);

    if ((this->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_INITED) && !(this->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_REENABLE_PENDING)) {
        this->UpdateWorldObject(0);
    }
}

void CGObject_C::UpdateInteractIcon() {
    this->m_behaviour->m_updateInteractIcon(*this);
}

void ObjectBase::UpdateInteractIconScale(CGObject_C& object) {
    if (!object.m_interactIcon || !object.m_interactIcon->m_attachParent || !object.m_worldModel || !object.m_worldModel->IsLoaded(0, 0)) {
        return;
    }

    C44Matrix attachment = object.m_worldModel->GetAttachmentWorldTransform(object.m_interactIcon->m_attachmentId);
    float scaleSq = attachment.a1 * attachment.a1 + attachment.a2 * attachment.a2 + attachment.a0 * attachment.a0;

    STORM_ASSERT(CMath::finite_(scaleSq));

    if (!(0.0f < scaleSq)) {
        return;
    }

    float scale = PlayerNameComputeScale(&object) / CMath::sqrt_(scaleSq);

    if (fequal(scale, 1.0f) || !(0.0f < scale)) {
        return;
    }

    C44Matrix matrix;
    matrix = object.m_interactIcon->m_worldTransform;
    float current = CMath::sqrt_(matrix.a1 * matrix.a1 + matrix.a2 * matrix.a2 + matrix.a0 * matrix.a0);

    if (0.01f < current && fabsf(scale - current) > 0.01f) {
        matrix.Scale(scale / current);
        object.m_interactIcon->SetWorldTransform(matrix);
    }
}

void ObjectBase::ObjectNameVisibilityChanged(CGObject_C& object) {
    if (!object.m_interactIcon) {
        return;
    }

    if (PlayerNameShowing(object.m_nameDesc)) {
        object.m_interactIcon->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_STAND_HIGH, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    } else {
        object.m_interactIcon->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }
}

void CGObject_C::PostReenable() {
    this->m_behaviour->m_postReenable(*this);
}

void CGObject_C::Reenable() {
    this->m_behaviour->m_reenable(*this);
}

void CGObject_C::Disable() {
    this->m_behaviour->m_disable(*this);
}

void CGObject_C::Fadeout() {
    if (!this->m_worldObject) {
        return;
    }

    if (this->ShouldFadeout()) {
        if (this->GetObjectModel() && !this->GetObjectModel()->m_attachParent) {
            this->Animate(0.0f);
        }

        CGObject_C::PrepareToFadeInt(this->m_worldObject, this->m_fade->m_alpha * ONE_OVER_255, this->GetTransportGUID());
        this->m_worldObject = nullptr;
    } else {
        World::ObjectDestroy(this->m_worldObject);
        this->m_worldObject = nullptr;
    }
}

void CGObject_C::UpdateEffectAttachments() {
    if (this->m_worldModel && this->m_worldModel->IsLoaded(0, 0)) {
        CEffect* effect = this->m_effectList;

        while (effect) {
            CEffect* next = effect->m_next;

            if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_POST_INITIALIZED) {
                effect->UpdateAttachment();
            }

            effect = next;
        }
    }
}

void ObjectBase::PreAnimate(CGObject_C& object, CGWorldFrame* worldFrame) {
    if (CGGameUI::m_lockedTarget == object.m_obj->m_guid && ClntObjMgrGetActivePlayer() != object.m_obj->m_guid && CGObject_C::s_cvObjectSelectionCircle->m_intValue) {
        worldFrame->m_trackedEffectGuidA = object.m_obj->m_guid;
    }

    if (CGPetInfo::GetTarget() == object.m_obj->m_guid && ClntObjMgrGetActivePlayer() != object.m_obj->m_guid) {
        worldFrame->m_trackedEffectGuidB = object.m_obj->m_guid;
    }

    uint32_t time = FrameTime::s_curTimeMs;
    object.ApplyAlpha(time);

    if (object.m_scaleChangeTime && time > object.m_scaleChangeTime) {
        int32_t elapsed = time - object.m_scaleChangeTime;

        if (elapsed < 2000) {
            object.m_scale = (object.GetScale() - object.m_scaleChangeStart) * (-cosf(elapsed * 0.0005f * PI) * 0.5f + 0.5f) + object.m_scaleChangeStart;
            object.ScaleChangeUpdate();
        } else {
            object.m_scale = object.m_obj->m_scale;
            object.m_scaleChangeTime = 0;
            object.ScaleChangeFinished();
        }
    }
}

void CGObject_C::SetModelFinish(CM2Model* model) {
    CEffect* effect = this->m_effectList;

    while (effect) {
        CEffect* next = effect->m_next;
        effect->DetachFromParent();

        if (this->m_worldModel->IsLoaded(0, 0)) {
            effect->UpdateAttachment();
        }

        effect = next;
    }

    if (model) {
        model->SetLoadedCallback(nullptr, nullptr);

        if (model->m_attachParent) {
            model->DetachFromParent();
        }

        model->Release();
    }

    if (this->m_worldModel) {
        this->m_worldModel->SetLoadedCallback(CGObject_C::ModelLoadedCallback, this);
    }

    if (this->m_worldObject) {
        CM2Model* worldModel = this->m_worldModel;

        if (worldModel == this->GetObjectModel()) {
            World::ObjectSetModel(this->m_worldObject, worldModel);
        }
    }
}

void CGObject_C::UpdateWorldObject(int32_t skipEntityUpdate) {
    this->m_behaviour->m_updateWorldObject(*this, skipEntityUpdate);
}

void CGObject_C::ModelLoadedCallback(CM2Model* model, void* arg) {
    CGObject_C* object = static_cast<CGObject_C*>(arg);

    if (object) {
        object->ModelLoaded(model);
    }
}

void CGObject_C::LoopEffectHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    CEffect* effect = reinterpret_cast<CEffect*>(static_cast<uintptr_t>(param));

    if (!interrupted && effect && effect->m_model) {
        effect->m_model->SetBoneSequence(M2_KEY_BONE_NONE, sequenceId, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }
}

CGObject_C::CGObject_C() {
    this->m_entity = 0;
    this->m_fade = nullptr;
    this->m_behaviour = &g_commonBehaviour;
    this->m_state = nullptr;
    this->m_place = nullptr;
}

void CGObject_C::HandleOutOfRange(OUT_OF_RANGE_TYPE type) {
    this->m_behaviour->m_handleOutOfRange(*this, type);
}

BOOL CGObject_C::ShouldFadeout() {
    return this->m_behaviour->m_shouldFadeout(*this);
}

void ObjectBase::UpdateDisplayInfo(CGObject_C& object, BOOL force) {
}

C3Vector CGObject_C::GetNamePosition() const {
    return this->m_behaviour->m_getNamePosition(*this);
}

const CGBag_C* CGObject_C::GetBag() const {
    return this->m_behaviour->m_getBag(*this);
}

CGBag_C* CGObject_C::GetBag() {
    return this->m_behaviour->m_getBag(*this);
}

C3Vector CGObject_C::GetPosition() const {
    return this->m_behaviour->m_getPosition(*this);
}

C3Vector CGObject_C::GetRawPosition() const {
    return this->m_behaviour->m_getRawPosition(*this);
}

float CGObject_C::GetFacing() const {
    return this->m_behaviour->m_getFacing(*this);
}

float CGObject_C::GetRawFacing() const {
    return this->m_behaviour->m_getRawFacing(*this);
}

float CGObject_C::GetScale() const {
    return this->m_behaviour->m_getScale(*this);
}

uint64_t CGObject_C::GetTransportGUID() const {
    return this->m_place ? this->m_place->GetTransportGUID().m_guid : 0;
}

C4Quaternion CGObject_C::GetRotation() const {
    return this->m_behaviour->m_getRotation(*this);
}

void CGObject_C::SetFrameOfReference(const C44Matrix* matrix) {
    this->m_behaviour->m_setFrameOfReference(*this, matrix);
}

BOOL CGObject_C::IsQuestGiver() const {
    return this->m_behaviour->m_isQuestGiver(*this);
}

void CGObject_C::RefreshInteractIcon() {
    this->m_behaviour->m_refreshInteractIcon(*this);
}

void CGObject_C::UpdateInteractIconAttach() {
    this->m_behaviour->m_updateInteractIconAttach(*this);
}

int32_t CGObject_C::GetModelFileName(const char** name) const {
    return this->m_behaviour->m_getModelFileName(*this, name);
}

void ObjectBase::ScaleChangeUpdate(CGObject_C& object) {
}

void ObjectBase::ScaleChangeFinished(CGObject_C& object) {
}

void CGObject_C::RenderTargetSelection() const {
    this->m_behaviour->m_renderTargetSelection(*this);
}

void ObjectBase::RenderPetTargetSelection(const CGObject_C& object) {
}

void ObjectBase::Render(CGObject_C& object) {
}

int32_t ObjectBase::GetSelectionHighlightColor(const CGObject_C& object, CImVector* color) {
    *reinterpret_cast<uint32_t*>(color) = COLOR_WHITE_ARGB;
    return 1;
}

float CGObject_C::GetTrueScale() const {
    return this->m_behaviour->m_getTrueScale(*this);
}

void ObjectBase::ApplyAlpha(CGObject_C& object, uint32_t time) {
    CM2Model* model = object.GetObjectModel();

    if (!model) {
        return;
    }

    if (object.m_fade->m_fadeDuration) {
        if (static_cast<int32_t>(time - object.m_fade->m_fadeStartTime - object.m_fade->m_fadeDuration) < 0) {
            object.m_fade->m_alpha = object.m_fade->m_fadeStartAlpha + static_cast<int32_t>((object.m_fade->m_fadeEndAlpha - object.m_fade->m_fadeStartAlpha) * (time - object.m_fade->m_fadeStartTime)) / static_cast<int32_t>(object.m_fade->m_fadeDuration);
        } else {
            object.m_fade->m_fadeDuration = 0;
            object.m_fade->m_alpha = object.m_fade->m_fadeEndAlpha;
        }
    }

    model->SetFadeAlpha(static_cast<float>(object.m_fade->m_alphaScale) * object.m_fade->m_alpha * (1.0f / 65025.0f));
}

int32_t CGObject_C::Animate(float elapsed) {
    return this->m_behaviour->m_animate(*this, elapsed);
}

void CGObject_C::ShouldRender(uint32_t flags, int32_t& render, int32_t& hidden) {
    this->m_behaviour->m_shouldRender(*this, flags, render, hidden);
}

float ObjectBase::GetRenderFacing(const CGObject_C& object) {
    return object.GetFacing();
}

void ObjectBase::OnSpecialMountAnim(CGObject_C& object) {
}

BOOL CGObject_C::IsSolidSelectable() const {
    return this->m_behaviour->m_isSolidSelectable(*this);
}

BOOL CGObject_C::IsCollidable(int32_t flags) const {
    return this->m_behaviour->m_isCollidable(*this, flags);
}

BOOL CGObject_C::CanHighlight() const {
    return this->m_behaviour->m_canHighlight(*this);
}

BOOL ObjectBase::CanBeTargetted(const CGObject_C& object) {
    return 0;
}

int32_t CGObject_C::FloatingTooltip() const {
    return this->m_behaviour->m_floatingTooltip(*this);
}

void CGObject_C::OnRightClick() {
    this->m_behaviour->m_onRightClick(*this);
}

BOOL CGObject_C::IsHighlightSuppressed() const {
    return this->m_behaviour->m_isHighlightSuppressed(*this);
}

C44Matrix CGObject_C::GetMatrix() const {
    return this->m_behaviour->m_getMatrix(*this);
}

int32_t ObjectBase::UpdateObjectNameString(CGObject_C& object, int32_t flags, char* buffer, uint32_t bufferSize) {
    STORM_ASSERT(buffer);
    STORM_ASSERT(bufferSize);

    if (object.GetObjectName()) {
        SStrPrintf(buffer, bufferSize, "%s", object.GetObjectName());
    } else {
        *buffer = '\0';
    }

    return 1;
}

BOOL ObjectBase::ShouldRenderObjectName(const CGObject_C& object, uint32_t flags) {
    if (object.m_interactIcon) {
        return 0;
    }

    return (flags & OBJECT_NAME_UNKNOWN_0x800) != 0;
}

CM2Model* ObjectBase::GetObjectModel(const CGObject_C& object) {
    return object.m_worldModel;
}

const char* CGObject_C::GetObjectName() const {
    return this->m_behaviour->m_getObjectName(*this);
}

int32_t CGObject_C::GetPageTextID(void (*callback)(int32_t, const WOWGUID&, void*, bool)) const {
    return this->m_behaviour->m_getPageTextID(*this, callback);
}

void ObjectBase::CleanUpVehicleBoneAnimsBeforeObjectModelChange(CGObject_C& object) {
}

BOOL CGObject_C::ShouldFadeIn() const {
    return this->m_behaviour->m_shouldFadeIn(*this);
}

float CGObject_C::GetBaseAlpha() const {
    return this->m_behaviour->m_getBaseAlpha(*this);
}

bool CGObject_C::IsTransport() const {
    return this->m_behaviour->m_isTransport(*this);
}

BOOL CGObject_C::IsPointInside(const C3Vector& point) const {
    return this->m_behaviour->m_isPointInside(*this, point);
}

int32_t CGObject_C::AddPassenger(CPassenger* passenger, int32_t reason) {
    return this->m_behaviour->m_addPassenger(*this, passenger, reason);
}

void CGObject_C::UpdateInteractIconScale() {
    this->m_behaviour->m_updateInteractIconScale(*this);
}

void CGObject_C::ObjectNameVisibilityChanged() {
    this->m_behaviour->m_objectNameVisibilityChanged(*this);
}

void CGObject_C::PreAnimate(CGWorldFrame* worldFrame) {
    this->m_behaviour->m_preAnimate(*this, worldFrame);
}

void CGObject_C::UpdateDisplayInfo(BOOL force) {
    this->m_behaviour->m_updateDisplayInfo(*this, force);
}

void CGObject_C::ScaleChangeUpdate() {
    this->m_behaviour->m_scaleChangeUpdate(*this);
}

void CGObject_C::ScaleChangeFinished() {
    this->m_behaviour->m_scaleChangeFinished(*this);
}

void CGObject_C::RenderPetTargetSelection() const {
    this->m_behaviour->m_renderPetTargetSelection(*this);
}

void CGObject_C::Render() {
    this->m_behaviour->m_render(*this);
}

int32_t CGObject_C::GetSelectionHighlightColor(CImVector* color) const {
    return this->m_behaviour->m_getSelectionHighlightColor(*this, color);
}

void CGObject_C::ApplyAlpha(uint32_t time) {
    this->m_behaviour->m_applyAlpha(*this, time);
}

float CGObject_C::GetRenderFacing() const {
    return this->m_behaviour->m_getRenderFacing(*this);
}

void CGObject_C::OnSpecialMountAnim() {
    this->m_behaviour->m_onSpecialMountAnim(*this);
}

BOOL CGObject_C::CanBeTargetted() const {
    return this->m_behaviour->m_canBeTargetted(*this);
}

int32_t CGObject_C::UpdateObjectNameString(int32_t flags, char* buffer, uint32_t bufferSize) {
    return this->m_behaviour->m_updateObjectNameString(*this, flags, buffer, bufferSize);
}

BOOL CGObject_C::ShouldRenderObjectName(uint32_t flags) const {
    return this->m_behaviour->m_shouldRenderObjectName(*this, flags);
}

CM2Model* CGObject_C::GetObjectModel() const {
    return this->m_behaviour->m_getObjectModel(*this);
}

void CGObject_C::CleanUpVehicleBoneAnimsBeforeObjectModelChange() {
    this->m_behaviour->m_cleanUpVehicleBoneAnimsBeforeObjectModelChange(*this);
}

void CGObject_C::PlaySpellVisualKit_PlayAnims(const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, BOOL playAnim, BOOL harmful, WOWGUID guid, uint32_t effectFadeTime, const SpellVisualRec* visual, uint32_t effectFlags, BOOL hasEffect) {
    this->m_behaviour->m_playSpellVisualKit_PlayAnims(*this, spell, kit, type, position, playAnim, harmful, guid, effectFadeTime, visual, effectFlags, hasEffect);
}

void CGObject_C::PlaySpellVisualKit_HandleWeapons(const SpellRec* spell, const SpellVisualKitRec* kit, const C3Vector* position, WOWGUID guid, uint32_t fadeTime, uint32_t flags, void (*callback)(CM2Model*, uint32_t, uint32_t, int32_t, uint32_t, uint64_t), BOOL* hasEffect) {
    this->m_behaviour->m_playSpellVisualKit_HandleWeapons(*this, spell, kit, position, guid, fadeTime, flags, callback, hasEffect);
}

BOOL CGObject_C::PlaySpellVisualKit_DelayLightningEffects(const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, WOWGUID guid, BOOL playAnim, BOOL harmful, BOOL skipBeamWait, int32_t lightningAttachment, uint32_t unusedFlags, const SpellVisualRec* visual) {
    return this->m_behaviour->m_playSpellVisualKit_DelayLightningEffects(*this, spell, kit, type, position, guid, playAnim, harmful, skipBeamWait, lightningAttachment, unusedFlags, visual);
}

const SpellVisualRec* CGObject_C::GetAppropriateSpellVisual(const SpellRec* spell, SpellVisualRec& visual, int32_t visualId, int32_t lowViolenceVisualId) const {
    return this->m_behaviour->m_getAppropriateSpellVisual(*this, spell, visual, visualId, lowViolenceVisualId);
}

void CGObject_C::ConnectToLightningThisFrame(uint32_t spellId, int32_t attachment) {
    this->m_behaviour->m_connectToLightningThisFrame(*this, spellId, attachment);
}

void CGObject_C::OnSpellEffectClear(CEffect* effect) {
    this->m_behaviour->m_onSpellEffectClear(*this, effect);
}

float CGObject_C::GetSpeed() const {
    return this->m_behaviour->m_getSpeed(*this);
}

void ObjectBase::PlaySpellVisualKit_PlayAnims(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, BOOL playAnim, BOOL harmful, WOWGUID guid, uint32_t effectFadeTime, const SpellVisualRec* visual, uint32_t effectFlags, BOOL hasEffect) {
}

void ObjectBase::PlaySpellVisualKit_HandleWeapons(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, const C3Vector* position, WOWGUID guid, uint32_t fadeTime, uint32_t flags, void (*callback)(CM2Model*, uint32_t, uint32_t, int32_t, uint32_t, uint64_t), BOOL* hasEffect) {
}

BOOL ObjectBase::PlaySpellVisualKit_DelayLightningEffects(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, WOWGUID guid, BOOL playAnim, BOOL harmful, BOOL skipBeamWait, int32_t lightningAttachment, uint32_t unusedFlags, const SpellVisualRec* visual) {
    return FALSE;
}

void CGObject_C::ClearSpellEffect(uint32_t spellId, int32_t all) {
    if (!spellId) {
        return;
    }

    for (CEffect* effect = this->m_effectList; effect;) {
        CEffect* next = effect->m_next;

        if (effect->m_spellId == spellId && (all || !(effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_PERSIST_ON_PARTIAL_CLEAR)) && !(effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME)) {
            this->OnSpellEffectClear(effect);
        }

        effect = next;
    }
}

void CGObject_C::DoFade(float alpha, uint32_t time) {
    uint8_t target = static_cast<int32_t>(alpha * 255.0f);
    uint8_t current = this->m_fade->m_alpha;

    if (target == current) {
        this->m_fade->m_fadeEndAlpha = target;
        this->m_fade->m_fadeDuration = 0;
        this->m_fade->m_alpha = target;
        return;
    }

    this->m_fade->m_fadeStartTime = FrameTime::s_curTimeMs;
    this->m_fade->m_fadeDuration = time;
    this->m_fade->m_fadeStartAlpha = current;
    this->m_fade->m_fadeEndAlpha = target;

    if (!time) {
        this->m_fade->m_alpha = target;
    }
}

C44Matrix CGObject_C::GetModelMatrix() {
    CM2Model* model = this->GetObjectModel();

    if (model && (model->m_runtimeFlags & M2_FLAGS::M2_WORLD_TRANSFORM_VALID)) {
        model->Animate();
        return model->m_matrixF4 * model->m_scene->m_viewInv;
    }

    return this->GetMatrix();
}

C3Vector CGObject_C::GetModelPosition() {
    CM2Model* model = this->GetObjectModel();

    if (model && (model->m_runtimeFlags & M2_FLAGS::M2_WORLD_TRANSFORM_VALID)) {
        model->Animate();
        return *reinterpret_cast<const C3Vector*>(&model->m_matrixF4.d0) * model->m_scene->m_viewInv;
    }

    return this->GetPosition();
}

int32_t CGObject_C::GetQuestGiverCursor(int32_t highlighted) {
    switch (this->m_questStatus) {
        case QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_2:
        case QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_3:
        case QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_4:
        case QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_5:
        case QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_7:
        case QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_8:
            return highlighted ? QUEST_ERROR_CURSOR : QUEST_CURSOR;

        case QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_6:
            return highlighted ? QUEST_REPEATABLE_ERROR_CURSOR : QUEST_REPEATABLE_CURSOR;

        case QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_9:
        case QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_10:
            return highlighted ? QUEST_TURNIN_ERROR_CURSOR : QUEST_TURNIN_CURSOR;

        default:
            STORM_ASSERT(!"Unhandled quest giver status");
            [[fallthrough]];
        case QUEST_GIVER_STATUS::QUEST_GIVER_NONE:
        case QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_1:
            return NO_CURSOR;
    }
}

void CGObject_C::HideHighlightType(HIGHLIGHTTYPE type) {
    STORM_ASSERT(type < NUM_HIGHLIGHTTYPES);

    this->m_modelFlags &= ~(1 << (type + OBJECT_MODEL_HIGHLIGHT_TYPE_SHIFT));

    if (s_highlightedObjectGuid == this->m_obj->m_guid) {
        s_highlightedObjectGuid = WOWGUID();
    }

    if (this->IsHighlightSuppressed()) {
        return;
    }

    CM2Model* model = this->GetObjectModel();

    if (model && !(this->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_HIGHLIGHT_MASK)) {
        model->SetEmissiveTint(C3Vector(0.0f, 0.0f, 0.0f));
        model->unk_01B8 = 1.0f;
    }
}

BOOL CGObject_C::IsObjectLocked() {
    return (this->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_LOCK_COUNT_MASK) != 0;
}

BOOL CGObject_C::IsObjectModelLoaded() {
    if (this->GetObjectModel() && this->GetObjectModel()->IsLoaded(0, 0)) {
        return 1;
    }

    return 0;
}

BOOL CGObject_C::IsReadyToDraw() {
    if (this->GetObjectModel() && this->GetObjectModel()->IsDrawable(0, 0)) {
        return 1;
    }

    return 0;
}

void CGObject_C::ModelChanged() {
    uint32_t loaded = this->GetObjectModel()->IsLoaded(0, 1);
    CAaBox box = this->GetObjectModel()->GetBoundingBox();

    if (box.IsValid()) {
        this->m_height = box.t.z - box.b.z;
    } else {
        this->m_height = 0.0f;
    }

    if (!(this->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLED)) {
        this->UpdateWorldObject(0);
    }

    if (loaded) {
        this->m_modelFlags &= ~OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_BOUNDS_DIRTY;
    } else {
        this->m_modelFlags |= OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_BOUNDS_DIRTY;
    }
}

void CGObject_C::ReleaseModel() {
    if (!this->m_worldModel) {
        return;
    }

    this->m_worldModel->SetLoadedCallback(nullptr, nullptr);
    this->m_worldModel->SetSequenceCallback(nullptr, 0);
    this->m_worldModel->SetEventCallback(nullptr, 0);
    this->m_worldModel->Release();
    this->m_worldModel = nullptr;
    Ecs::ModelSet(this->m_entity, nullptr);
}

void CGObject_C::RemoveInteractIcon() {
    if (!this->m_interactIcon) {
        return;
    }

    if (this->m_interactIcon->m_attachParent) {
        this->m_interactIcon->DetachFromParent();
    }

    this->m_interactIcon->Release();
    this->m_interactIcon = nullptr;
}

void CGObject_C::SetBlock(int32_t i, uint32_t data) {
#if defined(WOWDECOMP_ASSERTIONS)
    switch (this->m_obj->m_type) {
        case HEIR_TYPE_OBJECT:
            STORM_ASSERT(static_cast<uint32_t>(i) < CGObject::TotalFields());
            break;
        case HEIR_TYPE_ITEM:
            STORM_ASSERT(static_cast<uint32_t>(i) < ItemFields::TotalFields());
            break;
        case HEIR_TYPE_CONTAINER:
            STORM_ASSERT(static_cast<uint32_t>(i) < ContainerFields::TotalFields());
            break;
        case HEIR_TYPE_UNIT:
            STORM_ASSERT(static_cast<uint32_t>(i) < UnitFields::TotalFields());
            break;
        case HEIR_TYPE_PLAYER:
            STORM_ASSERT(static_cast<uint32_t>(i) < PlayerFields::TotalFields());
            break;
        case HEIR_TYPE_GAMEOBJECT:
            STORM_ASSERT(static_cast<uint32_t>(i) < GameObjectFields::TotalFields());
            break;
        case HEIR_TYPE_DYNAMICOBJECT:
            STORM_ASSERT(static_cast<uint32_t>(i) < DynamicObjectFields::TotalFields());
            break;
        case HEIR_TYPE_CORPSE:
            STORM_ASSERT(static_cast<uint32_t>(i) < CorpseFields::TotalFields());
            break;
        default:
            break;
    }
#endif

    reinterpret_cast<uint32_t*>(this->m_obj)[i] = data;
}

void CGObject_C::SetBoundsDirty() {
    this->m_modelFlags |= OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_BOUNDS_DIRTY;
}

void CGObject_C::SetDisablePending(int32_t pending) {
    if (pending) {
        this->m_modelFlags |= OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLE_PENDING;
    } else {
        this->m_modelFlags &= ~OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLE_PENDING;
    }
}

void CGObject_C::SetInteractIconVisible(BOOL visible) {
    CM2Model* icon = this->m_interactIcon;

    if (!icon || !icon->m_attachParent) {
        return;
    }

    uint32_t flag = visible & 0x1;
    CM2Model* parent = icon->m_attachParent;

    if (parent) {
        icon->m_runtimeFlags = (icon->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED) | (flag << M2_BITS::M2_BIT_ATTACHED_DRAW_ENABLED);
    } else {
        icon->m_runtimeFlags = (icon->m_runtimeFlags & ~M2_FLAGS::M2_DRAW_ENABLED) | (flag << M2_BITS::M2_BIT_DRAW_ENABLED);
    }

    if (parent) {
        icon->m_runtimeFlags = (icon->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED) | (flag << M2_BITS::M2_BIT_ATTACHED_PARTICLES_ENABLED);
    } else {
        icon->m_runtimeFlags = (icon->m_runtimeFlags & ~M2_FLAGS::M2_PARTICLES_ENABLED) | (flag << M2_BITS::M2_BIT_PARTICLES_ENABLED);
    }
}

CM2Model* CGObject_C::SetModelStart(CM2Model* model) {
    if (model) {
        model->m_refCount++;
    }

    CM2Model* previous = this->m_worldModel;
    this->m_worldModel = model;
    Ecs::ModelSet(this->m_entity, model);
    return previous;
}

void CGObject_C::SetObjectLocked(int32_t locked) {
    uint32_t count = this->m_modelFlags;

    if (locked && count != OBJECT_MODEL_FLAGS::OBJECT_MODEL_LOCK_COUNT_MASK) {
        this->m_modelFlags = count + 1;
    } else if (count) {
        this->m_modelFlags = count - 1;
    }
}

void CGObject_C::SetQuestStatus(uint32_t status) {
    STORM_ASSERT(status < QUEST_GIVER_NUMITEMS);

    // The status comes from a packet and names an icon: one the client does not know is not taken.
    if (status >= QUEST_GIVER_NUMITEMS) {
        return;
    }

    uint32_t previous = this->m_questStatus;

    if (status == previous && (!CGObject_C::s_questStatusIcons[status] || this->m_interactIcon)) {
        return;
    }

    uint32_t icon = CGObject_C::s_questStatusIcons[status];
    BOOL changed = icon != CGObject_C::s_questStatusIcons[previous] || (icon && !this->m_interactIcon);
    this->m_questStatus = status;

    if (changed) {
        this->UpdateInteractIcon();
    }
}

void CGObject_C::SetStorage(uint32_t* storage, uint32_t* saved) {
    this->m_obj = reinterpret_cast<CGObjectData*>(storage);
    this->m_objMirror = saved;
}

void CGObject_C::SetTypeID(OBJECT_TYPE_ID typeID) {
    this->m_typeId = typeID;

    switch (typeID) {
        case ID_OBJECT:
            this->m_obj->m_type = HEIR_TYPE_OBJECT;
            break;

        case ID_ITEM:
            this->m_obj->m_type = HEIR_TYPE_ITEM;
            break;

        case ID_CONTAINER:
            this->m_obj->m_type = HEIR_TYPE_CONTAINER;
            break;

        case ID_UNIT:
            this->m_obj->m_type = HEIR_TYPE_UNIT;
            break;

        case ID_PLAYER:
            this->m_obj->m_type = HEIR_TYPE_PLAYER;
            break;

        case ID_GAMEOBJECT:
            this->m_obj->m_type = HEIR_TYPE_GAMEOBJECT;
            break;

        case ID_DYNAMICOBJECT:
            this->m_obj->m_type = HEIR_TYPE_DYNAMICOBJECT;
            break;

        case ID_CORPSE:
            this->m_obj->m_type = HEIR_TYPE_CORPSE;
            break;

        default:
            STORM_ASSERT(0);
            break;
    }
}

void CGObject_C::ShowHighlightType(HIGHLIGHTTYPE type) {
    STORM_ASSERT(type < NUM_HIGHLIGHTTYPES);

    this->m_modelFlags |= 1 << (type + OBJECT_MODEL_HIGHLIGHT_TYPE_SHIFT);

    if (this->IsHighlightSuppressed()) {
        return;
    }

    s_highlightedObjectGuid = this->m_obj->m_guid;

    CM2Model* model = this->GetObjectModel();

    if (!model) {
        return;
    }

    DayNight::DNInfo* info = DayNight::GetInfo();
    STORM_ASSERT(info);
    model->SetEmissiveTint(C3Vector(info->light1.ambient.r * (1.0f / 255.0f), info->light1.ambient.g * (1.0f / 255.0f), info->light1.ambient.b * (1.0f / 255.0f)));

    if ((this->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_HIGHLIGHT_MASK) != OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_UNKNOWN_26) {
        model->unk_01B8 = 1.0f;
    }
}

void CGObject_C::ClearEffectList(int32_t all) {
    if (all) {
        for (CEffect* effect = this->m_effectList; effect; effect = this->m_effectList) {
            effect->UnLinkSelf();

            if (effect->m_attachmentId == MODEL_ATTACHMENT_ID::ATTACH_NONE && effect->m_expireTime) {
                effect->MoveToOrphanList();
            } else {
                effect->Release();
            }
        }

        return;
    }

    SpellRec spell;
    CEffect* effect = this->m_effectList;

    while (effect) {
        CEffect* next = effect->m_next;

        if (!g_spellDB.GetRecord(effect->m_spellId, &spell) || !(spell.m_attributesExC & SPELL_ATTR3::SPELL_ATTR3_ALLOW_AURA_WHILE_DEAD)) {
            effect->MoveToDestroyList();
        }

        effect = next;
    }
}

CGObject_C::~CGObject_C() {
    STORM_ASSERT(this->m_observers == nullptr);

    if (this->m_worldObject) {
        World::ObjectDestroy(this->m_worldObject);
        this->m_worldObject = nullptr;
    }

    this->ReleaseModel();
    this->ClearEffectList(1);
    this->RemoveInteractIcon();

    if (this->m_effectManager) {
        delete this->m_effectManager;
        this->m_effectManager = nullptr;
    }

    // Port: the derived destructors are done. The entity frees the boxes it owns.
    if (!this->m_entity) {
        delete this->m_fade;
    }

    this->m_fade = nullptr;
    Ecs::ObjectDead(this->m_entity);
    this->m_entity = 0;
}

int32_t CGObject_C::UpdateAllWorldObjects() {
    return ClntObjMgrEnumVisibleObjects(&UpdateAllWorldObjectsCallback, nullptr);
}

int32_t CGObject_C::UpdateAllObjectEffectManagers() {
    ClntObjMgrForEachVisible(&UpdateAllObjectEffectManagersCallback);
    return 1;
}

void CGObject_C::HandleScaleUpdate(float scale) {
    this->m_scaleChangeTime = FrameTime::s_curTimeMs;
    this->m_scaleChangeStart = scale;
    this->m_scale = scale;

    WOWGUID guid = this->m_obj->m_guid;
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (guid == (camera->m_targetGUID)) {
        CGGameUI::ResetCamera(this->m_obj->m_guid);
    }
}

void CGObject_C::Shutdown() {
    if (CGObject_C::s_selectionTexture) {
        HandleClose(reinterpret_cast<HOBJECT>(CGObject_C::s_selectionTexture));
    }

    CGObject_C::s_selectionTexture = nullptr;
    LoadInteractIcons(0);
    ClntObjMgrUnsetTypeMirrorHandler(ID_OBJECT, OBJECT_FIELD_SCALE_X * sizeof(uint32_t), &ScaleUpdateHandler, nullptr);
}

CGObject_C::CGObject_C(uint32_t time, const CClientObjCreate& create) {
    this->m_scale = 1.0f;
    this->m_scaleModifier = 1.0f;
    this->m_scaleChangeStart = 1.0f;
    this->m_interactIcon = nullptr;
    this->m_height = 1.0f;
    this->m_questStatus = QUEST_GIVER_STATUS::QUEST_GIVER_NONE;
    this->m_interactIconType = INTERACT_ICON_NONE;
    this->m_scaleChangeTime = 0;
    this->m_effectList = nullptr;
    this->m_nameDesc = nullptr;
    this->m_worldModel = nullptr;
    this->m_worldObject = nullptr;
    this->m_modelFlags = OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_NONE;
    this->m_effectManager = nullptr;
    this->m_observers = nullptr;
    this->m_behaviour = &g_commonBehaviour;
    this->m_state = nullptr;
    this->m_place = nullptr;

    ClntObjMgrLinkInNewObject(this);
    // Port: the entity is born here, the first constructor of the chain, when kind, GUID and fields are there. It is born
    // with no model, as the object above; each place that changes the model of the object tells it.
    this->m_entity = Ecs::ObjectBorn(this, this->m_obj->m_guid.m_guid, this->m_typeId, this->m_obj->m_guid == ClntObjMgrGetActivePlayer());
    // Port: how opaque the object is lives in a box of its entity, made here and freed with the entity at the end of the
    // destructor. An object without entity frees it itself.
    this->m_fade = new ObjectFade();

    if (this->m_entity) {
        bool attached = Ecs::BoxAttach(this->m_entity, Ecs::BOX_FADE, this->m_fade);
        STORM_ASSERT(attached);
        static_cast<void>(attached);
    }

    this->m_scale = this->m_obj->m_scale;
}

void CGObject_C::Initialize() {
    CGObject_C::s_cvObjectSelectionCircle = CVar::Register("ObjectSelectionCircle", nullptr, CVAR_FLAGS::CVAR_NONE, "1", nullptr, 0, false, nullptr, false);

    if (CGObject_C::s_selectionTexture) {
        HandleClose(reinterpret_cast<HOBJECT>(CGObject_C::s_selectionTexture));
    }

    CStatus status;
    CGObject_C::s_selectionTexture = TextureCreate("Textures\\UnitSelectTexture.blp", CGxTexFlags(), &status, 1);
    LoadInteractIcons(1);
    ClntObjMgrSetTypeMirrorHandler(ID_OBJECT, OBJECT_FIELD_SCALE_X * sizeof(uint32_t), sizeof(float), &ScaleUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
}

void CGObject_C::PostInit(uint32_t time, const CClientObjCreate& create, bool reenable) {
    this->m_modelFlags |= OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_INITED;
    this->DoFade(this->GetBaseAlpha(), this->ShouldFadeIn() ? 1000 : 0);
    this->RefreshInteractIcon();
    this->m_scaleChangeTime = 0;

    if (this->m_worldObject) {
        this->UpdateWorldObject(0);
    }
}

const SpellVisualRec* ObjectBase::GetAppropriateSpellVisual(const CGObject_C& object, const SpellRec* spell, SpellVisualRec& visual, int32_t visualId, int32_t lowViolenceVisualId) {
    return GetSpellVisual(spell);
}

void ObjectBase::ConnectToLightningThisFrame(CGObject_C& object, uint32_t spellId, int32_t attachment) {
    for (CEffect* effect = object.m_effectList; effect; effect = effect->m_next) {
        if (effect->m_spellId == spellId && (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_LIGHTNING_ENDPOINT) && effect->m_lightningAttachment == attachment) {
            effect->ConnectToLightningThisFrame();
        }
    }
}

CGObject_C* CGObject_C::GetFocusObject() {
    CGObject_C* object = ClntObjMgrObjectPtr(Units::s_activeMover, TYPE_UNIT, __FILE__, __LINE__);

    if (!object) {
        object = ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__);

        if (!object) {
            return nullptr;
        }
    }

    if (!(object->m_obj->m_type & TYPE_PLAYER) || !(Player::From(object).State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT)) {
        return object;
    }

    uint64_t farSight = Players::GetFarSightGuid(Player::From(object));

    if (!farSight) {
        return object;
    }

    CGObject_C* target = ClntObjMgrObjectPtr(WOWGUID{ farSight }, TYPE_OBJECT, __FILE__, __LINE__);
    return target ? target : object;
}

void CGObject_C::AuraDecayHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    if (!interrupted) {
        reinterpret_cast<CEffect*>(static_cast<uintptr_t>(param))->MoveToDestroyList();
    }
}

void ObjectBase::OnSpellEffectClear(CGObject_C& object, CEffect* effect) {
    if (effect->m_model && effect->m_model->IsLoaded(0, 0) && effect->m_model->HasSequence(ANIM_EFFECT_DECAY)) {
        effect->m_flags &= ~CEffect::EFFECT_FLAGS::EFFECT_AURA_ANIMATION;
        effect->m_model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_EFFECT_DECAY, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
        effect->m_model->SetSequenceCallback(&CGObject_C::AuraDecayHandler, reinterpret_cast<uintptr_t>(effect));
        return;
    }

    if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_PRECAST) {
        SI2::StopSound(&effect->m_soundKitObject, 0, 0.3f, 1);
    }

    effect->MoveToDestroyList();
}

void CGObject_C::EffectDecayHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    CEffect* effect = reinterpret_cast<CEffect*>(static_cast<uintptr_t>(param));

    if (!interrupted && effect) {
        effect->MoveToDestroyList();
    }
}

void CGObject_C::AuraEffectHoldHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    CEffect* effect = reinterpret_cast<CEffect*>(static_cast<uintptr_t>(param));

    if (interrupted || !effect || !effect->m_model) {
        return;
    }

    uint32_t endTime = effect->m_expireTime;

    if (endTime && static_cast<int32_t>(OsGetAsyncTimeMs() - endTime) > 0) {
        if (effect->m_model->HasSequence(ANIM_EFFECT_DECAY)) {
            effect->m_model->SetSequenceCallback(&CGObject_C::EffectDecayHandler, reinterpret_cast<uintptr_t>(effect));
            effect->m_model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_EFFECT_DECAY, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
        } else {
            effect->MoveToDestroyList();
        }
    } else {
        effect->m_model->SetBoneSequence(M2_KEY_BONE_NONE, sequenceId, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }
}

void CGObject_C::AuraEffectHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    CEffect* effect = reinterpret_cast<CEffect*>(static_cast<uintptr_t>(param));

    if (interrupted || !effect || !effect->m_model) {
        return;
    }

    if (effect->m_kitRec && (effect->m_kitRec->m_flags & SpellVisualKitRec::KIT_FLAGS::LOOP_STAND_FOR_AURA)) {
        effect->m_model->SetSequenceCallback(&CGObject_C::AuraEffectHoldHandler, reinterpret_cast<uintptr_t>(effect));
        effect->m_model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_EFFECT_STAND, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    } else if (effect->m_model->HasSequence(ANIM_EFFECT_HOLD)) {
        effect->m_model->SetSequenceCallback(&CGObject_C::AuraEffectHoldHandler, reinterpret_cast<uintptr_t>(effect));
        effect->m_model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_EFFECT_HOLD, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    }
}

void CGObject_C::PlayEffectName(int32_t attachType, uint32_t expireTime, int32_t spellId, const SpellVisualKitRec* kit, const SpellVisualEffectNameRec* effectName, uint32_t* flags, void (*callback)(CM2Model*, uint32_t, uint32_t, int32_t, uint32_t, uint64_t), const C3Vector* position, WOWGUID target, uint32_t fadeTime, const SpellVisualKitModelAttachRec* attach) {
    CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
    effect->m_expireTime = expireTime;

    WOWGUID source = this->m_obj->m_guid;

    if (!target.m_guid) {
        target = this->m_obj->m_guid;
    }

    effect->AddEffect(attachType, spellId, kit, effectName, &target, &source, *flags, callback, position, fadeTime, attach);

    if (*flags & CEffect::EFFECT_FLAGS::EFFECT_LIGHTNING_ENDPOINT) {
        effect->SetEnabled(0);
    }

    if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::IGNORE_PARENT_EFFECTIVE_ALPHA) {
        effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_IGNORE_PARENT_EFFECTIVE_ALPHA;
    }

    effect->Release();
    *flags = (*flags & ~(CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_PLAY_CAMERA_SHAKE | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND)) | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND;
}

void CGObject_C::PlaySpellVisualKit(const PlaySpellVisuaKitData& data) {
    uint32_t flags = CEffect::EFFECT_FLAGS::EFFECT_NONE;
    int32_t spellId = 0;
    BOOL hasEffect = FALSE;

    if (data.m_spellRec) {
        spellId = data.m_spellRec->m_ID;
    }

    if (!data.m_impactVisualKit) {
        return;
    }

    C3Vector transformed = { 0.0f, 0.0f, 0.0f };
    const C3Vector* position = nullptr;

    if (data.m_position) {
        if (data.m_transportGUID.m_guid) {
            position = &transformed;
            C44Matrix transport;
            MovementGetTransportMtxX(data.m_transportGUID, &transport, WOWGUID{ 0 }, __FILE__, __LINE__);
            transformed = *data.m_position * transport;
        } else {
            position = data.m_position;
        }
    }

    void (*callback)(CM2Model*, uint32_t, uint32_t, int32_t, uint32_t, uint64_t) = nullptr;

    if (data.m_impactVisualKit->m_shakeID) {
        flags = CEffect::EFFECT_FLAGS::EFFECT_PLAY_CAMERA_SHAKE;
    }

    if (SI2::IsSoundKitLooping(data.m_impactVisualKit->m_soundID)) {
        flags |= CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING;
    }

    const SpellRec* spell = data.m_spellRec;

    if (spell && spell->m_spellMissileID > 0) {
        flags |= CEffect::EFFECT_FLAGS::EFFECT_IGNORE_EMISSION_DISTANCE;
    }

    const SpellVisualRec* visual = spell ? g_spellVisualDB.GetRecord(spell->m_spellVisualID[0]) : nullptr;

    if (this->PlaySpellVisualKit_DelayLightningEffects(spell, data.m_impactVisualKit, data.m_kitType, data.m_position, data.m_transportGUID, data.m_playAnim, data.m_harmful, data.m_skipBeamWait, data.m_lightningAttachment, flags, visual)) {
        return;
    }

    if (visual && (visual->m_flags & SPELL_VISUAL_FLAG_SOUNDS_DO_NOT_ATTACH_TO_TARGET)) {
        flags |= CEffect::EFFECT_FLAGS::EFFECT_DETACHED_SOUND;
    }

    const SpellVisualKitRec* kit = data.m_impactVisualKit;

    if (kit->m_flags & SpellVisualKitRec::KIT_FLAGS::RAW_ANIMATION_ID_MASK) {
        flags |= CEffect::EFFECT_FLAGS::EFFECT_RAW_ANIMATION_ID;
    }

    BOOL playAnim = data.m_playAnim;

    switch (data.m_kitType) {
        case SPELL_VISUAL_KIT_CAST:
            flags |= CEffect::EFFECT_FLAGS::EFFECT_SET_SPECIAL_IDLE;
            callback = &CGObject_C::EffectOnceHandler;
            flags = (flags & ~(CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME)) | CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME;
            break;

        case SPELL_VISUAL_KIT_IMPACT:
        case SPELL_VISUAL_KIT_CASTER_IMPACT:
        case SPELL_VISUAL_KIT_TARGET_IMPACT:
        case SPELL_VISUAL_KIT_STATE_DONE:
            callback = &CGObject_C::EffectOnceHandler;
            flags = (flags & ~(CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME)) | CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME;
            break;

        case SPELL_VISUAL_KIT_STATE:
            flags |= (CEffect::EFFECT_FLAGS::EFFECT_AURA_ANIMATION | CEffect::EFFECT_FLAGS::EFFECT_PERSIST_ON_PARTIAL_CLEAR);
            callback = &CGObject_C::AuraEffectHandler;

            if (spell) {
                if (spell->m_effectAura[0] == SPELL_AURA_MOUNTED) {
                    flags |= CEffect::EFFECT_FLAGS::EFFECT_MOUNT_AURA;
                }

                if (spell->m_effectAura[1] == SPELL_AURA_MOUNTED) {
                    flags |= CEffect::EFFECT_FLAGS::EFFECT_MOUNT_AURA;
                }

                if (spell->m_effectAura[2] == SPELL_AURA_MOUNTED) {
                    flags |= CEffect::EFFECT_FLAGS::EFFECT_MOUNT_AURA;
                }
            }

            break;

        case SPELL_VISUAL_KIT_AT_POSITION:
            if (spell) {
                callback = &CGObject_C::EffectOnceHandler;
                flags = (flags & ~(CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME)) | CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME;
            }

            playAnim = FALSE;
            flags |= (CEffect::EFFECT_FLAGS::EFFECT_USE_SUPPLIED_POSITION | CEffect::EFFECT_FLAGS::EFFECT_PERSIST_ON_PARTIAL_CLEAR);
            break;

        case SPELL_VISUAL_KIT_PRECAST:
            callback = &CGObject_C::LoopEffectHandler;
            flags |= CEffect::EFFECT_FLAGS::EFFECT_PRECAST;
            break;

        case SPELL_VISUAL_KIT_MISSILE_TARGETING:
            if (spell) {
                callback = &CGObject_C::LoopEffectHandler;
            }

            flags |= (CEffect::EFFECT_FLAGS::EFFECT_USE_SUPPLIED_POSITION | CEffect::EFFECT_FLAGS::EFFECT_PERSIST_ON_PARTIAL_CLEAR);
            break;

        default:
            break;
    }

    SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(kit->m_headEffect);

    if (effectName) {
        this->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_HEAD, 0, spellId, kit, effectName, &flags, callback, position, data.m_someGUID, 0, nullptr);
        hasEffect = TRUE;
    }

    effectName = g_spellVisualEffectNameDB.GetRecord(data.m_impactVisualKit->m_worldEffect);

    if (effectName) {
        CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
        effect->m_expireTime = 0;

        if (data.m_spellRec && !data.m_position) {
            for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
                if (data.m_spellRec->m_effectAura[i] == SPELL_AURA_MOD_ROOT) {
                    flags |= CEffect::EFFECT_FLAGS::EFFECT_FOLLOW_SOURCE_POSITION;
                    break;
                }
            }
        }

        WOWGUID transport = data.m_transportGUID;
        C3Vector objectPosition = { 0.0f, 0.0f, 0.0f };

        if (!data.m_position) {
            flags |= CEffect::EFFECT_FLAGS::EFFECT_SCALE_TO_TARGET;
            objectPosition = this->GetRawPosition();
            transport.m_guid = this->GetTransportGUID();

            if ((this->m_obj->m_type & TYPE_UNIT) && (Unit::From(this).State().m_movement->m_flags & MOVEMENTFLAG_HOVER)) {
                objectPosition.z -= Unit::From(this).Fields().unitFieldHoverheight;
            }
        }

        WOWGUID guid = this->m_obj->m_guid;
        const C3Vector* effectPosition = data.m_position ? data.m_position : &objectPosition;
        effect->InitFromUnit(*effectPosition, OsGetAsyncTimeMs(), spellId, data.m_impactVisualKit, effectName, &guid, flags, callback, data.m_effectFadeTime, nullptr, transport);
        effect->Release();
        flags = (flags & ~(CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_PLAY_CAMERA_SHAKE | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND)) | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND;
        hasEffect = TRUE;
    }

    if (flags & CEffect::EFFECT_FLAGS::EFFECT_USE_SUPPLIED_POSITION) {
        effectName = g_spellVisualEffectNameDB.GetRecord(data.m_impactVisualKit->m_baseEffect);

        if (!effectName || !data.m_position) {
            goto attachments;
        }

        CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
        effect->m_expireTime = 0;
        WOWGUID guid = this->m_obj->m_guid;
        effect->InitFromUnit(*data.m_position, OsGetAsyncTimeMs(), spellId, data.m_impactVisualKit, effectName, &guid, flags, callback, data.m_effectFadeTime, nullptr, data.m_transportGUID);
        effect->Release();
        flags = (flags & ~(CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_PLAY_CAMERA_SHAKE | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND)) | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND;
    } else {
        effectName = g_spellVisualEffectNameDB.GetRecord(data.m_impactVisualKit->m_baseEffect);

        if (effectName) {
            this->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_BASE, 0, spellId, data.m_impactVisualKit, effectName, &flags, callback, position, data.m_someGUID, data.m_effectFadeTime, nullptr);
            hasEffect = TRUE;
        }

        effectName = g_spellVisualEffectNameDB.GetRecord(data.m_impactVisualKit->m_leftHandEffect);

        if (effectName) {
            this->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPELLLEFTHAND, 0, spellId, data.m_impactVisualKit, effectName, &flags, callback, position, data.m_someGUID, data.m_effectFadeTime, nullptr);
            hasEffect = TRUE;
        }

        effectName = g_spellVisualEffectNameDB.GetRecord(data.m_impactVisualKit->m_rightHandEffect);

        if (effectName) {
            this->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPELLRIGHTHAND, 0, spellId, data.m_impactVisualKit, effectName, &flags, callback, position, data.m_someGUID, data.m_effectFadeTime, nullptr);
            hasEffect = TRUE;
        }

        effectName = g_spellVisualEffectNameDB.GetRecord(data.m_impactVisualKit->m_breathEffect);

        if (effectName) {
            this->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_BREATH, 0, spellId, data.m_impactVisualKit, effectName, &flags, callback, position, data.m_someGUID, data.m_effectFadeTime, nullptr);
            hasEffect = TRUE;
        }

        effectName = g_spellVisualEffectNameDB.GetRecord(data.m_impactVisualKit->m_chestEffect);

        if (effectName) {
            this->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_TORSOSPELL, 0, spellId, data.m_impactVisualKit, effectName, &flags, callback, position, data.m_someGUID, data.m_effectFadeTime, nullptr);
            hasEffect = TRUE;
        }

        this->PlaySpellVisualKit_HandleWeapons(data.m_spellRec, data.m_impactVisualKit, position, data.m_someGUID, data.m_effectFadeTime, flags, callback, &hasEffect);

        const SpellVisualKitRec* special = data.m_impactVisualKit;
        effectName = g_spellVisualEffectNameDB.GetRecord(special->m_specialEffect[0]);

        if (effectName) {
            this->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPECIAL1, 0, spellId, special, effectName, &flags, callback, position, data.m_someGUID, data.m_effectFadeTime, nullptr);
            hasEffect = TRUE;
        }

        effectName = g_spellVisualEffectNameDB.GetRecord(data.m_impactVisualKit->m_specialEffect[1]);

        if (effectName) {
            this->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPECIAL2, 0, spellId, data.m_impactVisualKit, effectName, &flags, callback, position, data.m_someGUID, data.m_effectFadeTime, nullptr);
            hasEffect = TRUE;
        }

        effectName = g_spellVisualEffectNameDB.GetRecord(data.m_impactVisualKit->m_specialEffect[2]);

        if (!effectName) {
            goto attachments;
        }

        this->PlayEffectName(MODEL_ATTACHMENT_ID::ATTACH_UNITEFFECT_SPECIAL3, 0, spellId, data.m_impactVisualKit, effectName, &flags, callback, data.m_position, data.m_someGUID, data.m_effectFadeTime, nullptr);
    }

    hasEffect = TRUE;

attachments:
    int32_t attachCount = SpellVisualsGetModelAttachRecCount(data.m_impactVisualKit->m_ID);

    for (int32_t i = 0; i < attachCount; i++) {
        const SpellVisualKitModelAttachRec* attach = SpellVisualsGetModelAttachRec(data.m_impactVisualKit->m_ID, i);
        SpellVisualEffectNameRec* attachEffect = attach ? g_spellVisualEffectNameDB.GetRecord(attach->m_spellVisualEffectNameID) : nullptr;

        if (!attachEffect) {
            continue;
        }

        if (flags & CEffect::EFFECT_FLAGS::EFFECT_USE_SUPPLIED_POSITION) {
            if (!data.m_position) {
                continue;
            }

            CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
            effect->m_expireTime = 0;
            WOWGUID guid = this->m_obj->m_guid;
            effect->InitFromUnit(*data.m_position, OsGetAsyncTimeMs(), spellId, data.m_impactVisualKit, attachEffect, &guid, flags, callback, data.m_effectFadeTime, attach, data.m_transportGUID);
            effect->Release();
            flags = (flags & ~(CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_PLAY_CAMERA_SHAKE | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND)) | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND;
        } else if (attach->m_attachmentID == MODEL_ATTACHMENT_ID::ATTACH_NONE) {
            CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
            effect->m_expireTime = 0;

            if (data.m_spellRec && !data.m_position) {
                for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
                    if (data.m_spellRec->m_effectAura[j] == SPELL_AURA_MOD_ROOT) {
                        flags |= CEffect::EFFECT_FLAGS::EFFECT_FOLLOW_SOURCE_POSITION;
                        break;
                    }
                }
            }

            WOWGUID transport = data.m_transportGUID;
            C3Vector objectPosition = { 0.0f, 0.0f, 0.0f };

            if (!data.m_position) {
                flags |= CEffect::EFFECT_FLAGS::EFFECT_SCALE_TO_TARGET;
                objectPosition = this->GetRawPosition();
                transport.m_guid = this->GetTransportGUID();

                if ((this->m_obj->m_type & TYPE_UNIT) && (Unit::From(this).State().m_movement->m_flags & MOVEMENTFLAG_HOVER)) {
                    objectPosition.z -= Unit::From(this).Fields().unitFieldHoverheight;
                }
            }

            WOWGUID guid = this->m_obj->m_guid;
            const C3Vector* effectPosition = data.m_position ? data.m_position : &objectPosition;
            effect->InitFromUnit(*effectPosition, OsGetAsyncTimeMs(), spellId, data.m_impactVisualKit, attachEffect, &guid, flags, callback, data.m_effectFadeTime, attach, transport);
            effect->Release();
            flags = (flags & ~(CEffect::EFFECT_FLAGS::EFFECT_SOUND_LOOPING | CEffect::EFFECT_FLAGS::EFFECT_PLAY_CAMERA_SHAKE | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND)) | CEffect::EFFECT_FLAGS::EFFECT_SUPPRESS_SOUND;
        } else {
            this->PlayEffectName(attach->m_attachmentID, 0, spellId, data.m_impactVisualKit, attachEffect, &flags, callback, position, data.m_someGUID, data.m_effectFadeTime, attach);
        }

        hasEffect = TRUE;
    }

    this->PlaySpellVisualKit_PlayAnims(data.m_spellRec, data.m_impactVisualKit, data.m_kitType, position, playAnim, data.m_harmful, data.m_someGUID, data.m_effectFadeTime, visual, flags, hasEffect);
}

void CGObject_C::EffectOnceHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time, uint64_t param) {
    CEffect* effect = reinterpret_cast<CEffect*>(static_cast<uintptr_t>(param));

    if (interrupted || !effect) {
        return;
    }

    if (effect->m_model && effect->m_model->HasSequence(ANIM_EFFECT_DECAY)) {
        effect->m_model->SetSequenceCallback(&CGObject_C::EffectDecayHandler, reinterpret_cast<uintptr_t>(effect));
        effect->m_model->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_EFFECT_DECAY, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
        return;
    }

    M2BoneSequenceInfo info;
    effect->m_model->GetBoneSequenceInfo(boneId, info);
    effect->m_model->SetBoneSequenceTime(boneId, info.m_endTime - info.m_startTime - 1);
    uint32_t sceneTime = effect->m_model->m_scene->m_time;

    if (!sceneTime) {
        sceneTime = 1;
    }

    effect->m_model->m_lastAnimTime = sceneTime;
    effect->MoveToDestroyList();
}

void CGObject_C::ClearEffectKit(int32_t spellId, int32_t kitType, int32_t fadeTime, int32_t matchSpell, int32_t matchFadeTime) {
    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return;
    }

    SpellVisualRec visualRec;
    const SpellVisualRec* visual = this->GetAppropriateSpellVisual(&spell, visualRec, 0, 0);

    if (!visual) {
        return;
    }

    SpellVisualKitRec* kit;

    switch (kitType) {
    case SPELL_VISUAL_KIT_CAST:
        kit = g_spellVisualKitDB.GetRecord(visual->m_castKit);
        break;
    case SPELL_VISUAL_KIT_IMPACT:
        kit = g_spellVisualKitDB.GetRecord(visual->m_impactKit);
        break;
    case SPELL_VISUAL_KIT_STATE:
        kit = g_spellVisualKitDB.GetRecord(visual->m_stateKit);
        break;
    case SPELL_VISUAL_KIT_PRECAST:
        kit = g_spellVisualKitDB.GetRecord(visual->m_precastKit);
        break;
    case SPELL_VISUAL_KIT_CASTER_IMPACT:
        kit = g_spellVisualKitDB.GetRecord(visual->m_casterImpactKit);
        break;
    case SPELL_VISUAL_KIT_TARGET_IMPACT:
        kit = g_spellVisualKitDB.GetRecord(visual->m_targetImpactKit);
        break;
    case SPELL_VISUAL_KIT_MISSILE_TARGETING:
        kit = g_spellVisualKitDB.GetRecord(visual->m_missileTargetingKit);
        break;
    case SPELL_VISUAL_KIT_STATE_DONE:
        kit = g_spellVisualKitDB.GetRecord(visual->m_stateDoneKit);
        break;
    default:
        return;
    }

    if (!kit) {
        return;
    }

    CEffect* effect = this->m_effectList;

    while (effect) {
        CEffect* next = effect->m_next;

        if (effect->m_kitRec && effect->m_kitRec->m_ID == kit->m_ID && (!matchSpell || effect->m_spellId == static_cast<uint32_t>(spellId)) && (!matchFadeTime || effect->m_fadeTime == static_cast<uint32_t>(fadeTime))) {
            effect->MoveToDestroyList();
        }

        effect = next;
    }
}

void CGObject_C::SetModel(CM2Model* model) {
    if (model == this->m_worldModel) {
        return;
    }

    if (model) {
        model->m_refCount++;
    }

    CM2Model* old = this->m_worldModel;
    this->m_worldModel = model;
    Ecs::ModelSet(this->m_entity, model);
    this->SetModelFinish(old);
}

void __stdcall CGObject_C::BuildSelectionRotMatrix(C44Matrix* matrix, const C3Vector* position) {
    matrix->Identity();

    C3Vector camera(0.0f, 0.0f, 0.0f);
    CGWorldFrame::GetCameraPosition(&camera);
    matrix->RotateAroundZ(-CalculateFacingTo(&camera, position));
}

int32_t CGObject_C::SetCircleRenderStates() {
    CGxTex* texture = TextureGetGxTex(CGObject_C::s_selectionTexture, 0, nullptr);

    if (!texture) {
        return 0;
    }

    GxRsSet(GxRs_BlendingMode, GxBlend_Add);
    GxRsSet(GxRs_AlphaRef, static_cast<int32_t>(CGxDevice::s_alphaRef[g_theGxDevicePtr->m_appRenderStates.m_data[GxRs_BlendingMode].mValue.m_data.i[0]]));
    GxRsSet(GxRs_Culling, 0);
    GxRsSet(GxRs_Lighting, 0);
    GxRsSet(GxRs_DepthWrite, 0);
    g_theGxDevicePtr->RsSet(GxRs_Texture0, texture);
    g_theGxDevicePtr->RsSet(GxRs_Texture1, ProjectTex2dGetAddFadeTex());
    GxRsSet(GxRs_ColorOp0, GxTexOp_Mod);
    GxRsSet(GxRs_AlphaOp0, GxTexOp_Mod);
    GxRsSet(GxRs_ColorOp1, GxTexOp_Mod);
    GxRsSet(GxRs_AlphaOp1, GxTexOp_Mod);
    return 1;
}
