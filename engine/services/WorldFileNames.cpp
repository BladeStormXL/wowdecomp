#include "engine/services/WorldFileNames.h"
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/IConsole.h"
#include "engine/formats/names/FileNames.h"
#include "engine/storm/storm.h"

// See WorldFileNames.h.

namespace {

std::mutex s_lock;
std::unique_ptr<Formats::FileNames> s_names;

bool ReadWhole(const char* name, std::vector<std::byte>& bytes) {
    SFileImpl* file = nullptr;

    if (!SFileOpenFile(name, &file)) {
        return false;
    }

    bytes.resize(SFileGetFileSize(file, nullptr));
    const bool read = bytes.empty() || SFileReadFile(file, bytes.data(), static_cast<uint32_t>(bytes.size()), nullptr, nullptr, 0);
    SFileCloseFile(file);
    return read;
}

/** The names, read from the tables of the open archives when there are none yet. Called with the lock held. */
const Formats::FileNames& Names() {
    if (s_names) {
        return *s_names;
    }

    s_names = std::make_unique<Formats::FileNames>();

    for (const char* table : Formats::FileNames::TABLES) {
        for (const std::string& candidate : Formats::FileNames::Candidates(table)) {
            std::vector<std::byte> bytes;

            if (!ReadWhole(candidate.c_str(), bytes)) {
                continue;
            }

            Formats::ReadReport report;
            report.file = candidate;

            if (!s_names->Add(std::move(bytes), table, report)) {
                ConsoleWriteA("Table of file names refused: %s", ERROR_COLOR, report.Text().c_str());
            }

            break;
        }
    }

    return *s_names;
}

} // namespace

bool WorldFileNames::Find(uint32_t id, const char* extension, char* out, size_t outSize) {
    {
        const std::lock_guard lock(s_lock);
        const std::string_view name = Names().Find(id);

        if (!name.empty() && name.size() < outSize) {
            memcpy(out, name.data(), name.size());
            out[name.size()] = 0;
            return true;
        }
    }

    snprintf(out, outSize, "fdid\\%u.%s", id, extension);
    return false;
}

const Formats::FileNames& WorldFileNames::All() {
    const std::lock_guard lock(s_lock);
    return Names();
}

