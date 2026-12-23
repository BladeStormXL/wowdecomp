#include "game/data/records/SpellDescriptionVariablesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SpellDescriptionVariablesRec::SpellDescriptionVariablesRec() = default;

SpellDescriptionVariablesRec::~SpellDescriptionVariablesRec() = default;

const char* SpellDescriptionVariablesRec::GetFilename() {
    return "DBFilesClient\\SpellDescriptionVariables.dbc";
}

bool SpellDescriptionVariablesRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempvariablesIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &tempvariablesIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_variables = &stringBuffer[tempvariablesIndices[0]];
    } else {
        this->m_variables = "";
    }

    return true;
}
