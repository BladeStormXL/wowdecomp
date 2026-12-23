#include "game/data/records/ObjectEffectModifierRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ObjectEffectModifierRec::ObjectEffectModifierRec() = default;

ObjectEffectModifierRec::~ObjectEffectModifierRec() = default;

const char* ObjectEffectModifierRec::GetFilename() {
    return "DBFilesClient\\ObjectEffectModifier.dbc";
}

bool ObjectEffectModifierRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_inputType)
        | !SFileReadTyped(file, &this->m_mapType)
        | !SFileReadTyped(file, &this->m_outputType)
        | !SFileReadTyped(file, &this->m_param)) {
        return false;
    }

    return true;
}
