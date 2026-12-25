#include <cstddef>
#include <cstdint>
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/base/Coordinate.h"
#include "engine/base/Status.h"
#include "engine/ui/animations/CSimpleAlphaAnim.h"
#include "engine/ui/animations/CSimpleAnimGroup.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/frames/CSimpleTop.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/ui/xml/LoadListener.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/storm/storm.h"
#include "engine/math/geometry/CRect.h"
#include "third-party/lua-5.1/src/lua.h"

int32_t CScriptRegion::s_objectType;

const char* CScriptRegion::s_objectTypeName = "Region";

int32_t CScriptRegion::GetObjectType() {
    if (!CScriptRegion::s_objectType) {
        CScriptRegion::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CScriptRegion::s_objectType;
}

CScriptObject* CScriptRegion::GetScriptObjectParent() {
    return this->m_parent;
}

bool CScriptRegion::IsA(int32_t type) {
    return type == CScriptRegion::s_objectType || type == CScriptObject::s_objectType;
}

bool CScriptRegion::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CScriptRegion::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CScriptObject::s_objectTypeName, STORM_MAX_STR);
}

const char* CScriptRegion::GetObjectTypeName() {
    return CScriptRegion::s_objectTypeName;
}

CScriptRegion::CScriptRegion() {
    this->m_parent = nullptr;
    this->m_animGroups = nullptr;
    this->m_playingAnimGroups = nullptr;
}

bool CScriptRegion::IsDragging() {
    return this->m_parent ? this->m_parent->IsDragging() : false;
}

void CScriptRegion::SetParent(CSimpleFrame* parent) {
    this->m_parent = parent;
}

void CScriptRegion::LoadXML_Animations(XMLNode* node, CStatus* status) {
    XMLNode* animations = node->GetChildByName("Animations");

    if (!animations) {
        return;
    }

    LoadListener::Life life(this);

    for (XMLNode* child = animations->m_child; child && !life.Gone(); child = child->m_next) {
        if (SStrCmpI(child->m_name.m_str, "AnimationGroup", STORM_MAX_STR)) {
            const char* name = this->GetName();
            status->Add(STATUS_WARNING, "%s %s: Unknown child node in %s element: %s", this->GetObjectTypeName(), name ? name : "<unnamed>", animations->m_name.m_str, child->m_name.m_str);
        } else {
            LoadXML_AnimGroup(child, this, status);
        }
    }
}

CLayoutFrame* CScriptRegion::GetLayoutParent() {
    CLayoutFrame* parent = this->m_parent;
    return parent ? parent : CSimpleTop::s_instance;
}

CLayoutFrame* CScriptRegion::GetLayoutFrameByName(const char* name) {
    char fullName[1024];
    this->CreateName(name, fullName, sizeof(fullName));

    CScriptRegion* region = static_cast<CScriptRegion*>(CScriptObject::GetScriptObjectByName(fullName, CScriptRegion::GetObjectType()));
    return region;
}

bool CScriptRegion::ProtectedFunctionsAllowed() {
    return !this->IsProtected() || !lua_tainted || CSimpleTop::s_instance->m_allowProtectedActions != 0;
}

bool CScriptRegion::IsMouseOver(float top, float bottom, float left, float right) {
    CSimpleTop* simpleTop = CSimpleTop::s_instance;

    if (!simpleTop) {
        return false;
    }

    if (this->IsResizePending()) {
        this->Resize(1);
    }

    CRect rect = { 0.0f, 0.0f, 0.0f, 0.0f };

    if (!this->GetRect(&rect)) {
        return false;
    }

    float ddcX = 0.0f;
    float ddcY = 0.0f;
    NDCToDDC(simpleTop->m_mousePosition.x, simpleTop->m_mousePosition.y, &ddcX, &ddcY);

    float x = 1.0f / this->m_layoutScale * ddcX;
    float y = 1.0f / this->m_layoutScale * ddcY;
    float scale = 1.0f / this->m_layoutScale;

    return rect.minX * scale + left < x && rect.maxX * scale + right > x && scale * rect.minY + bottom < y && scale * rect.maxY + top > y;
}

void CScriptRegion::LoadXML(XMLNode* node, CStatus* status) {
    CLayoutFrame::LoadXML(node, status);

    const char* parentKey = node->GetAttributeByName("parentKey");

    if (parentKey && *parentKey) {
        lua_State* L = FrameScript_GetContext();
        CScriptObject* parent = this->GetScriptObjectParent();

        if (parent) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, parent->GetLuaObjectRef());
            lua_pushstring(L, parentKey);

            lua_rawgeti(L, LUA_REGISTRYINDEX, this->GetLuaObjectRef());
            lua_settable(L, -3);
            lua_settop(L, -2);
        }
    }

    this->LoadXML_Animations(node, status);
}

BOOL CScriptRegion::HasActiveAnimGroup() {
    for (CScriptRegion* region = this; region; region = region->m_parent) {
        if (region->m_playingAnimGroups && region->m_playingAnimGroups->Head()) {
            return 1;
        }
    }

    return 0;
}

BOOL CScriptRegion::HasActiveAnimOfType(int32_t type) {
    for (CScriptRegion* region = this; region; region = region->m_parent) {
        if (region->m_playingAnimGroups && region->m_playingAnimGroups->Head()) {
            for (CSimpleAnimGroup* group = region->m_playingAnimGroups->Head(); group; group = region->m_playingAnimGroups->Next(group)) {
                if (group->HasAnimOfType(type)) {
                    return 1;
                }
            }
        }
    }

    return 0;
}

void CScriptRegion::GetActiveAnimInfo(int32_t type, int32_t& active, int32_t& activeOfType) {
    active = 0;
    activeOfType = 0;

    for (CScriptRegion* region = this; region; region = region->m_parent) {
        if (region->m_playingAnimGroups && region->m_playingAnimGroups->Head()) {
            active = 1;

            for (CSimpleAnimGroup* group = region->m_playingAnimGroups->Head(); group; group = region->m_playingAnimGroups->Next(group)) {
                if (group->HasAnimOfType(type)) {
                    activeOfType = 1;
                    break;
                }
            }
        }
    }
}

void CScriptRegion::OnAnimUpdate(float elapsedSec) {
    if (!this->m_animGroups) {
        return;
    }

    for (CSimpleAnimGroup* group = this->m_animGroups->Head(); group; group = this->m_animGroups->Next(group)) {
        group->OnUpdate(elapsedSec);
    }
}

void CScriptRegion::StopAnimating() {
    if (!this->m_playingAnimGroups) {
        return;
    }

    for (CSimpleAnimGroup* group = this->m_playingAnimGroups->Head(); group; group = this->m_playingAnimGroups->Next(group)) {
        group->Stop(true);
    }
}

void CScriptRegion::NotifyAnimEnd(CSimpleAnimGroup* group) {
    if (!group || !this->m_playingAnimGroups) {
        return;
    }

    this->m_playingAnimGroups->UnlinkNode(group);
    this->AnimDeactivated(group, !this->HasActiveAnimGroup());
}

void CScriptRegion::NotifyAnimBegin(CSimpleAnimGroup* animGroup) {
    STORM_ASSERT_RECOVERABLE(animGroup);

    if (!animGroup) {
        return;
    }

    if (!this->m_playingAnimGroups) {
        this->m_playingAnimGroups = new (SMemAlloc(sizeof(*this->m_playingAnimGroups), __FILE__, __LINE__, 0)) TSExplicitList<CSimpleAnimGroup, offsetof(CSimpleAnimGroup, m_playingLink)>;

        if (!this->m_playingAnimGroups) {
            return;
        }
    }

    this->AnimActivated(animGroup, !this->HasActiveAnimGroup(), animGroup->HasAnimOfType(CSimpleAlphaAnim::GetObjectType()));
    this->m_playingAnimGroups->LinkToTail(animGroup);
}

void CScriptRegion::RegisterAnimGroup(CSimpleAnimGroup* animGroup) {
    STORM_ASSERT_RECOVERABLE(animGroup);

    if (!animGroup) {
        return;
    }

    if (!this->m_animGroups) {
        this->m_animGroups = new (SMemAlloc(sizeof(*this->m_animGroups), __FILE__, __LINE__, 0)) TSExplicitList<CSimpleAnimGroup, offsetof(CSimpleAnimGroup, m_regionLink)>;
    }

    if (this->m_animGroups) {
        this->m_animGroups->LinkToTail(animGroup);
    }
}

CScriptRegion::~CScriptRegion() {
    if (this->m_animGroups) {
        this->m_animGroups->Clear();
        delete this->m_animGroups;
    }

    if (this->m_playingAnimGroups) {
        delete this->m_playingAnimGroups;
    }
}

void CScriptRegion::PreOnAnimUpdate() {
}

void CScriptRegion::AnimActivated(CSimpleAnimGroup* group, int32_t first, BOOL hasAlpha) {
}

void CScriptRegion::AnimDeactivated(CSimpleAnimGroup* group, int32_t last) {
}

void CScriptRegion::AddAnimTranslation(const C2Vector& translation) {
}

void CScriptRegion::AddAnimRotation(FRAMEPOINT origin, const C2Vector& offset, float radians) {
}

void CScriptRegion::AddAnimScale(FRAMEPOINT origin, const C2Vector& offset, const C2Vector& scale) {
}

void CScriptRegion::AddAnimAlpha(int16_t alpha) {
}
