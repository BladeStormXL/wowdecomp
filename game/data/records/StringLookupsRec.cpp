#include "game/data/records/StringLookupsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

StringLookupsRec::StringLookupsRec() = default;

StringLookupsRec::~StringLookupsRec() = default;

const char* StringLookupsRec::GetFilename() {
    return "DBFilesClient\\StringLookups.dbc";
}

bool StringLookupsRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempStringIndices[1];

    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &tempStringIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_String = &stringBuffer[tempStringIndices[0]];
    } else {
        this->m_String = "";
    }

    return true;
}
