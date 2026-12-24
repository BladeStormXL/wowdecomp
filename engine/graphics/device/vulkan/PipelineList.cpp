#include "engine/graphics/device/vulkan/PipelineList.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <optional>
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/WholeFile.h"

namespace GxVk {

/// The head of the file, before its words. The hash is theirs.
struct ListHeader {
    char magic[8];
    uint64_t words;
    uint64_t hash;
};

static_assert(sizeof(ListHeader) == 24);

/// Its last two characters are the version of the layout: raise it when that changes.
static constexpr char s_listMagic[8] = { 'G', 'x', 'V', 'k', 'P', 'L', '0', '1' };

/// More than any file of the client has.
static constexpr long MOST_BYTES = 16 << 20;
static constexpr uint32_t MOST_ENTRY_CHARACTERS = 64;
static constexpr uint32_t MOST_CONSTANTS = 256;

using AttributeWords = std::array<uint32_t, 2>;
static_assert(sizeof(AttributeWords) == sizeof(VertexAttribute));

/**
 * Takes the words of a file one after the other. Past the end, or once one is out of its bounds, it gives zeros and is not good.
 */
class WordReader {
    public:
    explicit WordReader(const std::vector<uint32_t>& words) : m_words(words) {}

    uint32_t Take(uint32_t most = UINT32_MAX) {
        const uint32_t word = this->m_at < this->m_words.size() ? this->m_words[this->m_at] : 0;
        this->m_good = this->m_good && this->m_at < this->m_words.size() && word <= most;
        this->m_at++;
        return this->m_good ? word : 0;
    }

    bool Good() const { return this->m_good; }
    bool AtEnd() const { return this->m_good && this->m_at == this->m_words.size(); }

    private:
    const std::vector<uint32_t>& m_words;
    size_t m_at = 0;
    bool m_good = true;
};

static void Append(std::vector<uint32_t>& words, const TargetFormats& targets) {
    words.insert(words.end(), { static_cast<uint32_t>(targets.color), static_cast<uint32_t>(targets.depth), static_cast<uint32_t>(targets.samples) });
}

static TargetFormats TakeTargets(WordReader& reader) {
    TargetFormats targets;
    targets.color = static_cast<VkFormat>(reader.Take(INT32_MAX));
    targets.depth = static_cast<VkFormat>(reader.Take(INT32_MAX));
    targets.samples = static_cast<VkSampleCountFlagBits>(reader.Take(VK_SAMPLE_COUNT_64_BIT));
    return targets;
}

static void Append(std::vector<uint32_t>& words, const ListedProgram& program) {
    words.insert(words.end(), { static_cast<uint32_t>(program.words), static_cast<uint32_t>(program.words >> 32), static_cast<uint32_t>(program.entry.size()) });
    std::transform(program.entry.begin(), program.entry.end(), std::back_inserter(words), [](char c) { return static_cast<uint32_t>(static_cast<uint8_t>(c)); });
    words.push_back(static_cast<uint32_t>(program.constants.size()));
    words.insert(words.end(), program.constants.begin(), program.constants.end());
}

static ListedProgram TakeProgram(WordReader& reader) {
    ListedProgram program;
    program.words = reader.Take();
    program.words |= static_cast<uint64_t>(reader.Take()) << 32;

    for (uint32_t left = reader.Take(MOST_ENTRY_CHARACTERS); left; left--) {
        program.entry.push_back(static_cast<char>(reader.Take(127)));
    }

    for (uint32_t left = reader.Take(MOST_CONSTANTS); left; left--) {
        program.constants.push_back(reader.Take());
    }

    return program;
}

static void Append(std::vector<uint32_t>& words, const ListedPipeline& pipeline) {
    const PipelineDesc& desc = pipeline.desc;
    words.insert(words.end(), { pipeline.vertex, pipeline.pixel, pipeline.unused });
    Append(words, TargetFormats{ desc.colorFormat, desc.depthFormat, desc.samples });
    words.insert(words.end(), { static_cast<uint32_t>(desc.topology), static_cast<uint32_t>(desc.polygonMode), desc.wholePixels, desc.blend, static_cast<uint32_t>(desc.source),
        static_cast<uint32_t>(desc.destination), desc.writeMask, desc.attributeCount });

    for (uint32_t i = 0; i < desc.attributeCount; i++) {
        const AttributeWords attribute = std::bit_cast<AttributeWords>(desc.attributes[i]);
        words.insert(words.end(), attribute.begin(), attribute.end());
    }
}

/**
 * @return nothing when a value has no meaning
 */
static std::optional<ListedPipeline> TakePipeline(WordReader& reader, uint32_t programs) {
    ListedPipeline pipeline;
    PipelineDesc& desc = pipeline.desc;
    pipeline.vertex = reader.Take();
    pipeline.pixel = reader.Take();
    pipeline.unused = reader.Take();
    const TargetFormats targets = TakeTargets(reader);
    desc.colorFormat = targets.color;
    desc.depthFormat = targets.depth;
    desc.samples = targets.samples;
    desc.topology = static_cast<VkPrimitiveTopology>(reader.Take(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN));
    desc.polygonMode = static_cast<VkPolygonMode>(reader.Take(VK_POLYGON_MODE_POINT));
    desc.wholePixels = reader.Take(1);
    desc.blend = reader.Take(1);
    desc.source = static_cast<VkBlendFactor>(reader.Take(VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA));
    desc.destination = static_cast<VkBlendFactor>(reader.Take(VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA));
    desc.writeMask = reader.Take(0xF);
    desc.attributeCount = reader.Take(static_cast<uint32_t>(std::size(desc.attributes)));
    bool good = pipeline.vertex < programs && pipeline.pixel < programs && std::has_single_bit(static_cast<uint32_t>(desc.samples));

    for (uint32_t i = 0; i < desc.attributeCount; i++) {
        AttributeWords attribute;
        attribute[0] = reader.Take();
        attribute[1] = reader.Take();
        desc.attributes[i] = std::bit_cast<VertexAttribute>(attribute);
        good = good && desc.attributes[i].location < GXVK_INPUTS && desc.attributes[i].binding < Bindless::ZERO_BINDING;
    }

    return good && reader.Good() ? std::optional(pipeline) : std::nullopt;
}

/**
 * The words of the file when its head tells they are whole; empty if not.
 */
static std::vector<uint32_t> ReadWords(const std::string& file) {
    std::vector<uint32_t> words;
    FILE* stream = fopen(file.c_str(), "rb");

    if (!stream) {
        return words;
    }

    fseek(stream, 0, SEEK_END);
    const long bytes = ftell(stream);
    fseek(stream, 0, SEEK_SET);
    ListHeader header = {};

    if (bytes > static_cast<long>(sizeof(header)) && bytes <= MOST_BYTES && fread(&header, sizeof(header), 1, stream) == 1 && memcmp(header.magic, s_listMagic, sizeof(s_listMagic)) == 0
        && (bytes - sizeof(header)) % sizeof(uint32_t) == 0 && header.words == (bytes - sizeof(header)) / sizeof(uint32_t)) {
        words.resize(static_cast<size_t>(header.words));

        if (fread(words.data(), sizeof(uint32_t), words.size(), stream) != words.size() || Pipelines::Hash(words.data(), words.size() * sizeof(uint32_t)) != header.hash) {
            words.clear();
        }
    }

    fclose(stream);
    return words;
}

bool PipelineList::Read(const std::string& file) {
    *this = PipelineList();
    const std::vector<uint32_t> words = ReadWords(file);
    WordReader reader(words);
    PipelineList list;
    list.backBuffer = TakeTargets(reader);

    for (uint32_t left = reader.Take(); left && reader.Good(); left--) {
        list.programs.push_back(TakeProgram(reader));
    }

    bool good = reader.Good();

    for (uint32_t left = reader.Take(MOST); left && good; left--) {
        const std::optional<ListedPipeline> pipeline = TakePipeline(reader, static_cast<uint32_t>(list.programs.size()));
        good = pipeline.has_value();

        if (good) {
            list.pipelines.push_back(*pipeline);
        }
    }

    if (!good || !reader.AtEnd()) {
        return false;
    }

    *this = std::move(list);
    return true;
}

bool PipelineList::Write(const std::string& file) {
    std::stable_sort(this->pipelines.begin(), this->pipelines.end(), [](const ListedPipeline& a, const ListedPipeline& b) { return a.unused < b.unused; });
    this->pipelines.resize(std::min(this->pipelines.size(), MOST));
    std::vector<uint32_t> words;
    Append(words, this->backBuffer);
    words.push_back(static_cast<uint32_t>(this->programs.size()));

    for (const ListedProgram& program : this->programs) {
        Append(words, program);
    }

    words.push_back(static_cast<uint32_t>(this->pipelines.size()));

    for (const ListedPipeline& pipeline : this->pipelines) {
        Append(words, pipeline);
    }

    ListHeader header = {};
    memcpy(header.magic, s_listMagic, sizeof(s_listMagic));
    header.words = words.size();
    header.hash = Pipelines::Hash(words.data(), words.size() * sizeof(uint32_t));
    std::vector<uint8_t> bytes(sizeof(header) + words.size() * sizeof(uint32_t));
    memcpy(bytes.data(), &header, sizeof(header));
    memcpy(bytes.data() + sizeof(header), words.data(), words.size() * sizeof(uint32_t));
    return WriteWholeFile(file, bytes.data(), bytes.size());
}

} // namespace GxVk
