#include "game/data/records/StationeryRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

StationeryRec::StationeryRec() = default;

StationeryRec::~StationeryRec() = default;

const char* StationeryRec::GetFilename() {
    return "DBFilesClient\\Stationery.dbc";
}

bool StationeryRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t temptextureIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_itemID)
        | !SFileReadTyped(file, &temptextureIndices[0])
        | !SFileReadTyped(file, &this->m_flags)) {
        return false;
    }

    if (stringBuffer) {
        this->m_texture = &stringBuffer[temptextureIndices[0]];
    } else {
        this->m_texture = "";
    }

    return true;
}
