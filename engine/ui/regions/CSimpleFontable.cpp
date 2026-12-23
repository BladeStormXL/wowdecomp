#include <cstddef>
#include <cstdint>
#include "engine/ui/regions/CSimpleFontable.h"
#include "engine/ui/regions/CSimpleFont.h"

CSimpleFontable::CSimpleFontable() {
    this->m_fontableFlags = FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_COMPLETE_UPDATE;
    this->m_fontObject = nullptr;
}

CSimpleFontable::~CSimpleFontable() {
    this->SetFontObject(nullptr);
}

void CSimpleFontable::SetFontObject(CSimpleFont* font) {
    if (this->m_fontObject == font) {
        return;
    }

    if (this->m_fontObject) {
        this->m_fontObject->RemoveFontable(this);
    }

    this->m_fontObject = font;

    if (font) {
        font->m_fontableList.LinkToTail(this);
        font->m_flags |= FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_COMPLETE_UPDATE;
        this->FontObjectUpdated(*font);
        font->m_flags &= ~FONT_ATTRIBUTE_UPDATE_FLAGS::FLAG_COMPLETE_UPDATE;
    }
}
