// FormatCheck tables: the tables the client holds as rows, read from loose files as the client reads them from its archives.
#include "Commands.h"
#include "Files.h"
#include "TableReport.h"

#include "tools/formats-test/Built.h"

#include "game/data/tables/CreatureRows.h"
#include "game/data/tables/GroundEffectRows.h"
#include "game/data/tables/LightRows.h"
#include "game/data/tables/LiquidRows.h"
#include "game/data/tables/PlacedObjectRows.h"
#include "game/data/tables/SpellVisualRows.h"
#include "game/data/tables/TableRules.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <random>
#include <thread>

#include <windows.h>

#include <psapi.h>

using namespace Formats;

namespace {

/// The two texts of ChrClasses a player reads. The client holds no such rows yet: the table has a file for each
/// language in the newer data, which the tables of light and of liquids do not, and shows how a language is read.
struct ClassNameRow {
    static constexpr TableLayout LAYOUT = { "ChrClasses", 0xAFC9B0C2 };
    uint32_t id = 0;
    const char* name = "";
    const char* description = "";

    static std::span<const RowColumn> Columns() {
        static constexpr RowColumn COLUMNS[] = {
            { offsetof(ClassNameRow, id), COLUMN_ID, 1, ColumnKind::U32 },
            { offsetof(ClassNameRow, name), 0, 1, ColumnKind::Text },
            { offsetof(ClassNameRow, description), 5, 1, ColumnKind::Text },
        };
        return COLUMNS;
    }
};

/// Calls `each` once for every table the client holds as rows, with the rule the client loads it by.
template <class Each>
void EachTable(Each&& each) {
    each(TableRules::Light());
    each(TableRules::NewerWins<LightParamsRow>());
    each(TableRules::NewerWins<LightDataRow>());
    each(TableRules::NewerWins<LightSkyboxRow>());
    each(TableRules::NewerWins<LiquidTypeRow>());
    each(TableRules::NewerWins<LiquidObjectRow>());
    each(TableRules::NewerWins<LiquidMaterialRow>());
    each(TableRules::NewerWins<GroundEffectTextureRow>());
    each(TableRules::NewerWins<GroundEffectDoodadRow>());
    each(TableRule<PlacedObjectRow>{});
    each(TableRule<PlacedObjectDisplayRow>{});
    each(TableRules::NewerWins<CreatureModelRow>());
    each(TableRules::NewerWins<CreatureDisplayRow>());
    each(TableRule<CreatureDisplayGeosetRow>{});
    each(TableRule<SpellVisualRow>{});
    each(TableRule<SpellVisualKitRow>{});
    each(TableRule<SpellVisualKitModelAttachRow>{});
    each(TableRule<SpellVisualEffectNameRow>{});
    each(TableRule<SpellVisualEventRow>{});
    each(TableRule<SpellVisualKitEffectRow>{});
    each(TableRule<SpellVisualMissileRow>{});
    each(TableRule<SpellVisualAnimRow>{});
    each(TableRule<SpellProceduralEffectRow>{});
    each(TableRule<SoundKitRow>{});
    each(TableRule<SoundKitEntryRow>{});
}

/// The files of a table in a folder, in the order the client reads them: the 3.3.5 file, the newer file of the
/// language, the newer file.
template <class Row>
std::vector<TableSource> Sources(const std::filesystem::path& folder, const std::string& locale) {
    std::vector<TableSource> sources;
    const std::string name = Row::LAYOUT.name;
    const auto add = [&](const std::string& file) {
        TableSource source;
        source.file = file;
        if (ReadFile(folder / file, source.bytes)) {
            sources.push_back(std::move(source));
        }
    };
    if constexpr (ReadsStock<Row>) {
        add(name + ".dbc");
    }
    if (!locale.empty()) {
        add(locale + "\\" + name + ".db2");
    }
    add(name + ".db2");
    return sources;
}

// ---- Tables made in code

int s_failed = 0;

#define CHECK(condition)                                                    \
    do {                                                                    \
        if (!(condition)) {                                                 \
            std::printf("    FAILED line %d: %s\n", __LINE__, #condition);  \
            s_failed += 1;                                                  \
        }                                                                   \
    } while (false)

/// A value of a record of a 3.3.5 table: a number, or a text of the block of texts.
struct StockValue {
    uint32_t number = 0;
    const char* text = nullptr;

    StockValue(uint32_t value) : number(value) {}
    StockValue(int value) : number(static_cast<uint32_t>(value)) {}
    StockValue(float value) { std::memcpy(&this->number, &value, sizeof(value)); }
    StockValue(const char* value) : text(value) {}
};

/// A 3.3.5 table: a header of five numbers, the records, the texts.
std::vector<std::byte> MakeStock(uint32_t fields, const std::vector<std::vector<StockValue>>& rows) {
    Built::Writer file;
    std::string texts(1, '\0');
    file.Text("WDBC");
    file.U32(static_cast<uint32_t>(rows.size()));
    file.U32(fields);
    file.U32(fields * 4);
    const size_t textsSizeAt = file.Size();
    file.U32(0);
    for (const std::vector<StockValue>& row : rows) {
        for (const StockValue& value : row) {
            if (value.text) {
                file.U32(static_cast<uint32_t>(texts.size()));
                texts += value.text;
                texts += '\0';
            } else {
                file.U32(value.number);
            }
        }
    }
    file.Set32(textsSizeAt, static_cast<uint32_t>(texts.size()));
    file.Text(texts);
    return file.bytes;
}

/// @param locked    rows of a second part of the file, encrypted: a reader has no key for them
std::vector<std::byte> MakeSkyboxes(const std::vector<std::tuple<uint32_t, std::string, uint32_t, uint32_t>>& rows, uint32_t layout = LightSkyboxRow::LAYOUT.hash,
                                    const std::vector<std::tuple<uint32_t, std::string, uint32_t, uint32_t>>& locked = {}) {
    Built::Table spec;
    spec.layoutHash = layout;
    spec.fields = { Built::Field{ Built::Store::Plain, 32, 1, true }, Built::Field{}, Built::Field{}, Built::Field{} };
    spec.sections.resize(locked.empty() ? 1 : 2);
    const auto add = [&spec](size_t section, const std::tuple<uint32_t, std::string, uint32_t, uint32_t>& values) {
        const auto& [id, name, flags, model] = values;
        Built::Row row;
        row.id = id;
        row.values = { {}, { flags }, { model }, { 0 } };
        row.texts = { name };
        spec.sections[section].rows.push_back(row);
    };
    for (const auto& row : rows) {
        add(0, row);
    }
    for (const auto& row : locked) {
        spec.sections[1].key = 0x1122334455667788ull;
        add(1, row);
    }
    return Built::Make(spec);
}

uint32_t FloatBits(float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

std::vector<std::byte> MakeLights(const std::vector<std::pair<uint32_t, int32_t>>& rows) {
    Built::Table spec;
    spec.layoutHash = LightRow::LAYOUT.hash;
    spec.fields = { Built::Field{ Built::Store::Plain, 32, 3 }, Built::Field{}, Built::Field{}, Built::Field{ Built::Store::Plain, 16, 1 }, Built::Field{ Built::Store::Plain, 16, 8 } };
    spec.sections.resize(1);
    for (const auto& [id, map] : rows) {
        Built::Row row;
        row.id = id;
        row.values = { { FloatBits(1.0f), FloatBits(2.0f), FloatBits(3.0f) }, { FloatBits(10.0f) }, { FloatBits(20.0f) }, { static_cast<uint32_t>(map) & 0xFFFF }, { id, 0, 0, 0, 0, 0, 0, 0 } };
        spec.sections[0].rows.push_back(row);
    }
    return Built::Make(spec);
}

std::string_view Name(const LightSkyboxRow* row) {
    return row ? std::string_view(row->name) : std::string_view("(no row)");
}

void TestJoins() {
    const std::vector<std::byte> stock = MakeStock(3, { { 1, "sky\\one.m2", 0 }, { 5, "two", 2 }, { 3, "", 1 } });
    const std::vector<std::byte> modern = MakeSkyboxes({ { 5, "label", 7, 77 }, { 9, "nine", 0, 99 } });
    std::vector<ReadReport> refused;

    // The 3.3.5 file alone: its rows, in its order, and nothing else.
    {
        Table<LightSkyboxRow> table;
        CHECK(table.Load({ { "stock", stock } }, {}, refused) && refused.empty());
        CHECK(table.Rows().size() == 3 && table.Rows()[0].id == 1 && table.Rows()[1].id == 5 && table.Rows()[2].id == 3);
        CHECK(Name(table.Find(1)) == "sky\\one.m2" && Name(table.Find(3)).empty() && table.Find(5)->flags == 2 && table.Find(5)->model == 0);
        CHECK(table.KindOf(*table.Find(5)) == SourceKind::Stock && table.Shadowed().empty() && table.Find(9) == nullptr);
        CHECK(table.Sources().size() == 1 && table.Sources()[0].read && table.Sources()[0].rows == 3 && table.Sources()[0].taken == 3);
    }
    // Both: the row of the 3.3.5 file wins, the newer file adds the id the table lacks, and its row of the id both
    // have is kept apart, whole.
    {
        Table<LightSkyboxRow> table;
        CHECK(table.Load({ { "stock", stock }, { "modern", modern } }, {}, refused) && refused.empty());
        CHECK(table.Rows().size() == 4 && table.Rows()[3].id == 9 && table.KindOf(table.Rows()[3]) == SourceKind::Modern);
        CHECK(Name(table.Find(5)) == "two" && table.Find(5)->model == 0 && table.Find(5)->flags == 2);
        CHECK(Name(table.FindOf(SourceKind::Modern, 5)) == "label" && table.FindOf(SourceKind::Modern, 5)->model == 77 && table.FindOf(SourceKind::Modern, 5)->flags == 7);
        CHECK(table.FindOf(SourceKind::Stock, 5) == table.Find(5) && table.FindOf(SourceKind::Modern, 9) == table.Find(9) && table.FindOf(SourceKind::Stock, 9) == nullptr);
        CHECK(table.FindOf(SourceKind::Modern, 1) == nullptr && table.Shadowed().size() == 1 && table.KindOf(table.Shadowed()[0]) == SourceKind::Modern);
        CHECK(table.Sources().size() == 2 && table.Sources()[1].rows == 2 && table.Sources()[1].taken == 1 && table.Sources()[1].doubled == 1);
        TableReport::Totals totals;
        TableReport::Walk(table, &totals);
        CHECK(totals.wrongRows == 0 && totals.badTexts == 0 && totals.texts == 5);
    }
    // A table where the newer file wins: the other way round.
    {
        Table<LightSkyboxRow> table;
        TableRule<LightSkyboxRow> rule;
        rule.modernWins = true;
        CHECK(table.Load({ { "stock", stock }, { "modern", modern } }, rule, refused) && refused.empty());
        CHECK(table.Rows().size() == 4 && table.Rows()[0].id == 5 && table.Rows()[1].id == 9 && table.Rows()[2].id == 1 && table.Rows()[3].id == 3);
        CHECK(Name(table.Find(5)) == "label" && Name(table.FindOf(SourceKind::Stock, 5)) == "two" && table.KindOf(*table.FindOf(SourceKind::Stock, 5)) == SourceKind::Stock);
    }
    // A newer file with another layout: left out, with the table and both numbers; the 3.3.5 rows are there.
    {
        Table<LightSkyboxRow> table;
        refused.clear();
        CHECK(table.Load({ { "stock", stock }, { "other.db2", MakeSkyboxes({ { 9, "nine", 0, 99 } }, 0x11111111) } }, {}, refused));
        CHECK(refused.size() == 1 && refused[0].file == "other.db2" && refused[0].reason.find("LightSkybox") == 0);
        CHECK(refused.size() == 1 && refused[0].reason.find("0x11111111") != std::string::npos && refused[0].reason.find("0x9D4956FF") != std::string::npos);
        CHECK(table.Rows().size() == 3 && table.Find(9) == nullptr && table.Sources().size() == 2 && !table.Sources()[1].read);
        if (!refused.empty()) {
            std::printf("    a newer file with another layout says: %s\n", refused[0].Text().c_str());
        }
    }
    // A damaged 3.3.5 file: left out whole, and the newer rows are there.
    {
        std::vector<std::byte> damaged = stock;
        Built::Set32(damaged, 20 + 12 + 4, 0x7FFFFFF0); // the text of the second record
        Table<LightSkyboxRow> table;
        refused.clear();
        CHECK(table.Load({ { "stock", damaged }, { "modern", modern } }, {}, refused));
        CHECK(refused.size() == 1 && refused[0].reason.find("names no text") != std::string::npos);
        CHECK(table.Rows().size() == 2 && Name(table.Find(5)) == "label" && table.Shadowed().empty() && table.Find(1) == nullptr);
        std::vector<std::byte> narrow = MakeStock(4, { { 1, "a", 0, 0 } });
        refused.clear();
        CHECK(!table.Load({ { "stock", narrow } }, {}, refused) && refused.size() == 1 && refused[0].reason.find("4 fields") != std::string::npos && refused[0].reason.find("as 3") != std::string::npos);
        CHECK(table.Rows().size() == 2); // nothing read: the table keeps what it held
        std::vector<std::byte> cut(stock.begin(), stock.begin() + 30);
        refused.clear();
        CHECK(!table.Load({ { "stock", cut } }, {}, refused) && refused.size() == 1);
    }
    // Two records of one id in a 3.3.5 file: both are rows, and the id finds the last, as in the 3.3.5 client.
    {
        Table<LightSkyboxRow> table;
        CHECK(table.Load({ { "stock", MakeStock(3, { { 4, "first", 0 }, { 6, "six", 0 }, { 4, "last", 0 } }) } }, {}, refused));
        CHECK(table.Rows().size() == 3 && Name(table.Find(4)) == "last" && Name(&table.Rows()[0]) == "first");
    }
    // A table without a 3.3.5 file refuses one.
    {
        Table<LightDataRow> table;
        refused.clear();
        CHECK(!table.Load({ { "stock", stock } }, {}, refused) && refused.size() == 1 && refused[0].reason.find("LightData") == 0);
    }
    // Every member of a row of the 3.3.5 file is the field of the file; the others keep the value of the row type.
    {
        Table<LightParamsRow> table;
        CHECK(table.Load({ { "stock", MakeStock(9, { { 12, 1, 34, 56, 0.5f, 0.25f, 1.0f, 0.75f, 0.125f } }) } }, {}, refused));
        const LightParamsRow* row = table.Find(12);
        CHECK(row && row->highlightSky == 1 && row->lightSkyboxId == 34 && row->cloudTypeId == 56 && row->glow == 0.5f && row->waterShallowAlpha == 0.25f && row->waterDeepAlpha == 1.0f);
        CHECK(row && row->oceanShallowAlpha == 0.75f && row->oceanDeepAlpha == 0.125f && row->flags == 0 && row->sunPolar == 0.0f && row->later[22] == 0);
    }
    // Light: a row of the newer file joins on every map, one the 3.3.5 file lights too, and wins the id both have.
    {
        const std::vector<std::byte> lights = MakeStock(15, { { 1, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 12, 13, 0, 0, 0, 0, 0, 0 }, { 2, 1, 36.0f, 72.0f, 108.0f, 360.0f, 720.0f, 14, 0, 0, 0, 0, 0, 0, 0 } });
        Table<LightRow> table;
        refused.clear();
        CHECK(table.Load({ { "stock", lights }, { "modern", MakeLights({ { 100, 1 }, { 101, 2863 }, { 2, 2863 }, { 102, 2863 } }) } }, TableRules::Light(), refused) && refused.empty());
        CHECK(table.Rows().size() == 5 && table.Find(100) && table.Find(100)->map == 1 && table.Find(101) && table.Find(102) && table.Find(101)->map == 2863);
        CHECK(table.Find(2)->map == 2863 && table.Find(2)->position[1] == 2.0f && table.Find(2)->falloffEnd == 20.0f && table.Find(2)->params[0] == 2 && table.Find(1)->params[1] == 13);
        CHECK(table.KindOf(*table.Find(2)) == SourceKind::Modern && table.KindOf(*table.Find(1)) == SourceKind::Stock);
        CHECK(table.FindOf(SourceKind::Stock, 2) && table.FindOf(SourceKind::Stock, 2)->map == 1 && table.FindOf(SourceKind::Stock, 2)->position[1] == 72.0f && table.FindOf(SourceKind::Stock, 2)->params[0] == 14);
        CHECK(table.Find(101)->position[2] == 3.0f && table.Find(101)->params[0] == 101);
        CHECK(table.Sources().size() == 2 && table.Sources()[0].taken == 4 && table.Sources()[1].taken == 1 && table.Sources()[1].doubled == 1 && table.Sources()[1].leftOut == 0);
        // Without a 3.3.5 file every row joins.
        CHECK(table.Load({ { "modern", MakeLights({ { 100, 1 }, { 101, 2863 } }) } }, TableRules::Light(), refused) && table.Rows().size() == 2);
    }
    // A language: its file first, then the file of every language, which gives the rows the first lacks.
    {
        Table<LightSkyboxRow> table;
        CHECK(table.Load({ { "frFR", MakeSkyboxes({ { 1, "Chaman \xC3\xA9lite", 0, 0 }, { 2, "Guerrier", 0, 0 } }) }, { "base", MakeSkyboxes({ { 1, "Shaman", 0, 0 }, { 2, "Warrior", 0, 0 }, { 3, "Mage", 0, 0 } }) } }, {}, refused));
        CHECK(table.Rows().size() == 3 && Name(table.Find(1)) == "Chaman \xC3\xA9lite" && Name(table.Find(2)) == "Guerrier" && Name(table.Find(3)) == "Mage");
        CHECK(TableReport::IsUtf8(Name(table.Find(1))) && !TableReport::IsUtf8("Chaman \xE9lite") && !TableReport::IsUtf8("cut \xC3"));
    }
    // A part of a newer file the reader has no key for: its rows are not in the table, and the source says how many.
    {
        Table<LightSkyboxRow> table;
        CHECK(table.Load({ { "stock", stock }, { "modern", MakeSkyboxes({ { 9, "nine", 0, 99 } }, LightSkyboxRow::LAYOUT.hash, { { 20, "locked", 0, 1 }, { 21, "locked too", 0, 2 } }) } }, {}, refused) && refused.empty());
        CHECK(table.Rows().size() == 4 && table.Find(9) && !table.Find(20) && !table.Find(21));
        CHECK(table.Sources().size() == 2 && table.Sources()[0].keptBack == 0 && table.Sources()[1].rows == 1 && table.Sources()[1].taken == 1 && table.Sources()[1].keptBack == 2);
    }
}

/// Small models of the ground as the newer file has them: the number of the model, the flags, two scales.
std::vector<std::byte> MakeDoodads(const std::vector<std::tuple<uint32_t, uint32_t, uint32_t, float>>& rows) {
    Built::Table spec;
    spec.layoutHash = GroundEffectDoodadRow::LAYOUT.hash;
    spec.fields.resize(9);
    spec.sections.resize(1);
    for (const auto& [id, model, flags, animScale] : rows) {
        Built::Row row;
        row.id = id;
        row.values = { { model }, { flags }, { FloatBits(animScale) }, { FloatBits(0.5f) }, { 0 }, { 0 }, { 0 }, { 0 }, { 0 } };
        spec.sections[0].rows.push_back(row);
    }
    return Built::Make(spec);
}

/// Whether two rows have the same value in every member a file gives: numbers by their bits, texts by their characters.
template <class Row>
bool SameMembers(const Row& a, const Row& b) {
    const std::span<const std::byte> left = std::as_bytes(std::span<const Row, 1>(&a, 1)), right = std::as_bytes(std::span<const Row, 1>(&b, 1));
    bool same = true;
    const auto compare = [&](std::span<const RowColumn> members) {
        for (const RowColumn& member : members) {
            const size_t size = member.kind == ColumnKind::Text ? sizeof(const char*) : sizeof(uint32_t);
            for (uint32_t element = 0; element < member.elements; ++element) {
                const size_t at = member.offset + element * size;
                if (member.kind == ColumnKind::Text) {
                    const char* one = nullptr;
                    const char* two = nullptr;
                    std::memcpy(&one, left.subspan(at, size).data(), size);
                    std::memcpy(&two, right.subspan(at, size).data(), size);
                    same = same && std::strcmp(one ? one : "", two ? two : "") == 0;
                } else {
                    same = same && std::memcmp(left.subspan(at, size).data(), right.subspan(at, size).data(), size) == 0;
                }
            }
        }
    };
    compare(Row::Columns());
    if constexpr (ReadsStock<Row>) {
        compare(Row::StockColumns());
    }
    return same;
}

/**
 * The rows of the 3.3.5 file of a table against the table the client makes of all its files: a row no newer file has
 * the id of must be as the 3.3.5 file alone gives it, and one a newer row took the id of must be kept whole beside it.
 *
 * @return    the rows that differ
 */
template <class Row>
unsigned StockRowsChanged(const std::filesystem::path& folder, const Table<Row>& table) {
    unsigned differ = 0;
    if constexpr (ReadsStock<Row>) {
        std::vector<TableSource> sources(1);
        sources[0].file = std::string(Row::LAYOUT.name) + ".dbc";
        Table<Row> alone;
        std::vector<ReadReport> refused;
        if (!ReadFile(folder / sources[0].file, sources[0].bytes) || !alone.Load(std::move(sources), {}, refused)) {
            return 0;
        }
        unsigned without = 0, with = 0;
        for (const Row& row : alone.Rows()) {
            if (alone.Find(row.id) != &row) {
                continue; // an earlier record of an id the file has twice: the id does not find it
            }
            const Row* now = table.Find(row.id);
            if (now && table.KindOf(*now) == SourceKind::Modern) {
                const Row* kept = table.FindOf(SourceKind::Stock, row.id);
                with += 1;
                differ += kept && SameMembers(row, *kept) ? 0 : 1;
            } else {
                without += 1;
                differ += now && SameMembers(row, *now) ? 0 : 1;
            }
        }
        std::printf("    rows of the 3.3.5 file: %u no newer file has the id of, %u a newer row took the id of and that are kept beside it; all compared with the file read alone, %u differ\n", without, with, differ);
    }
    return differ;
}

/// Where the newer file wins: its row, as its file has it, and the row of the 3.3.5 file kept apart, whole.
void TestNewerWins() {
    std::vector<ReadReport> refused;
    TableRule<GroundEffectDoodadRow> wins;
    wins.modernWins = true;

    // The newer files of the lights, of the liquids and of the textures of ground effects give every member the 3.3.5
    // files give: the newer row says all its 3.3.5 row says. The models and the looks of creatures have members only the 3.3.5 file gives, and a ground
    // effect has its path: there a newer row leaves them empty, and the 3.3.5 row is asked.
    CHECK(NewerCoversStock<LightRow>() && NewerCoversStock<LightParamsRow>() && NewerCoversStock<LightSkyboxRow>());
    CHECK(NewerCoversStock<LiquidTypeRow>() && NewerCoversStock<LiquidMaterialRow>() && NewerCoversStock<GroundEffectTextureRow>());
    CHECK(!NewerCoversStock<GroundEffectDoodadRow>() && !NewerCoversStock<CreatureModelRow>() && !NewerCoversStock<CreatureDisplayRow>());
    const std::vector<std::byte> stock = MakeStock(3, { { 1, "one.m2", 4 }, { 5, "five.m2", 2 }, { 3, "", 1 } });
    const std::vector<std::byte> modern = MakeDoodads({ { 5, 555, 0, 1.5f }, { 9, 999, 6, 2.0f } });
    // Both files: the row of the id both have is the newer one, as its file has it: no path, which only the 3.3.5
    // file has, and a flag at 0 in the newer file is 0. A row one file has is the row of that file.
    {
        Table<GroundEffectDoodadRow> table, alone;
        CHECK(table.Load({ { "stock", stock }, { "modern", modern } }, wins, refused) && refused.empty());
        CHECK(alone.Load({ { "stock", stock } }, wins, refused) && refused.empty());
        const GroundEffectDoodadRow* five = table.Find(5);
        CHECK(table.Rows().size() == 4 && five && table.KindOf(*five) == SourceKind::Modern && five->model == 555 && five->flags == 0 && five->animScale == 1.5f && five->pushScale == 0.5f);
        CHECK(five && std::string_view(five->path).empty());
        // The row that lost the id is whole, and its own.
        const GroundEffectDoodadRow* lost = table.FindOf(SourceKind::Stock, 5);
        CHECK(lost && lost != five && lost->flags == 2 && lost->model == 0 && lost->animScale == 0.0f && std::string_view(lost->path) == "five.m2" && SameMembers(*lost, *alone.Find(5)));
        CHECK(table.Find(9) && table.Find(9)->model == 999 && table.Find(9)->flags == 6 && std::string_view(table.Find(9)->path).empty());
        // Every row of the 3.3.5 file no newer row has the id of: as the file alone gives it.
        for (const GroundEffectDoodadRow& row : alone.Rows()) {
            CHECK(row.id == 5 || (table.Find(row.id) && table.KindOf(*table.Find(row.id)) == SourceKind::Stock && SameMembers(row, *table.Find(row.id))));
        }
        CHECK(table.Sources().size() == 2 && table.Sources()[0].kind == SourceKind::Modern && table.Sources()[1].taken == 2 && table.Sources()[1].doubled == 1);
        TableReport::Totals totals;
        TableReport::Walk(table, &totals);
        CHECK(totals.wrongRows == 0 && totals.badTexts == 0);
    }
    // The 3.3.5 file alone, by the same rule: its rows in its order, the same as without the rule.
    {
        Table<GroundEffectDoodadRow> table, plain;
        CHECK(table.Load({ { "stock", stock } }, wins, refused) && plain.Load({ { "stock", stock } }, {}, refused) && refused.empty());
        CHECK(table.Rows().size() == 3 && table.Shadowed().empty());
        for (size_t row = 0; row < table.Rows().size() && row < plain.Rows().size(); ++row) {
            CHECK(SameMembers(table.Rows()[row], plain.Rows()[row]) && table.KindOf(table.Rows()[row]) == SourceKind::Stock);
        }
    }
    // The newer file alone: its rows, with the values of the row type where the 3.3.5 file would have given one.
    {
        Table<GroundEffectDoodadRow> table;
        CHECK(table.Load({ { "modern", modern } }, wins, refused) && refused.empty());
        CHECK(table.Rows().size() == 2 && table.Find(5)->model == 555 && std::string_view(table.Find(5)->path).empty() && table.Shadowed().empty());
    }
    // No file read: no table.
    {
        Table<GroundEffectDoodadRow> table;
        refused.clear();
        CHECK(!table.Load(std::vector<TableSource>{}, wins, refused) && table.Rows().empty() && refused.empty());
    }
    // A damaged 3.3.5 file: nothing of it reaches a row, the newer rows are whole. A damaged or foreign newer file:
    // the rows of the 3.3.5 file as the file alone gives them.
    {
        std::vector<std::byte> damaged = stock;
        Built::Set32(damaged, 20 + 12 + 4, 0x7FFFFFF0); // the text of the second record
        Table<GroundEffectDoodadRow> table, plain;
        refused.clear();
        CHECK(table.Load({ { "stock", damaged }, { "modern", modern } }, wins, refused) && refused.size() == 1);
        CHECK(table.Rows().size() == 2 && table.Find(5)->model == 555 && std::string_view(table.Find(5)->path).empty() && table.Shadowed().empty() && table.Find(1) == nullptr);
        CHECK(plain.Load({ { "stock", stock } }, {}, refused));
        const std::vector<std::byte> cut(modern.begin(), modern.begin() + static_cast<ptrdiff_t>(modern.size() / 2));
        for (const std::vector<std::byte>& bad : { cut, MakeSkyboxes({ { 5, "label", 7, 77 } }), MakeStock(4, { { 5, "a", 0, 0 } }) }) {
            refused.clear();
            CHECK(table.Load({ { "stock", stock }, { "bad", bad } }, wins, refused) && refused.size() == 1 && table.Rows().size() == 3 && table.Shadowed().empty());
            for (size_t row = 0; row < table.Rows().size() && row < plain.Rows().size(); ++row) {
                CHECK(SameMembers(table.Rows()[row], plain.Rows()[row]));
            }
        }
    }
    // Two records of one id in the 3.3.5 file: the newer row takes from neither, and the id finds the last in that file.
    {
        Table<GroundEffectDoodadRow> table;
        CHECK(table.Load({ { "stock", MakeStock(3, { { 5, "first.m2", 1 }, { 6, "six.m2", 0 }, { 5, "last.m2", 2 } }) }, { "modern", modern } }, wins, refused));
        CHECK(std::string_view(table.Find(5)->path).empty() && table.Find(5)->model == 555 && std::string_view(table.Find(6)->path) == "six.m2");
        // The row that lost the id is the same record: the last one.
        const GroundEffectDoodadRow* lost = table.FindOf(SourceKind::Stock, 5);
        CHECK(lost && std::string_view(lost->path) == "last.m2" && lost->flags == 2 && lost->model == 0);
    }
    // A table where the 3.3.5 file wins mixes nothing.
    {
        Table<GroundEffectDoodadRow> table;
        CHECK(table.Load({ { "stock", stock }, { "modern", modern } }, {}, refused));
        CHECK(table.Find(5)->model == 0 && table.Find(5)->flags == 2 && table.FindOf(SourceKind::Modern, 5)->model == 555 && std::string_view(table.FindOf(SourceKind::Modern, 5)->path).empty());
    }
    // A language and the 3.3.5 file: the row of the language wins, as its file has it like any newer row.
    {
        Table<GroundEffectDoodadRow> table;
        CHECK(table.Load({ { "stock", stock }, { "frFR", MakeDoodads({ { 5, 50, 1, 1.0f } }) }, { "base", modern } }, wins, refused));
        CHECK(table.Rows().size() == 4 && table.Find(5)->model == 50 && std::string_view(table.Find(5)->path).empty() && table.Find(9)->model == 999);
        CHECK(std::string_view(table.FindOf(SourceKind::Stock, 5)->path) == "five.m2");
    }
}

/// The objects a table places on the maps, as the newer file has them: which are props, and who sees them.
void TestPlacedObjects() {
    using enum Built::Store;
    Built::Table spec;
    spec.layoutHash = PlacedObjectRow::LAYOUT.hash;
    // The name, the place, the turn, the id, the map, the display, the flags, the size, the type, the use of the phase, the phase, its group,
    // one more, the properties.
    spec.fields.resize(14);
    spec.fields[0].text = true;
    spec.fields[1].elements = 3;
    spec.fields[2].elements = 4;
    spec.fields[7] = { .store = Common, .defaultValue = FloatBits(1.0f) };
    spec.fields[13].elements = PlacedObjectRow::PROPERTIES;
    spec.sections.resize(1);
    const auto add = [&](uint32_t id, uint32_t type, uint32_t use, uint32_t phase, uint32_t group, uint32_t serverOnly) {
        Built::Row row;
        row.id = id;
        row.values = { {}, { FloatBits(1.5f), FloatBits(-2.0f), FloatBits(3.0f) }, { 0, 0, FloatBits(0.6f), FloatBits(0.8f) }, { id }, { 12 }, { 7 }, { 0 },
            { FloatBits(id == 1 ? 0.7f : 1.0f) }, { type }, { use }, { phase }, { group }, { 0 }, { 0, 0, serverOnly, 1, 0, 0, 0, 0 } };
        row.texts.resize(14);
        row.texts[0] = "a sign";
        spec.sections[0].rows.push_back(row);
    };
    add(1, PlacedObjectRow::TYPE_GENERIC, 0, 0, 0, 0);
    add(2, PlacedObjectRow::TYPE_GENERIC, 0, 40, 0, 0);
    add(3, PlacedObjectRow::TYPE_GENERIC, 1, 40, 0, 0);
    add(4, PlacedObjectRow::TYPE_GENERIC, 2, 40, 0, 0);
    add(5, PlacedObjectRow::TYPE_GENERIC, 0, 0, 50, 1);
    add(6, 10, 0, 0, 0, 0);

    std::vector<ReadReport> refused;
    Table<PlacedObjectRow> table;
    CHECK(table.Load({ { "modern", Built::Make(spec) } }, {}, refused) && refused.empty() && table.Rows().size() == 6);
    if (table.Rows().size() != 6) {
        return;
    }
    const PlacedObjectRow& one = *table.Find(1);
    CHECK(one.position[0] == 1.5f && one.position[1] == -2.0f && one.position[2] == 3.0f && one.rotation[2] == 0.6f && one.rotation[3] == 0.8f);
    CHECK(one.map == 12 && one.display == 7 && one.scale == 0.7f && table.Find(2)->scale == 1.0f && one.properties[3] == 1);
    CHECK(one.IsProp() && !table.Find(5)->IsProp() && !table.Find(6)->IsProp());
    // Outside of all phases, then in the phase of the row.
    CHECK(one.IsSeen(false) && !table.Find(2)->IsSeen(false) && table.Find(3)->IsSeen(false) && table.Find(4)->IsSeen(false) && !table.Find(5)->IsSeen(false));
    CHECK(one.IsSeen(true) && table.Find(2)->IsSeen(true) && table.Find(3)->IsSeen(true) && !table.Find(4)->IsSeen(true) && table.Find(5)->IsSeen(true));
}

// ---- Damaged copies

/// A cut or altered copy of a file.
std::vector<std::byte> Alter(const std::vector<std::byte>& whole, std::mt19937_64& random) {
    static constexpr uint32_t EXTREMES[] = { 0, 1, 0x7F, 0xFF, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF, 0x00FFFFFF, 0x01000000 };
    std::vector<std::byte> bytes = whole;
    const auto below = [&](size_t limit) { return limit == 0 ? 0 : static_cast<size_t>(random() % limit); };
    // Headers are at the start: half of the changes fall there.
    const auto place = [&](size_t room) {
        const size_t limit = bytes.size() > room ? bytes.size() - room + 1 : 1;
        return random() % 2 == 0 ? below(std::min<size_t>(limit, 512)) : below(limit);
    };
    const unsigned changes = 1 + static_cast<unsigned>(random() % 3);
    for (unsigned change = 0; change < changes && !bytes.empty(); ++change) {
        switch (random() % 5) {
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
            default: { // a part taken out
                const size_t at = place(1);
                const size_t size = std::min(bytes.size() - at, 1 + below(64));
                bytes.erase(bytes.begin() + static_cast<ptrdiff_t>(at), bytes.begin() + static_cast<ptrdiff_t>(at + size));
                break;
            }
        }
    }
    return bytes;
}

double PeakMemoryMb() {
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
    return static_cast<double>(memory.PeakWorkingSetSize) / 1048576.0;
}

struct Tally {
    std::atomic<uint64_t> runs{ 0 }, loaded{ 0 }, refusedFiles{ 0 }, sink{ 0 };
};

/// One table read from copies of its files, of which one or two are damaged; what is read is then walked.
template <class Row>
void RunDamaged(const std::vector<TableSource>& whole, const TableRule<Row>& rule, std::mt19937_64& random, Tally& tally) {
    std::vector<TableSource> sources = whole;
    if (sources.empty()) {
        return;
    }
    for (unsigned damaged = 0, count = 1 + static_cast<unsigned>(random() % 2); damaged < count; ++damaged) {
        TableSource& source = sources[random() % sources.size()];
        source.bytes = Alter(source.bytes, random);
    }
    if (random() % 8 == 0) {
        std::swap(sources.front(), sources.back());
    }
    Table<Row> table;
    std::vector<ReadReport> refused;
    TableRule<Row> how = rule;
    how.modernWins = random() % 4 == 0;
    tally.runs += 1;
    if (table.Load(std::move(sources), how, refused)) {
        tally.loaded += 1;
        TableReport::Totals totals;
        tally.sink += TableReport::Walk(table, &totals) + totals.wrongRows;
    }
    tally.refusedFiles += refused.size();
}

void Usage() {
    std::puts(
        "FormatCheck tables <folder> [--locale <four letters>] [--seconds <n>] [--seed <n>] [--threads <n>]\n"
        "    reads from the folder the tables the client holds as rows of its own types: for each one the 3.3.5 file\n"
        "    (<Table>.dbc), the newer file of the language (<locale>\\<Table>.db2) and the newer file (<Table>.db2), as\n"
        "    the client joins them. Prints what each table is made of, then checks the joins on tables made in code,\n"
        "    then reads damaged copies of the files for that many seconds (default 0). Ends with 1 when a file of the\n"
        "    folder was refused or a check failed.");
}

} // namespace

int CommandTables(const std::vector<std::string>& arguments) {
    if (arguments.empty() || arguments[0] == "--help") {
        Usage();
        return arguments.empty() ? 2 : 0;
    }
    const std::filesystem::path folder = arguments[0];
    std::string locale;
    unsigned seconds = 0, threads = std::max(1u, std::thread::hardware_concurrency());
    uint64_t seed = 20261224;
    for (size_t i = 1; i < arguments.size(); ++i) {
        const bool more = i + 1 < arguments.size();
        if (arguments[i] == "--locale" && more) {
            locale = arguments[++i];
        } else if (arguments[i] == "--seconds" && more) {
            seconds = static_cast<unsigned>(std::atoi(arguments[++i].c_str()));
        } else if (arguments[i] == "--seed" && more) {
            seed = std::strtoull(arguments[++i].c_str(), nullptr, 10);
        } else if (arguments[i] == "--threads" && more) {
            threads = std::max(1, std::atoi(arguments[++i].c_str()));
        } else {
            Usage();
            return 2;
        }
    }

    // What the folder gives.
    std::printf("tables of %s, language %s\n", folder.string().c_str(), locale.empty() ? "none" : locale.c_str());
    TableReport::Totals totals;
    EachTable([&]<class Row>(const TableRule<Row>& rule) {
        Table<Row> table;
        std::vector<ReadReport> refused;
        std::vector<TableSource> sources = Sources<Row>(folder, locale);
        if (!sources.empty()) {
            table.Load(std::move(sources), rule, refused);
        }
        TableReport::Print(table, refused, totals);
        totals.wrongRows += StockRowsChanged(folder, table);
    });
    TableReport::PrintTotals(totals);

    // A table with a file for the language: the names a player reads.
    {
        Table<ClassNameRow> table;
        std::vector<ReadReport> refused;
        std::vector<TableSource> sources = Sources<ClassNameRow>(folder, locale);
        const size_t files = sources.size();
        if (files != 0 && table.Load(std::move(sources), {}, refused)) {
            TableReport::Totals names;
            TableReport::Print(table, refused, names);
            std::printf("    read as:");
            for (const ClassNameRow& row : table.Rows()) {
                std::printf(" %u \"%s\"", row.id, row.name);
            }
            std::printf("\n");
            totals.refused += names.refused;
            totals.badTexts += names.badTexts;
            totals.wrongRows += names.wrongRows;
        } else {
            std::printf("ChrClasses: %s\n", files == 0 ? "no file" : "refused");
            for (const ReadReport& report : refused) {
                std::printf("    REFUSED %s\n", report.Text().c_str());
            }
            totals.refused += static_cast<unsigned>(refused.size());
        }
    }

    // What a newer row says of what its 3.3.5 row says, for the tables read from both kinds of file.
    EachTable([&]<class Row>(const TableRule<Row>&) {
        if constexpr (ReadsStock<Row>) {
            std::printf("%s: the newer file %s\n", Row::LAYOUT.name, NewerCoversStock<Row>() ? "gives every member the 3.3.5 file gives" : "has no column for some members the 3.3.5 file gives; a newer row keeps them empty");
        }
    });

    std::printf("joins on tables made in code\n");
    TestJoins();
    TestNewerWins();
    TestPlacedObjects();
    std::printf("    %d checks failed\n", s_failed);

    if (seconds != 0) {
        Tally tally;
        std::atomic<bool> stop{ false };
        std::vector<std::thread> workers;
        // The files once, for all threads; the tables made in code as well, small, so that a change falls on a count.
        const std::vector<TableSource> builtSkyboxes = { { "stock", MakeStock(3, { { 1, "sky\\one.m2", 0 }, { 5, "two", 2 }, { 3, "", 1 } }) }, { "modern", MakeSkyboxes({ { 5, "label", 7, 77 }, { 9, "nine", 0, 99 } }) } };
        const std::vector<TableSource> builtLights = { { "stock", MakeStock(15, { { 1, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 12, 13, 0, 0, 0, 0, 0, 0 }, { 2, 1, 36.0f, 72.0f, 108.0f, 360.0f, 720.0f, 14, 0, 0, 0, 0, 0, 0, 0 } }) },
                                                       { "modern", MakeLights({ { 100, 1 }, { 101, 2863 }, { 2, 2863 }, { 102, 2863 } }) } };
        for (unsigned thread = 0; thread < threads; ++thread) {
            workers.emplace_back([&, thread] {
                std::mt19937_64 random(seed + thread * 7919);
                while (!stop.load(std::memory_order_relaxed)) {
                    EachTable([&]<class Row>(const TableRule<Row>& rule) { RunDamaged<Row>(Sources<Row>(folder, locale), rule, random, tally); });
                    RunDamaged<ClassNameRow>(Sources<ClassNameRow>(folder, locale), {}, random, tally);
                    for (unsigned i = 0; i < 64; ++i) {
                        RunDamaged<LightSkyboxRow>(builtSkyboxes, {}, random, tally);
                        RunDamaged<LightRow>(builtLights, TableRules::Light(), random, tally);
                    }
                }
            });
        }
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
        while (std::chrono::steady_clock::now() < end) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        stop = true;
        for (std::thread& worker : workers) {
            worker.join();
        }
        std::printf("damaged copies: %u threads, %u seconds, seed %llu: %llu loads without a fault, %llu gave a table, %llu files refused; most memory in use %.0f MB (check %llu)\n", threads, seconds,
                    static_cast<unsigned long long>(seed), static_cast<unsigned long long>(tally.runs.load()), static_cast<unsigned long long>(tally.loaded.load()),
                    static_cast<unsigned long long>(tally.refusedFiles.load()), PeakMemoryMb(), static_cast<unsigned long long>(tally.sink.load() & 0xFFFF));
    }
    return totals.refused != 0 || totals.wrongRows != 0 || totals.badTexts != 0 || s_failed != 0 ? 1 : 0;
}
