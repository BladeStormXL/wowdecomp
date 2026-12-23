#include "game/data/records/MaterialRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

MaterialRec::MaterialRec() = default;

MaterialRec::~MaterialRec() = default;

const char* MaterialRec::GetFilename() {
    return "DBFilesClient\\Material.dbc";
}

bool MaterialRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_flags)
        | !SFileReadTyped(file, &this->m_foleySoundID)
        | !SFileReadTyped(file, &this->m_sheatheSoundID)
        | !SFileReadTyped(file, &this->m_unsheatheSoundID)) {
        return false;
    }

    return true;
}
