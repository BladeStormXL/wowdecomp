#include "game/data/db/WowClientDB.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/storm/storm.h"
#include "game/app/Client.h"

std::vector<std::byte> ReadStockFile(const char* name) {
    SFileImpl* file = nullptr;

    if (!SFile::OpenEx(nullptr, name, 0x20000, &file)) {
        SErrDisplayAppFatalCustom(0x85100079, "Unable to open %s", name);
        return {};
    }

    std::vector<std::byte> bytes(SFileGetFileSize(file, nullptr));

    // A file that is not read whole is taken for its first bytes, which its header then does not agree with.
    uint32_t read = 0;

    if (!bytes.empty() && !SFileReadFile(file, bytes.data(), static_cast<uint32_t>(bytes.size()), &read, nullptr, 0)) {
        bytes.resize(read);
    }

    SFileCloseFile(file);
    return bytes;
}

void RefuseStockFile(const Formats::ReadReport& fault) {
    SErrDisplayAppFatalCustom(0x85100079, "%s", fault.reason.c_str());
}

uint32_t StockLanguage() {
    return static_cast<uint32_t>(s_locale);
}

WowClientDB_Base::WowClientDB_Base() {
    this->m_loaded = 0;
    this->m_nNumRecords = 0;
    this->m_maxID = -1;
    this->m_minID = 0xFFFFFFF;
}

WowClientDB_Base::~WowClientDB_Base() = default;

