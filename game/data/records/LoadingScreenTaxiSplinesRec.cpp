#include "game/data/records/LoadingScreenTaxiSplinesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

LoadingScreenTaxiSplinesRec::LoadingScreenTaxiSplinesRec() = default;

LoadingScreenTaxiSplinesRec::~LoadingScreenTaxiSplinesRec() = default;

const char* LoadingScreenTaxiSplinesRec::GetFilename() {
    return "DBFilesClient\\LoadingScreenTaxiSplines.dbc";
}

bool LoadingScreenTaxiSplinesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_pathID)
        | !SFileReadTyped(file, &this->m_locx)
        | !SFileReadTyped(file, &this->m_locy)
        | !SFileReadTyped(file, &this->m_legIndex)) {
        return false;
    }

    return true;
}
