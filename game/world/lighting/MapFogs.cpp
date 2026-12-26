#include "game/world/lighting/MapFogs.h"
#include <memory>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"

namespace {

std::vector<ModernPrograms::FogBody> s_bodies;
uint32_t s_generation;

} // namespace

void MapFogs::Load(const char* mapPath, const char* mapName) {
    MapFogs::Unload();
    char fileName[256];
    SFileImpl* file = nullptr;
    SStrPrintf(fileName, sizeof(fileName), "%s\\%s_fogs.wdt", mapPath, mapName);
    SFileOpenFile(fileName, &file);

    if (!file) {
        return;
    }

    const uint32_t size = SFileGetFileSize(file, nullptr);
    const std::unique_ptr<std::byte[]> bytes = std::make_unique_for_overwrite<std::byte[]>(size ? size : 1);
    const bool wasRead = SFileReadFile(file, bytes.get(), size, nullptr, nullptr, 0) != 0;
    SFileCloseFile(file);
    ReadReport report;

    if (wasRead) {
        s_bodies = MapFogs::Read(Bytes(bytes.get(), size), report);
    } else {
        report.reason = "the file could not be read";
    }

    if (report.reason) {
        ConsoleWriteA("Fogs refused: %s: %s", ERROR_COLOR, fileName, report.reason);
    }
}

void MapFogs::Unload() {
    s_bodies.clear();
    s_generation++;
}

const std::vector<ModernPrograms::FogBody>& MapFogs::Bodies() {
    return s_bodies;
}

uint32_t MapFogs::Generation() {
    return s_generation;
}
