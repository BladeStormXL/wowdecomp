// FormatsTest: the readers of the modern formats against files made in code. Every value a check expects was written
// by the test itself, so a reader that decodes wrongly fails here without any file of the game.
#include "Built.h"

#include "engine/formats/layouts/TerrainChunks.h"
#include "engine/formats/names/FileNames.h"
#include "engine/formats/survey/Survey.h"
#include "engine/formats/tables/StockRows.h"
#include "engine/formats/tables/Table.h"

#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <string>

#include <windows.h>

#include <psapi.h>

using namespace Formats;

namespace {

int s_checks = 0;
int s_failures = 0;

#define CHECK(condition)                                                                  \
    do {                                                                                  \
        ++s_checks;                                                                       \
        if (!(condition)) {                                                               \
            ++s_failures;                                                                 \
            std::printf("FAILED line %d: %s\n", __LINE__, #condition);                    \
        }                                                                                 \
    } while (0)

#if defined(__SANITIZE_ADDRESS__)
#define FORMATS_TEST_ADDRESS_CHECKER 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define FORMATS_TEST_ADDRESS_CHECKER 1
#endif
#endif

double CommittedMb();

/// Whether the memory of the program grew by less than `megabytes` since `before`. The address checker keeps freed
/// memory aside and adds its own to each block, so under it the question has no answer, and the check is left out.
bool GrewLessThan(double before, double megabytes) {
#ifdef FORMATS_TEST_ADDRESS_CHECKER
    (void)before;
    (void)megabytes;
    return true;
#else
    return CommittedMb() - before < megabytes;
#endif
}

/// How long a step that must be quick may take. The address checker makes every read of a byte several times slower.
constexpr std::chrono::seconds QUICK =
#ifdef FORMATS_TEST_ADDRESS_CHECKER
    std::chrono::seconds(20);
#else
    std::chrono::seconds(2);
#endif

double CommittedMb() {
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
    return static_cast<double>(memory.PagefileUsage) / 1048576.0;
}

/// The columns that read every field of a built table, a number of 64 bits as two words.
struct Columns {
    std::vector<std::string> names;
    std::vector<TableColumn> list;

    explicit Columns(const Built::Table& spec) {
        this->names.reserve(spec.fields.size());
        for (size_t f = 0; f < spec.fields.size(); ++f) {
            const Built::Field& field = spec.fields[f];
            this->names.push_back("field" + std::to_string(f));
            const uint32_t words = field.store == Built::Store::Plain && field.bits == 64 ? field.elements * 2 : field.elements;
            this->list.push_back({ this->names.back(), static_cast<int32_t>(f), static_cast<uint16_t>(field.text ? 1 : words), field.text ? ColumnKind::Text : ColumnKind::U32 });
        }
    }
};

bool Opens(PackedTable& table, std::vector<std::byte> bytes, std::span<const TableColumn> columns = {}, ReadReport* why = nullptr) {
    ReadReport report;
    const bool opened = table.Open(std::move(bytes), { "Built", {}, columns }, report);
    if (!opened && !why) {
        std::printf("  refused: %s\n", report.Text().c_str());
    }
    if (why) {
        *why = report;
    }
    return opened;
}

/// Whether the file is refused, for a reason that holds the given words.
bool Refuses(std::vector<std::byte> bytes, const char* words, std::span<const TableColumn> columns = {}) {
    PackedTable table;
    ReadReport report;
    if (Opens(table, std::move(bytes), columns, &report)) {
        std::printf("  accepted, with %u rows\n", table.Rows());
        return false;
    }
    if (report.reason.find(words) == std::string::npos) {
        std::printf("  refused for another reason: %s\n", report.Text().c_str());
        return false;
    }
    return true;
}

/// What the file stores for a value of a built field, as Raw gives it: bits with a sign are extended to 32 bits.
uint64_t AsStored(const Built::Field& field, uint64_t value) {
    const bool hasSign = field.store == Built::Store::SignedBits || (field.store == Built::Store::Bits && field.isSigned);
    if (hasSign && field.bits < 32 && (value >> (field.bits - 1) & 1) != 0) {
        value |= 0xFFFFFFFFull << field.bits & 0xFFFFFFFFull;
    }
    if (field.store == Built::Store::Pallet || field.store == Built::Store::PalletArray || field.store == Built::Store::Common) {
        value |= field.junk;
    }
    return value;
}

/// Every row, field and element of an open table against the description it was built from.
void Verify(const Built::Table& spec, const PackedTable& table, bool byColumn) {
    struct Expected {
        uint32_t id;
        const Built::Row* row;
    };
    std::vector<Expected> expected;
    size_t skipped = 0;
    for (const Built::Section& section : spec.sections) {
        skipped += section.key != 0 ? 1 : 0;
        for (const Built::Row& row : section.rows) {
            if (section.key == 0) {
                expected.push_back({ row.id, &row });
            }
        }
    }
    for (const Built::Section& section : spec.sections) {
        for (const auto& [id, source] : section.copies) {
            for (size_t i = 0; section.key == 0 && i < expected.size(); ++i) {
                if (expected[i].id == source) {
                    expected.push_back({ id, expected[i].row });
                    break;
                }
            }
        }
    }
    CHECK(table.Rows() == expected.size());
    CHECK(table.Skipped().size() == skipped);
    CHECK(table.Fields() == spec.fields.size());
    for (const Expected& want : expected) {
        const uint32_t row = table.Find(want.id);
        CHECK(row != IdIndex::NONE);
        if (row == IdIndex::NONE) {
            continue;
        }
        CHECK(table.Id(row) == want.id);
        CHECK(table.Parent(row) == (want.row->hasParent ? want.row->parent : 0));
        for (uint32_t f = 0; f < spec.fields.size(); ++f) {
            const Built::Field& field = spec.fields[f];
            if (field.text) {
                std::string_view text = "unread";
                if (byColumn) {
                    text = table.ReadText(row, static_cast<int32_t>(f));
                } else {
                    CHECK(table.TextAt(row, f, 0, text));
                }
                CHECK(text == want.row->texts[f]);
                continue;
            }
            const bool wide = field.store == Built::Store::Plain && field.bits == 64;
            CHECK(table.Elements(f) == field.elements);
            for (uint32_t e = 0; e < field.elements; ++e) {
                const uint64_t value = wide ? static_cast<uint64_t>(want.row->values[f][e * 2]) | static_cast<uint64_t>(want.row->values[f][e * 2 + 1]) << 32 : want.row->values[f][e];
                if (byColumn) {
                    if (wide) {
                        CHECK(table.Read(row, static_cast<int32_t>(f), e * 2) == static_cast<uint32_t>(value));
                        CHECK(table.Read(row, static_cast<int32_t>(f), e * 2 + 1) == static_cast<uint32_t>(value >> 32));
                    } else {
                        CHECK(table.Read(row, static_cast<int32_t>(f), e) == static_cast<uint32_t>(AsStored(field, value)));
                    }
                } else {
                    CHECK(table.Raw(row, f, e) == AsStored(field, value));
                }
            }
        }
    }
}

void VerifyBothWays(const Built::Table& spec) {
    const std::vector<std::byte> file = Built::Make(spec);
    if (!spec.offsetMap) {
        PackedTable table;
        CHECK(Opens(table, file));
        Verify(spec, table, false);
    }
    const Columns columns(spec);
    PackedTable table;
    CHECK(Opens(table, file, columns.list));
    Verify(spec, table, true);
    // A table that changed hands still answers: nothing in it points at where it was.
    const auto moved = std::make_unique<PackedTable>(std::move(table));
    Verify(spec, *moved, true);
    CHECK(moved->Column("field0") == 0);
    CHECK(moved->Columns() != 0 && moved->ColumnAt(0).name == "field0");
}

void TestDecoding() {
    VerifyBothWays(Built::EveryKind(true, 3, true));   // WDC5: every storage, three sections, one skipped, an id list
    VerifyBothWays(Built::EveryKind(true, 1, false));  // the id in a field of the row
    VerifyBothWays(Built::EveryKind(true, 2, false));  // (with a skipped section, a copy of one of its rows is left out)
    VerifyBothWays(Built::EveryKind(false, 1, true));  // WDC1
    VerifyBothWays(Built::EveryKind(false, 1, false));
    VerifyBothWays(Built::TextsInside(true));          // an offset map, two sections
    VerifyBothWays(Built::TextsInside(false));         // WDC1: one entry of the map for each id of the range
    VerifyBothWays(Built::ManyFields());
    Built::Table byId = Built::EveryKind(true, 3, true);
    byId.secondaryKeys = true;                         // the relationship block names rows by id
    VerifyBothWays(byId);
    Built::Table insideById = Built::TextsInside(true);
    insideById.secondaryKeys = true;
    VerifyBothWays(insideById);

    // The deliberate error: a value changed in the file is a value changed in the table.
    Built::Places places;
    const Built::Table spec = Built::EveryKind(true, 1, true);
    std::vector<std::byte> file = Built::Make(spec, &places);
    Built::Set32(file, places.records[0], 0xDEADBEEF);
    PackedTable table;
    CHECK(Opens(table, file));
    CHECK(table.Rows() > 1 && table.Raw(0, 0, 0) == 0xDEADBEEF);
    CHECK(table.Rows() > 1 && table.Raw(1, 0, 0) == spec.sections[0].rows[1].values[0][0]);
}

Built::Table OneCommonField(std::vector<uint32_t> ids) {
    Built::Table spec;
    spec.fields = { Built::Field{}, Built::Field{ Built::Store::Common, 32, 1, false, false, 1 } };
    spec.sections.resize(1);
    for (const uint32_t id : ids) {
        Built::Row row;
        row.id = id;
        row.values = { { id * 100 }, { id * 7 } };
        spec.sections[0].rows.push_back(row);
    }
    return spec;
}

void TestCopies() {
    // An id names one row. A copy whose id is a row already, and the second of two copies with the same id, are left
    // out; a copy reads the common data of its source.
    Built::Table spec = OneCommonField({ 5, 6 });
    spec.sections[0].copies = { { 10, 5 }, { 10, 6 }, { 5, 6 }, { 11, 5 }, { 10, 5 } };
    PackedTable table;
    CHECK(Opens(table, Built::Make(spec)));
    CHECK(table.Rows() == 4);
    CHECK(table.CopiesLeftOut() == 3);
    for (const uint32_t id : { 10u, 11u }) {
        const uint32_t row = table.Find(id);
        CHECK(row != IdIndex::NONE && table.Raw(row, 0, 0) == 500 && table.Raw(row, 1, 0) == 35);
    }
    const uint32_t six = table.Find(6);
    CHECK(six != IdIndex::NONE && table.Raw(six, 1, 0) == 42);

    // A copy of a row that is nowhere: damaged, unless a section was skipped and may hold it.
    spec.sections[0].copies = { { 10, 999 } };
    CHECK(Refuses(Built::Make(spec), "which is no row"));
    spec.sections.resize(2);
    spec.sections[1].key = 0x1234;
    spec.sections[1].rows = spec.sections[0].rows;
    spec.sections[0].copies = { { 10, 999 }, { 10, 5 }, { 10, 6 } };
    PackedTable partly;
    CHECK(Opens(partly, Built::Make(spec)));
    CHECK(partly.Rows() == 3 && partly.CopiesLeftOut() == 2 && partly.Skipped().size() == 1);
    const uint32_t ten = partly.Find(10);
    CHECK(ten != IdIndex::NONE && partly.Raw(ten, 1, 0) == 35);
    for (uint32_t row = 0; row < partly.Rows(); ++row) {
        CHECK(partly.Raw(row, 1, 0) != 0); // every row reads, the last ones too
    }
}

std::vector<std::byte> SharedNames(uint32_t rows, size_t length, uint32_t step);

/// The start of a WDC5 file written number by number, for the files no description of fields and rows can give.
Built::Writer RawHeader(uint32_t rows, uint32_t fields, uint32_t recordSize, uint32_t flags, uint32_t sections) {
    Built::Writer w;
    w.U32(0x35434457);
    w.U32(5);
    w.Zero(128);
    for (const uint32_t value : { rows, fields, recordSize, 0u, 0u, 0u, 0u, 0u, 0u }) { // then: texts, two hashes, two ids, locale
        w.U32(value);
    }
    w.U16(flags);
    w.U16(0);
    for (const uint32_t value : { fields, 0u, 0u, fields * 24, 0u, 0u, sections }) { // then: packed start, lookups, storage, common, pallet
        w.U32(value);
    }
    return w;
}

/// The header of one section: its rows at `at`, and for rows with texts inside, where they end and how many ids the
/// offset map has.
void RawSection(Built::Writer& w, uint32_t at, uint32_t rows, uint32_t rowsEnd, uint32_t relationshipSize, uint32_t mapIds) {
    w.U64(0);
    for (const uint32_t value : { at, rows, 0u, rowsEnd, 0u, relationshipSize, mapIds, 0u }) {
        w.U32(value);
    }
}

void RawField(Built::Writer& w, uint32_t offsetBits, uint32_t sizeBits) {
    w.U16(offsetBits);
    w.U16(sizeBits);
    w.Zero(20);
}

/// The most memory the program has held so far.
[[maybe_unused]] double PeakMb() {
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
    return static_cast<double>(memory.PeakPagefileUsage) / (1024.0 * 1024.0);
}

void TestCostOfCounts() {
    // Fields whose sizes add up to one byte more than 32 bits hold, in rows of one byte: the sum is not let to wrap,
    // and the file is refused before a place is kept for any row.
    {
        const uint32_t fields = 524353;
        const uint32_t rows = 1000;
        const uint32_t data = 204 + 40 + fields * 28;
        Built::Writer w = RawHeader(rows, fields, 1, 1, 1);
        RawSection(w, data, rows, data + rows, 0, rows);
        for (uint32_t f = 0; f < fields; ++f) {
            w.U16(24);
            w.U16(0);
        }
        for (uint32_t f = 0; f < fields; ++f) {
            RawField(w, 0, f + 1 < fields ? 8191 * 8 : 65 * 8);
        }
        w.Zero(rows);
        for (uint32_t row = 0; row < rows; ++row) {
            w.U32(data + row);
            w.U16(1);
        }
        for (uint32_t row = 0; row < rows; ++row) {
            w.U32(row + 1);
        }
        static const TableColumn COLUMNS[] = { { "id", COLUMN_ID, 1, ColumnKind::U32 } };
        const auto started = std::chrono::steady_clock::now();
        const double before = CommittedMb();
        CHECK(Refuses(std::move(w.bytes), "and its fields take 4294967297 or more", COLUMNS));
        CHECK(GrewLessThan(before, 128));
#ifndef FORMATS_TEST_ADDRESS_CHECKER
        CHECK(PeakMb() < before + 256); // also while the file was read, not only once it was refused
#endif
        CHECK(std::chrono::steady_clock::now() - started < QUICK);
    }
    // Two hundred thousand ids for one record, and as many entries of the relationship block for that record: each
    // entry is read once, the last one counts, and every id gets its parent.
    {
        const uint32_t ids = 200000;
        const uint32_t entries = 200000;
        const uint32_t data = 204 + 40 + 28;
        Built::Writer w = RawHeader(ids, 1, 4, 1, 1);
        RawSection(w, data, ids, data + 4, 12 + entries * 8, ids);
        w.U16(0);
        w.U16(0);
        RawField(w, 0, 32);
        w.U32(7);
        for (uint32_t id = 0; id < ids; ++id) {
            w.U32(data);
            w.U16(4);
        }
        w.U32(entries);
        w.U32(0);
        w.U32(0);
        for (uint32_t entry = 0; entry < entries; ++entry) {
            w.U32(1000 + entry);
            w.U32(0);
        }
        for (uint32_t id = 0; id < ids; ++id) {
            w.U32(id + 1);
        }
        static const TableColumn COLUMNS[] = { { "number", 0, 1, ColumnKind::U32 } };
        const auto started = std::chrono::steady_clock::now();
        const double before = CommittedMb();
        PackedTable table;
        CHECK(Opens(table, std::move(w.bytes), COLUMNS));
        CHECK(GrewLessThan(before, 64));
        CHECK(std::chrono::steady_clock::now() - started < QUICK);
        CHECK(table.Rows() == ids);
        bool right = table.Rows() == ids;
        for (uint32_t row = 0; right && row < ids; ++row) {
            right = table.Parent(row) == 1000 + entries - 1 && table.Read(row, 0) == 7;
        }
        CHECK(right);
    }
    // A section without rows or texts, whose header names a place far past the end of the file: nothing of it is read.
    for (const uint32_t place : { 0u, 0xFFFFFFF0u }) {
        const uint32_t data = 204 + 80 + 28;
        Built::Writer w = RawHeader(1, 1, 4, 0, 2);
        RawSection(w, data, 1, 0, 0, 0);
        RawSection(w, place, 0, 0, 0, 0);
        w.U16(0);
        w.U16(0);
        RawField(w, 0, 32);
        w.U32(9);
        w.bytes.shrink_to_fit(); // (so that the address checker sees a read past the end)
        PackedTable table;
        CHECK(Opens(table, w.bytes));
        CHECK(table.Rows() == 1 && table.Raw(0, 0, 0) == 9);
    }
    // A table opened again under the name it holds, when the file is read and when it is refused.
    {
        const std::string name(60, 'n');
        const std::vector<std::byte> good = Built::MakeNames({ { 1, "a" }, { 2, "b" } });
        PackedTable table;
        ReadReport report;
        CHECK(table.Open(good, { name, {}, {} }, report));
        CHECK(table.Open(good, { table.Name(), {}, {} }, report) && table.Name() == name && table.Rows() == 2);
        CHECK(!table.Open(std::vector<std::byte>(good.begin(), good.begin() + 50), { table.Name(), {}, {} }, report));
        CHECK(table.Name() == name && table.Rows() == 0 && report.reason.find(name) == 0);
    }
    // Copies whose ids repeat: the first of each id is the row, in the order of the file.
    {
        Built::Table spec;
        spec.fields = { Built::Field{} };
        spec.sections.resize(1);
        for (const uint32_t id : { 1u, 2u }) {
            Built::Row row;
            row.id = id;
            row.values = { { id * 10 } };
            spec.sections[0].rows.push_back(row);
        }
        for (uint32_t copy = 0; copy < 100000; ++copy) {
            spec.sections[0].copies.emplace_back(100 + copy % 50000 * 4099, copy < 50000 ? 1 : 2);
        }
        const auto started = std::chrono::steady_clock::now();
        PackedTable table;
        CHECK(Opens(table, Built::Make(spec)));
        CHECK(std::chrono::steady_clock::now() - started < QUICK);
        CHECK(table.Rows() == 50002 && table.CopiesLeftOut() == 50000);
        const uint32_t last = table.Find(100 + 49999 * 4099);
        CHECK(last != IdIndex::NONE && table.Raw(last, 0, 0) == 10);
    }
}

void TestHostileTables() {
    const Built::Table spec = Built::EveryKind(true, 3, true);
    Built::Places places;
    const std::vector<std::byte> good = Built::Make(spec, &places);

    // Sections on the same bytes: a file names at most what it holds.
    {
        std::vector<std::byte> file = good;
        Built::Table open = spec;
        open.sections[1].key = 0;
        file = Built::Make(open, &places);
        Built::Set32(file, places.sectionHeaders[2] + 8, static_cast<uint32_t>(places.records[0]));
        CHECK(Refuses(file, "lie on the bytes of"));
    }
    {
        // Five thousand sections that all name the rows of the first: refused, and at once.
        Built::Table many = OneCommonField({ 1, 2, 3, 4 });
        many.sections.resize(5000, many.sections[0]);
        std::vector<std::byte> file = Built::Make(many, &places);
        for (size_t s = 1; s < many.sections.size(); ++s) {
            Built::Set32(file, places.sectionHeaders[s] + 8, static_cast<uint32_t>(places.records[0]));
        }
        const auto started = std::chrono::steady_clock::now();
        CHECK(Refuses(file, "lie on the bytes of"));
        CHECK(std::chrono::steady_clock::now() - started < QUICK);
    }
    // A count the file cannot hold, in each number of the header and of the first section.
    Built::Make(spec, &places);
    for (size_t at = places.header; at < places.sectionHeaders[0] + 40; at += 4) {
        for (const uint32_t value : { 0xFFFFFFFFu, 0x7FFFFFFFu, 0x10000000u }) {
            std::vector<std::byte> file = good;
            Built::Set32(file, at, value);
            const double before = CommittedMb();
            PackedTable table;
            ReadReport report;
            const bool opened = Opens(table, std::move(file), {}, &report);
            CHECK(GrewLessThan(before, 16));
            CHECK(opened || report.Refused());
        }
    }
    // Rows of no byte.
    {
        std::vector<std::byte> file = good;
        Built::Set32(file, places.header + 8, 0);
        CHECK(Refuses(file, ""));
    }
    // Two fields on the same bits, and many: the cost of a check is bounded by the bytes of the file.
    {
        std::vector<std::byte> file = good;
        Built::Set16(file, places.fieldInfo + 24 * 3, 0);
        CHECK(Refuses(file, "starts on the bits of"));
        Built::Table wide;
        wide.fields.assign(4000, Built::Field{ Built::Store::Pallet, 1, 1 });
        wide.sections.resize(1);
        for (uint32_t id = 1; id <= 400; ++id) {
            Built::Row row;
            row.id = id;
            row.values.assign(4000, { 0 });
            wide.sections[0].rows.push_back(row);
        }
        file = Built::Make(wide, &places);
        for (size_t f = 0; f < wide.fields.size(); ++f) {
            Built::Set16(file, places.fieldInfo + 24 * f, 0);
        }
        const auto started = std::chrono::steady_clock::now();
        CHECK(Refuses(file, "starts on the bits of"));
        CHECK(std::chrono::steady_clock::now() - started < QUICK);
    }
    // A value of a pallet that the pallet does not have: the fault names the field, the row and the place.
    {
        const Built::Table one = Built::EveryKind(true, 1, true);
        std::vector<std::byte> file = Built::Make(one, &places);
        const size_t rowAt = places.records[0] + 2 * places.recordSize;
        // field 6 is the pallet of 6 bits; its place in the row is in the description of the field
        const uint32_t offsetBits = Load<uint16_t>(Bytes(file), places.fieldInfo + 24 * 6);
        for (uint32_t bit = 0; bit < 6; ++bit) {
            file[rowAt + (offsetBits + bit) / 8] |= static_cast<std::byte>(1u << ((offsetBits + bit) % 8));
        }
        PackedTable table;
        ReadReport report;
        CHECK(!Opens(table, file, {}, &report));
        CHECK(report.reason.find("field 6 of the row " + std::to_string(one.sections[0].rows[2].id)) != std::string::npos);
        CHECK(report.place == rowAt + offsetBits / 8);
    }
    // A text that is not in the texts of the file.
    {
        const Built::Table one = Built::EveryKind(true, 1, true);
        std::vector<std::byte> file = Built::Make(one, &places);
        Built::Set32(file, places.records[0] + places.recordSize + 4, 0x00FFFFFF);
        const Columns columns(one);
        CHECK(Refuses(file, "names no text of the file", columns.list));
    }
    // The layout the reader was written for.
    {
        PackedTable table;
        ReadReport report;
        CHECK(!table.Open(good, { "Named", 0x0BADF00D, {} }, report));
        CHECK(report.reason.find("Named") == 0 && report.reason.find("0x1234ABCD") != std::string::npos && report.reason.find("0xBADF00D") != std::string::npos);
        CHECK(table.Open(good, { "Named", 0x1234ABCD, {} }, report = ReadReport()));
    }
    // An offset map whose entries share bytes.
    {
        Built::Table inside = Built::TextsInside(true);
        for (Built::Section& section : inside.sections) {
            for (Built::Row& row : section.rows) {
                row.hasParent = false; // (a relationship block counts rows, and this test makes two of them one)
            }
        }
        const Columns columns(inside);
        std::vector<std::byte> file = Built::Make(inside, &places);
        const uint32_t first = Load<uint32_t>(Bytes(file), places.offsetMap[0]);
        const uint16_t firstSize = Load<uint16_t>(Bytes(file), places.offsetMap[0] + 4);
        std::vector<std::byte> twice = file;
        Built::Set32(twice, places.offsetMap[0] + 6, first);
        Built::Set16(twice, places.offsetMap[0] + 10, firstSize);
        PackedTable table;
        CHECK(Opens(table, twice, columns.list)); // the same row under two ids
        CHECK(table.Rows() == 12 && table.Read(0, 0) == table.Read(1, 0) && table.Id(0) != table.Id(1));
        Built::Set32(file, places.offsetMap[0] + 6, first + 1);
        CHECK(Refuses(file, "share a part of their bytes", columns.list));
    }
    // Many fields of one bit each on bits of their own, one row, and a quarter of a million copies of it. A copy reads
    // the bytes of its source, so the checks of the values cost the rows of the file, not the rows of the table.
    {
        Built::Table wide;
        wide.fields.assign(60000, Built::Field{ Built::Store::Pallet, 1, 1 });
        wide.sections.resize(1);
        Built::Row row;
        row.id = 1;
        row.values.assign(60000, { 5 });
        wide.sections[0].rows.push_back(row);
        for (uint32_t copy = 0; copy < 250000; ++copy) {
            wide.sections[0].copies.emplace_back(copy + 2, 1);
        }
        std::vector<std::byte> file = Built::Make(wide);
        const size_t size = file.size();
        const auto started = std::chrono::steady_clock::now();
        PackedTable table;
        CHECK(Opens(table, std::move(file)));
        CHECK(std::chrono::steady_clock::now() - started < QUICK);
        CHECK(size > 3000000 && table.Rows() == 250001 && table.Raw(250000, 59999, 0) == 5 && table.Id(250000) == 250001);
    }
    // Rows that each name the text one letter further in a long one: opening and reading cost the rows, not the rows
    // times the length of the text.
    {
        std::vector<std::byte> file = SharedNames(250000, 2000000, 1);
        static const TableColumn COLUMNS[] = { { "id", 0, 1, ColumnKind::U32 }, { "path", 1, 1, ColumnKind::Text } };
        const auto started = std::chrono::steady_clock::now();
        PackedTable table;
        CHECK(Opens(table, std::move(file), COLUMNS));
        size_t letters = 0;
        for (uint32_t row = 0; row < table.Rows(); ++row) {
            letters += table.ReadText(row, 1).size();
        }
        CHECK(std::chrono::steady_clock::now() - started < QUICK);
        CHECK(table.Rows() == 250000 && table.ReadText(1000, 1).size() == 1999000 && letters == 250000ull * 2000000 - 250000ull * 249999 / 2);
    }
    // Rows with their texts inside, and far more copies than rows: a copy uses the places of its source, and the table
    // is healthy however many it has. The same holds for the ids of the offset map that name one row.
    {
        Built::Table inside = Built::TextsInside(true);
        for (uint32_t copy = 0; copy < 60000; ++copy) {
            inside.sections[0].copies.emplace_back(100000 + copy, inside.sections[0].rows[copy % 6].id);
        }
        const Columns columns(inside);
        Built::Places where;
        std::vector<std::byte> file = Built::Make(inside, &where);
        const auto started = std::chrono::steady_clock::now();
        PackedTable table;
        CHECK(Opens(table, file, columns.list));
        CHECK(std::chrono::steady_clock::now() - started < QUICK);
        CHECK(table.Rows() == 60012);
        Verify(inside, table, true);
    }
    // An array of texts inside a row: each text of it is found, and the field after it.
    {
        Built::Table inside;
        inside.offsetMap = true;
        inside.fields = { Built::Field{ Built::Store::Plain, 32, 1 }, Built::Field{ Built::Store::Plain, 32, 3, true }, Built::Field{ Built::Store::Plain, 8, 1 } };
        inside.sections.resize(1);
        for (const uint32_t id : { 4u, 9u }) {
            Built::Row row;
            row.id = id;
            row.values = { { id * 7 }, {}, { id + 1 } };
            // (the writer puts a zero after the text: with the two inside it, these are three texts)
            row.texts = { "", id == 4 ? std::string("one\0\0three", 10) : std::string("\0b\0", 3) };
            inside.sections[0].rows.push_back(row);
        }
        inside.sections[0].copies = { { 20, 4 } };
        static const TableColumn COLUMNS[] = { { "number", 0, 1, ColumnKind::U32 }, { "texts", 1, 3, ColumnKind::Text }, { "byte", 2, 1, ColumnKind::U32 } };
        PackedTable table;
        CHECK(Opens(table, Built::Make(inside), COLUMNS));
        for (const uint32_t id : { 4u, 20u }) {
            const uint32_t row = table.Find(id);
            CHECK(row != IdIndex::NONE && table.Read(row, 0) == 28 && table.Read(row, 2) == 5);
            CHECK(row != IdIndex::NONE && table.ReadText(row, 1, 0) == "one" && table.ReadText(row, 1, 1).empty() && table.ReadText(row, 1, 2) == "three");
        }
        const uint32_t other = table.Find(9);
        CHECK(other != IdIndex::NONE && table.ReadText(other, 1, 0).empty() && table.ReadText(other, 1, 1) == "b" && table.ReadText(other, 1, 2).empty() && table.Read(other, 2) == 10);
        // A row too short for its fields is refused before any place is kept.
        static const TableColumn NUMBERS[] = { { "number", 0, 1, ColumnKind::U32 }, { "three", 1, 3, ColumnKind::U32 }, { "byte", 2, 1, ColumnKind::U32 } };
        CHECK(Refuses(Built::Make(inside), "and its fields take", NUMBERS));
    }
    // Every file cut short: refused or read, never past its end (the address checker sees the rest).
    for (const auto& [name, file] : Built::Samples()) {
        for (size_t size = 0; size < file.size(); size += size < 400 ? 1 : 7) {
            PackedTable table;
            ReadReport report;
            const bool opened = table.Open(std::vector<std::byte>(file.begin(), file.begin() + static_cast<ptrdiff_t>(size)), { name, {}, {} }, report);
            CHECK(opened || report.Refused());
        }
    }
}

void TestWidths() {
    // A pallet and the common data hold 32 bits for a column of 8 or 16: the high bytes are whatever was left there.
    Built::Table spec;
    spec.fields = { Built::Field{ Built::Store::Pallet, 4, 1, false, false, 0, 0xABCD0000 }, Built::Field{ Built::Store::Common, 32, 1, false, false, 3, 0x7F00 },
                    Built::Field{ Built::Store::Plain, 16, 1 } };
    spec.sections.resize(1);
    for (const uint32_t id : { 1u, 2u }) {
        Built::Row row;
        row.id = id;
        row.values = { { id == 1 ? 0xFFFEu : 5u }, { id == 1 ? 0xF0u : 9u }, { 0xFFFFu } };
        spec.sections[0].rows.push_back(row);
    }
    const TableColumn asStored[] = { { "a", 0, 1, ColumnKind::U32 }, { "b", 1, 1, ColumnKind::U32 }, { "c", 2, 1, ColumnKind::U32 } };
    const TableColumn narrow[] = { { "a", 0, 1, ColumnKind::I32, 16 }, { "b", 1, 1, ColumnKind::U32, 8 }, { "c", 2, 1, ColumnKind::I32 } };
    PackedTable table;
    CHECK(Opens(table, Built::Make(spec), asStored));
    CHECK(table.Read(0, 0) == 0xABCDFFFE && table.Read(0, 1) == 0x7FF0 && table.Read(0, 2) == 0xFFFF);
    CHECK(Opens(table, Built::Make(spec), narrow));
    CHECK(table.Read(0, 0) == 0xFFFFFFFE && table.Read(1, 0) == 5); // -2: the sign comes from bit 15
    CHECK(table.Read(0, 1) == 0xF0 && table.Read(1, 1) == 9);
    CHECK(table.Read(0, 2) == 0xFFFFFFFF);                           // a plain field has the width of the file
    const TableColumn odd[] = { { "a", 0, 1, ColumnKind::U32, 12 } };
    CHECK(Refuses(Built::Make(spec), "8, 16 or 32 bits", odd));
}

struct ThingRow {
    static constexpr TableLayout LAYOUT = { "Thing", 0x1234ABCD };
    uint32_t id;
    const char* name;
    uint32_t sizes[3];
    uint32_t kind;
    uint32_t parent;

    static std::span<const RowColumn> Columns() {
        static constexpr RowColumn COLUMNS[] = {
            { offsetof(ThingRow, id), COLUMN_ID, 1, ColumnKind::U32 },       { offsetof(ThingRow, name), 0, 1, ColumnKind::Text },
            { offsetof(ThingRow, sizes), 1, 3, ColumnKind::U32 },            { offsetof(ThingRow, kind), 2, 1, ColumnKind::U32, 8 },
            { offsetof(ThingRow, parent), COLUMN_PARENT, 1, ColumnKind::U32 },
        };
        return COLUMNS;
    }
};

Built::Table Things(std::vector<std::pair<uint32_t, std::string>> rows) {
    Built::Table spec;
    spec.fields = { Built::Field{ Built::Store::Plain, 32, 1, true }, Built::Field{ Built::Store::Plain, 16, 3 }, Built::Field{ Built::Store::Pallet, 3, 1, false, false, 0, 0xFFFFFF00 } };
    spec.sections.resize(1);
    for (const auto& [id, name] : rows) {
        Built::Row row;
        row.id = id;
        row.values = { {}, { id, id + 1, id + 2 }, { id % 4 } };
        row.texts = { name };
        row.hasParent = true;
        row.parent = id + 1000;
        spec.sections[0].rows.push_back(row);
    }
    return spec;
}

void TestRowTables() {
    std::vector<ReadReport> refused;
    Table<ThingRow> table;
    CHECK(table.Load({ Built::Make(Things({ { 4, "four" }, { 9, "nine" }, { 2, "" } })) }, refused));
    CHECK(refused.empty() && table.Rows().size() == 3);
    const ThingRow* nine = table.Find(9);
    CHECK(nine && std::string_view(nine->name) == "nine" && nine->sizes[0] == 9 && nine->sizes[2] == 11 && nine->kind == 1 && nine->parent == 1009);
    CHECK(table.Find(2) && std::string_view(table.Find(2)->name).empty());
    CHECK(table.Find(3) == nullptr);

    // Moved, the rows still point at their texts.
    auto first = std::make_unique<Table<ThingRow>>();
    CHECK(first->Load({ Built::Make(Things({ { 1, "a text long enough not to fit inside the object that holds it" } })) }, refused));
    Table<ThingRow> second = std::move(*first);
    first.reset();
    CHECK(second.Find(1) && std::string_view(second.Find(1)->name) == "a text long enough not to fit inside the object that holds it");

    // A damaged source between two good ones is left out and told; the first row of an id is the one that stays.
    std::vector<std::vector<std::byte>> sources;
    sources.push_back(Built::Make(Things({ { 4, "stock four" }, { 5, "stock five" } })));
    sources.push_back(std::vector<std::byte>(50));
    Built::Table other = Things({ { 6, "six" } });
    other.layoutHash = 0x55555555;
    sources.push_back(Built::Make(other));
    sources.push_back(Built::Make(Things({ { 5, "later five" }, { 7, "seven" } })));
    refused.clear();
    CHECK(table.Load(std::move(sources), refused));
    CHECK(refused.size() == 2 && refused[0].file == "source 1" && refused[1].file == "source 2");
    CHECK(refused.size() == 2 && refused[1].reason.find("Thing") == 0 && refused[1].reason.find("0x55555555") != std::string::npos);
    CHECK(table.Rows().size() == 3 && table.Find(4) && table.Find(7) && !table.Find(6) && !table.Find(9));
    CHECK(table.Find(5) && std::string_view(table.Find(5)->name) == "stock five");
    // Nothing but damaged sources: the table keeps what it had.
    refused.clear();
    CHECK(!table.Load({ std::vector<std::byte>(50) }, refused));
    CHECK(refused.size() == 1 && table.Rows().size() == 3 && table.Find(7) && std::string_view(table.Find(7)->name) == "seven");
}

/// A record of the 3.3.5 client with each kind of column: 4 + 1 + 1 + 2 * 4 + 17 * 4 + 2 * 4 + 2 * 4 bytes.
struct StockThing {
    struct Range {
        float least, most;
    };
    enum Kind : int32_t { FIRST = 1 };

    int32_t id;
    int8_t small[2];
    Kind kinds[2];
    const char* name;
    const char* icons[2];
    Range range;

    static constexpr const char* STOCK_FILE = "Folder\\StockThing.dbc";

    static consteval auto StockColumns() {
        return StockList(
            Id(&StockThing::id),
            &StockThing::small,
            &StockThing::kinds,
            Localised(&StockThing::name),
            &StockThing::icons,
            &StockThing::range);
    }
};

/// A record the file does not number.
struct StockUnnumbered {
    float value;
    int32_t number;

    static constexpr const char* STOCK_FILE = "Unnumbered.dbc";

    static consteval auto StockColumns() {
        return StockList(RowNumber(&StockUnnumbered::number), &StockUnnumbered::value);
    }
};

static_assert(decltype(StockThing::StockColumns())::SHAPE.columns == 1 + 2 + 2 + 17 + 2 + 2 && decltype(StockThing::StockColumns())::SHAPE.rowSize == 98);
static_assert(decltype(StockUnnumbered::StockColumns())::SHAPE.columns == 1 && decltype(StockUnnumbered::StockColumns())::SHAPE.rowSize == 4);

/// A file of 3.3.5 records, made by hand: the header, the records, the texts.
std::vector<std::byte> StockFile(uint32_t rows, uint32_t columns, uint32_t rowSize, const std::vector<std::byte>& records, std::string_view texts) {
    Built::Writer w;
    for (const uint32_t number : { 0x43424457u, rows, columns, rowSize, static_cast<uint32_t>(texts.size()) }) {
        w.U32(number);
    }
    w.Append(records);
    w.Text(texts);
    return w.bytes;
}

constexpr std::string_view STOCK_TEXTS("\0one\0icon\0French\0", 17);

/// Two things: the text of the third language is `name`, the one of the others is outside of the file.
std::vector<std::byte> StockThings(uint32_t name = 10) {
    Built::Writer w;
    for (const uint32_t id : { 7u, 0xFFFFFFFDu }) {
        w.U32(id);
        w.U8(0xFF);
        w.U8(5);
        w.U32(1);
        w.U32(40);
        for (uint32_t language = 0; language < 17; ++language) {
            w.U32(language == 2 ? name : 9999u);
        }
        w.U32(1);
        w.U32(0);
        w.U32(std::bit_cast<uint32_t>(0.5f));
        w.U32(std::bit_cast<uint32_t>(2.0f));
    }
    return StockFile(2, 26, 98, w.bytes, STOCK_TEXTS);
}

template <class Row>
std::string StockFault(const std::vector<std::byte>& file, uint32_t language = 2) {
    StockRows<Row> read;
    ReadReport fault;
    const bool taken = ReadStockRows(file, language, read, fault);
    CHECK(taken == fault.reason.empty() && (taken || (read.rows.empty() && read.texts.empty())));
    return fault.reason;
}

void TestStockRows() {
    StockRows<StockThing> read;
    ReadReport fault;
    CHECK(ReadStockRows(StockThings(), 2, read, fault) && read.rows.size() == 2);
    const StockRows<StockThing> moved = std::move(read);
    const StockThing& row = moved.rows.at(1);
    CHECK(StockIdOf(moved.rows[0]) == 7 && StockIdOf(row) == -3 && row.small[0] == -1 && row.small[1] == 5 && row.kinds[0] == StockThing::FIRST && static_cast<int32_t>(row.kinds[1]) == 40);
    CHECK(std::string_view(row.name) == "French" && std::string_view(row.icons[0]) == "one" && std::string_view(row.icons[1]).empty() && row.range.least == 0.5f && row.range.most == 2.0f);

    Built::Writer values;
    values.U32(std::bit_cast<uint32_t>(1.5f));
    values.U32(std::bit_cast<uint32_t>(2.5f));
    StockRows<StockUnnumbered> unnumbered;
    CHECK(ReadStockRows(StockFile(2, 1, 4, values.bytes, ""), 0, unnumbered, fault) && unnumbered.rows.size() == 2 && unnumbered.rows[1].value == 2.5f && StockIdOf(unnumbered.rows[1]) == 1);

    // Damaged and foreign files: each is refused with the words of the client, and none is read past its end.
    const std::string table = StockThing::STOCK_FILE;
    const std::vector<std::byte> whole = StockThings();
    for (size_t size = 0; size < whole.size(); ++size) {
        const char* const lacks[] = { "signature from ", "record count from ", "column count from ", "row size from ", "string size from " };
        const std::string expected = size < 20 ? std::string("Unable to read ") + lacks[size / 4] + table : table + ": Cannot read string table";
        CHECK(StockFault<StockThing>(std::vector<std::byte>(whole.begin(), whole.begin() + static_cast<ptrdiff_t>(size))) == expected);
    }
    std::vector<std::byte> other = whole;
    other[0] = std::byte{ 0x58 };
    CHECK(StockFault<StockThing>(other) == "Invalid signature 0x43424458 from " + table);
    CHECK(StockFault<StockUnnumbered>(whole) == "Unnumbered.dbc has wrong number of columns (found 26, expected 1)");
    CHECK(StockFault<StockUnnumbered>(StockFile(1, 1, 8, values.bytes, "")) == "Unnumbered.dbc has wrong row size (found 8, expected 4)");
    CHECK(StockFault<StockUnnumbered>(StockFile(0xFFFFFFFF, 1, 4, values.bytes, "")) == "Unnumbered.dbc: Cannot read string table");
    // More records than the file has room for, taken from its texts: the texts no longer fit.
    other = whole;
    other[4] = std::byte{ 3 };
    CHECK(StockFault<StockThing>(other) == table + ": Cannot read string table");
    // A text outside of the texts, in the language read alone. The last text may lack its zero.
    CHECK(StockFault<StockThing>(StockThings(16)).empty() && StockFault<StockThing>(StockThings(17)).empty());
    CHECK(ReadStockRows(StockThings(17), 2, read, fault) && read.strayTexts == 0);
    CHECK(ReadStockRows(StockThings(18), 2, read, fault) && read.strayTexts == 2 && std::string_view(read.rows[1].name).empty() && std::string_view(read.rows[1].icons[0]) == "one" && read.rows[1].range.most == 2.0f);
    CHECK(ReadStockRows(whole, 3, read, fault) && read.strayTexts == 2 && !StockFault<StockThing>(whole, 16).empty());
    // Without records, the rest of the header says nothing.
    CHECK(StockFault<StockThing>(StockFile(0, 9, 9, {}, "")).empty());
}

struct PathRow {
    static constexpr TableLayout LAYOUT = { "Path", 0x1234ABCD };
    uint32_t id;
    const char* path;
    static std::span<const RowColumn> Columns() { return FilePathRow::Columns(); }
};

/// A table of names whose rows all name the same text, or the end of it: `step` letters further for each row.
std::vector<std::byte> SharedNames(uint32_t rows, size_t length, uint32_t step) {
    std::vector<std::pair<uint32_t, std::string>> names;
    for (uint32_t id = 1; id <= rows; ++id) {
        names.emplace_back(id, id == 1 ? std::string(length, 'a') : std::string());
    }
    Built::Table spec;
    spec.wdc5 = false;
    spec.idList = false;
    spec.fields = { Built::Field{}, Built::Field{ Built::Store::Plain, 32, 1, true } };
    spec.sections.resize(1);
    for (const auto& [id, path] : names) {
        Built::Row row;
        row.id = id;
        row.values = { { id }, {} };
        row.texts = { "", path };
        spec.sections[0].rows.push_back(row);
    }
    Built::Places places;
    std::vector<std::byte> file = Built::Make(spec, &places);
    const uint32_t first = Load<uint32_t>(Bytes(file), places.records[0] + 4);
    for (uint32_t row = 1; row < rows; ++row) {
        Built::Set32(file, places.records[0] + row * places.recordSize + 4, first + static_cast<uint32_t>(std::min<size_t>(static_cast<size_t>(row) * step, length - 1)));
    }
    return file;
}

void TestSharedTexts() {
    // Rows that name the same text cost the text once, whatever their number.
    {
        std::vector<ReadReport> refused;
        Table<PathRow> table;
        const std::vector<std::byte> file = SharedNames(50000, 1000, 0);
        const double before = CommittedMb();
        CHECK(table.Load({ file }, refused));
        CHECK(GrewLessThan(before, 32));
        CHECK(table.Rows().size() == 50000 && table.Rows()[0].path == table.Rows()[49999].path && std::string_view(table.Rows()[7].path).size() == 1000);
    }
    {
        // Each row names the end of the same text, a letter further: still the text once.
        std::vector<ReadReport> refused;
        Table<PathRow> table;
        const std::vector<std::byte> file = SharedNames(50000, 40000, 1);
        const double before = CommittedMb();
        CHECK(table.Load({ file }, refused));
        CHECK(GrewLessThan(before, 32));
        CHECK(table.Rows()[100].path == table.Rows()[0].path + 100 && std::string_view(table.Rows()[39000].path).size() == 1000);
    }
    {
        FileNames names;
        ReadReport report;
        const double before = CommittedMb();
        CHECK(names.Add(SharedNames(50000, 1000, 0), "ModelFilePath", report));
        CHECK(GrewLessThan(before, 32));
        CHECK(names.Count() == 50000 && names.Find(1).data() == names.Find(50000).data() && names.Find(3).size() == 1000);
        // A text longer than a path can be is no name.
        FileNames longOnes;
        CHECK(longOnes.Add(SharedNames(1000, 40000, 0), "ModelFilePath", report = ReadReport()));
        CHECK(longOnes.Count() == 0 && longOnes.LeftOut() == 1000);
    }
}

void TestNames() {
    FileNames names;
    ReadReport report;
    CHECK(names.Add(Built::MakeNames({ { 10, "World\\Tree.m2" }, { 20, "World\\Rock.m2" }, { 30, "" } }), "ModelFilePath", report));
    CHECK(names.Count() == 2 && names.LeftOut() == 1);
    CHECK(names.Find(10) == "World\\Tree.m2" && names.Find(20) == "World\\Rock.m2" && names.Find(11).empty());
    CHECK(names.Name(10, "m2") == "World\\Tree.m2" && names.Name(11, "m2") == "fdid\\11.m2");
    const std::string_view held = names.Find(10);
    // A later table wins, in WDC5 as well; a name given before stays readable.
    CHECK(names.Add(Built::MakeNames({ { 20, "Map\\Rock.m2" }, { 40, "Map\\New.m2" } }, true), "ModelFilePath", report));
    CHECK(names.Count() == 3 && names.Find(20) == "Map\\Rock.m2" && names.Find(40) == "Map\\New.m2" && held == "World\\Tree.m2");
    // The same table again changes nothing.
    CHECK(names.Add(Built::MakeNames({ { 20, "Map\\Rock.m2" }, { 40, "Map\\New.m2" } }, true), "ModelFilePath", report));
    CHECK(names.Count() == 3);
    names.Add(50, "One\\By\\One.blp");
    names.Add(20, "Map\\Rock.m2");
    const std::pair<uint32_t, std::string_view> many[] = { { 60, "A.blp" }, { 5, "B.blp" }, { 60, "C.blp" }, { 10, "World\\Oak.m2" } };
    names.Add(many);
    CHECK(names.Count() == 6 && names.Find(50) == "One\\By\\One.blp" && names.Find(60) == "C.blp" && names.Find(5) == "B.blp" && names.Find(10) == "World\\Oak.m2");
    names.Add(70, std::string(FileNames::LONGEST_PATH + 1, 'x'));
    CHECK(names.Find(70).empty());
    // A file that is no table of names.
    CHECK(!names.Add(Built::Make(Built::ManyFields()), "ModelFilePath", report = ReadReport()));
    CHECK(report.Refused() && names.Count() == 6);
    CHECK(FileNames::Candidates("ModelFilePath", "Azeroth")[1] == "World\\Maps\\Azeroth\\DBFilesClient\\ModelFilePath.db2");

    // The tables of two maps added in turn, sixty times: each visit changes every name back to one the names already
    // keep, and costs no memory. A name read before is still where it was.
    std::vector<std::pair<uint32_t, std::string>> here, there;
    for (uint32_t id = 1; id <= 20000; ++id) {
        here.emplace_back(id, "World\\Here\\" + std::to_string(id) + ".m2");
        there.emplace_back(id, "World\\There\\" + std::to_string(id) + ".m2");
    }
    const std::vector<std::byte> hereFile = Built::MakeNames(here);
    const std::vector<std::byte> thereFile = Built::MakeNames(there, true);
    FileNames visits;
    CHECK(visits.Add(hereFile, "ModelFilePath", report = ReadReport()) && visits.Add(thereFile, "ModelFilePath", report));
    const std::string_view early = visits.Find(77);
    const double before = CommittedMb();
    for (uint32_t visit = 0; visit < 60; ++visit) {
        CHECK(visits.Add(visit % 2 == 0 ? hereFile : thereFile, "ModelFilePath", report = ReadReport()));
        visits.Add(30000 + visit % 3, "One\\" + std::to_string(visit % 2));
        CHECK(visits.Find(20000) == (visit % 2 == 0 ? "World\\Here\\20000.m2" : "World\\There\\20000.m2"));
    }
    CHECK(GrewLessThan(before, 8));
    CHECK(early == "World\\There\\77.m2" && visits.Count() == 20003 && visits.Find(30001) == "One\\0");
}

std::vector<std::byte> Number(uint32_t value) {
    Built::Writer w;
    w.U32(value);
    return w.bytes;
}

void TestChunks() {
    const std::vector<std::byte> file = Built::MakeChunks({ { "MVER", Number(18) }, { "MHDR", std::vector<std::byte>(64) }, { "ZZZZ", std::vector<std::byte>(5) } });
    ChunkWalk walk(file);
    Chunk chunk;
    CHECK(walk.Next(chunk) && chunk.tag == Tag("MVER") && chunk.data.size() == 4 && chunk.place == 8 && Load<uint32_t>(chunk.data) == 18);
    CHECK(walk.Next(chunk) && chunk.tag == Tag("MHDR") && chunk.offset == 12 && chunk.place == 20);
    CHECK(walk.Next(chunk) && TagText(chunk.tag) == "ZZZZ" && chunk.data.size() == 5);
    CHECK(!walk.Next(chunk) && !walk.Failed());
    // Models write their tags as they read.
    const std::vector<std::byte> model = Built::MakeChunks({ { "SFID", Number(7) } }, false);
    ChunkWalk models(model);
    CHECK(models.Next(chunk) && chunk.tag == Tag("SFID", TagOrder::AsRead) && TagText(chunk.tag, TagOrder::AsRead) == "SFID");

    // Cut anywhere, a file is walked to the cut and refused there, with the byte.
    for (size_t size = 0; size < file.size(); ++size) {
        ChunkWalk cut(Bytes(file).first(size));
        size_t met = 0;
        while (cut.Next(chunk)) {
            ++met;
        }
        const bool whole = size == 0 || size == 12 || size == 84;
        CHECK(cut.Failed() == !whole);
        CHECK(whole || cut.FaultPlace() == (size < 12 ? 0u : size < 84 ? 12u : 84u));
        CHECK(met == (size < 12 ? 0u : size < 84 ? 1u : 2u));
    }

    // A catalog: an unknown chunk is counted and accepted, a size that is no whole number of records refuses the file.
    ChunkCensus census;
    ReadReport report;
    CHECK(WalkCatalog(file, 0, Terrain::ROOT, &census, report, [](const Chunk&) { return true; }));
    CHECK(census.Of(Terrain::ROOT, Tag("MVER")).chunks == 1 && census.Of(Terrain::ROOT, Tag("ZZZZ")).bytes == 5 && census.Of(Terrain::ROOT, Tag("MCNK")).chunks == 0);
    CHECK(WalkCatalog(file, 0, Terrain::ROOT, nullptr, report, [](const Chunk&) { return true; }));
    const std::vector<std::byte> badSize = Built::MakeChunks({ { "MVER", Number(18) }, { "MHDR", std::vector<std::byte>(63) } });
    CHECK(!WalkCatalog(badSize, 0, Terrain::ROOT, nullptr, report, [](const Chunk&) { return true; }));
    CHECK(report.chunk == Tag("MHDR") && report.place == 12 && report.Text().find("at byte 12 of the file") != std::string::npos);
    // The reader of a chunk refuses: the report gets the chunk and its place.
    report = ReadReport();
    CHECK(!WalkCatalog(file, 0, Terrain::ROOT, nullptr, report, [&](const Chunk& each) { return each.tag == Tag("MHDR") ? report.Refuse("no") : true; }));
    CHECK(report.chunk == Tag("MHDR") && report.place == 12 && report.reason == "no");
}

bool Surveys(FileKind kind, const std::vector<std::byte>& file, std::string* reason = nullptr) {
    ChunkCensus census;
    Survey survey;
    ReadReport report;
    const bool read = SurveyFile(kind, file, census, survey, report);
    if (reason) {
        *reason = report.reason;
    }
    return read;
}

void TestFirstReading() {
    // The versions a map's small files come in.
    for (const uint32_t version : { 2u, 3u, 4u, 5u }) {
        CHECK(Surveys(FileKind::MapParticulates, Built::MakeChunks({ { "MVER", Number(version) } })) == (version == 3 || version == 4));
    }
    for (const uint32_t version : { 0u, 1u, 2u, 3u }) {
        CHECK(Surveys(FileKind::MapFogs, Built::MakeChunks({ { "MVER", Number(version) } })) == (version == 1 || version == 2));
    }
    CHECK(!Surveys(FileKind::MapFogs, Built::MakeChunks({ { "MHDR", std::vector<std::byte>(64) } })));

    // A chunk no file has shown has no proved size, and any length of it goes through the walk: its reader checks the
    // length before it reads. A version of two bytes is refused, a file id of one byte is no file id.
    std::string why;
    CHECK(!Surveys(FileKind::TileLod, Built::MakeChunks({ { "MVER", std::vector<std::byte>(2) } }), &why));
    CHECK(why.find("a version of 2 bytes") != std::string::npos);
    CHECK(!Surveys(FileKind::MapPreload, Built::MakeChunks({ { "MVER", {} } })));
    for (const size_t size : { 0u, 1u, 3u, 4u, 5u }) {
        CHECK(Surveys(FileKind::BuildingRoot, Built::MakeChunks({ { "MVER", Number(17) }, { "MOHD", std::vector<std::byte>(64) }, { "MOSI", std::vector<std::byte>(size) } })));
    }

    // The water of a tile: 256 headers, then the layers. Cells that all name the same thousand layers are refused
    // before a layer is read.
    const auto water = [](uint32_t layers, uint32_t cells) {
        Built::Writer w;
        for (uint32_t cell = 0; cell < 256; ++cell) {
            w.U32(cell < cells ? 3072 : 0);
            w.U32(cell < cells ? layers : 0);
            w.U32(0);
        }
        w.Zero(layers * 24);
        return Built::MakeChunks({ { "MVER", Number(18) }, { "MH2O", w.bytes } });
    };
    CHECK(Surveys(FileKind::TileRoot, water(3, 1)));
    std::string reason;
    CHECK(!Surveys(FileKind::TileRoot, water(1000, 256), &reason));
    CHECK(reason.find("more than its chunk holds") != std::string::npos);
}

} // namespace

int main() {
    const struct {
        const char* name;
        void (*run)();
    } tests[] = {
        { "decoding", TestDecoding },   { "copies", TestCopies }, { "hostile tables", TestHostileTables }, { "cost of counts", TestCostOfCounts }, { "widths", TestWidths },      { "row tables", TestRowTables }, { "stock rows", TestStockRows },
        { "shared texts", TestSharedTexts }, { "names", TestNames },   { "chunks", TestChunks },                { "first reading", TestFirstReading },
    };
    for (const auto& test : tests) {
        const int before = s_failures;
        const int checksBefore = s_checks;
        test.run();
        std::printf("%-16s %6d checks, %d failed\n", test.name, s_checks - checksBefore, s_failures - before);
        std::fflush(stdout);
    }
    std::printf("%d checks, %d failed\n", s_checks, s_failures);
    return s_failures == 0 ? 0 : 1;
}
