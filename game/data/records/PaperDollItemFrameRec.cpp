#include "game/data/records/PaperDollItemFrameRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

PaperDollItemFrameRec::PaperDollItemFrameRec() = default;

PaperDollItemFrameRec::~PaperDollItemFrameRec() = default;

const char* PaperDollItemFrameRec::GetFilename() {
    return "DBFilesClient\\PaperDollItemFrame.dbc";
}

bool PaperDollItemFrameRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempItemButtonNameIndices[1];
    uint32_t tempSlotIconIndices[1];

    if (!SFileReadTyped(file, &tempItemButtonNameIndices[0])
        | !SFileReadTyped(file, &tempSlotIconIndices[0])
        | !SFileReadTyped(file, &this->m_SlotNumber)) {
        return false;
    }

    if (stringBuffer) {
        this->m_ItemButtonName = &stringBuffer[tempItemButtonNameIndices[0]];
        this->m_SlotIcon = &stringBuffer[tempSlotIconIndices[0]];
    } else {
        this->m_ItemButtonName = "";
        this->m_SlotIcon = "";
    }

    return true;
}
