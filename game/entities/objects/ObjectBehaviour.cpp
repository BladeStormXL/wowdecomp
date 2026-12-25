#include "game/entities/objects/ObjectBehaviour.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/C4Quaternion.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/data/ModelData.h"
#include "engine/storm/storm.h"
#include "game/ecs/Ecs.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/movement/Passenger.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/world/World.h"
#include "game/world/camera/Camera.h"
#include "game/world/map/CMap.h"
#include "game/world/time/FrameTime.h"

constinit const ObjectBehaviour g_commonBehaviour;

void AttachObjectBox(CGObject_C& object, uint32_t box, void* data) {
    if (object.m_entity) {
        bool attached = Ecs::BoxAttach(object.m_entity, static_cast<Ecs::Box>(box), data);
        STORM_ASSERT(attached);
        static_cast<void>(attached);
    }
}

void ObjectBase::ModelLoaded(CGObject_C& object, CM2Model* model) {
    if (model != object.GetObjectModel()) {
        return;
    }

    object.ModelChanged();

    CEffect* effect = object.m_effectList;

    while (effect) {
        CEffect* next = effect->m_next;
        effect->UpdateAttachment();
        effect = next;
    }
}

void ObjectBase::PostReenable(CGObject_C& object) {
    object.RefreshInteractIcon();
    object.m_modelFlags &= ~OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_REENABLE_PENDING;

    if (!object.m_worldObject && object.GetObjectModel()) {
        object.AddWorldObject();
    }
}

void ObjectBase::Reenable(CGObject_C& object) {
    object.m_modelFlags = (object.m_modelFlags & ~OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLED)
        | OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_REENABLE_PENDING;
    object.m_scale = object.GetScale();
    object.m_scaleChangeTime = 0;
    uint32_t time = object.ShouldFadeIn() ? 1000 : 0;
    object.DoFade(object.GetBaseAlpha(), time);
}

void ObjectBase::Disable(CGObject_C& object) {
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera && camera->m_relativeTo == object.m_obj->m_guid) {
        camera->MakeRelativeTo(WOWGUID{ 0 });
    }

    object.Fadeout();

    if (object.m_interactIcon) {
        if (object.m_interactIcon->m_attachParent) {
            object.m_interactIcon->DetachFromParent();
        }

        object.m_interactIcon->Release();
        object.m_interactIcon = nullptr;
    }

    object.m_fade->m_fadeDuration = 0;
    object.m_fade->m_fadeEndAlpha = 0;
    object.m_fade->m_alpha = 0;
    object.m_modelFlags = (object.m_modelFlags & ~OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_HIGHLIGHT_MASK)
        | OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLED;
    object.m_disableTime = FrameTime::s_curTimeMs;
}

void ObjectBase::HandleOutOfRange(CGObject_C& object, OUT_OF_RANGE_TYPE type) {
}

BOOL ObjectBase::ShouldFadeout(CGObject_C& object) {
    return 1;
}

float ObjectBase::GetScale(const CGObject_C& object) {
    return object.m_obj->m_scale;
}

void ObjectBase::SetFrameOfReference(CGObject_C& object, const C44Matrix* matrix) {
    CM2Model* model = object.m_worldModel;

    if (!model || !(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        return;
    }

    if (matrix) {
        model->m_frameOfReferenceMatrix = *matrix;
        model->ChangeFrameOfReference(&model->m_frameOfReferenceMatrix);
    } else {
        model->ChangeFrameOfReference(nullptr);
    }
}

int32_t ObjectBase::GetModelFileName(const CGObject_C& object, const char** name) {
    return 0;
}

void ObjectBase::RenderTargetSelection(const CGObject_C& object) {
}

float ObjectBase::GetTrueScale(const CGObject_C& object) {
    return object.m_scaleModifier * object.m_scale;
}

int32_t ObjectBase::Animate(CGObject_C& object, float elapsed) {
    CM2Model* model = object.GetObjectModel();

    if (model) {
        float scale = object.GetTrueScale();
        float facing = object.GetRenderFacing();
        model->SetWorldTransform(object.GetPosition(), facing, scale);
    }

    return 1;
}

void ObjectBase::ShouldRender(CGObject_C& object, uint32_t flags, int32_t& render, int32_t& hidden) {
    if (!(flags & MAP_OBJECT_FUNC_VISIBLE)) {
        render = 1;
    }
}

BOOL ObjectBase::CanHighlight(const CGObject_C& object) {
    return 0;
}

C44Matrix ObjectBase::GetMatrix(const CGObject_C& object) {
    return C44Matrix();
}

void ObjectBase::OnRightClick(CGObject_C& object) {
}

const char* ObjectBase::GetObjectName(const CGObject_C& object) {
    return nullptr;
}

int32_t ObjectBase::GetPageTextID(const CGObject_C& object, void (*callback)(int32_t, const WOWGUID&, void*, bool)) {
    return 0;
}

C3Vector ObjectBase::GetPosition(const CGObject_C& object) {
    return object.m_place ? object.m_place->GetPosition(object.m_place->m_position) : C3Vector(0.0f, 0.0f, 0.0f);
}

C3Vector ObjectBase::GetRawPosition(const CGObject_C& object) {
    return object.m_place ? object.m_place->m_position : object.GetPosition();
}

float ObjectBase::GetFacing(const CGObject_C& object) {
    return object.m_place ? object.m_place->GetFacing() : 0.0f;
}

float ObjectBase::GetRawFacing(const CGObject_C& object) {
    return object.m_place ? object.m_place->GetRawFacing() : object.GetFacing();
}

C4Quaternion ObjectBase::GetRotation(const CGObject_C& object) {
    C4Quaternion rotation;
    rotation.x = 0.0f;
    rotation.y = 0.0f;
    rotation.z = 0.0f;
    rotation.w = 1.0f;
    rotation.FromAngleAxis(object.GetFacing(), C3Vector(0.0f, 0.0f, 1.0f));
    return rotation;
}

C3Vector ObjectBase::GetNamePosition(const CGObject_C& object) {
    if (object.m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME)) {
        return object.m_worldModel->GetAttachmentPosition(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME);
    }

    C3Vector position = object.GetPosition();
    position.z += object.m_height * object.m_scale * 1.25f;
    return position;
}

void ObjectBase::UpdateWorldObject(CGObject_C& object, int32_t skipEntityUpdate) {
    if (!object.m_worldObject) {
        return;
    }

    C44Matrix mat;
    mat.Translate(object.GetPosition());
    mat.RotateAroundZ(object.GetFacing());
    mat.Scale(object.GetTrueScale());

    C3Vector vec(0.0f, 0.0f, 0.0f);
    CAaBox box(C3Vector(0.0f, 0.0f, 0.0f), C3Vector(0.0f, 0.0f, 0.0f));
    CAaSphere sphere;
    sphere.c = C3Vector(0.0f, 0.0f, 0.0f);
    sphere.r = 0.0f;

    if (object.m_worldModel && object.m_worldModel->IsLoaded(0, 0)) {
        CM2Model* model = object.m_worldModel;

        if (!(model->m_shared->m_flags & CM2Shared::SHARED_FLAGS::FLAG_MODEL_LOADED)) {
            model->WaitForLoad(nullptr);
        }

        CAaBox bounds = model->m_shared->Model().collisionBounds;
        vec = C3Vector((bounds.t.x + bounds.b.x) * 0.5f, (bounds.t.y + bounds.b.y) * 0.5f, (bounds.t.z + bounds.b.z) * 0.5f);
        box = object.m_worldModel->GetBoundingBox();
        sphere = object.m_worldModel->GetBoundingSphere();
    }

    CMap::ObjectUpdate(object.m_worldObject, mat, box, sphere, vec, skipEntityUpdate, 0xFFFFFFFF);
}

float ObjectBase::GetSpeed(const CGObject_C& object) {
    return -1.0f;
}

BOOL ObjectBase::ShouldFadeIn(const CGObject_C& object) {
    return 1;
}

float ObjectBase::GetBaseAlpha(const CGObject_C& object) {
    return 1.0f;
}

BOOL ObjectBase::IsQuestGiver(const CGObject_C& object) {
    return 0;
}

void ObjectBase::RefreshInteractIcon(CGObject_C& object) {
}

void ObjectBase::UpdateInteractIcon(CGObject_C& object) {
    if (object.m_interactIcon) {
        if (object.m_interactIcon->m_attachParent) {
            object.m_interactIcon->DetachFromParent();
        }

        object.m_interactIcon->Release();
        object.m_interactIcon = nullptr;
    }

    uint32_t index;
    uint32_t status = object.m_questStatus;

    if (status && (status - QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_2 > 2 || CGMinimapFrame::IsTrackingTrivialQuests())) {
        index = CGObject_C::s_questStatusIcons[object.m_questStatus];
    } else {
        index = object.m_interactIconType;

        if (!index) {
            return;
        }
    }

    if (!index) {
        return;
    }

    STORM_ASSERT(index < CGObject_C::INTERACTICON_NUMITEMS);
    STORM_ASSERT(CGObject_C::s_interactIconModelInfo[index].model);

    CM2Model* model = World::s_m2Scene->DuplicateModel(CGObject_C::s_interactIconModelInfo[index].model, 0);
    object.m_interactIcon = model;

    if (model) {
        model->SetFadeAlpha(CGObject_C::s_interactIconModelInfo[index].scale);
    }

    object.UpdateInteractIconAttach();
    object.SetInteractIconVisible(CGGameUI::m_visible);
}

void ObjectBase::UpdateInteractIconAttach(CGObject_C& object) {
    if (!object.m_interactIcon || !object.m_worldModel || !object.m_worldModel->IsLoaded(0, 0)) {
        return;
    }

    if (object.m_interactIcon->m_attachParent) {
        object.m_interactIcon->DetachFromParent();
    }

    if (object.m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME)) {
        object.m_interactIcon->AttachToParent(object.m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME, nullptr, 0);
        object.UpdateInteractIconScale();
        object.ObjectNameVisibilityChanged();
    }
}

BOOL ObjectBase::IsSolidSelectable(const CGObject_C& object) {
    return 1;
}

BOOL ObjectBase::IsCollidable(const CGObject_C& object, int32_t flags) {
    return 1;
}

BOOL ObjectBase::IsHighlightSuppressed(const CGObject_C& object) {
    return 0;
}

int32_t ObjectBase::FloatingTooltip(const CGObject_C& object) {
    return 0;
}

bool ObjectBase::IsTransport(const CGObject_C& object) {
    return false;
}

BOOL ObjectBase::IsPointInside(const CGObject_C& object, const C3Vector& point) {
    return 0;
}

int32_t ObjectBase::AddPassenger(CGObject_C& object, CPassenger* passenger, int32_t reason) {
    return 1;
}

CGBag_C* ObjectBase::GetBag(const CGObject_C& object) {
    return Items::BagOf(object);
}
