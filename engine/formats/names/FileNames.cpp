#include "engine/formats/names/FileNames.h"

#include <algorithm>
#include <mutex>

namespace Formats {

std::array<std::string, 2> FileNames::Candidates(std::string_view table, std::string_view map) {
    std::string folder;
    if (!map.empty()) {
        folder = "World\\Maps\\" + std::string(map) + "\\";
    }
    const std::string file = std::string(table) + ".db2";
    return { folder + "DB2FilesClient\\" + file, folder + "DBFilesClient\\" + file };
}

bool FileNames::Add(std::vector<std::byte> file, std::string_view table, std::string& fault) {
    static constexpr TableColumn COLUMNS[] = { { "id", COLUMN_ID, 1, ColumnKind::U32 }, { "path", 1, 1, ColumnKind::Text } };
    PackedTable packed;
    if (!packed.Open(std::move(file), { table, FilePathRow::LAYOUT.hash, COLUMNS }, fault)) {
        return false;
    }
    if (packed.Fields() != 2) {
        fault = std::string(table) + ": a table of names has an id and a path, and this file has " + std::to_string(packed.Fields()) + " fields";
        return false;
    }
    auto block = std::make_unique<std::string>();
    std::vector<std::pair<uint32_t, std::pair<size_t, size_t>>> places;
    for (uint32_t row = 0; row < packed.Rows(); ++row) {
        const std::string_view path = packed.ReadText(row, 1);
        places.push_back({ packed.Id(row), { block->size(), path.size() } });
        block->append(path);
        block->push_back('\0');
    }
    std::vector<Entry> added;
    added.reserve(places.size());
    for (const auto& [id, place] : places) {
        added.push_back({ id, static_cast<uint32_t>(place.second), block->data() + place.first });
    }
    const std::unique_lock lock(this->m_lock);
    this->m_text.push_back(std::move(block));
    this->Merge(added);
    return true;
}

void FileNames::Add(uint32_t id, std::string_view path) {
    auto block = std::make_unique<std::string>(path);
    std::vector<Entry> added = { { id, static_cast<uint32_t>(path.size()), block->c_str() } };
    const std::unique_lock lock(this->m_lock);
    this->m_text.push_back(std::move(block));
    this->Merge(added);
}

void FileNames::Merge(std::vector<Entry>& added) {
    // A stable sort, and the new rows after the old ones: of the rows of one id, the last is the latest. It is kept.
    const size_t before = this->m_entries.size();
    this->m_entries.insert(this->m_entries.end(), added.begin(), added.end());
    std::stable_sort(this->m_entries.begin() + static_cast<ptrdiff_t>(before), this->m_entries.end(), [](const Entry& a, const Entry& b) { return a.id < b.id; });
    std::inplace_merge(this->m_entries.begin(), this->m_entries.begin() + static_cast<ptrdiff_t>(before), this->m_entries.end(), [](const Entry& a, const Entry& b) { return a.id < b.id; });
    size_t kept = 0;
    for (size_t i = 0; i < this->m_entries.size(); ++i) {
        if (i + 1 < this->m_entries.size() && this->m_entries[i + 1].id == this->m_entries[i].id) {
            continue;
        }
        this->m_entries[kept++] = this->m_entries[i];
    }
    this->m_entries.resize(kept);
}

std::string_view FileNames::Find(uint32_t id) const {
    const std::shared_lock lock(this->m_lock);
    const auto found = std::lower_bound(this->m_entries.begin(), this->m_entries.end(), id, [](const Entry& entry, uint32_t value) { return entry.id < value; });
    if (found == this->m_entries.end() || found->id != id) {
        return {};
    }
    return std::string_view(found->text, found->length);
}

std::string FileNames::Name(uint32_t id, std::string_view extension) const {
    const std::string_view found = this->Find(id);
    return found.empty() ? Fallback(id, extension) : std::string(found);
}

std::string FileNames::Fallback(uint32_t id, std::string_view extension) {
    return "fdid\\" + std::to_string(id) + "." + std::string(extension);
}

size_t FileNames::Count() const {
    const std::shared_lock lock(this->m_lock);
    return this->m_entries.size();
}

} // namespace Formats
