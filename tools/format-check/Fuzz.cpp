#include "Commands.h"
#include "Files.h"

#include "tools/formats-test/Built.h"

#include "engine/formats/names/FileNames.h"
#include "engine/formats/survey/Survey.h"
#include "engine/formats/tables/PackedTable.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <thread>

#include <windows.h>

#include <psapi.h>

using namespace Formats;

namespace {

/// A sample is small: a run has to take a moment, so that a minute holds many of them.
constexpr uint64_t LARGEST_SAMPLE = 3 * 1024 * 1024;
constexpr size_t SAMPLES_OF_A_KIND = 8;
constexpr size_t SAMPLES_OF_TABLES = 24;
/// The rows of an accepted table that are read back, field by field.
constexpr uint32_t ROWS_READ_BACK = 400;

struct Sample {
    std::string name;
    FileKind kind;
    std::vector<std::byte> bytes;
    std::vector<TableColumn> columns; ///< of a table: every field of the whole file, as a list given at run time
};

struct Tally {
    uint64_t runs = 0, accepted = 0, refused = 0;
};

using Tallies = std::array<Tally, static_cast<size_t>(FileKind::Count)>;

std::vector<Sample> FindSamples(const std::filesystem::path& root) {
    struct Candidate {
        std::filesystem::path path;
        std::string name;
        uint64_t size;
    };
    std::array<std::vector<Candidate>, static_cast<size_t>(FileKind::Count)> byKind;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error)) {
        if (!it->is_regular_file(error)) {
            continue;
        }
        const std::string name = it->path().filename().string();
        const FileKind kind = FileKindOf(name);
        const uint64_t size = it->file_size(error);
        if (kind != FileKind::Unknown && size != 0 && size <= LARGEST_SAMPLE) {
            byKind[static_cast<size_t>(kind)].push_back({ it->path(), name, size });
        }
    }
    std::vector<Sample> samples;
    for (size_t kind = 0; kind < byKind.size(); ++kind) {
        std::vector<Candidate>& candidates = byKind[kind];
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.size != b.size ? a.size < b.size : a.name < b.name; });
        // Spread over the sizes, the smallest and the largest included.
        const size_t wanted = std::min(candidates.size(), static_cast<FileKind>(kind) == FileKind::Table ? SAMPLES_OF_TABLES : SAMPLES_OF_A_KIND);
        for (size_t i = 0; i < wanted; ++i) {
            const Candidate& candidate = candidates[wanted == 1 ? 0 : i * (candidates.size() - 1) / (wanted - 1)];
            Sample sample{ candidate.name, static_cast<FileKind>(kind), {}, {} };
            if (ReadFile(candidate.path, sample.bytes)) {
                samples.push_back(std::move(sample));
            }
        }
    }
    // Tables made in code as well: small, so that a change falls on a count or an offset far more often, and of every
    // shape, which the tables of one set of data are not: several sections, a skipped one, many fields, copies,
    // parents, offset maps in both formats.
    for (auto& [name, bytes] : Built::Samples()) {
        samples.push_back({ name, FileKind::Table, std::move(bytes), {} });
    }
    return samples;
}

/// A cut or altered copy of a file.
std::vector<std::byte> Alter(const std::vector<std::byte>& whole, std::mt19937_64& random) {
    static constexpr uint32_t EXTREMES[] = { 0, 1, 0x7F, 0xFF, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF, 0x00FFFFFF, 0x01000000 };
    std::vector<std::byte> bytes = whole;
    const auto below = [&](size_t limit) { return limit == 0 ? 0 : static_cast<size_t>(random() % limit); };
    // Headers are at the start: half of the changes fall there.
    const auto place = [&](size_t room) {
        const size_t limit = bytes.size() > room ? bytes.size() - room + 1 : 1;
        return random() % 2 == 0 ? below(std::min<size_t>(limit, 768)) : below(limit);
    };
    const unsigned changes = 1 + static_cast<unsigned>(random() % 3);
    for (unsigned change = 0; change < changes && !bytes.empty(); ++change) {
        switch (random() % 6) {
            case 0: // cut
                bytes.resize(random() % 4 == 0 ? below(std::min<size_t>(bytes.size(), 256)) : below(bytes.size()));
                break;
            case 1: // some bytes changed
                for (unsigned i = 0, count = 1 + static_cast<unsigned>(random() % 8); i < count; ++i) {
                    bytes[place(1)] = static_cast<std::byte>(random() & 0xFF);
                }
                break;
            case 2:   // a number at a place of four bytes
            case 3: { // (twice as often: counts, sizes and offsets are what a reader follows)
                if (bytes.size() >= 8) {
                    const size_t at = place(8) & ~static_cast<size_t>(3);
                    const uint32_t value = random() % 4 == 0 ? static_cast<uint32_t>(random()) : EXTREMES[random() % std::size(EXTREMES)];
                    std::memcpy(bytes.data() + at, &value, sizeof(value));
                }
                break;
            }
            case 4: { // a part taken out
                const size_t at = place(1);
                const size_t size = std::min(bytes.size() - at, 1 + below(64));
                bytes.erase(bytes.begin() + static_cast<ptrdiff_t>(at), bytes.begin() + static_cast<ptrdiff_t>(at + size));
                break;
            }
            default: { // a part written twice
                const size_t at = place(1);
                const size_t size = std::min(bytes.size() - at, 1 + below(64));
                const std::vector<std::byte> part(bytes.begin() + static_cast<ptrdiff_t>(at), bytes.begin() + static_cast<ptrdiff_t>(at + size));
                bytes.insert(bytes.begin() + static_cast<ptrdiff_t>(at), part.begin(), part.end());
                break;
            }
        }
    }
    return bytes;
}

/// Reads back what an accepted table gives, so that a wrong place inside it is met.
uint64_t ReadBack(const PackedTable& table) {
    uint64_t sum = 0;
    const uint32_t rows = std::min(table.Rows(), ROWS_READ_BACK);
    for (uint32_t i = 0; i < rows; ++i) {
        // The first rows, and rows spread over the table.
        const uint32_t row = i % 2 == 0 ? i / 2 : static_cast<uint32_t>(static_cast<uint64_t>(i) * table.Rows() / rows);
        sum += table.Id(row) + table.Parent(row) + table.Find(table.Id(row));
        if (table.FieldsReadable()) {
            for (uint32_t field = 0; field < table.Fields(); ++field) {
                for (uint32_t element = 0; element < table.Elements(field); ++element) {
                    sum += table.Raw(row, field, element);
                    std::string_view text;
                    if (table.TextAt(row, field, element, text)) {
                        sum += text.size() + (text.empty() ? 0 : static_cast<unsigned char>(text.back()));
                    }
                }
            }
        }
        for (uint32_t column = 0; column < table.Columns(); ++column) {
            const TableColumn how = table.ColumnAt(static_cast<int32_t>(column));
            for (uint32_t element = 0; element < how.elements; ++element) {
                sum += table.Read(row, static_cast<int32_t>(column), element);
            }
        }
    }
    return sum;
}

bool RunTable(const Sample& sample, std::vector<std::byte> bytes, uint64_t& sink) {
    bool accepted = false;
    {
        PackedTable table;
        ReadReport fault;
        std::vector<std::byte> copy = bytes;
        if (table.Open(std::move(copy), { sample.name, {}, {} }, fault)) {
            accepted = true;
            sink += ReadBack(table);
        }
    }
    if (!sample.columns.empty()) {
        // With the columns of the whole file: an altered file may no longer have them.
        PackedTable table;
        ReadReport fault;
        std::vector<std::byte> copy = bytes;
        if (table.Open(std::move(copy), { sample.name, {}, sample.columns }, fault)) {
            sink += ReadBack(table);
        }
    }
    {
        // As rows of a type, from two sources of which the second is the file once more.
        Table<FilePathRow> rows;
        std::vector<ReadReport> refused;
        if (rows.Load({ bytes, bytes }, refused)) {
            for (const FilePathRow& row : rows.Rows()) {
                sink += row.id + std::string_view(row.path).size();
            }
        }
    }
    {
        FileNames names;
        ReadReport fault;
        if (names.Add(std::move(bytes), sample.name, fault)) {
            sink += names.Count() + names.Find(static_cast<uint32_t>(sink)).size();
        }
    }
    return accepted;
}

/// One altered copy through the readers of its kind.
bool Run(const Sample& sample, std::vector<std::byte> bytes, uint64_t& sink) {
    if (sample.kind == FileKind::Table) {
        return RunTable(sample, std::move(bytes), sink);
    }
    ChunkCensus census;
    Survey survey;
    ReadReport report;
    const bool accepted = SurveyFile(sample.kind, bytes, census, survey, report);
    sink += survey.uses.size();
    return accepted;
}

/**
 * The counts and sizes at the start of a file, set two at a time to values no file can hold: a count of four thousand
 * million beside a size of nothing, or both at their highest. A reader that sizes a list from a number before it has
 * compared it with the bytes of the file shows here as memory, which the caller of this program limits.
 */
Tally RunHugeCounts(const std::vector<Sample>& samples, uint64_t& sink) {
    static constexpr uint32_t PAIRS[][2] = { { 0xFFFFFFFF, 0 }, { 0, 0xFFFFFFFF }, { 0xFFFFFFFF, 0xFFFFFFFF }, { 0x7FFFFFFF, 1 }, { 0x40000000, 4 } };
    Tally tally;
    for (const Sample& sample : samples) {
        // A table has its numbers after its magic, and a WDC5 one after its version and its schema text as well. Other
        // files: the header of the first chunks, or of the file.
        size_t first = 0;
        if (sample.kind == FileKind::Table) {
            first = sample.bytes.size() > 4 && sample.bytes[3] == std::byte{ '5' } ? 136 : 4;
        }
        // A small file is tried further in: the headers of its sections and of its fields are there.
        const size_t places = sample.bytes.size() < 64 * 1024 ? 48 : 24;
        for (size_t a = 0; a < places; ++a) {
            for (size_t b = 0; b < places; ++b) {
                const size_t atA = first + a * 4, atB = first + b * 4;
                if (a == b || atA + 4 > sample.bytes.size() || atB + 4 > sample.bytes.size()) {
                    continue;
                }
                for (const auto& pair : PAIRS) {
                    std::vector<std::byte> bytes = sample.bytes;
                    std::memcpy(bytes.data() + atA, &pair[0], 4);
                    std::memcpy(bytes.data() + atB, &pair[1], 4);
                    tally.runs += 1;
                    (Run(sample, std::move(bytes), sink) ? tally.accepted : tally.refused) += 1;
                }
            }
        }
    }
    return tally;
}

double PeakMemoryMb() {
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
    return static_cast<double>(memory.PeakWorkingSetSize) / 1048576.0;
}

} // namespace

int CommandFuzz(const std::vector<std::string>& arguments) {
    std::filesystem::path root;
    unsigned seconds = 60, threads = std::max(1u, std::thread::hardware_concurrency());
    uint64_t seed = std::random_device{}();
    for (size_t i = 0; i < arguments.size(); ++i) {
        const bool more = i + 1 < arguments.size();
        if (arguments[i] == "--seconds" && more) {
            seconds = static_cast<unsigned>(std::strtoul(arguments[++i].c_str(), nullptr, 10));
        } else if (arguments[i] == "--seed" && more) {
            seed = std::strtoull(arguments[++i].c_str(), nullptr, 10);
        } else if (arguments[i] == "--threads" && more) {
            threads = std::max(1u, std::min(threads, static_cast<unsigned>(std::strtoul(arguments[++i].c_str(), nullptr, 10))));
        } else {
            root = arguments[i];
        }
    }
    if (root.empty()) {
        std::fputs("fuzz: no data folder\n", stderr);
        return 2;
    }

    std::vector<Sample> samples = FindSamples(root);
    if (samples.empty()) {
        std::fputs("fuzz: no file of a known kind in the folder\n", stderr);
        return 2;
    }
    // A whole sample has to be accepted, or the altered copies prove nothing.
    Tallies whole{};
    int faults = 0;
    for (Sample& sample : samples) {
        Tally& tally = whole[static_cast<size_t>(sample.kind)];
        tally.runs += 1;
        bool accepted = false;
        std::string reason;
        if (sample.kind == FileKind::Table) {
            PackedTable table;
            ReadReport report;
            accepted = table.Open(sample.bytes, { sample.name, {}, {} }, report);
            reason = report.Text();
            for (uint32_t field = 0; accepted && table.FieldsReadable() && field < table.Fields(); ++field) {
                sample.columns.push_back({ {}, static_cast<int32_t>(field), static_cast<uint16_t>(table.Elements(field)), ColumnKind::U32 });
            }
        } else {
            ChunkCensus census;
            Survey survey;
            ReadReport report;
            accepted = SurveyFile(sample.kind, sample.bytes, census, survey, report);
            reason = report.Text();
        }
        if (accepted) {
            tally.accepted += 1;
        } else {
            tally.refused += 1;
            faults += 1;
            std::printf("the whole file %s is refused: %s\n", sample.name.c_str(), reason.c_str());
        }
    }
    std::printf("fuzz: %zu samples, %u threads, %u seconds, seed %llu\n", samples.size(), threads, seconds, static_cast<unsigned long long>(seed));
    std::fflush(stdout);

    uint64_t countsSink = 0;
    const Tally counts = RunHugeCounts(samples, countsSink);
    std::printf("  counts and sizes no file can hold, two at a time: %llu runs, %llu accepted, %llu refused; most memory in use %.0f MB\n", static_cast<unsigned long long>(counts.runs),
                static_cast<unsigned long long>(counts.accepted), static_cast<unsigned long long>(counts.refused), PeakMemoryMb());
    std::fflush(stdout);

    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    std::vector<Tallies> tallies(threads);
    std::atomic<uint64_t> sinks{ 0 };
    {
        std::vector<std::thread> workers;
        for (unsigned worker = 0; worker < threads; ++worker) {
            workers.emplace_back([&, worker] {
                std::mt19937_64 random(seed + worker * 0x9E3779B97F4A7C15ull);
                uint64_t sink = 0;
                while (std::chrono::steady_clock::now() < until) {
                    const Sample& sample = samples[random() % samples.size()];
                    std::vector<std::byte> bytes = Alter(sample.bytes, random);
                    Tally& tally = tallies[worker][static_cast<size_t>(sample.kind)];
                    tally.runs += 1;
                    (Run(sample, std::move(bytes), sink) ? tally.accepted : tally.refused) += 1;
                }
                sinks += sink;
            });
        }
        for (std::thread& worker : workers) {
            worker.join();
        }
    }

    std::printf("  %-40s %8s %12s %12s %12s\n", "kind", "samples", "runs", "accepted", "refused");
    uint64_t allRuns = 0;
    for (size_t kind = 0; kind < whole.size(); ++kind) {
        Tally sum;
        for (const Tallies& of : tallies) {
            sum.runs += of[kind].runs;
            sum.accepted += of[kind].accepted;
            sum.refused += of[kind].refused;
        }
        if (whole[kind].runs == 0) {
            continue;
        }
        allRuns += sum.runs;
        std::printf("  %-40s %8llu %12llu %12llu %12llu\n", FileKindName(static_cast<FileKind>(kind)), static_cast<unsigned long long>(whole[kind].runs), static_cast<unsigned long long>(sum.runs),
                    static_cast<unsigned long long>(sum.accepted), static_cast<unsigned long long>(sum.refused));
    }
    std::printf("  %llu runs without a fault; most memory in use %.0f MB (check %llu)\n", static_cast<unsigned long long>(allRuns), PeakMemoryMb(), static_cast<unsigned long long>(sinks.load() & 0xFFFF));
    return faults == 0 ? 0 : 1;
}
