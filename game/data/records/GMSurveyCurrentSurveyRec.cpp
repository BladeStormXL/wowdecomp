#include "game/data/records/GMSurveyCurrentSurveyRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

GMSurveyCurrentSurveyRec::GMSurveyCurrentSurveyRec() = default;

GMSurveyCurrentSurveyRec::~GMSurveyCurrentSurveyRec() = default;

const char* GMSurveyCurrentSurveyRec::GetFilename() {
    return "DBFilesClient\\GMSurveyCurrentSurvey.dbc";
}

bool GMSurveyCurrentSurveyRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_gmsurveyID)) {
        return false;
    }

    return true;
}
