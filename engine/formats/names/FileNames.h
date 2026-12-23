#ifndef ENGINE_FORMATS_NAMES_FILENAMES_H
#define ENGINE_FORMATS_NAMES_FILENAMES_H

#include "engine/formats/tables/Table.h"

#include <array>
#include <cstddef>
#include <memory>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_set>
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
 * valid for the session: the texts are kept until the names themselves go. Find is safe from several threads, also
 * while names are added.
 */
class FileNames {
    public:
    /// The tables of names, without folder or extension.
    static constexpr std::array<const char*, 3> TABLES = { "ModelFilePath", "TextureFilePath", "SoundFilePath" };
    /// A path longer than this is no path of the game: its row is left out, and counted.
    static constexpr size_t LONGEST_PATH = 1024;

    /// Where a table of names is looked for, in order; the first file that exists is the one to add. An empty map: the
    /// tables of the data as a whole. Else the tables of that map, to add after them.
    static std::array<std::string, 2> Candidates(std::string_view table, std::string_view map = {});

    /// Adds the rows of one table. False when the file is refused: nothing is added then. The file is kept as it is
    /// and the names point into it, so a table costs its own size whatever its rows say. A text is kept once: a table
    /// that brings no text the names do not already keep is freed at once, also when it changes which id has which
    /// name. A file that brings one new text is kept whole.
    bool Add(std::vector<std::byte> file, std::string_view table, ReadReport& report);
    /// Adds one name, as a table would. A name that is already the one of the id costs nothing.
    void Add(uint32_t id, std::string_view path);
    /// Adds many names at once: one pass over the list instead of one for each name.
    void Add(std::span<const std::pair<uint32_t, std::string_view>> names);

    /// The name, or an empty text when no table names the file.
    std::string_view Find(uint32_t id) const;
    /// The name, or `fdid\<id>.<extension>` for a file no table names.
    std::string Name(uint32_t id, std::string_view extension) const;
    static std::string Fallback(uint32_t id, std::string_view extension);

    size_t Count() const;
    /// Rows left out because their path was empty or longer than LONGEST_PATH.
    size_t LeftOut() const;

    private:
    struct Entry {
        uint32_t id;
        uint32_t length;
        const char* text;
    };

    /// Merges into the list the names of `added` that it does not have yet, and gives them in `taken` when asked.
    void Merge(std::vector<Entry>& added, std::vector<Entry>* taken);
    const char* Keep(std::string_view text);

    mutable std::shared_mutex m_lock;
    std::vector<Entry> m_entries;                 // sorted by id
    std::vector<std::vector<std::byte>> m_tables; // the files of the tables that gave a name
    std::vector<std::vector<char>> m_pages;       // the names added one by one, page by page
    std::unordered_set<std::string_view> m_known; // every text kept, in a file or in a page: a text is kept once
    size_t m_pageUsed = 0;
    size_t m_leftOut = 0;
};

} // namespace Formats

#endif
