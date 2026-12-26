#include "game/data/dbc/RecordTable.h"
#include <string>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/storm/storm.h"
#include "game/app/Client.h"

bool StockFiles::Read(const char* name, std::vector<std::byte>& bytes, Formats::ReadReport& fault) {
    SFileImpl* file = nullptr;

    if (!SFile::OpenEx(nullptr, name, 0x20000, &file)) {
        return fault.Refuse(std::string("Unable to open ") + name);
    }

    bytes.resize(SFileGetFileSize(file, nullptr));
    uint32_t read = 0;

    // A file that could not be read whole is judged by the part that came: the reader refuses it as cut short.
    if (!bytes.empty() && !SFileReadFile(file, bytes.data(), static_cast<uint32_t>(bytes.size()), &read, nullptr, 0)) {
        bytes.resize(std::min<size_t>(read, bytes.size()));
    }

    SFileCloseFile(file);
    return true;
}

uint32_t StockFiles::Language() {
    return static_cast<uint32_t>(s_locale);
}

void StockFiles::Refuse(const Formats::ReadReport& fault) {
    SErrDisplayAppFatalCustom(0x85100079, "%s", fault.reason.c_str());
}
