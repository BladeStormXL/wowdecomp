#include "game/data/records/ObjectEffectRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ObjectEffectRec::ObjectEffectRec() = default;

ObjectEffectRec::~ObjectEffectRec() = default;

const char* ObjectEffectRec::GetFilename() {
    return "DBFilesClient\\ObjectEffect.dbc";
}

bool ObjectEffectRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempnameIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &tempnameIndices[0])
        | !SFileReadTyped(file, &this->m_objectEffectGroupID)
        | !SFileReadTyped(file, &this->m_triggerType)
        | !SFileReadTyped(file, &this->m_eventType)
        | !SFileReadTyped(file, &this->m_effectRecType)
        | !SFileReadTyped(file, &this->m_effectRecID)
        | !SFileReadTyped(file, &this->m_attachment)
        | !SFileReadTyped(file, &this->m_offset[0])
        | !SFileReadTyped(file, &this->m_offset[1])
        | !SFileReadTyped(file, &this->m_offset[2])
        | !SFileReadTyped(file, &this->m_objectEffectModifierID)) {
        return false;
    }

    if (stringBuffer) {
        this->m_name = &stringBuffer[tempnameIndices[0]];
    } else {
        this->m_name = "";
    }

    return true;
}
