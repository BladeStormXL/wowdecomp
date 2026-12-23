#include "game/data/records/AreaGroupRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

AreaGroupRec::AreaGroupRec() = default;

AreaGroupRec::~AreaGroupRec() = default;

const char* AreaGroupRec::GetFilename() {
    return "DBFilesClient\\AreaGroup.dbc";
}

bool AreaGroupRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_areaID)
        | !SFileReadTyped(file, &this->m_nextAreaID)) {
        return false;
    }

    return true;
}
