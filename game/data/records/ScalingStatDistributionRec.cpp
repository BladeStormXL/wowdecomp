#include "game/data/records/ScalingStatDistributionRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ScalingStatDistributionRec::ScalingStatDistributionRec() = default;

ScalingStatDistributionRec::~ScalingStatDistributionRec() = default;

const char* ScalingStatDistributionRec::GetFilename() {
    return "DBFilesClient\\ScalingStatDistribution.dbc";
}

bool ScalingStatDistributionRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_statID)
        | !SFileReadTyped(file, &this->m_bonus)
        | !SFileReadTyped(file, &this->m_maxlevel)) {
        return false;
    }

    return true;
}
