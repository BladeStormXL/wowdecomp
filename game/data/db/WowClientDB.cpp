#include "game/data/db/WowClientDB.h"

WowClientDB_Base::WowClientDB_Base() {
    this->m_loaded = 0;
    this->m_nNumRecords = 0;
    this->m_maxID = -1;
    this->m_minID = 0xFFFFFFF;
    this->m_strings = nullptr;
}

WowClientDB_Base::~WowClientDB_Base() = default;

