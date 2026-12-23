#include "engine/formats/Chunks.h"

namespace Formats {

std::string TagText(uint32_t tag, TagOrder order) {
    std::string text(4, '?');
    for (int i = 0; i < 4; ++i) {
        const int shift = order == TagOrder::Reversed ? 24 - 8 * i : 8 * i;
        const char letter = static_cast<char>(tag >> shift & 0xFF);
        if (letter >= 0x20 && letter < 0x7F) {
            text[static_cast<size_t>(i)] = letter;
        }
    }
    return text;
}

bool ChunkWalk::Next(Chunk& chunk) {
    if (this->Failed() || this->m_at >= this->m_block.size()) {
        return false;
    }
    const size_t left = this->m_block.size() - this->m_at;
    if (left < HEADER_SIZE) {
        this->Fail("a chunk header is cut short");
        return false;
    }
    const uint32_t tag = Load<uint32_t>(this->m_block, this->m_at);
    const uint32_t size = Load<uint32_t>(this->m_block, this->m_at + 4);
    if (size > left - HEADER_SIZE) {
        this->Fail("a chunk is longer than what is left of the file");
        return false;
    }
    chunk.tag = tag;
    chunk.data = this->m_block.subspan(this->m_at + HEADER_SIZE, size);
    chunk.offset = this->m_at;
    chunk.place = this->m_place + this->m_at + HEADER_SIZE;
    this->m_at += HEADER_SIZE + size;
    return true;
}

void ChunkWalk::Fail(const char* reason) {
    this->m_fault = reason;
}

const ChunkRule* ChunkCatalog::Find(uint32_t tag) const {
    for (const ChunkRule& rule : this->rules) {
        if (rule.tag == tag) {
            return &rule;
        }
    }
    return nullptr;
}

const char* ChunkCatalog::SizeFault(const ChunkRule& rule, size_t size) {
    if (rule.fixedSize != 0 && size != rule.fixedSize) {
        return "its size is not the fixed size of this chunk";
    }
    if (rule.recordSize != 0 && size % rule.recordSize != 0) {
        return "its size is not a whole number of records";
    }
    return nullptr;
}

void ChunkCensus::Count(const ChunkCatalog& catalog, uint32_t tag, size_t size, bool firstInFile) {
    ChunkCount& count = this->m_counts[&catalog][tag];
    count.chunks += 1;
    count.bytes += size;
    count.files += firstInFile ? 1 : 0;
}

void ChunkCensus::Merge(const ChunkCensus& other) {
    for (const auto& [catalog, tags] : other.m_counts) {
        auto& mine = this->m_counts[catalog];
        for (const auto& [tag, count] : tags) {
            ChunkCount& sum = mine[tag];
            sum.files += count.files;
            sum.chunks += count.chunks;
            sum.bytes += count.bytes;
        }
    }
}

ChunkCount ChunkCensus::Of(const ChunkCatalog& catalog, uint32_t tag) const {
    const std::map<uint32_t, ChunkCount>* tags = this->Of(catalog);
    if (!tags) {
        return {};
    }
    const auto found = tags->find(tag);
    return found == tags->end() ? ChunkCount{} : found->second;
}

const std::map<uint32_t, ChunkCount>* ChunkCensus::Of(const ChunkCatalog& catalog) const {
    const auto found = this->m_counts.find(&catalog);
    return found == this->m_counts.end() ? nullptr : &found->second;
}

} // namespace Formats
