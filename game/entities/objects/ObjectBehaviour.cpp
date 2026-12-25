#include "game/entities/objects/ObjectBehaviour.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/models/M2Model.h"
#include "engine/storm/storm.h"
#include "game/ecs/Ecs.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/ui/framework/WorldFrame.h"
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
