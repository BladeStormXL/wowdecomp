#include "game/data/records/TeamContributionPointsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

TeamContributionPointsRec::TeamContributionPointsRec() = default;

TeamContributionPointsRec::~TeamContributionPointsRec() = default;

const char* TeamContributionPointsRec::GetFilename() {
    return "DBFilesClient\\TeamContributionPoints.dbc";
}

bool TeamContributionPointsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
