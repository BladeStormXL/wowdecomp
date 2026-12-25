#include "game/data/tables/ClientTables.h"
#include <algorithm>
#include <cstring>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"
#include "game/data/tables/TableRules.h"

// See ClientTables.h.

Formats::Table<LightRow> g_lightTable;
Formats::Table<LightParamsRow> g_lightParamsTable;
Formats::Table<LightDataRow> g_lightDataTable;
Formats::Table<LightSkyboxRow> g_lightSkyboxTable;
Formats::Table<LiquidTypeRow> g_liquidTypeTable;
Formats::Table<LiquidObjectRow> g_liquidObjectTable;
Formats::Table<LiquidMaterialRow> g_liquidMaterialTable;
Formats::Table<GroundEffectTextureRow> g_groundEffectTextureTable;
Formats::Table<GroundEffectDoodadRow> g_groundEffectDoodadTable;
Formats::Table<CreatureModelRow> g_creatureModelTable;
Formats::Table<CreatureDisplayRow> g_creatureDisplayTable;
Formats::Table<CreatureDisplayGeosetRow> g_creatureDisplayGeosetTable;
Formats::Table<SpellVisualRow> g_spellVisualTable;
Formats::Table<SpellVisualKitRow> g_spellVisualKitTable;
Formats::Table<SpellVisualKitModelAttachRow> g_spellVisualKitModelAttachTable;
Formats::Table<SpellVisualEffectNameRow> g_spellVisualEffectNameTable;
Formats::Table<SpellVisualEventRow> g_spellVisualEventTable;
Formats::Table<SpellVisualKitEffectRow> g_spellVisualKitEffectTable;
Formats::Table<SpellVisualMissileRow> g_spellVisualMissileTable;
Formats::Table<SpellVisualAnimRow> g_spellVisualAnimTable;
Formats::Table<SpellProceduralEffectRow> g_spellProceduralEffectTable;
Formats::Table<SoundKitRow> g_soundKitTable;
Formats::Table<SoundKitEntryRow> g_soundKitEntryTable;

namespace {

bool ReadWhole(const std::string& name, std::vector<std::byte>& bytes) {
    SFileImpl* file = nullptr;

    if (!SFileOpenFile(name.c_str(), &file)) {
        return false;
    }

    bytes.resize(SFileGetFileSize(file, nullptr));
    const bool read = bytes.empty() || SFileReadFile(file, bytes.data(), static_cast<uint32_t>(bytes.size()), nullptr, nullptr, 0);
    SFileCloseFile(file);
    return read;
}

/** The first of the two folders of the newer files that holds the file. */
void AddNewer(const std::string& file, std::vector<Formats::TableSource>& sources) {
    for (const char* folder : { "DB2FilesClient\\", "DBFilesClient\\" }) {
        Formats::TableSource source;
        source.file = folder + file;

        if (ReadWhole(source.file, source.bytes)) {
            sources.push_back(std::move(source));
            return;
        }
    }
}

/**
 * @param needsStock    the client stops when the 3.3.5 file of the table gave no row, as it did when it could not read it
 */
template <class Row>
void LoadTable(Formats::Table<Row>& table, const std::string& locale, bool needsStock = false, const Formats::TableRule<Row>& rule = TableRules::NewerWins<Row>()) {
    std::vector<Formats::TableSource> sources = ClientTables::ReadSources(Row::LAYOUT.name, Formats::ReadsStock<Row>, locale);
    std::vector<Formats::ReadReport> refused;
    table = Formats::Table<Row>();

    if (!sources.empty()) {
        table.Load(std::move(sources), rule, refused);
    }

    for (const Formats::ReadReport& report : refused) {
        ConsoleWriteA("Table refused: %s", ERROR_COLOR, report.Text().c_str());
    }

    for (const Formats::SourceCount& source : table.Sources()) {
        if (source.keptBack) {
            ConsoleWriteA("Table read in part: %s: %u rows are in parts of the file the client has no key for", WARNING_COLOR, source.file.c_str(), source.keptBack);
        }
    }

    if (needsStock) {
        const std::span<const Formats::SourceCount> counts = table.Sources();
        const bool read = std::any_of(counts.begin(), counts.end(), [](const Formats::SourceCount& count) { return count.kind == Formats::SourceKind::Stock && count.read; });

        if (!read) {
            SErrDisplayAppFatalCustom(0x85100079, "Unable to open DBFilesClient\\%s.dbc%s%s", Row::LAYOUT.name, refused.empty() ? "" : ": ", refused.empty() ? "" : refused[0].reason.c_str());
        }
    }
}

/**
 * A table the client reads only where the data has its newer file: the newer row then wins an id both files have.
 * Without a newer file the table stays empty, and its 3.3.5 file is not read here.
 */
template <class Row>
void LoadWhereNewer(Formats::Table<Row>& table, const std::string& locale) {
    table = Formats::Table<Row>();

    if (!ClientTables::ReadSources(Row::LAYOUT.name, false, locale).empty()) {
        LoadTable(table, locale, false, TableRules::NewerWins<Row>());
    }
}

} // namespace

std::vector<Formats::TableSource> ClientTables::ReadSources(const char* table, bool stock, const std::string& locale) {
    std::vector<Formats::TableSource> sources;

    if (stock) {
        Formats::TableSource source;
        source.file = std::string("DBFilesClient\\") + table + ".dbc";

        if (ReadWhole(source.file, source.bytes)) {
            sources.push_back(std::move(source));
        }
    }

    if (!locale.empty()) {
        AddNewer(locale + "\\" + table + ".db2", sources);
    }

    AddNewer(std::string(table) + ".db2", sources);
    return sources;
}

std::string ClientTables::Locale() {
    const CVar* locale = CVar::Lookup("locale");
    const char* name = locale ? locale->m_stringValue.m_str : nullptr;
    return name && strlen(name) == 4 && strcmp(name, "****") ? name : "";
}

void ClientTables::Load() {
    const std::string locale = Locale();
    LoadTable(g_lightTable, locale, true, TableRules::Light());
    LoadTable(g_lightParamsTable, locale, true);
    LoadTable(g_lightDataTable, locale);
    LoadTable(g_lightSkyboxTable, locale, true);
    LoadTable(g_liquidTypeTable, locale);
    LoadTable(g_liquidObjectTable, locale);
    LoadTable(g_liquidMaterialTable, locale);
    LoadTable(g_groundEffectTextureTable, locale);
    LoadTable(g_groundEffectDoodadTable, locale);
    LoadWhereNewer(g_creatureModelTable, locale);
    LoadWhereNewer(g_creatureDisplayTable, locale);
    LoadTable(g_creatureDisplayGeosetTable, locale);
    // The newer visuals of spells, from their newer files alone. Without SpellVisual.db2 no spell names a newer
    // visual, and none of the others is read.
    LoadTable(g_spellVisualTable, locale, false, {});
    g_spellVisualKitTable = {};
    g_spellVisualKitModelAttachTable = {};
    g_spellVisualEffectNameTable = {};
    g_spellVisualEventTable = {};
    g_spellVisualKitEffectTable = {};
    g_spellVisualMissileTable = {};
    g_spellVisualAnimTable = {};
    g_spellProceduralEffectTable = {};
    g_soundKitTable = {};
    g_soundKitEntryTable = {};

    if (!g_spellVisualTable.Rows().empty()) {
        LoadTable(g_spellVisualKitTable, locale, false, {});
        LoadTable(g_spellVisualKitModelAttachTable, locale, false, {});
        LoadTable(g_spellVisualEffectNameTable, locale, false, {});
        LoadTable(g_spellVisualEventTable, locale, false, {});
        LoadTable(g_spellVisualKitEffectTable, locale, false, {});
        LoadTable(g_spellVisualMissileTable, locale, false, {});
        LoadTable(g_spellVisualAnimTable, locale, false, {});
        LoadTable(g_spellProceduralEffectTable, locale, false, {});
        LoadTable(g_soundKitTable, locale, false, {});
        LoadTable(g_soundKitEntryTable, locale, false, {});
    }
}

