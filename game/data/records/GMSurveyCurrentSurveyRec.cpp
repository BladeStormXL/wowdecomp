#include "game/data/records/GMSurveyCurrentSurveyRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

GMSurveyCurrentSurveyRec::GMSurveyCurrentSurveyRec() {
}

GMSurveyCurrentSurveyRec::~GMSurveyCurrentSurveyRec() {
}

// VERIFY: 18363f31 auto
// OFFSET: 0x008AFE20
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
