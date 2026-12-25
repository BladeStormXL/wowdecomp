#include "Commands.h"
#include "Files.h"

#include "engine/formats/tables/PackedTable.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <numeric>

using namespace Formats;

int CommandDump(const std::vector<std::string>& arguments) {
    std::string path;
    std::vector<uint32_t> textFields;
    bool withTexts = false;
    bool fields = false;
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (arguments[i] == "--fields") {
            fields = true;
        } else if (arguments[i] == "--text" && i + 1 < arguments.size()) {
            withTexts = true;
            const std::string& list = arguments[++i];
            for (size_t at = 0; at < list.size();) {
                size_t end = list.find(',', at);
                end = end == std::string::npos ? list.size() : end;
                if (end > at) {
                    textFields.push_back(static_cast<uint32_t>(std::strtoul(list.substr(at, end - at).c_str(), nullptr, 10)));
                }
                at = end + 1;
            }
        } else {
            path = arguments[i];
        }
    }
    std::vector<std::byte> bytes;
    if (path.empty() || !ReadFile(path, bytes)) {
        std::fprintf(stderr, "FormatCheck: cannot read %s\n", path.c_str());
        return 2;
    }
    const std::string name = std::filesystem::path(path).stem().string();
    ReadReport fault;
    fault.file = path;

    // First by number, to learn the fields of the file; then, when texts are named, with a layout that names them.
    PackedTable table;
    if (!table.Open(bytes, { name, {}, {} }, fault)) {
        std::fprintf(stderr, "FormatCheck: %s\n", fault.Text().c_str());
        return 1;
    }
    std::vector<std::string> names;
    std::vector<TableColumn> columns;
    if (withTexts) {
        names.resize(table.Fields());
        for (uint32_t field = 0; field < table.Fields(); ++field) {
            names[field] = std::to_string(field);
            const bool text = std::find(textFields.begin(), textFields.end(), field) != textFields.end();
            const uint32_t words = table.ElementBits(field) == 64 ? table.Elements(field) * 2 : table.Elements(field);
            columns.push_back({ names[field], static_cast<int32_t>(field), static_cast<uint16_t>(words), text ? ColumnKind::Text : ColumnKind::U32 });
        }
        if (!table.Open(std::move(bytes), { name, {}, columns }, fault)) {
            std::fprintf(stderr, "FormatCheck: %s\n", fault.Text().c_str());
            return 1;
        }
    }
    if (fields) {
        std::printf("%s %s layout 0x%08X: %u rows, %u fields%s\n", name.c_str(), table.Format(), table.LayoutHash(), table.Rows(), table.Fields(), table.HasParents() ? ", with parents" : "");
        for (uint32_t field = 0; field < table.Fields(); ++field) {
            std::printf("field %u: %u x %u bits%s\n", field, table.Elements(field), table.ElementBits(field), table.FileSigned(field) ? ", signed" : "");
        }
        return 0;
    }
    if (!table.FieldsReadable()) {
        std::fprintf(stderr, "FormatCheck: %s holds its texts inside the rows: name its text fields with --text (none: --text \"\")\n", name.c_str());
    }

    std::vector<uint32_t> order(table.Rows());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return table.Id(a) < table.Id(b); });
    std::string line;
    for (const uint32_t row : order) {
        line = std::to_string(table.Id(row)) + "\t" + std::to_string(table.Parent(row));
        for (uint32_t field = 0; table.FieldsReadable() && field < table.Fields(); ++field) {
            line += '\t';
            const bool text = std::find(textFields.begin(), textFields.end(), field) != textFields.end();
            for (uint32_t element = 0; element < table.Elements(field); ++element) {
                line += element ? "," : "";
                std::string_view value;
                if (text && table.TextAt(row, field, element, value)) {
                    line += value;
                } else {
                    line += std::to_string(table.Raw(row, field, element));
                }
            }
        }
        std::puts(line.c_str());
    }
    return 0;
}
