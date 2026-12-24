#include "tools/render-bench/Tables.h"
#include <cstdio>
#include <filesystem>
#include <string>
#include "game/data/tables/ClientTables.h"
#include "tools/format-check/TableReport.h"

// See Tables.h.

namespace {

/** The refused files are in the console of the client; here a file that was not read counts as one. */
template <class Row>
bool Report(const Formats::Table<Row>& table, const std::string& locale, const char* folder, TableReport::Totals& totals) {
    bool written = true;
    TableReport::Print(table, {}, totals);

    for (const Formats::SourceCount& source : table.Sources()) {
        totals.refused += source.read ? 0 : 1;
    }

    if (!folder[0]) {
        return true;
    }

    for (const Formats::TableSource& source : ClientTables::ReadSources(Row::LAYOUT.name, Formats::ReadsStock<Row>, locale)) {
        const std::filesystem::path path = std::filesystem::path(folder) / source.file;
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        FILE* file = fopen(path.string().c_str(), "wb");

        if (!file) {
            written = false;
            continue;
        }

        written = fwrite(source.bytes.data(), 1, source.bytes.size(), file) == source.bytes.size() && written;
        fclose(file);
    }

    return written;
}

} // namespace

bool TablesReport(const char* folder) {
    const std::string locale = ClientTables::Locale();
    TableReport::Totals totals;
    bool written = true;
    printf("tables of the client, language %s\n", locale.empty() ? "none" : locale.c_str());
    written = Report(g_lightTable, locale, folder, totals) && written;
    written = Report(g_lightParamsTable, locale, folder, totals) && written;
    written = Report(g_lightDataTable, locale, folder, totals) && written;
    written = Report(g_lightSkyboxTable, locale, folder, totals) && written;
    written = Report(g_liquidTypeTable, locale, folder, totals) && written;
    written = Report(g_liquidObjectTable, locale, folder, totals) && written;
    written = Report(g_liquidMaterialTable, locale, folder, totals) && written;
    written = Report(g_groundEffectTextureTable, locale, folder, totals) && written;
    written = Report(g_groundEffectDoodadTable, locale, folder, totals) && written;
    TableReport::PrintTotals(totals);
    return written && totals.refused == 0 && totals.badTexts == 0 && totals.wrongRows == 0;
}
