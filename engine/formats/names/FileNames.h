#ifndef ENGINE_FORMATS_NAMES_FILENAMES_H
#define ENGINE_FORMATS_NAMES_FILENAMES_H

#include "engine/formats/tables/Table.h"

#include <array>
#include <cstddef>
#include <memory>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <vector>

namespace Formats {

/// A row of ModelFilePath, TextureFilePath or SoundFilePath: the three tables have the same two columns.
struct FilePathRow {
    static constexpr TableLayout LAYOUT = { "FilePath", 0 };
    uint32_t id;
    const char* path;

    static std::span<const RowColumn> Columns() {
        static constexpr RowColumn COLUMNS[] = {
            { offsetof(FilePathRow, id), COLUMN_ID, 1, ColumnKind::U32 },
            { offsetof(FilePathRow, path), 1, 1, ColumnKind::Text },
        };
        return COLUMNS;
    }
};

/**
 * The name of a file by its FileDataID. The names come from the tables ModelFilePath, TextureFilePath and
 * SoundFilePath of the data, then from those of a map's own folder; a later table wins, and a name once given stays
 * valid for the session. Find is safe from several threads, also while a table is added.
 */
class FileNames {
    public:
    /// The tables of names, without folder or extension.
    static constexpr std::array<const char*, 3> TABLES = { "ModelFilePath", "TextureFilePath", "SoundFilePath" };

    /// Where a table of names is looked for, in order; the first file that exists is the one to add. An empty map: the
    /// tables of the data as a whole. Else the tables of that map, to add after them.
    static std::array<std::string, 2> Candidates(std::string_view table, std::string_view map = {});

    /// Adds the rows of one table. False when the file is refused: nothing is added then.
    bool Add(std::vector<std::byte> file, std::string_view table, std::string& fault);
    /// Adds one name, as a table would.
    void Add(uint32_t id, std::string_view path);

    /// The name, or an empty text when no table names the file.
    std::string_view Find(uint32_t id) const;
    /// The name, or `fdid\<id>.<extension>` for a file no table names.
    std::string Name(uint32_t id, std::string_view extension) const;
    static std::string Fallback(uint32_t id, std::string_view extension);

    size_t Count() const;

    private:
    struct Entry {
        uint32_t id;
        uint32_t length;
        const char* text;
    };

    void Merge(std::vector<Entry>& added);

    mutable std::shared_mutex m_lock;
    std::vector<Entry> m_entries;                     // sorted by id
    std::vector<std::unique_ptr<std::string>> m_text; // one block a table, never freed: a name given stays valid
};

} // namespace Formats

#endif
