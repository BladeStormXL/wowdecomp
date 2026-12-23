#include "game/data/records/Cfg_ConfigsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

Cfg_ConfigsRec::Cfg_ConfigsRec() = default;

Cfg_ConfigsRec::~Cfg_ConfigsRec() = default;

const char* Cfg_ConfigsRec::GetFilename() {
    return "DBFilesClient\\Cfg_Configs.dbc";
}

bool Cfg_ConfigsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_realmType)
        | !SFileReadTyped(file, &this->m_playerKillingAllowed)
        | !SFileReadTyped(file, &this->m_roleplaying)) {
        return false;
    }

    return true;
}
