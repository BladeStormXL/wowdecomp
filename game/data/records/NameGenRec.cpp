#include "game/data/records/NameGenRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

NameGenRec::NameGenRec() = default;

NameGenRec::~NameGenRec() = default;

const char* NameGenRec::GetFilename() {
    return "DBFilesClient\\NameGen.dbc";
}

bool NameGenRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempnameIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &tempnameIndices[0])
        | !SFileReadTyped(file, &this->m_raceID)
        | !SFileReadTyped(file, &this->m_sex)) {
        return false;
    }

    if (stringBuffer) {
        this->m_name = &stringBuffer[tempnameIndices[0]];
    } else {
        this->m_name = "";
    }

    return true;
}
