#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/objects/ObjectBehaviour.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"

class CGUnitVirtualItem;
class ItemDisplayInfoRec;

/** What every unit does, where a player does nothing else. A player that only adds to it calls it from its own function. */
namespace UnitBase {
    void UpdateWorldObject(CGObject_C& object, int32_t skipEntityUpdate);
    void UpdateDisplayInfo(CGObject_C& object, BOOL force);
    int32_t Animate(CGObject_C& object, float elapsed);
    void ShouldRender(CGObject_C& object, uint32_t flags, int32_t& culled, int32_t& hidden);
    void ModelLoaded(CGObject_C& object, CM2Model* model);
    void PreAnimate(CGObject_C& object, CGWorldFrame* worldFrame);
    void RefreshInteractIcon(CGObject_C& object);
    void ScaleChangeUpdate(CGObject_C& object);
    void ScaleChangeFinished(CGObject_C& object);
    void Render(CGObject_C& object);
    const char* GetObjectName(const CGObject_C& object);
    int32_t UpdateObjectNameString(CGObject_C& object, int32_t flags, char* buffer, uint32_t size);
    void ObjectNameVisibilityChanged(CGObject_C& object);
    BOOL CanHighlight(const CGObject_C& object);
    int32_t GetSelectionHighlightColor(const CGObject_C& object, CImVector* color);
    BOOL ShouldRenderObjectName(const CGObject_C& object, uint32_t flags);
    void OnRightClick(CGObject_C& object);
    BOOL CanBeTargetted(const CGObject_C& object);
    BOOL IsHighlightSuppressed(const CGObject_C& object);
    CM2Model* GetObjectModel(const CGObject_C& object);
    BOOL ShouldFadeout(CGObject_C& object);
    float GetBaseAlpha(const CGObject_C& object);
    uint32_t GetVirtualItemDisplayID(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot);
    BOOL IsQuestGiver(const CGObject_C& object);
    void UpdateInteractIcon(CGObject_C& object);
    void UpdateInteractIconAttach(CGObject_C& object);
    void UpdateInteractIconScale(CGObject_C& object);
    UNITSTANDSTATE GetClientStandState(const CGObject_C& object);
    int32_t GetSpellRank(const CGObject_C& object, const SpellRec* spell);
    void ApplyAlpha(CGObject_C& object, uint32_t time);
    int32_t GetSpellCastingTime(const CGObject_C& object, const SpellRec* spell);
    float GetTrueScale(const CGObject_C& object);
    C44Matrix GetMatrix(const CGObject_C& object);
    void GetDefenseSkillRank(const CGObject_C& object, int32_t& rank, int32_t& bonus);
    void GetAttackSkillRank(const CGObject_C& object, int32_t hand, int32_t& rank, int32_t& bonus);
    BOOL ShouldFadeIn(const CGObject_C& object);
    int32_t GetModelFileName(const CGObject_C& object, const char** name);
    const CGUnitVirtualItem* GetVirtualItem(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, bool ignoreDisarm);
    C3Vector GetNamePosition(const CGObject_C& object);
    float GetRenderFacing(const CGObject_C& object);
    bool IsTransport(const CGObject_C& object);
    int32_t GetVirtualItemDisplayRec(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, ItemDisplayInfoRec& rec);
    bool IsDeadOrGhost(const CGObject_C& object);
    void GetAFKText(const CGObject_C& object, char* buffer, uint32_t size);
    void GetDNDText(const CGObject_C& object, char* buffer, uint32_t size);
    void GetGMText(const CGObject_C& object, char* buffer, uint32_t size);
    void GetDevText(const CGObject_C& object, char* buffer, uint32_t size);
    const CGUnitVirtualItem* GetDefendingItem(const CGObject_C& object);
    void Reenable(CGObject_C& object);
    void PostReenable(CGObject_C& object);
    void Disable(CGObject_C& object);
    BOOL PlaySpellVisualKit_DelayLightningEffects(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, WOWGUID guid, BOOL playAnim, BOOL harmful, BOOL skipBeamWait, int32_t lightningAttachment, uint32_t unusedFlags, const SpellVisualRec* visual);
    void PlaySpellVisualKit_HandleWeapons(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, const C3Vector* position, WOWGUID guid, uint32_t fadeTime, uint32_t flags, void (*callback)(CM2Model*, uint32_t, uint32_t, int32_t, uint32_t, uint64_t), BOOL* hasEffect);
    void PlaySpellVisualKit_PlayAnims(CGObject_C& object, const SpellRec* spell, const SpellVisualKitRec* kit, SPELL_VISUAL_KIT_TYPE type, const C3Vector* position, BOOL playAnim, BOOL harmful, WOWGUID guid, uint32_t effectFadeTime, const SpellVisualRec* visual, uint32_t effectFlags, BOOL hasEffect);
    void RenderTargetSelection(const CGObject_C& object);
    void RenderPetTargetSelection(const CGObject_C& object);
    void OnSpecialMountAnim(CGObject_C& object);
    const SpellVisualRec* GetAppropriateSpellVisual(const CGObject_C& object, const SpellRec* spellRec, SpellVisualRec& visual, int32_t visualId, int32_t lowViolenceVisualId);
    void ConnectToLightningThisFrame(CGObject_C& object, uint32_t spellId, int32_t attachment);
    int32_t AddPassenger(CGObject_C& object, CPassenger* passenger, int32_t reason);
    void CleanUpVehicleBoneAnimsBeforeObjectModelChange(CGObject_C& object);
    void PlayUnitSound(CGObject_C& object, UNITSOUNDTYPE soundType, BOOL force);
    uint32_t GetImpactType(const CGObject_C& object);
    void PlayFoleySound(CGObject_C& object);
}

/** What a kind of unit does: what every object does, and what only a unit can do. Each unit has such a table, a player its own. */
struct UnitBehaviour : ObjectBehaviour {
    constexpr UnitBehaviour();

    uint32_t (*m_getVirtualItemDisplayID)(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot) = &UnitBase::GetVirtualItemDisplayID;
    UNITSTANDSTATE (*m_getClientStandState)(const CGObject_C& object) = &UnitBase::GetClientStandState;
    int32_t (*m_getSpellRank)(const CGObject_C& object, const SpellRec* spell) = &UnitBase::GetSpellRank;
    int32_t (*m_getSpellCastingTime)(const CGObject_C& object, const SpellRec* spell) = &UnitBase::GetSpellCastingTime;
    void (*m_getDefenseSkillRank)(const CGObject_C& object, int32_t& rank, int32_t& bonus) = &UnitBase::GetDefenseSkillRank;
    void (*m_getAttackSkillRank)(const CGObject_C& object, int32_t hand, int32_t& rank, int32_t& bonus) = &UnitBase::GetAttackSkillRank;
    const CGUnitVirtualItem* (*m_getVirtualItem)(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, bool ignoreDisarm) = &UnitBase::GetVirtualItem;
    int32_t (*m_getVirtualItemDisplayRec)(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, ItemDisplayInfoRec& rec) = &UnitBase::GetVirtualItemDisplayRec;
    bool (*m_isDeadOrGhost)(const CGObject_C& object) = &UnitBase::IsDeadOrGhost;
    void (*m_getAFKText)(const CGObject_C& object, char* buffer, uint32_t size) = &UnitBase::GetAFKText;
    void (*m_getDNDText)(const CGObject_C& object, char* buffer, uint32_t size) = &UnitBase::GetDNDText;
    void (*m_getGMText)(const CGObject_C& object, char* buffer, uint32_t size) = &UnitBase::GetGMText;
    void (*m_getDevText)(const CGObject_C& object, char* buffer, uint32_t size) = &UnitBase::GetDevText;
    const CGUnitVirtualItem* (*m_getDefendingItem)(const CGObject_C& object) = &UnitBase::GetDefendingItem;
    void (*m_playUnitSound)(CGObject_C& object, UNITSOUNDTYPE soundType, BOOL force) = &UnitBase::PlayUnitSound;
    uint32_t (*m_getImpactType)(const CGObject_C& object) = &UnitBase::GetImpactType;
    void (*m_playFoleySound)(CGObject_C& object) = &UnitBase::PlayFoleySound;
};

/** What a unit does otherwise than the other objects. */
constexpr UnitBehaviour::UnitBehaviour() {
    this->m_updateWorldObject = &UnitBase::UpdateWorldObject;
    this->m_updateDisplayInfo = &UnitBase::UpdateDisplayInfo;
    this->m_animate = &UnitBase::Animate;
    this->m_shouldRender = &UnitBase::ShouldRender;
    this->m_modelLoaded = &UnitBase::ModelLoaded;
    this->m_preAnimate = &UnitBase::PreAnimate;
    this->m_refreshInteractIcon = &UnitBase::RefreshInteractIcon;
    this->m_scaleChangeUpdate = &UnitBase::ScaleChangeUpdate;
    this->m_scaleChangeFinished = &UnitBase::ScaleChangeFinished;
    this->m_render = &UnitBase::Render;
    this->m_getObjectName = &UnitBase::GetObjectName;
    this->m_updateObjectNameString = &UnitBase::UpdateObjectNameString;
    this->m_objectNameVisibilityChanged = &UnitBase::ObjectNameVisibilityChanged;
    this->m_canHighlight = &UnitBase::CanHighlight;
    this->m_getSelectionHighlightColor = &UnitBase::GetSelectionHighlightColor;
    this->m_shouldRenderObjectName = &UnitBase::ShouldRenderObjectName;
    this->m_onRightClick = &UnitBase::OnRightClick;
    this->m_canBeTargetted = &UnitBase::CanBeTargetted;
    this->m_isHighlightSuppressed = &UnitBase::IsHighlightSuppressed;
    this->m_getObjectModel = &UnitBase::GetObjectModel;
    this->m_shouldFadeout = &UnitBase::ShouldFadeout;
    this->m_getBaseAlpha = &UnitBase::GetBaseAlpha;
    this->m_isQuestGiver = &UnitBase::IsQuestGiver;
    this->m_updateInteractIcon = &UnitBase::UpdateInteractIcon;
    this->m_updateInteractIconAttach = &UnitBase::UpdateInteractIconAttach;
    this->m_updateInteractIconScale = &UnitBase::UpdateInteractIconScale;
    this->m_applyAlpha = &UnitBase::ApplyAlpha;
    this->m_getTrueScale = &UnitBase::GetTrueScale;
    this->m_getMatrix = &UnitBase::GetMatrix;
    this->m_shouldFadeIn = &UnitBase::ShouldFadeIn;
    this->m_getModelFileName = &UnitBase::GetModelFileName;
    this->m_getNamePosition = &UnitBase::GetNamePosition;
    this->m_getRenderFacing = &UnitBase::GetRenderFacing;
    this->m_isTransport = &UnitBase::IsTransport;
    this->m_reenable = &UnitBase::Reenable;
    this->m_postReenable = &UnitBase::PostReenable;
    this->m_disable = &UnitBase::Disable;
    this->m_playSpellVisualKit_DelayLightningEffects = &UnitBase::PlaySpellVisualKit_DelayLightningEffects;
    this->m_playSpellVisualKit_HandleWeapons = &UnitBase::PlaySpellVisualKit_HandleWeapons;
    this->m_playSpellVisualKit_PlayAnims = &UnitBase::PlaySpellVisualKit_PlayAnims;
    this->m_renderTargetSelection = &UnitBase::RenderTargetSelection;
    this->m_renderPetTargetSelection = &UnitBase::RenderPetTargetSelection;
    this->m_onSpecialMountAnim = &UnitBase::OnSpecialMountAnim;
    this->m_getAppropriateSpellVisual = &UnitBase::GetAppropriateSpellVisual;
    this->m_connectToLightningThisFrame = &UnitBase::ConnectToLightningThisFrame;
    this->m_addPassenger = &UnitBase::AddPassenger;
    this->m_cleanUpVehicleBoneAnimsBeforeObjectModelChange = &UnitBase::CleanUpVehicleBoneAnimsBeforeObjectModelChange;
}

/** The table of a unit that is not a player. */
extern const UnitBehaviour g_unitBehaviour;

inline const UnitBehaviour& Unit::Behaviour() const {
    return static_cast<const UnitBehaviour&>(*this->m_object->m_behaviour);
}
