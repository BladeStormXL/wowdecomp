#include "game/data/records/LightFloatBandRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

LightFloatBandRec::LightFloatBandRec() = default;

LightFloatBandRec::~LightFloatBandRec() = default;

const char* LightFloatBandRec::GetFilename() {
    return "DBFilesClient\\LightFloatBand.dbc";
}

bool LightFloatBandRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_num)
        | !SFileReadTyped(file, &this->m_time)
        | !SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
