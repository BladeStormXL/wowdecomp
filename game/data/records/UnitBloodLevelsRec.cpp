#include "game/data/records/UnitBloodLevelsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

UnitBloodLevelsRec::UnitBloodLevelsRec() {
}

UnitBloodLevelsRec::~UnitBloodLevelsRec() {
}

const char* UnitBloodLevelsRec::GetFilename() {
    return "DBFilesClient\\UnitBloodLevels.dbc";
}

bool UnitBloodLevelsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_Violencelevel)) {
        return false;
    }

    return true;
}
