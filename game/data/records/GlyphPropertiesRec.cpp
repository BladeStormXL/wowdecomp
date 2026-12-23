#include "game/data/records/GlyphPropertiesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

GlyphPropertiesRec::GlyphPropertiesRec() = default;

GlyphPropertiesRec::~GlyphPropertiesRec() = default;

const char* GlyphPropertiesRec::GetFilename() {
    return "DBFilesClient\\GlyphProperties.dbc";
}

bool GlyphPropertiesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_spellID)
        | !SFileReadTyped(file, &this->m_glyphSlotFlags)
        | !SFileReadTyped(file, &this->m_spellIconID)) {
        return false;
    }

    return true;
}
