#include <cstddef>
#include <cstdint>
#include <new>
#include <typeinfo>
#include "engine/ui/widgets/CSimpleCheckbox.h"
#include "engine/ui/frames/CScriptObject.h"
#include "engine/ui/frames/CScriptRegion.h"
#include "engine/ui/widgets/CSimpleButton.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/ui/regions/CSimpleTexture.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lauxlib.h"

int32_t CSimpleCheckbox::s_metatable = LUA_NOREF;

int32_t CSimpleCheckbox::s_objectType;

const char* CSimpleCheckbox::s_objectTypeName = "CheckButton";

CDataAllocator CSimpleCheckbox::s_simpleCheckboxHeap(sizeof(CSimpleCheckbox), 50);

void CSimpleCheckbox::operator delete(void* ptr) {
    if (ptr) {
        CSimpleCheckbox::s_simpleCheckboxHeap.PutData(ptr, nullptr, 0);
    }
}

int32_t CSimpleCheckbox::GetObjectType() {
    if (!CSimpleCheckbox::s_objectType) {
        CSimpleCheckbox::s_objectType = ++FrameScript_Object::s_objectTypes;
    }

    return CSimpleCheckbox::s_objectType;
}

CSimpleCheckbox::CSimpleCheckbox(CSimpleFrame* parent) : CSimpleButton(parent) {
    this->m_checked = 0;
    this->m_checkedTexture = nullptr;
    this->m_disabledCheckedTexture = nullptr;
}

const char* CSimpleCheckbox::GetObjectTypeName() {
    return CSimpleCheckbox::s_objectTypeName;
}

int32_t CSimpleCheckbox::GetScriptMetaTable() {
    return CSimpleCheckbox::s_metatable;
}

void CSimpleCheckbox::UnregisterRegion(CSimpleRegion* region) {
    if (region == this->m_checkedTexture) {
        this->m_checkedTexture = nullptr;
    }

    if (region == this->m_disabledCheckedTexture) {
        this->m_disabledCheckedTexture = nullptr;
    }

    CSimpleButton::UnregisterRegion(region);
}

CSimpleCheckbox::~CSimpleCheckbox() = default;

bool CSimpleCheckbox::IsA(int32_t type) {
    return type == CSimpleCheckbox::s_objectType || type == CSimpleButton::s_objectType || type == CSimpleFrame::s_objectType || type == CScriptRegion::s_objectType || type == CScriptObject::s_objectType;
}

bool CSimpleCheckbox::IsA(const char* typeName) {
    return !SStrCmpI(typeName, CSimpleCheckbox::s_objectTypeName, STORM_MAX_STR) || !SStrCmpI(typeName, CSimpleButton::s_objectTypeName, STORM_MAX_STR) || CSimpleFrame::IsA(typeName);
}

void CSimpleCheckbox::SetChecked(int32_t state, BOOL force) {
    if (!force && state == this->m_checked) {
        return;
    }

    this->m_checked = state;

    if (this->m_checkedTexture) {
        this->m_checkedTexture->m_shown = 0;
        this->m_checkedTexture->HideThis();
    }

    if (this->m_disabledCheckedTexture) {
        this->m_disabledCheckedTexture->m_shown = 0;
        this->m_disabledCheckedTexture->HideThis();
    }

    if (!this->m_checked) {
        return;
    }

    CSimpleTexture* texture;

    if (this->m_disabledCheckedTexture && this->m_state == BUTTONSTATE_DISABLED) {
        texture = this->m_disabledCheckedTexture;
    } else {
        texture = this->m_checkedTexture;

        if (!texture) {
            return;
        }
    }

    texture->m_shown = 1;
    texture->ShowThis();
}

void CSimpleCheckbox::OnClick(const char* btn, int32_t down) {
    this->SetChecked(this->m_checked == 0, 0);
    CSimpleButton::OnClick(btn, down);
}

void CSimpleCheckbox::SetCheckedTexture(CSimpleTexture* texture) {
    if (texture == this->m_checkedTexture) {
        return;
    }

    if (this->m_checkedTexture) {
        delete this->m_checkedTexture;
    }

    if (texture) {
        texture->SetFrame(this, 3, 0);
    }

    this->m_checkedTexture = texture;
    this->SetChecked(this->m_checked, 1);
}

void CSimpleCheckbox::SetDisabledCheckedTexture(CSimpleTexture* texture) {
    if (texture == this->m_disabledCheckedTexture) {
        return;
    }

    if (this->m_disabledCheckedTexture) {
        delete this->m_disabledCheckedTexture;
    }

    if (texture) {
        texture->SetFrame(this, 3, 0);
    }

    this->m_disabledCheckedTexture = texture;
    this->SetChecked(this->m_checked, 1);
}

void CSimpleCheckbox::Enable(BOOL enabled) {
    CSimpleButton::Enable(enabled);
    this->SetChecked(this->m_checked, 1);
}

void CSimpleCheckbox::LoadXML(XMLNode* node, CStatus* status) {
    CSimpleButton::LoadXML(node, status);

    const char* checked = node->GetAttributeByName("checked");

    if (checked && *checked) {
        this->SetChecked(StringToBOOL(checked), 0);
    }

    for (XMLNode* child = node->m_child; child; child = child->m_next) {
        if (!SStrCmpI(child->m_name.m_str, "CheckedTexture", STORM_MAX_STR)) {
            if (CSimpleTexture* texture = LoadXML_Texture(child, this, status)) {
                this->SetCheckedTexture(texture);
            }
        } else if (!SStrCmpI(child->m_name.m_str, "DisabledCheckedTexture", STORM_MAX_STR)) {
            if (CSimpleTexture* texture = LoadXML_Texture(child, this, status)) {
                this->SetDisabledCheckedTexture(texture);
            }
        }
    }
}

int32_t CSimpleCheckbox::SetCheckedTexture(const char* texFile) {
    if (this->m_checkedTexture) {
        this->m_checkedTexture->SetTexture(texFile, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
        return 1;
    }

    void* data = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    CSimpleTexture* texture = data ? new (data) CSimpleTexture(nullptr, 2, 1) : nullptr;

    if (!texture->SetTexture(texFile, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal)) {
        if (texture) {
            delete texture;
        }

        return 0;
    }

    texture->SetAllPoints(this, 1);
    texture->SetBlendMode(GxBlend_Add);
    this->SetCheckedTexture(texture);
    return 1;
}

int32_t CSimpleCheckbox::SetDisabledCheckedTexture(const char* texFile) {
    if (this->m_disabledCheckedTexture) {
        this->m_disabledCheckedTexture->SetTexture(texFile, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal);
        return 1;
    }

    void* data = CSimpleTexture::Allocate(sizeof(CSimpleTexture));
    CSimpleTexture* texture = data ? new (data) CSimpleTexture(nullptr, 2, 1) : nullptr;

    if (!texture->SetTexture(texFile, 0, 0, CSimpleTexture::s_textureFilterMode, ImageMode_Normal)) {
        if (texture) {
            delete texture;
        }

        return 0;
    }

    texture->SetAllPoints(this, 1);
    texture->SetBlendMode(GxBlend_Add);
    this->SetDisabledCheckedTexture(texture);
    return 1;
}
