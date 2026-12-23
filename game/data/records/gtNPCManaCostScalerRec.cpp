#include "game/data/records/gtNPCManaCostScalerRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtNPCManaCostScalerRec::gtNPCManaCostScalerRec() = default;

gtNPCManaCostScalerRec::~gtNPCManaCostScalerRec() = default;

const char* gtNPCManaCostScalerRec::GetFilename() {
    return "DBFilesClient\\gtNPCManaCostScaler.dbc";
}

bool gtNPCManaCostScalerRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
