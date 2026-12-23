#include "game/data/records/GlyphSlotRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

GlyphSlotRec::GlyphSlotRec() = default;

GlyphSlotRec::~GlyphSlotRec() = default;

const char* GlyphSlotRec::GetFilename() {
    return "DBFilesClient\\GlyphSlot.dbc";
}

bool GlyphSlotRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_type)
        | !SFileReadTyped(file, &this->m_tooltip)) {
        return false;
    }

    return true;
}
