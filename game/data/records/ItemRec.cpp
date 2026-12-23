#include "game/data/records/ItemRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ItemRec::ItemRec() = default;

ItemRec::~ItemRec() = default;

const char* ItemRec::GetFilename() {
    return "DBFilesClient\\Item.dbc";
}

bool ItemRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_classID)
        | !SFileReadTyped(file, &this->m_subclassID)
        | !SFileReadTyped(file, &this->m_soundOverrideSubclassID)
        | !SFileReadTyped(file, &this->m_material)
        | !SFileReadTyped(file, &this->m_displayInfoID)
        | !SFileReadTyped(file, &this->m_inventoryType)
        | !SFileReadTyped(file, &this->m_sheatheType)) {
        return false;
    }

    return true;
}
