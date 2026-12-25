#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/objects/Object_C.h"

class C3Vector;
class C44Matrix;
class C4Quaternion;
class CM2Model;
class CPassenger;

/** What every object does, where its kind says nothing else. A kind that only adds to it calls it from its own function. */
namespace ObjectBase {
    void Disable(CGObject_C& object);
    void Reenable(CGObject_C& object);
    void PostReenable(CGObject_C& object);
    void HandleOutOfRange(CGObject_C& object, OUT_OF_RANGE_TYPE type);
    BOOL ShouldFadeout(CGObject_C& object);
    float GetScale(const CGObject_C& object);
    float GetTrueScale(const CGObject_C& object);
    C44Matrix GetMatrix(const CGObject_C& object);
    void SetFrameOfReference(CGObject_C& object, const C44Matrix* matrix);
    int32_t GetModelFileName(const CGObject_C& object, const char** name);
    void ModelLoaded(CGObject_C& object, CM2Model* model);
    int32_t Animate(CGObject_C& object, float elapsed);
    void ShouldRender(CGObject_C& object, uint32_t flags, int32_t& render, int32_t& hidden);
    BOOL CanHighlight(const CGObject_C& object);
    void RenderTargetSelection(const CGObject_C& object);
    void OnRightClick(CGObject_C& object);
    const char* GetObjectName(const CGObject_C& object);
    int32_t GetPageTextID(const CGObject_C& object, void (*callback)(int32_t, const WOWGUID&, void*, bool));
    C3Vector GetPosition(const CGObject_C& object);
    C3Vector GetRawPosition(const CGObject_C& object);
    float GetFacing(const CGObject_C& object);
    float GetRawFacing(const CGObject_C& object);
    C4Quaternion GetRotation(const CGObject_C& object);
    C3Vector GetNamePosition(const CGObject_C& object);
    void UpdateWorldObject(CGObject_C& object, int32_t skipEntityUpdate);
    float GetSpeed(const CGObject_C& object);
    BOOL ShouldFadeIn(const CGObject_C& object);
    float GetBaseAlpha(const CGObject_C& object);
    BOOL IsQuestGiver(const CGObject_C& object);
    void RefreshInteractIcon(CGObject_C& object);
    void UpdateInteractIcon(CGObject_C& object);
    void UpdateInteractIconAttach(CGObject_C& object);
    BOOL IsSolidSelectable(const CGObject_C& object);
    BOOL IsCollidable(const CGObject_C& object, int32_t flags);
    BOOL IsHighlightSuppressed(const CGObject_C& object);
    int32_t FloatingTooltip(const CGObject_C& object);
    bool IsTransport(const CGObject_C& object);
    BOOL IsPointInside(const CGObject_C& object, const C3Vector& point);
    int32_t AddPassenger(CGObject_C& object, CPassenger* passenger, int32_t reason);
}

/**
 * What the objects of a kind do, for the kinds that are a CGObject_C and nothing more: one constant table for each,
 * which says what it does otherwise than every object. An object has the table of its kind from the birth of its state
 * to its death, and the common one before and after: then it is of no kind for anybody.
 */
struct ObjectBehaviour {
    void (*m_disable)(CGObject_C& object) = &ObjectBase::Disable;
    void (*m_reenable)(CGObject_C& object) = &ObjectBase::Reenable;
    void (*m_postReenable)(CGObject_C& object) = &ObjectBase::PostReenable;
    void (*m_handleOutOfRange)(CGObject_C& object, OUT_OF_RANGE_TYPE type) = &ObjectBase::HandleOutOfRange;
    BOOL (*m_shouldFadeout)(CGObject_C& object) = &ObjectBase::ShouldFadeout;
    float (*m_getScale)(const CGObject_C& object) = &ObjectBase::GetScale;
    float (*m_getTrueScale)(const CGObject_C& object) = &ObjectBase::GetTrueScale;
    C44Matrix (*m_getMatrix)(const CGObject_C& object) = &ObjectBase::GetMatrix;
    void (*m_setFrameOfReference)(CGObject_C& object, const C44Matrix* matrix) = &ObjectBase::SetFrameOfReference;
    int32_t (*m_getModelFileName)(const CGObject_C& object, const char** name) = &ObjectBase::GetModelFileName;
    void (*m_modelLoaded)(CGObject_C& object, CM2Model* model) = &ObjectBase::ModelLoaded;
    int32_t (*m_animate)(CGObject_C& object, float elapsed) = &ObjectBase::Animate;
    void (*m_shouldRender)(CGObject_C& object, uint32_t flags, int32_t& render, int32_t& hidden) = &ObjectBase::ShouldRender;
    BOOL (*m_canHighlight)(const CGObject_C& object) = &ObjectBase::CanHighlight;
    void (*m_renderTargetSelection)(const CGObject_C& object) = &ObjectBase::RenderTargetSelection;
    void (*m_onRightClick)(CGObject_C& object) = &ObjectBase::OnRightClick;
    const char* (*m_getObjectName)(const CGObject_C& object) = &ObjectBase::GetObjectName;
    int32_t (*m_getPageTextID)(const CGObject_C& object, void (*callback)(int32_t, const WOWGUID&, void*, bool)) = &ObjectBase::GetPageTextID;
    C3Vector (*m_getPosition)(const CGObject_C& object) = &ObjectBase::GetPosition;
    C3Vector (*m_getRawPosition)(const CGObject_C& object) = &ObjectBase::GetRawPosition;
    float (*m_getFacing)(const CGObject_C& object) = &ObjectBase::GetFacing;
    float (*m_getRawFacing)(const CGObject_C& object) = &ObjectBase::GetRawFacing;
    C4Quaternion (*m_getRotation)(const CGObject_C& object) = &ObjectBase::GetRotation;
    C3Vector (*m_getNamePosition)(const CGObject_C& object) = &ObjectBase::GetNamePosition;
    void (*m_updateWorldObject)(CGObject_C& object, int32_t skipEntityUpdate) = &ObjectBase::UpdateWorldObject;
    float (*m_getSpeed)(const CGObject_C& object) = &ObjectBase::GetSpeed;
    BOOL (*m_shouldFadeIn)(const CGObject_C& object) = &ObjectBase::ShouldFadeIn;
    float (*m_getBaseAlpha)(const CGObject_C& object) = &ObjectBase::GetBaseAlpha;
    BOOL (*m_isQuestGiver)(const CGObject_C& object) = &ObjectBase::IsQuestGiver;
    void (*m_refreshInteractIcon)(CGObject_C& object) = &ObjectBase::RefreshInteractIcon;
    void (*m_updateInteractIcon)(CGObject_C& object) = &ObjectBase::UpdateInteractIcon;
    void (*m_updateInteractIconAttach)(CGObject_C& object) = &ObjectBase::UpdateInteractIconAttach;
    BOOL (*m_isSolidSelectable)(const CGObject_C& object) = &ObjectBase::IsSolidSelectable;
    BOOL (*m_isCollidable)(const CGObject_C& object, int32_t flags) = &ObjectBase::IsCollidable;
    BOOL (*m_isHighlightSuppressed)(const CGObject_C& object) = &ObjectBase::IsHighlightSuppressed;
    int32_t (*m_floatingTooltip)(const CGObject_C& object) = &ObjectBase::FloatingTooltip;
    bool (*m_isTransport)(const CGObject_C& object) = &ObjectBase::IsTransport;
    BOOL (*m_isPointInside)(const CGObject_C& object, const C3Vector& point) = &ObjectBase::IsPointInside;
    int32_t (*m_addPassenger)(CGObject_C& object, CPassenger* passenger, int32_t reason) = &ObjectBase::AddPassenger;
};

/** The table of an object of no kind. */
extern const ObjectBehaviour g_commonBehaviour;

/** What the client keeps of an object beside its fields, by its kind: ItemState and the like. Its box frees it as what it is. */
struct ObjectState {};

/** Hands memory of an object over to its entity, which frees it at the end of the object. */
void AttachObjectBox(CGObject_C& object, uint32_t box, void* data);
