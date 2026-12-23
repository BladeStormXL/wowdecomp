#include "Commands.h"
#include "Files.h"

#include "engine/formats/layouts/BuildingChunks.h"
#include "engine/formats/layouts/ModelChunks.h"
#include "engine/formats/layouts/TerrainChunks.h"
#include "engine/formats/names/FileNames.h"
#include "engine/formats/survey/Survey.h"
#include "engine/formats/tables/PackedTable.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <thread>
#include <unordered_set>

#include <windows.h>

#include <psapi.h>

using namespace Formats;

namespace {

struct Found {
    std::filesystem::path path;
    std::string name; // inside its archive folder, as the game names it
    FileKind kind;
    uint64_t size;
};

struct TableSeen {
    std::string name;
    std::string format;
    uint32_t rows = 0;
    uint32_t fields = 0;
    uint32_t layoutHash = 0;
    uint64_t size = 0;
    bool sparse = false;
    uint32_t skippedSections = 0;
};

struct KindCount {
    uint64_t files = 0;
    uint64_t bytes = 0;
    uint64_t refused = 0;
};

/// What one thread found; merged at the end.
struct Result {
    ChunkCensus census;
    Survey survey;
    std::array<KindCount, static_cast<size_t>(FileKind::Count)> kinds{};
    std::vector<ReadReport> refused;
    std::vector<TableSeen> tables;
};

/// Prints to the screen and, when there is one, to the report file.
struct Output {
    std::FILE* file = nullptr;

    void Line(const char* format, ...) const {
        char text[2048];
        va_list arguments;
        va_start(arguments, format);
        std::vsnprintf(text, sizeof(text), format, arguments);
        va_end(arguments);
        std::puts(text);
        if (this->file) {
            std::fprintf(this->file, "%s\n", text);
        }
    }
};

/// The catalogs in the order of the report.
const ChunkCatalog* const CATALOGS[] = {
    &Buildings::ROOT,     &Buildings::GROUP_TOP,     &Buildings::GROUP,       &Terrain::ROOT,          &Terrain::ROOT_CELL, &Terrain::TEXTURES, &Terrain::TEXTURES_CELL, &Terrain::OBJECTS,
    &Terrain::OBJECTS_CELL, &Terrain::FAR_OBJECTS,   &Terrain::LOD,           &Terrain::MAP,           &Terrain::LOW_MAP,   &Terrain::MAP_OCCLUSION, &Terrain::MAP_LIGHTS, &Terrain::MAP_FOGS,
    &Terrain::MAP_PARTICULATES, &Terrain::MAP_PRELOAD, &Terrain::MAP_TEXTURES, &Models::MODEL,          &Models::SKELETON,   &Models::ANIMATION, &Models::BONE_SET,
};

const char* MarkName(ChunkMark mark) {
    switch (mark) {
        case ChunkMark::Held: return "held";
        case ChunkMark::Checked: return "checked";
        case ChunkMark::NotNeeded: return "not needed";
        default: return "not read yet";
    }
}

std::string WithCommas(uint64_t value) {
    std::string digits = std::to_string(value);
    for (ptrdiff_t at = static_cast<ptrdiff_t>(digits.size()) - 3; at > 0; at -= 3) {
        digits.insert(static_cast<size_t>(at), ",");
    }
    return digits;
}

/// The files of the data folder. A folder named like an archive (Patch-X.MPQ) is one: the names start inside it.
std::vector<Found> FindFiles(const std::filesystem::path& root, std::unordered_set<std::string>& present, std::map<std::string, uint64_t>& otherExtensions) {
    std::vector<Found> found;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error)) {
        if (!it->is_regular_file(error)) {
            continue;
        }
        const std::filesystem::path relative = it->path().lexically_relative(root);
        std::string name;
        bool first = true;
        for (const auto& part : relative) {
            const std::string text = part.string();
            const bool archive = first && text.size() > 4 && FileKey(text.substr(text.size() - 4)) == ".mpq";
            first = false;
            if (archive) {
                continue;
            }
            name += name.empty() ? "" : "\\";
            name += text;
        }
        present.insert(FileKey(name));
        const FileKind kind = FileKindOf(name);
        if (kind == FileKind::Unknown) {
            otherExtensions[FileKey(it->path().extension().string())] += 1;
            continue;
        }
        found.push_back({ it->path(), name, kind, it->file_size(error) });
    }
    return found;
}

void PrintCatalog(const Output& out, const ChunkCatalog& catalog, const ChunkCensus& census) {
    const std::map<uint32_t, ChunkCount>* counts = census.Of(catalog);
    if (!counts) {
        return;
    }
    out.Line("");
    out.Line("  %s", catalog.format);
    out.Line("    %-5s %-28s %-13s %10s %12s %16s  %s", "chunk", "name", "mark", "blocks", "chunks", "bytes", "waits for");
    uint64_t byMark[4] = {}, tagsByMark[4] = {}, unknownTags = 0, unknownBytes = 0;
    for (const ChunkRule& rule : catalog.rules) {
        const auto count = counts->find(rule.tag);
        if (count == counts->end()) {
            continue;
        }
        byMark[static_cast<size_t>(rule.mark)] += count->second.bytes;
        tagsByMark[static_cast<size_t>(rule.mark)] += 1;
        out.Line("    %-5s %-28s %-13s %10s %12s %16s  %s", TagText(rule.tag, catalog.order).c_str(), rule.name, MarkName(rule.mark), WithCommas(count->second.files).c_str(),
                 WithCommas(count->second.chunks).c_str(), WithCommas(count->second.bytes).c_str(), rule.note);
    }
    for (const auto& [tag, count] : *counts) {
        if (catalog.Find(tag)) {
            continue;
        }
        unknownTags += 1;
        unknownBytes += count.bytes;
        out.Line("    %-5s %-28s %-13s %10s %12s %16s", TagText(tag, catalog.order).c_str(), "?", "UNKNOWN", WithCommas(count.files).c_str(), WithCommas(count.chunks).c_str(), WithCommas(count.bytes).c_str());
    }
    const auto tags = [&](ChunkMark mark) { return static_cast<unsigned long long>(tagsByMark[static_cast<size_t>(mark)]); };
    const auto bytes = [&](ChunkMark mark) { return WithCommas(byMark[static_cast<size_t>(mark)]); };
    out.Line("    in all: held %llu chunks (%s bytes), checked %llu (%s), not needed %llu (%s), not read yet %llu (%s), unknown %llu (%s)", tags(ChunkMark::Held), bytes(ChunkMark::Held).c_str(),
             tags(ChunkMark::Checked), bytes(ChunkMark::Checked).c_str(), tags(ChunkMark::NotNeeded), bytes(ChunkMark::NotNeeded).c_str(), tags(ChunkMark::NotReadYet),
             bytes(ChunkMark::NotReadYet).c_str(), static_cast<unsigned long long>(unknownTags), WithCommas(unknownBytes).c_str());
}

void PrintHistogram(const Output& out, const char* title, const std::map<uint32_t, uint64_t>& values) {
    if (values.empty()) {
        return;
    }
    std::string line = std::string("  ") + title + ":";
    for (const auto& [key, count] : values) {
        line += " " + std::to_string(key) + ": " + WithCommas(count) + ";";
    }
    out.Line("%s", line.c_str());
}

/// Loads the tables of names: those of the data as a whole, then those of each map's folder.
void LoadNames(const Output& out, const std::vector<Found>& files, FileNames& names) {
    std::map<std::string, const Found*> byName;
    std::set<std::string> maps;
    for (const Found& file : files) {
        if (file.kind != FileKind::Table) {
            continue;
        }
        const std::string key = FileKey(file.name);
        byName[key] = &file;
        if (key.rfind("world\\maps\\", 0) == 0) {
            const size_t end = key.find('\\', 11);
            if (end != std::string::npos) {
                maps.insert(key.substr(11, end - 11));
            }
        }
    }
    const auto load = [&](const std::string& map) {
        for (const char* table : FileNames::TABLES) {
            bool loaded = false;
            for (const std::string& candidate : FileNames::Candidates(table, map)) {
                const auto found = byName.find(FileKey(candidate));
                if (found == byName.end()) {
                    continue;
                }
                std::vector<std::byte> bytes;
                ReadReport fault;
                fault.file = candidate;
                const size_t before = names.Count();
                if (!ReadFile(found->second->path, bytes) || !names.Add(std::move(bytes), table, fault)) {
                    out.Line("  REFUSED: %s", fault.Refused() ? fault.Text().c_str() : (candidate + ": cannot be read").c_str());
                } else {
                    out.Line("  %s: read, %s names in all (%s new)", candidate.c_str(), WithCommas(names.Count()).c_str(), WithCommas(names.Count() - before).c_str());
                }
                loaded = true;
                break;
            }
            if (!loaded && map.empty()) {
                out.Line("  %s: no such table in the data", table);
            }
        }
    };
    load("");
    for (const std::string& map : maps) {
        load(map);
    }
    if (maps.empty()) {
        out.Line("  no folder of a map holds tables of its own");
    }
}

} // namespace

int CommandCheck(const std::vector<std::string>& arguments) {
    std::filesystem::path root;
    std::filesystem::path outFolder;
    unsigned threads = std::max(1u, std::thread::hardware_concurrency());
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (arguments[i] == "--threads" && i + 1 < arguments.size()) {
            const unsigned cap = static_cast<unsigned>(std::strtoul(arguments[++i].c_str(), nullptr, 10));
            threads = std::max(1u, std::min(threads, cap));
        } else if (arguments[i] == "--out" && i + 1 < arguments.size()) {
            outFolder = arguments[++i];
        } else {
            root = arguments[i];
        }
    }
    if (root.empty() || !std::filesystem::is_directory(root)) {
        std::fprintf(stderr, "FormatCheck: %s is no folder\n", root.string().c_str());
        return 2;
    }
    Output out;
    if (!outFolder.empty()) {
        std::filesystem::create_directories(outFolder);
        out.file = std::fopen((outFolder / "report.txt").string().c_str(), "wb");
    }

    const auto started = std::chrono::steady_clock::now();
    std::unordered_set<std::string> present;
    std::map<std::string, uint64_t> otherExtensions;
    std::vector<Found> files = FindFiles(root, present, otherExtensions);
    // The largest first: the threads then end together.
    std::sort(files.begin(), files.end(), [](const Found& a, const Found& b) { return a.size != b.size ? a.size > b.size : a.name < b.name; });
    const auto listed = std::chrono::steady_clock::now();

    out.Line("FormatCheck: %s files of a known kind, %u threads", WithCommas(files.size()).c_str(), threads);
    out.Line("");
    out.Line("== Names by FileDataID");
    FileNames names;
    LoadNames(out, files, names);

    std::vector<Result> results(threads);
    std::atomic<size_t> next{ 0 };
    {
        std::vector<std::thread> workers;
        for (unsigned worker = 0; worker < threads; ++worker) {
            workers.emplace_back([&, worker] {
                Result& result = results[worker];
                std::vector<std::byte> bytes;
                for (size_t index = next.fetch_add(1); index < files.size(); index = next.fetch_add(1)) {
                    const Found& file = files[index];
                    KindCount& count = result.kinds[static_cast<size_t>(file.kind)];
                    count.files += 1;
                    count.bytes += file.size;
                    ReadReport report;
                    report.file = file.name;
                    if (!ReadFile(file.path, bytes)) {
                        report.reason = "the file cannot be read";
                    } else if (file.kind == FileKind::Table) {
                        PackedTable table;
                        const std::string name = std::filesystem::path(file.name).stem().string();
                        if (table.Open(std::move(bytes), { name, {}, {} }, report)) {
                            result.tables.push_back({ file.name, table.Format(), table.Rows(), table.Fields(), table.LayoutHash(), file.size, table.Sparse(), static_cast<uint32_t>(table.Skipped().size()) });
                        }
                        bytes.clear();
                    } else {
                        SurveyFile(file.kind, bytes, result.census, result.survey, report);
                    }
                    if (report.Refused()) {
                        count.refused += 1;
                        result.refused.push_back(std::move(report));
                    }
                }
            });
        }
        for (std::thread& worker : workers) {
            worker.join();
        }
    }
    Result all;
    for (const Result& result : results) {
        all.census.Merge(result.census);
        all.survey.Merge(result.survey);
        for (size_t kind = 0; kind < all.kinds.size(); ++kind) {
            all.kinds[kind].files += result.kinds[kind].files;
            all.kinds[kind].bytes += result.kinds[kind].bytes;
            all.kinds[kind].refused += result.kinds[kind].refused;
        }
        all.refused.insert(all.refused.end(), result.refused.begin(), result.refused.end());
        all.tables.insert(all.tables.end(), result.tables.begin(), result.tables.end());
    }
    const auto read = std::chrono::steady_clock::now();

    out.Line("");
    out.Line("== Files");
    out.Line("  %-40s %10s %18s %10s", "kind", "files", "bytes", "refused");
    uint64_t allFiles = 0, allBytes = 0, allRefused = 0;
    for (size_t kind = 0; kind < all.kinds.size(); ++kind) {
        if (all.kinds[kind].files == 0) {
            continue;
        }
        allFiles += all.kinds[kind].files;
        allBytes += all.kinds[kind].bytes;
        allRefused += all.kinds[kind].refused;
        out.Line("  %-40s %10s %18s %10s", FileKindName(static_cast<FileKind>(kind)), WithCommas(all.kinds[kind].files).c_str(), WithCommas(all.kinds[kind].bytes).c_str(),
                 WithCommas(all.kinds[kind].refused).c_str());
    }
    out.Line("  %-40s %10s %18s %10s", "in all", WithCommas(allFiles).c_str(), WithCommas(allBytes).c_str(), WithCommas(allRefused).c_str());
    std::string others = "  other files, not read:";
    for (const auto& [extension, count] : otherExtensions) {
        others += " " + extension + " " + WithCommas(count) + ";";
    }
    out.Line("%s", others.c_str());

    out.Line("");
    out.Line("== Tables");
    std::sort(all.tables.begin(), all.tables.end(), [](const TableSeen& a, const TableSeen& b) { return FileKey(a.name) < FileKey(b.name); });
    std::map<std::string, std::array<uint64_t, 4>> byFormat; // files, rows, bytes, with texts in the rows
    for (const TableSeen& table : all.tables) {
        auto& sum = byFormat[table.format];
        sum[0] += 1;
        sum[1] += table.rows;
        sum[2] += table.size;
        sum[3] += table.sparse ? 1 : 0;
    }
    for (const auto& [format, sum] : byFormat) {
        out.Line("  %s: %s files, %s rows, %s bytes, %s with their texts inside the rows", format.c_str(), WithCommas(sum[0]).c_str(), WithCommas(sum[1]).c_str(), WithCommas(sum[2]).c_str(),
                 WithCommas(sum[3]).c_str());
    }
    if (out.file) {
        std::ofstream list(outFolder / "tables.tsv", std::ios::binary);
        list << "table\tformat\trows\tfields\tlayout\tbytes\ttexts in rows\tsections skipped\n";
        for (const TableSeen& table : all.tables) {
            char hash[16];
            std::snprintf(hash, sizeof(hash), "0x%08X", table.layoutHash);
            list << table.name << '\t' << table.format << '\t' << table.rows << '\t' << table.fields << '\t' << hash << '\t' << table.size << '\t' << (table.sparse ? "yes" : "no") << '\t'
                 << table.skippedSections << '\n';
        }
    }

    out.Line("");
    out.Line("== Chunks, format by format (blocks: files, or cells for the inside of a cell)");
    for (const ChunkCatalog* catalog : CATALOGS) {
        PrintCatalog(out, *catalog, all.census);
    }

    out.Line("");
    out.Line("== Files named by FileDataID in tiles, buildings and models");
    std::sort(all.survey.uses.begin(), all.survey.uses.end(), [](const FileUse& a, const FileUse& b) { return a.kind != b.kind ? a.kind < b.kind : a.id < b.id; });
    all.survey.uses.erase(std::unique(all.survey.uses.begin(), all.survey.uses.end(), [](const FileUse& a, const FileUse& b) { return a.kind == b.kind && a.id == b.id; }), all.survey.uses.end());
    struct UseCount {
        uint64_t ids = 0, named = 0, namedPresent = 0, unnamed = 0, unnamedPresent = 0;
    };
    std::array<UseCount, static_cast<size_t>(UseKind::Count)> useCounts{};
    std::ofstream useList;
    if (out.file) {
        useList.open(outFolder / "files-by-id.tsv", std::ios::binary);
        useList << "kind\tid\tname\tnamed by a table\tfile\n";
    }
    for (const FileUse& use : all.survey.uses) {
        UseCount& count = useCounts[static_cast<size_t>(use.kind)];
        const std::string_view found = names.Find(use.id);
        const std::string name = names.Name(use.id, UseKindExtension(use.kind));
        const bool exists = present.count(FileKey(name)) != 0;
        count.ids += 1;
        (found.empty() ? count.unnamed : count.named) += 1;
        (found.empty() ? count.unnamedPresent : count.namedPresent) += exists ? 1 : 0;
        if (useList.is_open()) {
            useList << UseKindName(use.kind) << '\t' << use.id << '\t' << name << '\t' << (found.empty() ? "no" : "yes") << '\t' << (exists ? "there" : "MISSING") << '\n';
        }
    }
    out.Line("  %-16s %10s %10s %12s %12s %12s %14s", "kind", "ids", "named", "file there", "missing", "no name", "there as fdid");
    for (size_t kind = 0; kind < useCounts.size(); ++kind) {
        const UseCount& count = useCounts[kind];
        if (count.ids == 0) {
            continue;
        }
        out.Line("  %-16s %10s %10s %12s %12s %12s %14s", UseKindName(static_cast<UseKind>(kind)), WithCommas(count.ids).c_str(), WithCommas(count.named).c_str(), WithCommas(count.namedPresent).c_str(),
                 WithCommas(count.named - count.namedPresent).c_str(), WithCommas(count.unnamed).c_str(), WithCommas(count.unnamedPresent).c_str());
    }
    out.Line("  a file is looked for among the loose files of the data folder only: one that exists inside a packed archive counts as missing");

    out.Line("");
    out.Line("== What the files use");
    for (size_t fact = 0; fact < all.survey.facts.size(); ++fact) {
        out.Line("  %-64s %14s", FactName(static_cast<Fact>(fact)), WithCommas(all.survey.facts[fact]).c_str());
    }
    for (size_t peak = 0; peak < all.survey.peaks.size(); ++peak) {
        out.Line("  %-64s %14s", PeakName(static_cast<Peak>(peak)), WithCommas(all.survey.peaks[peak]).c_str());
    }
    PrintHistogram(out, "building materials by shader", all.survey.buildingShaders);
    PrintHistogram(out, "groups by bit of their second flags", all.survey.groupFlags2);
    PrintHistogram(out, "water instances by type", all.survey.liquidTypes);
    PrintHistogram(out, "water instances by object (under 42: a vertex format)", all.survey.liquidObjects);
    PrintHistogram(out, "models by version", all.survey.modelVersions);

    out.Line("");
    out.Line("== Refused files: %s", WithCommas(all.refused.size()).c_str());
    std::sort(all.refused.begin(), all.refused.end(), [](const ReadReport& a, const ReadReport& b) { return a.file < b.file; });
    for (size_t i = 0; i < all.refused.size(); ++i) {
        if (i < 40) {
            out.Line("  %s", all.refused[i].Text().c_str());
        }
    }
    if (out.file) {
        std::ofstream list(outFolder / "refused.tsv", std::ios::binary);
        for (const ReadReport& report : all.refused) {
            list << report.file << '\t' << report.reason << '\t' << (report.place == ReadReport::NOWHERE ? std::string() : std::to_string(report.place)) << '\n';
        }
    }

    const auto ended = std::chrono::steady_clock::now();
    const auto seconds = [](auto from, auto to) { return std::chrono::duration<double>(to - from).count(); };
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
    out.Line("");
    out.Line("== Time and memory");
    out.Line("  listing the folder %.2f s, reading %.2f s (%.0f MB a second), report %.2f s; most memory in use %.0f MB", seconds(started, listed), seconds(listed, read),
             static_cast<double>(allBytes) / 1048576.0 / std::max(0.001, seconds(listed, read)), seconds(read, ended), static_cast<double>(memory.PeakWorkingSetSize) / 1048576.0);
    if (out.file) {
        std::fclose(out.file);
    }
    return all.refused.empty() ? 0 : 1;
}
