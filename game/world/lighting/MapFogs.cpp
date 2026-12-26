#include "game/world/lighting/MapFogs.h"
#include <cstring>
#include <memory>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"
#include "game/world/buildings/BuildingChunks.h"

namespace {

constexpr uint32_t MVER = ChunkTag("MVER");
/// The records of the bodies, one after the other.
constexpr uint32_t VFOG = ChunkTag("VFOG");
/// More of one body, and the second part of that.
constexpr uint32_t VFEX = ChunkTag("VFEX");
constexpr uint32_t VFE2 = ChunkTag("VFE2");

std::vector<ModernPrograms::FogBody> s_bodies;
uint32_t s_generation;

/// The part of a body with this number.
Bytes PartOf(uint32_t number, const std::vector<Bytes>& parts, bool (*numberOf)(Bytes, uint32_t&)) {
    for (const Bytes& part : parts) {
        uint32_t of = 0;

        if (numberOf(part, of) && of == number) {
            return part;
        }
    }

    return {};
}

} // namespace

std::vector<ModernPrograms::FogBody> MapFogs::Read(Bytes file, ReadReport& report) {
    report = {};
    Bytes records;
    std::vector<Bytes> more;
    std::vector<Bytes> second;
    bool hasVersion = false;

    const bool whole = WalkChunks(file, [&](uint32_t tag, Bytes bytes) {
        switch (tag) {
            case MVER: hasVersion = true; break;
            case VFOG: records = bytes; break;
            case VFEX: more.push_back(bytes); break;
            case VFE2: second.push_back(bytes); break;

            default:
                if (!report.unknownChunk) {
                    report.unknownChunk = tag;
                }

                break;
        }
    });

    if (!whole) {
        report.reason = "a chunk that goes on past the end of the file";
        return {};
    }

    if (!hasVersion) {
        report.chunk = MVER;
        report.reason = "not a file of fogs";
        return {};
    }

    if (records.size() % ModernPrograms::FOG_FILE_BODY_BYTES) {
        report.chunk = VFOG;
        report.reason = "bodies of another size";
        return {};
    }

    std::vector<ModernPrograms::FogBody> bodies;

    for (size_t at = 0; at < records.size(); at += ModernPrograms::FOG_FILE_BODY_BYTES) {
        const Bytes first = records.subspan(at, ModernPrograms::FOG_FILE_BODY_BYTES);
        uint32_t number = 0;
        ModernPrograms::FogBody body;

        if (!ModernPrograms::FogBodyNumber(first, number)
            || !ModernPrograms::ReadFogBody(first, PartOf(number, more, ModernPrograms::FogMoreNumber), PartOf(number, second, ModernPrograms::FogSecondNumber), {}, body)) {
            report.chunk = VFOG;
            report.reason = "a body that is not whole";
            return {};
        }

        bodies.push_back(body);
    }

    return bodies;
}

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
