#include "engine/formats/tables/PackedTable.h"

#include <algorithm>
#include <cstdio>

namespace Formats {

namespace {

constexpr uint32_t MAGIC_WDC1 = 0x31434457;
constexpr uint32_t MAGIC_WDC5 = 0x35434457;
constexpr size_t WDC1_HEADER_SIZE = 84;
constexpr size_t WDC5_HEADER_SIZE = 204;
constexpr size_t WDC5_SECTION_HEADER_SIZE = 40;
constexpr size_t FIELD_STRUCTURE_SIZE = 4;
constexpr size_t FIELD_INFO_SIZE = 24;
constexpr size_t OFFSET_MAP_ENTRY_SIZE = 6;
constexpr size_t COPY_ENTRY_SIZE = 8;
constexpr size_t RELATIONSHIP_HEADER_SIZE = 12;
constexpr size_t RELATIONSHIP_ENTRY_SIZE = 8;

constexpr uint16_t FLAG_OFFSET_MAP = 0x01;
constexpr uint16_t FLAG_SECONDARY_KEYS = 0x02;
constexpr uint16_t FLAG_ID_LIST = 0x04;
/// Says that rows are packed, which the description of each field says again: nothing to read from it.
constexpr uint16_t FLAG_PACKED = 0x10;

/// The bytes a sparse row may end with after its last field: rows are padded to their widest field.
constexpr uint32_t SPARSE_ROW_PADDING = 7;

/// What the start of a text is when the field names none: the text is then empty.
constexpr size_t NO_TEXT = ~size_t{ 0 };

std::string Hex(uint64_t value) {
    char text[24];
    std::snprintf(text, sizeof(text), "0x%llX", static_cast<unsigned long long>(value));
    return text;
}

/// One section as both formats describe it, every place as a file offset.
struct SectionPlan {
    uint64_t key = 0;
    uint64_t recordsAt = 0;
    uint64_t recordCount = 0;
    uint64_t stringsSize = 0;
    uint64_t variableEnd = 0; // sparse: where the rows end
    uint64_t idListAt = 0;
    uint64_t idCount = 0;
    uint64_t copiesAt = 0;
    uint64_t copyCount = 0;
    uint64_t mapAt = 0;
    uint64_t mapCount = 0;
    uint64_t mapIdsAt = 0;
    bool mapByRange = false; // WDC1: one entry for each id from the lowest to the highest
    uint64_t relationshipAt = 0;
    uint64_t relationshipSize = 0;
    uint64_t headerAt = 0; // where the file describes the section
};

} // namespace

struct PackedTable::Header {
    uint32_t recordCount = 0;
    uint32_t fieldCount = 0;
    uint32_t recordSize = 0;
    uint32_t stringTableSize = 0;
    uint32_t tableHash = 0;
    uint32_t layoutHash = 0;
    uint32_t minId = 0;
    uint32_t maxId = 0;
    uint16_t flags = 0;
    uint16_t idIndex = 0;
    uint32_t totalFieldCount = 0;
    uint32_t fieldInfoSize = 0;
    uint32_t commonSize = 0;
    uint32_t palletSize = 0;
    uint64_t fieldsAt = 0;
    uint64_t fieldInfoAt = 0;
    uint64_t palletAt = 0;
    uint64_t commonAt = 0;
    std::vector<SectionPlan> sections;
};

bool PackedTable::Fail(ReadReport& fault, const std::string& reason, uint64_t place) const {
    return fault.Refuse(this->m_name + ": " + reason, place);
}

std::vector<std::byte> PackedTable::Release() {
    std::vector<std::byte> file = std::move(this->m_file);
    *this = PackedTable();
    return file;
}

bool PackedTable::Open(std::vector<std::byte> file, const TableOpen& how, ReadReport& fault) {
    // The name may be the one this table holds: it is copied before the table is cleared.
    std::string name(how.name);
    *this = PackedTable();
    this->m_name = name;
    if (this->ReadFile(std::move(file), how, fault)) {
        return true;
    }
    // A refused file leaves nothing behind: the table has no row, and asking it is as safe as asking an empty one.
    *this = PackedTable();
    this->m_name = std::move(name);
    return false;
}

bool PackedTable::ReadFile(std::vector<std::byte> file, const TableOpen& how, ReadReport& fault) {
    this->m_file = std::move(file);
    const Bytes bytes = this->File();
    const size_t size = bytes.size();
    if (size < 4) {
        return this->Fail(fault, "the file is shorter than its magic");
    }
    if (size > 0xFFFFFFFFull) {
        return this->Fail(fault, "the file is larger than the offsets of the format can name");
    }

    Header header;
    const uint32_t magic = Load<uint32_t>(bytes);
    size_t at = 0;
    if (magic == MAGIC_WDC5) {
        this->m_wdc5 = true;
        at = 136; // the magic, a version number and a text of 128 bytes
        if (size < WDC5_HEADER_SIZE) {
            return this->Fail(fault, "the file is shorter than a WDC5 header");
        }
    } else if (magic == MAGIC_WDC1) {
        at = 4;
        if (size < WDC1_HEADER_SIZE) {
            return this->Fail(fault, "the file is shorter than a WDC1 header");
        }
    } else {
        const std::string text(Characters(bytes.first(4)));
        const bool known = text == "WDC2" || text == "WDC3" || text == "WDC4" || text == "1SLC";
        return this->Fail(fault, known ? "the file is a " + text + " table, which has no reader" : "the file is no WDC1 or WDC5 table (magic " + Hex(magic) + ")");
    }

    const auto next = [&]() {
        const uint32_t value = Load<uint32_t>(bytes, at);
        at += 4;
        return value;
    };
    header.recordCount = next();
    header.fieldCount = next();
    header.recordSize = next();
    header.stringTableSize = next();
    header.tableHash = next();
    header.layoutHash = next();
    header.minId = next();
    header.maxId = next();
    next(); // the locale
    uint32_t copyTableSize = 0;
    if (!this->m_wdc5) {
        copyTableSize = next();
    }
    header.flags = Load<uint16_t>(bytes, at);
    header.idIndex = Load<uint16_t>(bytes, at + 2);
    at += 4;
    header.totalFieldCount = next();
    next(); // where the packed bits start in a record
    next(); // the lookup columns
    uint32_t offsetMapAt = 0;
    uint32_t idListSize = 0;
    uint32_t relationshipSize = 0;
    uint32_t sectionCount = 1;
    if (this->m_wdc5) {
        header.fieldInfoSize = next();
        header.commonSize = next();
        header.palletSize = next();
        sectionCount = next();
    } else {
        offsetMapAt = next();
        idListSize = next();
        header.fieldInfoSize = next();
        header.commonSize = next();
        header.palletSize = next();
        relationshipSize = next();
    }

    this->m_layoutHash = header.layoutHash;
    this->m_tableHash = header.tableHash;
    this->m_recordSize = header.recordSize;
    this->m_sparse = (header.flags & FLAG_OFFSET_MAP) != 0;
    this->m_idField = header.idIndex;
    if (how.layoutHash && *how.layoutHash != header.layoutHash) {
        return this->Fail(fault, "the layout of the file is " + Hex(header.layoutHash) + ", the reader was written for " + Hex(*how.layoutHash));
    }
    if ((header.flags & ~(FLAG_OFFSET_MAP | FLAG_SECONDARY_KEYS | FLAG_ID_LIST | FLAG_PACKED)) != 0) {
        return this->Fail(fault, "the header has flags of unknown meaning (" + Hex(header.flags) + ")");
    }
    if (!this->m_wdc5 && (header.flags & FLAG_SECONDARY_KEYS) != 0) {
        return this->Fail(fault, "a WDC1 table with secondary keys has no reader");
    }
    if (header.totalFieldCount != header.fieldCount) {
        return this->Fail(fault, "the two field counts of the header differ");
    }
    if (static_cast<uint64_t>(header.fieldInfoSize) != static_cast<uint64_t>(header.totalFieldCount) * FIELD_INFO_SIZE) {
        return this->Fail(fault, "the storage block does not describe every field once");
    }

    // Where the blocks are. WDC5: headers of sections, fields, storage, pallet, common data, then the sections where their
    // headers say. WDC1: fields, rows, lists, then storage, pallet, common data and the relationship block.
    if (this->m_wdc5) {
        if (!Fits(size, at, static_cast<uint64_t>(sectionCount) * WDC5_SECTION_HEADER_SIZE)) {
            return this->Fail(fault, "the headers of the sections run past the end of the file");
        }
        const size_t sectionsAt = at;
        header.fieldsAt = at + static_cast<uint64_t>(sectionCount) * WDC5_SECTION_HEADER_SIZE;
        header.fieldInfoAt = header.fieldsAt + static_cast<uint64_t>(header.totalFieldCount) * FIELD_STRUCTURE_SIZE;
        header.palletAt = header.fieldInfoAt + header.fieldInfoSize;
        header.commonAt = header.palletAt + header.palletSize;
        for (uint32_t i = 0; i < sectionCount; ++i) {
            const size_t base = sectionsAt + i * WDC5_SECTION_HEADER_SIZE;
            SectionPlan plan;
            plan.headerAt = base;
            plan.key = Load<uint64_t>(bytes, base);
            plan.recordsAt = Load<uint32_t>(bytes, base + 8);
            plan.recordCount = Load<uint32_t>(bytes, base + 12);
            plan.stringsSize = Load<uint32_t>(bytes, base + 16);
            plan.variableEnd = Load<uint32_t>(bytes, base + 20);
            plan.idCount = Load<uint32_t>(bytes, base + 24) / 4;
            plan.relationshipSize = Load<uint32_t>(bytes, base + 28);
            plan.mapCount = Load<uint32_t>(bytes, base + 32);
            plan.copyCount = Load<uint32_t>(bytes, base + 36);
            if (this->m_sparse && plan.variableEnd < plan.recordsAt) {
                return this->Fail(fault, "section " + std::to_string(i) + ": its rows end before they start", base);
            }
            const uint64_t rowsEnd = this->m_sparse ? plan.variableEnd : plan.recordsAt + plan.recordCount * header.recordSize + plan.stringsSize;
            plan.idListAt = rowsEnd;
            plan.copiesAt = plan.idListAt + plan.idCount * 4;
            plan.mapAt = plan.copiesAt + plan.copyCount * COPY_ENTRY_SIZE;
            const uint64_t afterMap = plan.mapAt + plan.mapCount * OFFSET_MAP_ENTRY_SIZE;
            // With secondary keys, the ids of the offset map come before the relationship block, else after it.
            if ((header.flags & FLAG_SECONDARY_KEYS) != 0) {
                plan.mapIdsAt = afterMap;
                plan.relationshipAt = afterMap + plan.mapCount * 4;
            } else {
                plan.relationshipAt = afterMap;
                plan.mapIdsAt = afterMap + plan.relationshipSize;
            }
            header.sections.push_back(plan);
        }
    } else {
        header.fieldsAt = at;
        SectionPlan plan;
        plan.recordsAt = at + static_cast<uint64_t>(header.totalFieldCount) * FIELD_STRUCTURE_SIZE;
        plan.recordCount = header.recordCount;
        plan.stringsSize = header.stringTableSize;
        uint64_t rowsEnd = plan.recordsAt + plan.recordCount * header.recordSize + plan.stringsSize;
        if (this->m_sparse) {
            if (header.maxId < header.minId || offsetMapAt < plan.recordsAt) {
                return this->Fail(fault, "the offset map lies before the rows, or the highest id is under the lowest");
            }
            plan.variableEnd = offsetMapAt;
            plan.mapAt = offsetMapAt;
            plan.mapCount = static_cast<uint64_t>(header.maxId) - header.minId + 1;
            plan.mapByRange = true;
            rowsEnd = plan.mapAt + plan.mapCount * OFFSET_MAP_ENTRY_SIZE;
        }
        plan.idListAt = rowsEnd;
        plan.idCount = idListSize / 4;
        plan.copiesAt = plan.idListAt + idListSize;
        plan.copyCount = copyTableSize / COPY_ENTRY_SIZE;
        header.fieldInfoAt = plan.copiesAt + copyTableSize;
        header.palletAt = header.fieldInfoAt + header.fieldInfoSize;
        header.commonAt = header.palletAt + header.palletSize;
        plan.relationshipAt = header.commonAt + header.commonSize;
        plan.relationshipSize = relationshipSize;
        header.sections.push_back(plan);
    }

    if (!this->ReadLayout(header, fault) || !this->ReadSections(header, fault)) {
        return false;
    }
    this->m_index.Build(this->m_ids);
    return this->BindColumns(how, fault) && this->CheckValues(fault);
}

bool PackedTable::ReadLayout(const Header& header, ReadReport& fault) {
    const Bytes bytes = this->File();
    const size_t size = bytes.size();
    if (!Fits(size, header.fieldsAt, static_cast<uint64_t>(header.totalFieldCount) * FIELD_STRUCTURE_SIZE) || !Fits(size, header.fieldInfoAt, header.fieldInfoSize) ||
        !Fits(size, header.palletAt, header.palletSize) || !Fits(size, header.commonAt, header.commonSize)) {
        return this->Fail(fault, "the description of the fields runs past the end of the file");
    }
    if (header.palletSize % 4 != 0 || header.commonSize % 8 != 0) {
        return this->Fail(fault, "the pallet or the common data is not a whole number of values");
    }

    this->m_fields.resize(header.totalFieldCount);
    uint64_t palletAt = header.palletAt;
    uint64_t commonAt = header.commonAt;
    for (uint32_t i = 0; i < header.totalFieldCount; ++i) {
        Field& field = this->m_fields[i];
        const std::string where = "field " + std::to_string(i) + ": ";
        const int32_t sizeCode = Load<int16_t>(bytes, static_cast<size_t>(header.fieldsAt) + i * FIELD_STRUCTURE_SIZE);
        const size_t info = static_cast<size_t>(header.fieldInfoAt) + i * FIELD_INFO_SIZE;
        const auto refuse = [&](const std::string& reason) { return this->Fail(fault, where + reason, info); };
        field.offsetBits = Load<uint16_t>(bytes, info);
        field.sizeBits = Load<uint16_t>(bytes, info + 2);
        const uint32_t extraSize = Load<uint32_t>(bytes, info + 4);
        const uint32_t storage = Load<uint32_t>(bytes, info + 8);
        const uint32_t first = Load<uint32_t>(bytes, info + 12);
        const uint32_t third = Load<uint32_t>(bytes, info + 20);
        if (storage > static_cast<uint32_t>(Storage::SignedBits) || (!this->m_wdc5 && storage == static_cast<uint32_t>(Storage::SignedBits))) {
            return refuse("unknown kind of storage " + std::to_string(storage));
        }
        field.storage = static_cast<Storage>(storage);
        switch (field.storage) {
            case Storage::Plain:
                field.elementBits = static_cast<uint32_t>(32 - sizeCode);
                if (sizeCode > 24 || sizeCode < -32 || field.elementBits % 8 != 0 || field.sizeBits == 0 || field.sizeBits % field.elementBits != 0 || field.offsetBits % 8 != 0) {
                    return refuse("a plain field of " + std::to_string(field.sizeBits) + " bits with elements of " + std::to_string(32 - sizeCode) + " bits");
                }
                field.elements = field.sizeBits / field.elementBits;
                break;
            case Storage::Bits:
            case Storage::SignedBits:
                // The bits of one element come from the first description of the field, the bits of the whole field from
                // the second: an array stored as bits shares them in equal parts. A first description of no bit at all
                // is a field of one element.
                field.elementBits = sizeCode < 32 ? static_cast<uint32_t>(32 - sizeCode) : field.sizeBits;
                if (field.elementBits == 0 || field.elementBits > 32 || field.sizeBits % field.elementBits != 0) {
                    return refuse("a packed field of " + std::to_string(field.sizeBits) + " bits with elements of " + std::to_string(field.elementBits) + " bits has no reader");
                }
                field.elements = field.sizeBits / field.elementBits;
                field.isSigned = field.storage == Storage::SignedBits || (third & 1) != 0;
                break;
            case Storage::Common:
                field.elementBits = 32;
                field.elements = 1;
                field.defaultValue = first;
                if (extraSize % 8 != 0 || !Fits(static_cast<size_t>(header.commonAt) + header.commonSize, commonAt, extraSize)) {
                    return refuse("its common data runs past the common block");
                }
                field.commonFirst = static_cast<uint32_t>(this->m_common.size());
                field.extraCount = extraSize / 8;
                for (uint32_t pair = 0; pair < field.extraCount; ++pair) {
                    const size_t entry = static_cast<size_t>(commonAt) + pair * 8;
                    this->m_common.emplace_back(Load<uint32_t>(bytes, entry), Load<uint32_t>(bytes, entry + 4));
                }
                // A stable sort: of two values for one id, the first in the file answers.
                std::stable_sort(this->m_common.begin() + field.commonFirst, this->m_common.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
                commonAt += extraSize;
                break;
            case Storage::Indexed:
            case Storage::IndexedArray:
                field.elementBits = 32;
                field.elements = field.storage == Storage::IndexedArray ? third : 1;
                if (field.elements == 0 || extraSize % 4 != 0 || !Fits(static_cast<size_t>(header.palletAt) + header.palletSize, palletAt, extraSize)) {
                    return refuse("its pallet runs past the pallet block, or its array has no element");
                }
                field.extraAt = static_cast<uint32_t>(palletAt);
                field.extraCount = extraSize / 4;
                palletAt += extraSize;
                break;
        }
        const bool packed = field.storage != Storage::Plain && field.storage != Storage::Common;
        const bool indexed = field.storage == Storage::Indexed || field.storage == Storage::IndexedArray;
        if (packed && (field.sizeBits == 0 || (indexed && field.sizeBits > 32))) {
            return refuse("a packed field of " + std::to_string(field.sizeBits) + " bits has no reader");
        }
        if (packed && this->m_sparse) {
            return refuse("a packed field in a file whose rows hold their texts has no reader");
        }
        if (!this->m_sparse && field.storage != Storage::Common && static_cast<uint64_t>(field.offsetBits) + field.sizeBits > static_cast<uint64_t>(header.recordSize) * 8) {
            return refuse("it ends past the end of a row");
        }
    }

    // The fields of a row follow one another. Two on the same bits would let a small file name any number of fields,
    // and every check that reads each field of each row would then cost far more than the file is large.
    if (!this->m_sparse) {
        std::vector<std::pair<uint32_t, uint32_t>> places; // first bit, field
        for (uint32_t i = 0; i < header.totalFieldCount; ++i) {
            if (this->m_fields[i].storage != Storage::Common) {
                places.emplace_back(this->m_fields[i].offsetBits, i);
            }
        }
        std::sort(places.begin(), places.end());
        for (size_t i = 1; i < places.size(); ++i) {
            const Field& before = this->m_fields[places[i - 1].second];
            if (before.offsetBits + before.sizeBits > places[i].first) {
                return this->Fail(fault, "field " + std::to_string(places[i].second) + " starts on the bits of field " + std::to_string(places[i - 1].second),
                                  static_cast<size_t>(header.fieldInfoAt) + places[i].second * FIELD_INFO_SIZE);
            }
        }
    }

    const bool idInRow = (header.flags & FLAG_ID_LIST) == 0 && !this->m_sparse;
    if (idInRow) {
        if (header.idIndex >= this->m_fields.size()) {
            return this->Fail(fault, "the id is in field " + std::to_string(header.idIndex) + ", which the file does not have");
        }
        const Storage storage = this->m_fields[header.idIndex].storage;
        if (storage != Storage::Plain && storage != Storage::Bits && storage != Storage::SignedBits) {
            return this->Fail(fault, "the id is in a field that is neither plain nor packed bits");
        }
    }
    return true;
}

bool PackedTable::ReadSections(const Header& header, ReadReport& fault) {
    const Bytes bytes = this->File();
    const size_t size = bytes.size();

    // The rows and the texts of all sections, laid end to end: a WDC5 text is named by its distance from the field.
    uint64_t allRecords = 0;
    uint64_t allStrings = 0;
    for (const SectionPlan& plan : header.sections) {
        Section section;
        section.recordsAt = static_cast<size_t>(plan.recordsAt);
        section.recordsSize = this->m_sparse ? static_cast<size_t>(plan.variableEnd - plan.recordsAt) : static_cast<size_t>(plan.recordCount * header.recordSize);
        section.stringsAt = section.recordsAt + section.recordsSize;
        section.stringsSize = this->m_sparse ? 0 : static_cast<size_t>(plan.stringsSize);
        section.virtualRecords = allRecords;
        section.virtualStrings = allStrings;
        section.skipped = plan.key != 0;
        allRecords += section.recordsSize;
        allStrings += section.stringsSize;
        this->m_sections.push_back(section);
    }
    this->m_allRecords = allRecords;
    for (Section& section : this->m_sections) {
        section.virtualStrings += allRecords;
    }

    // Every block of the file has bytes of its own. Blocks checked against the end of the file alone could all lie on
    // the same bytes, and a file of a few thousand bytes would then name millions of rows: with this rule, what a
    // file names is at most what it holds.
    struct Block {
        uint64_t at, size;
        uint32_t section;
        const char* what;
    };
    std::vector<Block> blocks;
    const uint32_t noSection = 0xFFFFFFFF;
    const uint64_t headerEnd = this->m_wdc5 ? WDC5_HEADER_SIZE + header.sections.size() * WDC5_SECTION_HEADER_SIZE : WDC1_HEADER_SIZE;
    blocks.push_back({ 0, headerEnd, noSection, "the header" });
    blocks.push_back({ header.fieldsAt, static_cast<uint64_t>(header.totalFieldCount) * FIELD_STRUCTURE_SIZE, noSection, "the sizes of the fields" });
    blocks.push_back({ header.fieldInfoAt, header.fieldInfoSize, noSection, "the storage of the fields" });
    blocks.push_back({ header.palletAt, header.palletSize, noSection, "the pallet" });
    blocks.push_back({ header.commonAt, header.commonSize, noSection, "the common data" });
    bool anyParent = false;
    for (size_t index = 0; index < header.sections.size(); ++index) {
        const SectionPlan& plan = header.sections[index];
        const Section& section = this->m_sections[index];
        if (section.skipped) {
            continue;
        }
        anyParent = anyParent || plan.relationshipSize != 0;
        const uint32_t number = static_cast<uint32_t>(index);
        blocks.push_back({ section.recordsAt, static_cast<uint64_t>(section.recordsSize) + section.stringsSize, number, "its rows and texts" });
        blocks.push_back({ plan.idListAt, plan.idCount * 4, number, "its list of ids" });
        blocks.push_back({ plan.copiesAt, plan.copyCount * COPY_ENTRY_SIZE, number, "its copy table" });
        blocks.push_back({ plan.mapAt, plan.mapCount * OFFSET_MAP_ENTRY_SIZE, number, "its offset map" });
        blocks.push_back({ plan.relationshipAt, plan.relationshipSize, number, "its relationship block" });
        if (plan.mapIdsAt != 0) {
            blocks.push_back({ plan.mapIdsAt, plan.mapCount * 4, number, "the ids of its offset map" });
        }
    }
    const auto named = [](const Block& block) { return block.section == 0xFFFFFFFF ? std::string(block.what) : "section " + std::to_string(block.section) + ": " + block.what; };
    std::erase_if(blocks, [](const Block& block) { return block.size == 0; });
    for (const Block& block : blocks) {
        if (!Fits(size, block.at, block.size)) {
            return this->Fail(fault, named(block) + " (" + std::to_string(block.size) + " bytes) run past the end of the file", block.at);
        }
    }
    std::sort(blocks.begin(), blocks.end(), [](const Block& a, const Block& b) { return a.at < b.at; });
    for (size_t i = 1; i < blocks.size(); ++i) {
        if (blocks[i - 1].at + blocks[i - 1].size > blocks[i].at) {
            return this->Fail(fault, named(blocks[i]) + " lie on the bytes of: " + named(blocks[i - 1]), blocks[i].at);
        }
    }

    // Where the rows of each section are, in the order of the file: a text is found from the place of its row.
    for (uint32_t index = 0; index < this->m_sections.size(); ++index) {
        if (!this->m_sections[index].skipped && this->m_sections[index].recordsSize != 0) {
            this->m_sectionsByPlace.push_back(index);
        }
    }
    std::sort(this->m_sectionsByPlace.begin(), this->m_sectionsByPlace.end(), [this](uint32_t a, uint32_t b) { return this->m_sections[a].recordsAt < this->m_sections[b].recordsAt; });

    std::vector<std::pair<uint32_t, uint32_t>> copies;
    for (size_t index = 0; index < header.sections.size(); ++index) {
        const SectionPlan& plan = header.sections[index];
        const Section& section = this->m_sections[index];
        const std::string where = "section " + std::to_string(index) + ": ";
        const uint64_t described = this->m_wdc5 ? plan.headerAt : ReadReport::NOWHERE;
        if (section.skipped) {
            // The rows of such a section are encrypted, or left out of the file: there is no key to try.
            this->m_skipped.push_back({ static_cast<uint32_t>(index), plan.key, static_cast<uint32_t>(plan.recordCount), "encrypted, and the client has no key" });
            continue;
        }
        if (section.stringsSize != 0 && bytes[section.stringsAt + section.stringsSize - 1] != std::byte{ 0 }) {
            return this->Fail(fault, where + "its texts do not end with a zero", section.stringsAt + section.stringsSize - 1);
        }
        // Where every text of the section ends. A text is then found without a walk over its bytes, which many rows
        // naming the inside of one long text would otherwise repeat for each of them.
        // (a section without texts has no block of them, and its place was not checked)
        const Bytes texts = section.stringsSize != 0 ? bytes.subspan(section.stringsAt, section.stringsSize) : Bytes();
        for (auto zero = std::find(texts.begin(), texts.end(), std::byte{ 0 }); zero != texts.end(); zero = std::find(zero + 1, texts.end(), std::byte{ 0 })) {
            this->m_textEnds.push_back(static_cast<uint32_t>(section.stringsAt + (zero - texts.begin())));
        }

        // Rows of no byte would let a header name any number of them: the rows a file names are those it has bytes for.
        if (!this->m_sparse && header.recordSize == 0 && plan.recordCount != 0) {
            return this->Fail(fault, where + "it names " + std::to_string(plan.recordCount) + " rows of no byte", described);
        }

        const size_t firstRow = this->m_ids.size();
        std::vector<uint32_t> recordOfRow;
        if (this->m_sparse) {
            if (!this->ReadSparseRows(header, section, static_cast<size_t>(plan.mapAt), static_cast<size_t>(plan.mapCount), static_cast<size_t>(plan.mapIdsAt), plan.mapByRange, recordOfRow, fault)) {
                return false;
            }
        } else {
            const bool idList = (header.flags & FLAG_ID_LIST) != 0;
            if (idList && plan.idCount != plan.recordCount) {
                return this->Fail(fault, where + "it has " + std::to_string(plan.recordCount) + " rows and " + std::to_string(plan.idCount) + " ids", described);
            }
            for (uint64_t record = 0; record < plan.recordCount; ++record) {
                const size_t rowAt = section.recordsAt + static_cast<size_t>(record) * header.recordSize;
                this->m_rowAt.push_back(static_cast<uint32_t>(rowAt));
                this->m_ids.push_back(idList ? Load<uint32_t>(bytes, static_cast<size_t>(plan.idListAt) + static_cast<size_t>(record) * 4) : 0);
                if (!idList) {
                    this->m_ids.back() = static_cast<uint32_t>(this->Raw(static_cast<uint32_t>(this->m_ids.size() - 1), this->m_idField, 0));
                }
            }
        }
        if (anyParent) {
            this->m_parents.resize(this->m_ids.size(), 0);
        }
        if (plan.relationshipSize != 0 && !this->ReadRelationship(header, static_cast<size_t>(plan.relationshipAt), static_cast<size_t>(plan.relationshipSize), firstRow, recordOfRow, fault)) {
            return false;
        }
        for (uint64_t copy = 0; copy < plan.copyCount; ++copy) {
            const size_t entry = static_cast<size_t>(plan.copiesAt + copy * COPY_ENTRY_SIZE);
            copies.emplace_back(Load<uint32_t>(bytes, entry), Load<uint32_t>(bytes, entry + 4));
        }
    }
    std::sort(this->m_textEnds.begin(), this->m_textEnds.end());
    this->m_ownRows = static_cast<uint32_t>(this->m_ids.size());
    return this->AddCopies(copies, fault);
}

bool PackedTable::ReadSparseRows(const Header& header, const Section& section, size_t mapAt, size_t mapCount, size_t mapIdsAt, bool mapByRange, std::vector<uint32_t>& recordOfRow, ReadReport& fault) {
    const Bytes bytes = this->File();
    if (!mapByRange && mapIdsAt == 0 && mapCount != 0) {
        return this->Fail(fault, "the offset map has no list of ids", mapAt);
    }
    // The position of a row among the rows of the section, in file order: the relationship block names rows by it. Two
    // entries of the map may name the same row, which is then one row under two ids.
    std::vector<std::pair<uint32_t, uint16_t>> starts;
    const size_t firstRow = this->m_ids.size();
    for (size_t entry = 0; entry < mapCount; ++entry) {
        const size_t entryAt = mapAt + entry * OFFSET_MAP_ENTRY_SIZE;
        const uint32_t offset = Load<uint32_t>(bytes, entryAt);
        const uint16_t rowSize = Load<uint16_t>(bytes, entryAt + 4);
        if (mapByRange && offset == 0 && rowSize == 0) {
            continue; // no row has this id
        }
        if (offset < section.recordsAt || !Fits(section.recordsAt + section.recordsSize, offset, rowSize)) {
            return this->Fail(fault, "entry " + std::to_string(entry) + " of the offset map names a row outside the rows of its section", entryAt);
        }
        this->m_ids.push_back(mapByRange ? header.minId + static_cast<uint32_t>(entry) : Load<uint32_t>(bytes, mapIdsAt + entry * 4));
        this->m_rowAt.push_back(offset);
        this->m_rowSize.push_back(rowSize);
        starts.emplace_back(offset, rowSize);
    }
    std::vector<std::pair<uint32_t, uint16_t>> sorted = starts;
    std::sort(sorted.begin(), sorted.end());
    sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
    // The same row twice is the same bytes twice. Two rows that share only a part of their bytes are a damaged map.
    for (size_t i = 1; i < sorted.size(); ++i) {
        if (static_cast<uint64_t>(sorted[i - 1].first) + sorted[i - 1].second > sorted[i].first) {
            return this->Fail(fault, "the offset map names two rows that share a part of their bytes", sorted[i].first);
        }
    }
    recordOfRow.resize(this->m_ids.size() - firstRow);
    for (size_t row = 0; row < recordOfRow.size(); ++row) {
        recordOfRow[row] = static_cast<uint32_t>(std::lower_bound(sorted.begin(), sorted.end(), starts[row]) - sorted.begin());
        this->m_sparseRecord.push_back(this->m_sparseRecords + recordOfRow[row]);
    }
    this->m_sparseRecords += static_cast<uint32_t>(sorted.size());
    return true;
}

bool PackedTable::ReadRelationship(const Header& header, size_t at, size_t size, size_t firstRow, const std::vector<uint32_t>& recordOfRow, ReadReport& fault) {
    const Bytes bytes = this->File();
    if (size < RELATIONSHIP_HEADER_SIZE) {
        return this->Fail(fault, "the relationship block is shorter than its header");
    }
    const uint64_t entries = Load<uint32_t>(bytes, at);
    if (entries * RELATIONSHIP_ENTRY_SIZE > size - RELATIONSHIP_HEADER_SIZE) {
        return this->Fail(fault, "the relationship block names more rows than it holds");
    }
    const size_t rows = this->m_ids.size() - firstRow;
    const bool byId = (header.flags & FLAG_SECONDARY_KEYS) != 0;

    // Sparse: from the position of a row among the rows of the section to the entries of the map that name it.
    std::vector<std::pair<uint32_t, uint32_t>> rowsOfRecord;
    for (size_t row = 0; row < recordOfRow.size(); ++row) {
        rowsOfRecord.emplace_back(recordOfRow[row], static_cast<uint32_t>(row));
    }
    std::sort(rowsOfRecord.begin(), rowsOfRecord.end());
    // Sparse: the parent each record was given, and whether it was given one. Many ids may name one record, and many
    // entries too: the parent is noted for the record, and handed to its ids once all entries are read.
    const size_t records = rowsOfRecord.empty() ? 0 : static_cast<size_t>(rowsOfRecord.back().first) + 1;
    std::vector<uint32_t> parentOfRecord(records, 0);
    std::vector<bool> recordNamed(records, false);
    IdIndex ids;
    if (byId) {
        ids.Build(std::span<const uint32_t>(this->m_ids).subspan(firstRow));
    }

    for (uint64_t entry = 0; entry < entries; ++entry) {
        const size_t entryAt = at + RELATIONSHIP_HEADER_SIZE + static_cast<size_t>(entry) * RELATIONSHIP_ENTRY_SIZE;
        const uint32_t parent = Load<uint32_t>(bytes, entryAt);
        const uint32_t target = Load<uint32_t>(bytes, entryAt + 4);
        if (byId) {
            const uint32_t row = ids.Find(target);
            if (row == IdIndex::NONE) {
                return this->Fail(fault, "the relationship block names the id " + std::to_string(target) + ", which is no row of its section");
            }
            this->m_parents[firstRow + row] = parent;
        } else if (this->m_sparse) {
            // (the records are numbered without a gap, so every number under their count is one of them)
            if (target >= records) {
                return this->Fail(fault, "the relationship block names row " + std::to_string(target) + " of a section that has fewer");
            }
            parentOfRecord[target] = parent; // of two entries for one record, the last counts
            recordNamed[target] = true;
        } else {
            if (target >= rows) {
                return this->Fail(fault, "the relationship block names row " + std::to_string(target) + " of a section of " + std::to_string(rows));
            }
            this->m_parents[firstRow + target] = parent;
        }
    }
    for (const auto& [record, row] : rowsOfRecord) {
        if (!byId && recordNamed[record]) {
            this->m_parents[firstRow + row] = parentOfRecord[record];
        }
    }
    return true;
}

bool PackedTable::AddCopies(const std::vector<std::pair<uint32_t, uint32_t>>& copies, ReadReport& fault) {
    if (copies.empty()) {
        return true;
    }
    // A copy is its source under another id. An id names one row: a copy whose id is already a row is left out, and of
    // two copies that give the same id the first is the row. Both are counted in CopiesLeftOut.
    IdIndex index;
    index.Build(this->m_ids);
    const size_t own = this->m_ids.size();
    // The first copy of each new id, found by sorting: the ids are the file's own choice, and a table of hashes would
    // let it choose them to fall in one place.
    std::vector<std::pair<uint32_t, uint32_t>> order; // id, position in the copy table
    order.reserve(copies.size());
    for (size_t copy = 0; copy < copies.size(); ++copy) {
        order.emplace_back(copies[copy].first, static_cast<uint32_t>(copy));
    }
    std::sort(order.begin(), order.end());
    // Of two copies that give the same id, the first one that can be a row is the row.
    std::vector<bool> taken(copies.size(), false); // by the place of the first copy of the id
    std::vector<uint32_t> firstOf(copies.size(), 0);
    for (size_t i = 0; i < order.size(); ++i) {
        firstOf[order[i].second] = i == 0 || order[i - 1].first != order[i].first ? order[i].second : firstOf[order[i - 1].second];
    }
    for (size_t copy = 0; copy < copies.size(); ++copy) {
        const auto& [id, sourceId] = copies[copy];
        const uint32_t source = index.Find(sourceId);
        if (source == IdIndex::NONE) {
            // Its row may be in a section that was skipped. In a file read whole, the copy names nothing: damaged.
            if (this->m_skipped.empty()) {
                return this->Fail(fault, "the copy table makes the id " + std::to_string(id) + " from the id " + std::to_string(sourceId) + ", which is no row");
            }
            this->m_copiesLeftOut += 1;
            continue;
        }
        const uint32_t leader = firstOf[copy];
        if (index.Find(id) != IdIndex::NONE || taken[leader]) {
            this->m_copiesLeftOut += 1;
            continue;
        }
        taken[leader] = true;
        if (this->m_copyOf.empty()) {
            this->m_copyOf.resize(own);
            for (size_t row = 0; row < own; ++row) {
                this->m_copyOf[row] = static_cast<uint32_t>(row);
            }
        }
        this->m_ids.push_back(id);
        this->m_rowAt.push_back(this->m_rowAt[source]);
        // The common data of a copy is the one of its source, found again by the id of the source.
        this->m_copyOf.push_back(source);
        if (this->m_sparse) {
            this->m_rowSize.push_back(this->m_rowSize[source]);
            this->m_sparseRecord.push_back(this->m_sparseRecord[source]);
        }
        if (!this->m_parents.empty()) {
            this->m_parents.push_back(this->m_parents[source]);
        }
    }
    return true;
}

bool PackedTable::BindColumns(const TableOpen& how, ReadReport& fault) {
    for (const TableColumn& column : how.columns) {
        const std::string where = "column " + std::string(column.name) + ": ";
        if (column.field == COLUMN_ID || column.field == COLUMN_PARENT) {
            if (column.kind == ColumnKind::Text || column.kind == ColumnKind::F32 || column.elements != 1) {
                return this->Fail(fault, where + "the id and the parent are one number each");
            }
        } else {
            if (column.field < 0 || static_cast<uint32_t>(column.field) >= this->Fields()) {
                return this->Fail(fault, where + "the file has no field " + std::to_string(column.field));
            }
            Field& field = this->m_fields[static_cast<size_t>(column.field)];
            const uint32_t words = field.elementBits == 64 ? field.elements * 2 : field.elements;
            if (column.elements != words) {
                return this->Fail(fault, where + "the layout gives it " + std::to_string(column.elements) + " elements, the file " + std::to_string(words));
            }
            if (column.kind == ColumnKind::Text) {
                if (field.storage != Storage::Plain || (!this->m_sparse && field.elementBits != 32)) {
                    return this->Fail(fault, where + "a text is a plain field of 32 bits, and this one is not");
                }
                field.isText = true;
            } else if (column.kind == ColumnKind::F32 && field.elementBits != 32) {
                return this->Fail(fault, where + "a float is 32 bits, and the file gives it " + std::to_string(field.elementBits));
            }
        }
        if (column.bits != 0 && column.bits != 8 && column.bits != 16 && column.bits != 32) {
            return this->Fail(fault, where + "a column is 8, 16 or 32 bits wide");
        }
        this->m_columns.push_back({ column, std::string(column.name) });
        this->m_columns.back().column.name = {};
    }

    if (this->m_sparse && !how.columns.empty()) {
        if (!this->PlaceSparseFields(fault)) {
            return false;
        }
        this->m_sparseKnown = true;
    }
    if (!this->m_sparse) {
        // A copy reads the bytes of its source: the rows of the file itself are all there is to check. A text that
        // starts inside a block of texts ends inside it, since the block ends with a zero.
        for (uint32_t fieldIndex = 0; fieldIndex < this->Fields(); ++fieldIndex) {
            const Field& field = this->m_fields[fieldIndex];
            for (uint32_t row = 0; field.isText && row < this->m_ownRows; ++row) {
                for (uint32_t element = 0; element < field.elements; ++element) {
                    size_t start = 0;
                    if (!this->TextStart(row, fieldIndex, element, start)) {
                        return this->Fail(fault, "field " + std::to_string(fieldIndex) + ", element " + std::to_string(element) + " of the row " + std::to_string(this->Id(row)) + " names no text of the file",
                                          this->m_rowAt[row] + field.offsetBits / 8 + element * 4);
                    }
                }
            }
        }
    }
    return true;
}

bool PackedTable::PlaceSparseFields(ReadReport& fault) {
    const Bytes bytes = this->File();
    const size_t fields = this->m_fields.size();
    // One place for each field that is in the row, and one for each text of a field of texts. Each takes a byte of the
    // row or more, so the places of all records are fewer than the bytes of the rows.
    // (sums of what the file declares for each field, so in 64 bits: in 32 they would wrap, and pass the check below)
    uint64_t slots = 0;
    uint64_t least = 0; // the bytes of a row whose texts are all empty
    std::vector<uint32_t> inRow; // the fields that take bytes of the row: the others cost nothing for each row
    this->m_sparseSlot.resize(fields);
    for (size_t fieldIndex = 0; fieldIndex < fields; ++fieldIndex) {
        const Field& field = this->m_fields[fieldIndex];
        this->m_sparseSlot[fieldIndex] = static_cast<uint32_t>(std::min<uint64_t>(slots, 0xFFFFFFFF));
        if (field.storage != Storage::Common) {
            slots += field.isText ? field.elements : 1;
            least += field.isText ? field.elements : field.sizeBits / 8;
            inRow.push_back(static_cast<uint32_t>(fieldIndex));
        }
    }
    for (uint32_t row = 0; row < this->m_ownRows; ++row) {
        if (this->m_rowSize[row] < least) {
            return this->Fail(fault, "the row " + std::to_string(this->Id(row)) + " has " + std::to_string(this->m_rowSize[row]) + " bytes, and its fields take " + std::to_string(least) + " or more", this->m_rowAt[row]);
        }
    }
    // The places are kept once for each record of the file. A row of the copy table, and a second id of the offset map
    // for the same bytes, use the places of the record they name.
    const size_t width = static_cast<size_t>(slots) + 1;
    this->m_sparseSlots = static_cast<uint32_t>(width);
    this->m_sparseFields.resize(this->m_sparseRecords * width);
    std::vector<bool> placed(this->m_sparseRecords, false);
    for (uint32_t row = 0; row < this->m_ownRows; ++row) {
        const uint32_t record = this->m_sparseRecord[row];
        if (placed[record]) {
            continue;
        }
        placed[record] = true;
        const size_t rowAt = this->m_rowAt[row];
        const uint32_t rowSize = this->m_rowSize[row];
        uint16_t* places = &this->m_sparseFields[record * width];
        uint32_t at = 0;
        for (const uint32_t fieldIndex : inRow) {
            const Field& field = this->m_fields[fieldIndex];
            uint32_t slot = this->m_sparseSlot[fieldIndex];
            if (!field.isText) {
                places[slot] = static_cast<uint16_t>(at);
                at += field.sizeBits / 8;
            } else {
                for (uint32_t element = 0; element < field.elements && at <= rowSize; ++element) {
                    places[slot++] = static_cast<uint16_t>(at);
                    std::string_view text;
                    at = TextUntilZero(bytes, rowAt + at, rowAt + rowSize, text) ? at + static_cast<uint32_t>(text.size()) + 1 : rowSize + 1;
                }
            }
            if (at > rowSize) {
                return this->Fail(fault, "field " + std::to_string(fieldIndex) + " of the row " + std::to_string(this->Id(row)) + " ends past the end of the row", rowAt);
            }
        }
        places[slots] = static_cast<uint16_t>(at);
        if (rowSize - at > SPARSE_ROW_PADDING) {
            return this->Fail(fault, "the layout leaves " + std::to_string(rowSize - at) + " bytes of the row " + std::to_string(this->Id(row)) + " unread: it does not name every text field", rowAt + at);
        }
    }
    return true;
}

bool PackedTable::CheckValues(ReadReport& fault) {
    for (uint32_t fieldIndex = 0; fieldIndex < this->Fields(); ++fieldIndex) {
        const Field& field = this->m_fields[fieldIndex];
        if (field.storage != Storage::Indexed && field.storage != Storage::IndexedArray) {
            continue;
        }
        const uint64_t step = field.storage == Storage::IndexedArray ? field.elements : 1;
        // The rows of the file itself: a copy reads the bytes of its source.
        for (uint32_t row = 0; row < this->m_ownRows; ++row) {
            const uint64_t index = this->Bits(this->m_rowAt[row], field.offsetBits, field.sizeBits);
            if ((index + 1) * step > field.extraCount) {
                return this->Fail(fault, "field " + std::to_string(fieldIndex) + " of the row " + std::to_string(this->Id(row)) + " names the value " + std::to_string(index) + " of a pallet of " +
                                             std::to_string(field.extraCount / step),
                                  this->m_rowAt[row] + field.offsetBits / 8);
            }
        }
    }
    return true;
}

uint64_t PackedTable::Bits(size_t at, uint32_t offsetBits, uint32_t sizeBits) const {
    const size_t bytes = (sizeBits + (offsetBits & 7) + 7) / 8;
    uint64_t value = 0;
    std::memcpy(&value, this->m_file.data() + at + offsetBits / 8, bytes);
    value >>= offsetBits & 7;
    return sizeBits >= 64 ? value : value & ((uint64_t{ 1 } << sizeBits) - 1);
}

uint32_t PackedTable::FieldAt(uint32_t row, uint32_t field, uint32_t element) const {
    if (this->m_sparseKnown) {
        return this->m_sparseFields[static_cast<size_t>(this->m_sparseRecord[row]) * this->m_sparseSlots + this->m_sparseSlot[field] + element];
    }
    return this->m_fields[field].offsetBits / 8;
}

uint64_t PackedTable::Raw(uint32_t row, uint32_t fieldIndex, uint32_t element) const {
    const Field& field = this->m_fields[fieldIndex];
    if (element >= field.elements) {
        return 0;
    }
    const size_t rowAt = this->m_rowAt[row];
    switch (field.storage) {
        case Storage::Plain: {
            const uint32_t width = field.elementBits / 8;
            const uint32_t at = this->FieldAt(row, fieldIndex) + element * width;
            if (this->m_sparse && (!this->m_sparseKnown || at + width > this->m_rowSize[row])) {
                return 0;
            }
            uint64_t value = 0;
            std::memcpy(&value, this->m_file.data() + rowAt + at, width);
            return value;
        }
        case Storage::Bits:
        case Storage::SignedBits: {
            uint64_t value = this->Bits(rowAt, field.offsetBits + element * field.elementBits, field.elementBits);
            if (field.isSigned && field.elementBits < 32 && (value >> (field.elementBits - 1)) != 0) {
                value |= 0xFFFFFFFFull << field.elementBits & 0xFFFFFFFFull;
            }
            return value;
        }
        case Storage::Common: {
            const uint32_t id = this->m_ids[this->m_copyOf.empty() ? row : this->m_copyOf[row]];
            const auto first = this->m_common.begin() + field.commonFirst;
            const auto last = first + field.extraCount;
            const auto found = std::lower_bound(first, last, id, [](const auto& pair, uint32_t value) { return pair.first < value; });
            return found != last && found->first == id ? found->second : field.defaultValue;
        }
        case Storage::Indexed:
        case Storage::IndexedArray: {
            const uint64_t index = this->Bits(rowAt, field.offsetBits, field.sizeBits) * (field.storage == Storage::IndexedArray ? field.elements : 1) + element;
            return index < field.extraCount ? Load<uint32_t>(this->File(), field.extraAt + static_cast<size_t>(index) * 4) : 0;
        }
    }
    return 0;
}

bool PackedTable::TextAt(uint32_t row, uint32_t fieldIndex, uint32_t element, std::string_view& text) const {
    const Field& field = this->m_fields[fieldIndex];
    if (field.storage != Storage::Plain || element >= field.elements) {
        return false;
    }
    const Bytes bytes = this->File();
    if (this->m_sparse) {
        // The texts of such a row follow one another at the place of the field: each was placed when the file was
        // opened, and ends one byte before the next place.
        if (!this->m_sparseKnown || !field.isText) {
            return false;
        }
        const uint32_t start = this->FieldAt(row, fieldIndex, element);
        const uint32_t next = this->FieldAt(row, fieldIndex, element + 1);
        text = Characters(bytes.subspan(this->m_rowAt[row] + start, next - start - 1));
        return true;
    }
    size_t start = 0;
    if (!this->TextStart(row, fieldIndex, element, start)) {
        return false;
    }
    if (start == NO_TEXT) {
        text = std::string_view();
        return true;
    }
    // The block ends with a zero (checked when the file was opened), so a zero follows the start.
    const auto end = std::lower_bound(this->m_textEnds.begin(), this->m_textEnds.end(), start);
    if (end == this->m_textEnds.end()) {
        return false;
    }
    text = Characters(bytes.subspan(start, *end - start));
    return true;
}

bool PackedTable::TextStart(uint32_t row, uint32_t fieldIndex, uint32_t element, size_t& at) const {
    const Field& field = this->m_fields[fieldIndex];
    if (field.elementBits != 32) {
        return false;
    }
    const Bytes bytes = this->File();
    const size_t rowAt = this->m_rowAt[row];
    const size_t fieldAt = field.offsetBits / 8 + static_cast<size_t>(element) * 4;
    const uint32_t value = Load<uint32_t>(bytes, rowAt + fieldAt);
    if (this->m_wdc5) {
        if (value == 0) {
            at = NO_TEXT;
            return true;
        }
        // The value is the distance from the field to the text, with the rows of all sections, then their texts, laid
        // end to end.
        // The section of the row: the last one that starts at the row or before it.
        const auto after = std::upper_bound(this->m_sectionsByPlace.begin(), this->m_sectionsByPlace.end(), rowAt, [this](size_t place, uint32_t index) { return place < this->m_sections[index].recordsAt; });
        if (after == this->m_sectionsByPlace.begin()) {
            return false;
        }
        const Section* home = &this->m_sections[*(after - 1)];
        if (rowAt >= home->recordsAt + home->recordsSize) {
            return false;
        }
        // The section of the text: their texts follow one another in the order of the sections, so it is the last
        // one whose texts start at the target or before it.
        const uint64_t target = home->virtualRecords + (rowAt - home->recordsAt) + fieldAt + value;
        const auto past = std::upper_bound(this->m_sections.begin(), this->m_sections.end(), target, [](uint64_t place, const Section& section) { return place < section.virtualStrings; });
        if (past == this->m_sections.begin()) {
            return false;
        }
        const Section* holder = &*(past - 1);
        if (target >= holder->virtualStrings + holder->stringsSize || holder->skipped) {
            return false;
        }
        at = holder->stringsAt + static_cast<size_t>(target - holder->virtualStrings);
        return true;
    }
    const Section& section = this->m_sections.front();
    if (value >= section.stringsSize) {
        return false;
    }
    at = section.stringsAt + value;
    return true;
}

int32_t PackedTable::Column(std::string_view name) const {
    for (size_t i = 0; i < this->m_columns.size(); ++i) {
        if (this->m_columns[i].name == name) { // the name the caller gave when it opened the table
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

uint32_t PackedTable::Read(uint32_t row, int32_t columnIndex, uint32_t element) const {
    const TableColumn& column = this->m_columns[static_cast<size_t>(columnIndex)].column;
    if (column.field == COLUMN_ID) {
        return this->Id(row);
    }
    if (column.field == COLUMN_PARENT) {
        return this->Parent(row);
    }
    if (element >= column.elements || column.kind == ColumnKind::Text) {
        return 0;
    }
    const uint32_t fieldIndex = static_cast<uint32_t>(column.field);
    const Field& field = this->m_fields[fieldIndex];
    if (field.elementBits == 64) {
        return static_cast<uint32_t>(this->Raw(row, fieldIndex, element / 2) >> (32 * (element & 1)));
    }
    uint32_t value = static_cast<uint32_t>(this->Raw(row, fieldIndex, element));
    // A plain field has the width the file gives it. A value of the pallet or of the common data is stored as 32 bits
    // whatever the width of the column, and its high bytes are then whatever the writer left there: the column says
    // how many bits count.
    const uint32_t bits = column.bits != 0 ? column.bits : field.storage == Storage::Plain ? field.elementBits : 32;
    if (bits < 32) {
        value &= (1u << bits) - 1;
        if (column.kind == ColumnKind::I32 && (value >> (bits - 1)) != 0) {
            value |= 0xFFFFFFFFu << bits;
        }
    }
    return value;
}

std::string_view PackedTable::ReadText(uint32_t row, int32_t columnIndex, uint32_t element) const {
    const TableColumn& column = this->m_columns[static_cast<size_t>(columnIndex)].column;
    std::string_view text;
    if (column.kind == ColumnKind::Text && column.field >= 0) {
        this->TextAt(row, static_cast<uint32_t>(column.field), element, text);
    }
    return text;
}

} // namespace Formats
