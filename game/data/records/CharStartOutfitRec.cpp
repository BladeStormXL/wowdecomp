#include "game/data/records/CharStartOutfitRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

CharStartOutfitRec::CharStartOutfitRec() = default;

CharStartOutfitRec::~CharStartOutfitRec() = default;

const char* CharStartOutfitRec::GetFilename() {
    return "DBFilesClient\\CharStartOutfit.dbc";
}

bool CharStartOutfitRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_raceID)
        | !SFileReadTyped(file, &this->m_classID)
        | !SFileReadTyped(file, &this->m_sexID)
        | !SFileReadTyped(file, &this->m_outfitID)
        | !SFileReadTyped(file, &this->m_ItemID)
        | !SFileReadTyped(file, &this->m_DisplayItemID)
        | !SFileReadTyped(file, &this->m_InventoryType)) {
        return false;
    }

    return true;
}
