#include "game/data/db2/ClientTables.h"
#include <algorithm>
#include <cstring>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"
#include "game/data/db2/TableRules.h"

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
Formats::Table<PlacedObjectRow> g_placedObjectTable;
Formats::Table<PlacedObjectDisplayRow> g_placedObjectDisplayTable;
Formats::Table<CreatureModelRow> g_creatureModelTable;
Formats::Table<CreatureDisplayRow> g_creatureDisplayTable;
Formats::Table<CreatureDisplayGeosetRow> g_creatureDisplayGeosetTable;
Formats::Table<CreatureExtraRow> g_creatureExtraTable;
Formats::Table<AnimationRow> g_animationTable;
Formats::Table<EmoteRow> g_emoteTable;
Formats::Table<CharacterModelRow> g_characterModelTable;
Formats::Table<CharacterRaceModelRow> g_characterRaceModelTable;
Formats::Table<CharacterLayerRow> g_characterLayerTable;
Formats::Table<CharacterLayoutRow> g_characterLayoutTable;
Formats::Table<CharacterRectangleRow> g_characterRectangleTable;
Formats::Table<CharacterOptionRow> g_characterOptionTable;
Formats::Table<CharacterChoiceRow> g_characterChoiceTable;
Formats::Table<CharacterElementRow> g_characterElementTable;
Formats::Table<CharacterGeosetRow> g_characterGeosetTable;
Formats::Table<CharacterMaterialRow> g_characterMaterialTable;
Formats::Table<CharacterRequirementRow> g_characterRequirementTable;
Formats::Table<CharacterRequiredChoiceRow> g_characterRequiredChoiceTable;
Formats::Table<CharacterConversionRow> g_characterConversionTable;
Formats::Table<CharacterBoneSetRow> g_characterBoneSetTable;
Formats::Table<CharacterSkinnedModelRow> g_characterSkinnedModelTable;
Formats::Table<CharacterBodyRow> g_characterBodyTable;
Formats::Table<CharacterItemGeosetRow> g_characterItemGeosetTable;
Formats::Table<CreatureChoiceRow> g_creatureChoiceTable;
Formats::Table<CreatureItemRow> g_creatureItemTable;
Formats::Table<HelmetGeosetRow> g_helmetGeosetTable;
Formats::Table<TextureFileRow> g_textureFileTable;
Formats::Table<ItemDisplayRow> g_itemDisplayTable;
Formats::Table<ItemBodyTextureRow> g_itemBodyTextureTable;
Formats::Table<ItemModelTextureRow> g_itemModelTextureTable;
Formats::Table<ItemModelWearerRow> g_itemModelWearerTable;
Formats::Table<ItemTextureWearerRow> g_itemTextureWearerTable;
Formats::Table<ModelFileRow> g_modelFileTable;
Formats::Table<ItemAppearanceRow> g_itemAppearanceTable;
Formats::Table<ItemModifiedAppearanceRow> g_itemModifiedAppearanceTable;
Formats::Table<ItemRaceRow> g_itemRaceTable;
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
    LoadTable(g_placedObjectTable, locale, false, {});
    LoadTable(g_placedObjectDisplayTable, locale, false, {});
    LoadTable(g_creatureModelTable, locale, true, TableRules::NewerWins<CreatureModelRow>());
    LoadTable(g_creatureDisplayTable, locale, true, TableRules::NewerWins<CreatureDisplayRow>());
    LoadTable(g_creatureDisplayGeosetTable, locale);
    LoadTable(g_creatureExtraTable, locale);
    LoadTable(g_animationTable, locale, true);
    LoadTable(g_emoteTable, locale, true);
    // The looks of characters, from their newer files alone. Without ChrModel.db2 no character has a newer model, and
    // none of the others is read.
    LoadTable(g_characterModelTable, locale, false, {});
    g_characterRaceModelTable = {};
    g_characterLayerTable = {};
    g_characterLayoutTable = {};
    g_characterRectangleTable = {};
    g_characterOptionTable = {};
    g_characterChoiceTable = {};
    g_characterElementTable = {};
    g_characterGeosetTable = {};
    g_characterMaterialTable = {};
    g_characterRequirementTable = {};
    g_characterRequiredChoiceTable = {};
    g_characterConversionTable = {};
    g_characterBoneSetTable = {};
    g_characterSkinnedModelTable = {};
    g_characterBodyTable = {};
    g_characterItemGeosetTable = {};
    g_creatureChoiceTable = {};
    g_creatureItemTable = {};
    g_helmetGeosetTable = {};
    g_textureFileTable = {};
    g_itemDisplayTable = {};
    g_itemBodyTextureTable = {};
    g_itemModelTextureTable = {};
    g_itemModelWearerTable = {};
    g_itemTextureWearerTable = {};
    g_modelFileTable = {};
    g_itemAppearanceTable = {};
    g_itemModifiedAppearanceTable = {};
    g_itemRaceTable = {};

    if (!g_characterModelTable.Rows().empty()) {
        LoadTable(g_characterRaceModelTable, locale, false, {});
        LoadTable(g_characterLayerTable, locale, false, {});
        LoadTable(g_characterLayoutTable, locale, false, {});
        LoadTable(g_characterRectangleTable, locale, false, {});
        LoadTable(g_characterOptionTable, locale, false, {});
        LoadTable(g_characterChoiceTable, locale, false, {});
        LoadTable(g_characterElementTable, locale, false, {});
        LoadTable(g_characterGeosetTable, locale, false, {});
        LoadTable(g_characterMaterialTable, locale, false, {});
        LoadTable(g_characterRequirementTable, locale, false, {});
        LoadTable(g_characterRequiredChoiceTable, locale, false, {});
        LoadTable(g_characterConversionTable, locale, false, {});
        LoadTable(g_characterBoneSetTable, locale, false, {});
        LoadTable(g_characterSkinnedModelTable, locale, false, {});
        LoadTable(g_characterBodyTable, locale, false, {});
        LoadTable(g_characterItemGeosetTable, locale, false, {});
        LoadTable(g_creatureChoiceTable, locale, false, {});
        LoadTable(g_helmetGeosetTable, locale, false, {});
        LoadTable(g_textureFileTable, locale, false, {});
        // What they wear, from the newer files alone.
        LoadTable(g_itemDisplayTable, locale, false, {});

        if (!g_itemDisplayTable.Rows().empty()) {
            LoadTable(g_creatureItemTable, locale, false, {});
            LoadTable(g_itemBodyTextureTable, locale, false, {});
            LoadTable(g_itemModelTextureTable, locale, false, {});
            LoadTable(g_itemModelWearerTable, locale, false, {});
            LoadTable(g_itemTextureWearerTable, locale, false, {});
            LoadTable(g_modelFileTable, locale, false, {});
            LoadTable(g_itemAppearanceTable, locale, false, {});
            LoadTable(g_itemModifiedAppearanceTable, locale, false, {});
            LoadTable(g_itemRaceTable, locale, false, {});
        }
    }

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

