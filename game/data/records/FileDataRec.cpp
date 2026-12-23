#include "game/data/records/FileDataRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

FileDataRec::FileDataRec() = default;

FileDataRec::~FileDataRec() = default;

const char* FileDataRec::GetFilename() {
    return "DBFilesClient\\FileData.dbc";
}

bool FileDataRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempfilenameIndices[1];
    uint32_t tempfilepathIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &tempfilenameIndices[0])
        | !SFileReadTyped(file, &tempfilepathIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_filename = &stringBuffer[tempfilenameIndices[0]];
        this->m_filepath = &stringBuffer[tempfilepathIndices[0]];
    } else {
        this->m_filename = "";
        this->m_filepath = "";
    }

    return true;
}
