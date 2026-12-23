#include "game/data/records/GMSurveySurveysRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

GMSurveySurveysRec::GMSurveySurveysRec() = default;

GMSurveySurveysRec::~GMSurveySurveysRec() = default;

const char* GMSurveySurveysRec::GetFilename() {
    return "DBFilesClient\\GMSurveySurveys.dbc";
}

bool GMSurveySurveysRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_questionIds)) {
        return false;
    }

    return true;
}
