#include "game/data/records/gtOCTClassCombatRatingScalarRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtOCTClassCombatRatingScalarRec::gtOCTClassCombatRatingScalarRec() {
}

gtOCTClassCombatRatingScalarRec::~gtOCTClassCombatRatingScalarRec() {
}

// VERIFY: 5ff0a7d1 auto
// OFFSET: 0x008B0010
const char* gtOCTClassCombatRatingScalarRec::GetFilename() {
    return "DBFilesClient\\gtOCTClassCombatRatingScalar.dbc";
}

bool gtOCTClassCombatRatingScalarRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
