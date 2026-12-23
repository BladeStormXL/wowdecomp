#include "Built.h"

#include <algorithm>
#include <cstring>

namespace Built {

void Writer::U16(uint32_t value) {
    this->U8(value);
    this->U8(value >> 8);
}

void Writer::U32(uint32_t value) {
    this->U16(value);
    this->U16(value >> 16);
}

void Writer::U64(uint64_t value) {
    this->U32(static_cast<uint32_t>(value));
    this->U32(static_cast<uint32_t>(value >> 32));
}

void Writer::Text(std::string_view text) {
    for (const char letter : text) {
        this->U8(static_cast<uint8_t>(letter));
    }
}

void Writer::Set32(size_t at, uint32_t value) {
    Built::Set32(this->bytes, at, value);
}

void Set32(std::vector<std::byte>& bytes, size_t at, uint32_t value) {
    std::memcpy(bytes.data() + at, &value, 4);
}

void Set16(std::vector<std::byte>& bytes, size_t at, uint32_t value) {
    const uint16_t low = static_cast<uint16_t>(value);
    std::memcpy(bytes.data() + at, &low, 2);
}

namespace {

constexpr uint32_t MAGIC_WDC1 = 0x31434457;
constexpr uint32_t MAGIC_WDC5 = 0x35434457;

struct Laid {
    uint32_t offsetBits = 0;
    uint32_t sizeBits = 0;
};

/// One section before it is written: its rows packed, its texts, and what its lists hold.
struct Packed {
    std::vector<std::byte> records;
    std::vector<std::byte> strings;
    std::vector<uint32_t> ids;
    std::vector<std::pair<size_t, size_t>> textRefs;        // where the number is in the rows, where the text is in the texts
    std::vector<std::pair<uint32_t, uint32_t>> rows;        // offset map: where a row starts in the rows, its size
    std::vector<std::pair<uint32_t, uint32_t>> parents;     // the parent, the row it belongs to
};

void PutBits(std::vector<std::byte>& record, size_t at, uint32_t bits, uint64_t value) {
    for (uint32_t i = 0; i < bits; ++i) {
        if ((value >> i & 1) != 0) {
            record[(at + i) / 8] |= static_cast<std::byte>(1u << ((at + i) % 8));
        }
    }
}

void PutBytes(std::vector<std::byte>& bytes, uint64_t value, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        bytes.push_back(static_cast<std::byte>(value >> (8 * i) & 0xFF));
    }
}

uint64_t Element(const Field& field, const std::vector<uint32_t>& values, uint32_t element) {
    if (field.bits == 64) {
        return static_cast<uint64_t>(values[element * 2]) | static_cast<uint64_t>(values[element * 2 + 1]) << 32;
    }
    return values[element];
}

} // namespace

std::vector<std::byte> Make(const Table& table, Places* places) {
    const size_t fieldCount = table.fields.size();

    // The place of each field in a row: one after another, a plain field on a whole byte.
    std::vector<Laid> laid(fieldCount);
    uint32_t bit = 0;
    for (size_t f = 0; f < fieldCount; ++f) {
        const Field& field = table.fields[f];
        if (field.store == Store::Plain) {
            bit = (bit + 7) / 8 * 8;
        }
        laid[f].offsetBits = bit;
        switch (field.store) {
            case Store::Plain:
            case Store::Bits:
            case Store::SignedBits: laid[f].sizeBits = field.elements * field.bits; break;
            case Store::Pallet:
            case Store::PalletArray: laid[f].sizeBits = field.bits; break;
            case Store::Common: laid[f].sizeBits = 0; break;
        }
        bit += laid[f].sizeBits;
    }
    const uint32_t recordSize = table.offsetMap ? 0 : (bit + 7) / 8;

    std::vector<std::vector<uint32_t>> pallets(fieldCount);
    std::vector<std::vector<std::pair<uint32_t, uint32_t>>> commons(fieldCount);
    const auto palletIndex = [&](size_t f, const std::vector<uint32_t>& tuple) {
        std::vector<uint32_t>& pallet = pallets[f];
        const size_t width = tuple.size();
        for (size_t at = 0; at + width <= pallet.size(); at += width) {
            bool same = true;
            for (size_t i = 0; i < width; ++i) {
                same = same && pallet[at + i] == (tuple[i] | table.fields[f].junk);
            }
            if (same) {
                return static_cast<uint32_t>(at / width);
            }
        }
        for (const uint32_t value : tuple) {
            pallet.push_back(value | table.fields[f].junk);
        }
        return static_cast<uint32_t>(pallet.size() / width - 1);
    };

    std::vector<Packed> packed(table.sections.size());
    uint32_t minId = 0xFFFFFFFF, maxId = 0, rowCount = 0;
    for (size_t s = 0; s < table.sections.size(); ++s) {
        Packed& out = packed[s];
        if (!table.offsetMap) {
            out.strings.push_back(std::byte{ 0 }); // the empty text, at the start of the block
        }
        for (size_t r = 0; r < table.sections[s].rows.size(); ++r) {
            const Row& row = table.sections[s].rows[r];
            minId = std::min(minId, row.id);
            maxId = std::max(maxId, row.id);
            rowCount += 1;
            out.ids.push_back(row.id);
            if (row.hasParent) {
                out.parents.emplace_back(row.parent, table.secondaryKeys ? row.id : static_cast<uint32_t>(r));
            }
            const size_t start = out.records.size();
            std::vector<std::byte> record(recordSize);
            for (size_t f = 0; f < fieldCount; ++f) {
                const Field& field = table.fields[f];
                const std::vector<uint32_t> none;
                const std::vector<uint32_t>& values = f < row.values.size() ? row.values[f] : none;
                const std::string text = f < row.texts.size() ? row.texts[f] : std::string();
                if (field.store == Store::Common) {
                    if (values[0] != field.defaultValue) {
                        commons[f].emplace_back(row.id, values[0] | field.junk);
                    }
                    continue;
                }
                if (table.offsetMap) {
                    // The fields follow one another in the row, a text as its characters and a zero.
                    if (field.text) {
                        for (const char letter : text) {
                            out.records.push_back(static_cast<std::byte>(letter));
                        }
                        out.records.push_back(std::byte{ 0 });
                    } else {
                        for (uint32_t e = 0; e < field.elements; ++e) {
                            PutBytes(out.records, Element(field, values, e), field.bits / 8);
                        }
                    }
                    continue;
                }
                const size_t at = laid[f].offsetBits;
                switch (field.store) {
                    case Store::Plain:
                        if (field.text) {
                            if (!text.empty()) {
                                out.textRefs.emplace_back(start + at / 8, out.strings.size());
                                for (const char letter : text) {
                                    out.strings.push_back(static_cast<std::byte>(letter));
                                }
                                out.strings.push_back(std::byte{ 0 });
                            }
                        } else {
                            for (uint32_t e = 0; e < field.elements; ++e) {
                                PutBits(record, at + e * field.bits, field.bits, Element(field, values, e));
                            }
                        }
                        break;
                    case Store::Bits:
                    case Store::SignedBits:
                        for (uint32_t e = 0; e < field.elements; ++e) {
                            PutBits(record, at + e * field.bits, field.bits, values[e]);
                        }
                        break;
                    case Store::Pallet: PutBits(record, at, field.bits, palletIndex(f, { values[0] })); break;
                    case Store::PalletArray: PutBits(record, at, field.bits, palletIndex(f, values)); break;
                    case Store::Common: break;
                }
            }
            if (table.offsetMap) {
                out.rows.emplace_back(static_cast<uint32_t>(start), static_cast<uint32_t>(out.records.size() - start));
            } else {
                out.records.insert(out.records.end(), record.begin(), record.end());
            }
        }
    }
    if (rowCount == 0) {
        minId = 0;
    }

    // A WDC5 text is named by the distance from its number to the text, with the rows of all sections and then
    // their texts laid end to end. A WDC1 text is named by its place in the texts.
    uint64_t allRecords = 0, allStrings = 0;
    for (const Packed& out : packed) {
        allRecords += out.records.size();
    }
    uint64_t recordsBefore = 0;
    for (Packed& out : packed) {
        for (const auto& [numberAt, textAt] : out.textRefs) {
            const uint64_t value = table.wdc5 ? allRecords + allStrings + textAt - (recordsBefore + numberAt) : textAt;
            Set32(out.records, numberAt, static_cast<uint32_t>(value));
        }
        recordsBefore += out.records.size();
        allStrings += table.offsetMap ? 0 : out.strings.size();
    }

    size_t palletSize = 0, commonSize = 0;
    for (size_t f = 0; f < fieldCount; ++f) {
        palletSize += pallets[f].size() * 4;
        commonSize += commons[f].size() * 8;
    }
    const uint32_t flags = (table.offsetMap ? 0x01u : 0u) | (table.secondaryKeys ? 0x02u : 0u) | (table.idList && !table.offsetMap ? 0x04u : 0u);

    Writer w;
    Places where;
    where.recordSize = recordSize;
    const auto writeFields = [&]() {
        for (size_t f = 0; f < fieldCount; ++f) {
            const Field& field = table.fields[f];
            const bool sized = field.store == Store::Plain || field.store == Store::Bits || field.store == Store::SignedBits;
            w.U16(static_cast<uint16_t>(static_cast<int16_t>(sized ? 32 - static_cast<int32_t>(field.bits) : 0)));
            w.U16(laid[f].offsetBits / 8);
        }
    };
    const auto writeInfo = [&]() {
        where.fieldInfo = w.Size();
        for (size_t f = 0; f < fieldCount; ++f) {
            const Field& field = table.fields[f];
            w.U16(laid[f].offsetBits);
            w.U16(laid[f].sizeBits);
            switch (field.store) {
                case Store::Plain: w.U32(0), w.U32(0), w.U32(0), w.U32(0), w.U32(0); break;
                case Store::Bits: w.U32(0), w.U32(1), w.U32(laid[f].offsetBits), w.U32(laid[f].sizeBits), w.U32(field.isSigned ? 1 : 0); break;
                case Store::SignedBits: w.U32(0), w.U32(5), w.U32(laid[f].offsetBits), w.U32(laid[f].sizeBits), w.U32(0); break;
                case Store::Common: w.U32(static_cast<uint32_t>(commons[f].size() * 8)), w.U32(2), w.U32(field.defaultValue), w.U32(0), w.U32(0); break;
                case Store::Pallet: w.U32(static_cast<uint32_t>(pallets[f].size() * 4)), w.U32(3), w.U32(laid[f].offsetBits), w.U32(laid[f].sizeBits), w.U32(0); break;
                case Store::PalletArray: w.U32(static_cast<uint32_t>(pallets[f].size() * 4)), w.U32(4), w.U32(laid[f].offsetBits), w.U32(laid[f].sizeBits), w.U32(field.elements); break;
            }
        }
        where.pallet = w.Size();
        for (size_t f = 0; f < fieldCount; ++f) {
            for (const uint32_t value : pallets[f]) {
                w.U32(value);
            }
        }
        where.common = w.Size();
        for (size_t f = 0; f < fieldCount; ++f) {
            for (const auto& [id, value] : commons[f]) {
                w.U32(id);
                w.U32(value);
            }
        }
    };
    const auto writeRelationship = [&](const Packed& out) {
        where.relationship.push_back(w.Size());
        if (out.parents.empty()) {
            return static_cast<uint32_t>(0);
        }
        const size_t start = w.Size();
        w.U32(static_cast<uint32_t>(out.parents.size()));
        w.U32(0);
        w.U32(0xFFFFFFFF);
        for (const auto& [parent, row] : out.parents) {
            w.U32(parent);
            w.U32(row);
        }
        return static_cast<uint32_t>(w.Size() - start);
    };

    if (table.wdc5) {
        w.U32(MAGIC_WDC5);
        w.U32(5);
        w.Zero(128);
        where.header = w.Size();
        w.U32(rowCount), w.U32(static_cast<uint32_t>(fieldCount)), w.U32(recordSize), w.U32(static_cast<uint32_t>(allStrings));
        w.U32(0x7AB1E), w.U32(table.layoutHash), w.U32(minId), w.U32(maxId), w.U32(0);
        w.U16(flags), w.U16(table.idField);
        w.U32(static_cast<uint32_t>(fieldCount)), w.U32(0), w.U32(0);
        w.U32(static_cast<uint32_t>(fieldCount * 24)), w.U32(static_cast<uint32_t>(commonSize)), w.U32(static_cast<uint32_t>(palletSize));
        w.U32(static_cast<uint32_t>(table.sections.size()));
        for (size_t s = 0; s < table.sections.size(); ++s) {
            where.sectionHeaders.push_back(w.Size());
            w.Zero(40);
        }
        writeFields();
        writeInfo();
        for (size_t s = 0; s < table.sections.size(); ++s) {
            const Packed& out = packed[s];
            const Section& section = table.sections[s];
            const size_t recordsAt = w.Size();
            where.records.push_back(recordsAt);
            w.Append(out.records);
            where.strings.push_back(w.Size());
            if (!table.offsetMap) {
                w.Append(out.strings);
            }
            const size_t recordsEnd = w.Size();
            where.idList.push_back(w.Size());
            const bool ids = table.idList && !table.offsetMap;
            for (size_t i = 0; ids && i < out.ids.size(); ++i) {
                w.U32(out.ids[i]);
            }
            where.copies.push_back(w.Size());
            for (const auto& [id, source] : section.copies) {
                w.U32(id);
                w.U32(source);
            }
            where.offsetMap.push_back(w.Size());
            for (const auto& [at, size] : out.rows) {
                w.U32(static_cast<uint32_t>(recordsAt + at));
                w.U16(size);
            }
            uint32_t relationshipSize = 0;
            const auto mapIds = [&]() {
                for (size_t i = 0; table.offsetMap && i < out.ids.size(); ++i) {
                    w.U32(out.ids[i]);
                }
            };
            if (table.secondaryKeys) {
                mapIds();
                relationshipSize = writeRelationship(out);
            } else {
                relationshipSize = writeRelationship(out);
                mapIds();
            }
            const size_t header = where.sectionHeaders[s];
            Set32(w.bytes, header, static_cast<uint32_t>(section.key));
            Set32(w.bytes, header + 4, static_cast<uint32_t>(section.key >> 32));
            Set32(w.bytes, header + 8, static_cast<uint32_t>(recordsAt));
            Set32(w.bytes, header + 12, static_cast<uint32_t>(section.rows.size()));
            Set32(w.bytes, header + 16, table.offsetMap ? 0 : static_cast<uint32_t>(out.strings.size()));
            Set32(w.bytes, header + 20, table.offsetMap ? static_cast<uint32_t>(recordsEnd) : 0);
            Set32(w.bytes, header + 24, ids ? static_cast<uint32_t>(out.ids.size() * 4) : 0);
            Set32(w.bytes, header + 28, relationshipSize);
            Set32(w.bytes, header + 32, static_cast<uint32_t>(out.rows.size()));
            Set32(w.bytes, header + 36, static_cast<uint32_t>(section.copies.size()));
        }
    } else {
        // WDC1 has one section, and its lists come before the description of the fields.
        const Packed& out = packed.front();
        const Section& section = table.sections.front();
        const bool ids = table.idList && !table.offsetMap;
        w.U32(MAGIC_WDC1);
        where.header = w.Size();
        w.U32(rowCount), w.U32(static_cast<uint32_t>(fieldCount)), w.U32(recordSize), w.U32(table.offsetMap ? 0 : static_cast<uint32_t>(out.strings.size()));
        w.U32(0x7AB1E), w.U32(table.layoutHash), w.U32(minId), w.U32(maxId), w.U32(0);
        w.U32(static_cast<uint32_t>(section.copies.size() * 8));
        w.U16(flags), w.U16(table.idField);
        w.U32(static_cast<uint32_t>(fieldCount)), w.U32(0), w.U32(0);
        const size_t offsetMapNumber = w.Size();
        w.U32(0);
        w.U32(ids ? static_cast<uint32_t>(out.ids.size() * 4) : 0);
        w.U32(static_cast<uint32_t>(fieldCount * 24)), w.U32(static_cast<uint32_t>(commonSize)), w.U32(static_cast<uint32_t>(palletSize));
        const size_t relationshipNumber = w.Size();
        w.U32(0);
        writeFields();
        const size_t recordsAt = w.Size();
        where.records.push_back(recordsAt);
        w.Append(out.records);
        where.strings.push_back(w.Size());
        if (!table.offsetMap) {
            w.Append(out.strings);
        }
        where.offsetMap.push_back(w.Size());
        if (table.offsetMap) {
            // One entry for each id from the lowest to the highest; an id without a row has an entry of zeros.
            Set32(w.bytes, offsetMapNumber, static_cast<uint32_t>(w.Size()));
            for (uint64_t id = minId; id <= maxId && rowCount != 0; ++id) {
                const auto found = std::find(out.ids.begin(), out.ids.end(), static_cast<uint32_t>(id));
                if (found == out.ids.end()) {
                    w.U32(0);
                    w.U16(0);
                } else {
                    const auto& [at, size] = out.rows[static_cast<size_t>(found - out.ids.begin())];
                    w.U32(static_cast<uint32_t>(recordsAt + at));
                    w.U16(size);
                }
            }
        }
        where.idList.push_back(w.Size());
        for (size_t i = 0; ids && i < out.ids.size(); ++i) {
            w.U32(out.ids[i]);
        }
        where.copies.push_back(w.Size());
        for (const auto& [id, source] : section.copies) {
            w.U32(id);
            w.U32(source);
        }
        writeInfo();
        Set32(w.bytes, relationshipNumber, writeRelationship(out));
    }
    if (places) {
        *places = where;
    }
    return std::move(w.bytes);
}

std::vector<std::byte> MakeNames(const std::vector<std::pair<uint32_t, std::string>>& names, bool wdc5) {
    Table table;
    table.wdc5 = wdc5;
    table.idList = false;
    table.idField = 0;
    table.fields = { Field{}, Field{ Store::Plain, 32, 1, true } };
    table.sections.resize(1);
    for (const auto& [id, path] : names) {
        Row row;
        row.id = id;
        row.values = { { id }, {} };
        row.texts = { "", path };
        table.sections[0].rows.push_back(row);
    }
    return Make(table);
}

std::vector<std::byte> MakeChunks(const std::vector<ChunkSpec>& chunks, bool reversed) {
    Writer w;
    for (const ChunkSpec& chunk : chunks) {
        for (int i = 0; i < 4; ++i) {
            w.U8(static_cast<uint8_t>(chunk.tag[reversed ? 3 - i : i]));
        }
        w.U32(static_cast<uint32_t>(chunk.data.size()));
        w.Append(chunk.data);
    }
    return std::move(w.bytes);
}

Table EveryKind(bool wdc5, size_t sections, bool idList) {
    {
        Table table;
        table.wdc5 = wdc5;
        table.idList = idList;
        table.idField = 0;
        table.fields = {
            Field{ Store::Plain, 32, 1 },
            Field{ Store::Plain, 32, 1, true },
            Field{ Store::Plain, 16, 3 },
            Field{ Store::Bits, 5, 1 },
            Field{ Store::Bits, 13, 4 },
            Field{ wdc5 ? Store::SignedBits : Store::Bits, 9, 1 },
            Field{ Store::Pallet, 6, 1 },
            Field{ Store::PalletArray, 4, 3 },
            Field{ Store::Common, 32, 1, false, false, 7 },
            Field{ Store::Plain, 64, 1 },
            Field{ Store::Plain, 8, 2 },
            Field{ Store::Bits, 7, 1, false, true },
        };
        table.sections.resize(sections);
        uint32_t id = 10;
        for (size_t s = 0; s < sections; ++s) {
            table.sections[s].key = s == 1 ? 0x0123456789ABCDEFull : 0;
            // The two fields with a sign hold values on both sides of their sign bit: a reader that forgets the sign,
            // or gives one to a field without, reads another number.
            for (uint32_t r = 0; r < 9; ++r, id += 3) {
                Row row;
                row.id = id;
                row.hasParent = r % 2 == 0;
                row.parent = 1000 + id;
                row.values = { { id }, {}, { id, id + 1, id + 2 }, { id % 32 }, { id, id * 3, id * 5, id * 7 }, { id * 37 % 512 }, { id % 4 * 1000 }, { id % 3, 2, id % 5 }, { r % 3 == 0 ? 7u : id }, { id, ~id }, { id % 256, r }, { id * 11 % 128 } };
                for (uint32_t& value : row.values[4]) {
                    value %= 1u << 13;
                }
                row.texts = { "", r % 4 == 0 ? "" : "text of row " + std::to_string(id) };
                table.sections[s].rows.push_back(row);
            }
            if (s != 1) {
                table.sections[s].copies = { { 5000 + static_cast<uint32_t>(s), id - 3 }, { 6000 + static_cast<uint32_t>(s), id - 6 } };
            }
        }
        return table;
    }
}

Table TextsInside(bool wdc5) {
    {
        Table table;
        table.wdc5 = wdc5;
        table.offsetMap = true;
        table.fields = { Field{ Store::Plain, 32, 1 }, Field{ Store::Plain, 32, 1, true }, Field{ Store::Plain, 16, 2 }, Field{ Store::Plain, 32, 1, true } };
        table.sections.resize(wdc5 ? 2 : 1);
        uint32_t id = 3;
        for (Section& section : table.sections) {
            for (uint32_t r = 0; r < 6; ++r, id += 2) {
                Row row;
                row.id = id;
                row.hasParent = true;
                row.parent = id * 2;
                row.values = { { id * 11 }, {}, { id, id + 1 }, {} };
                row.texts = { "", std::string(r * 3, 'a'), "", "second of " + std::to_string(id) };
                section.rows.push_back(row);
            }
        }
        return table;
    }
}

Table ManyFields() {
    {
        Table table;
        for (uint32_t f = 0; f < 120; ++f) {
            table.fields.push_back(f % 3 == 0 ? Field{ Store::Pallet, 3, 1 } : f % 3 == 1 ? Field{ Store::Bits, 7, 1 } : Field{ Store::Common, 32, 1, false, false, f });
        }
        table.sections.resize(4);
        uint32_t id = 1;
        for (Section& section : table.sections) {
            for (uint32_t r = 0; r < 12; ++r, ++id) {
                Row row;
                row.id = id;
                for (uint32_t f = 0; f < 120; ++f) {
                    row.values.push_back({ f % 3 == 0 ? (id + f) % 5 : f % 3 == 1 ? (id * f) % 128 : (r == 0 ? f : id) });
                }
                section.rows.push_back(row);
            }
        }
        return table;
    }
}

std::vector<std::pair<std::string, std::vector<std::byte>>> Samples() {
    std::vector<std::pair<std::string, std::vector<std::byte>>> samples;
    samples.emplace_back("built-every-kind", Make(EveryKind(true, 3, true)));
    samples.emplace_back("built-id-in-row", Make(EveryKind(true, 1, false)));
    samples.emplace_back("built-wdc1", Make(EveryKind(false, 1, true)));
    samples.emplace_back("built-texts-inside", Make(TextsInside(true)));
    samples.emplace_back("built-texts-inside-wdc1", Make(TextsInside(false)));
    samples.emplace_back("built-many-fields", Make(ManyFields()));
    samples.emplace_back("ModelFilePath", MakeNames({ { 1, "World\\Tree.m2" }, { 2, "World\\Rock.m2" }, { 900, "Creature\\Wolf\\Wolf.m2" } }));
    samples.emplace_back("TextureFilePath", MakeNames({ { 7, "Textures\\Bark.blp" }, { 8, "Textures\\Moss.blp" } }, true));
    return samples;
}

} // namespace Built
