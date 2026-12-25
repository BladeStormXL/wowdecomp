#include "engine/graphics/device/vulkan/PipelineList.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>
#include <windows.h>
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
static constexpr char s_listMagic[8] = { 'G', 'x', 'V', 'k', 'P', 'L', '0', '3' };

/// More than any file of the client has.
static constexpr long MOST_BYTES = 16 << 20;
static constexpr uint32_t MOST_ENTRY_CHARACTERS = 64;
static constexpr uint32_t MOST_CONSTANTS = 256;
/// Two for each pipeline.
static constexpr uint32_t MOST_PROGRAMS = 2 * PipelineList::MOST;

/// In the first slot of a marker whose session ended.
static constexpr uint64_t ENDED = UINT64_MAX;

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
    std::ranges::transform(targets.more, std::back_inserter(words), [](VkFormat format) { return static_cast<uint32_t>(format); });
}

static TargetFormats TakeTargets(WordReader& reader) {
    TargetFormats targets;
    targets.color = static_cast<VkFormat>(reader.Take(INT32_MAX));
    targets.depth = static_cast<VkFormat>(reader.Take(INT32_MAX));
    targets.samples = static_cast<VkSampleCountFlagBits>(reader.Take(VK_SAMPLE_COUNT_64_BIT));

    for (VkFormat& format : targets.more) {
        format = static_cast<VkFormat>(reader.Take(INT32_MAX));
    }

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

/// All but its programs.
static void Append(std::vector<uint32_t>& words, const PipelineDesc& desc) {
    Append(words, desc.Targets());
    words.insert(words.end(), { static_cast<uint32_t>(desc.topology), static_cast<uint32_t>(desc.polygonMode), desc.wholePixels, desc.blend, static_cast<uint32_t>(desc.source),
        static_cast<uint32_t>(desc.destination), desc.writeMask, desc.records, desc.attributeCount });

    for (uint32_t i = 0; i < desc.attributeCount; i++) {
        const AttributeWords attribute = std::bit_cast<AttributeWords>(desc.attributes[i]);
        words.insert(words.end(), attribute.begin(), attribute.end());
    }
}

static void Append(std::vector<uint32_t>& words, const ListedPipeline& pipeline) {
    words.insert(words.end(), { pipeline.vertex, pipeline.pixel, pipeline.unused });
    Append(words, pipeline.desc);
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
    desc.SetTargets(TakeTargets(reader));
    desc.topology = static_cast<VkPrimitiveTopology>(reader.Take(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN));
    desc.polygonMode = static_cast<VkPolygonMode>(reader.Take(VK_POLYGON_MODE_POINT));
    desc.wholePixels = reader.Take(1);
    desc.blend = reader.Take(1);
    desc.source = static_cast<VkBlendFactor>(reader.Take(VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA));
    desc.destination = static_cast<VkBlendFactor>(reader.Take(VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA));
    desc.writeMask = reader.Take(0xF);
    desc.records = reader.Take(1);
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

    for (uint32_t left = reader.Take(MOST_PROGRAMS); left && reader.Good(); left--) {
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
    std::erase_if(this->pipelines, [](const ListedPipeline& pipeline) { return pipeline.unused > MOST_UNUSED; });
    std::ranges::stable_sort(this->pipelines, {}, &ListedPipeline::unused);
    this->pipelines.resize(std::min<size_t>(this->pipelines.size(), MOST));

    // Only the programs of those that are left, in the order these name them.
    std::vector<ListedProgram> named;
    std::vector<uint32_t> numbers(this->programs.size(), UINT32_MAX);

    for (ListedPipeline& pipeline : this->pipelines) {
        for (uint32_t* program : { &pipeline.vertex, &pipeline.pixel }) {
            uint32_t& number = numbers[*program];

            if (number == UINT32_MAX) {
                number = static_cast<uint32_t>(named.size());
                named.push_back(this->programs[*program]);
            }

            *program = number;
        }
    }

    this->programs = std::move(named);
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

/// @param vertex  Program::hash, as @p pixel
static uint64_t IdentityOf(uint64_t vertex, uint64_t pixel, const PipelineDesc& desc) {
    std::vector<uint32_t> words = { static_cast<uint32_t>(vertex), static_cast<uint32_t>(vertex >> 32), static_cast<uint32_t>(pixel), static_cast<uint32_t>(pixel >> 32) };
    Append(words, desc);
    return std::clamp<uint64_t>(Pipelines::Hash(words.data(), words.size() * sizeof(uint32_t)), 1, ENDED - 1);
}

uint64_t PipelineList::Identity(const PipelineDesc& desc) {
    return IdentityOf(desc.vertex->hash, desc.pixel ? desc.pixel->hash : 0, desc);
}

uint64_t PipelineList::Identity(const ListedPipeline& pipeline) const {
    const auto hash = [this](uint32_t number) {
        const ListedProgram& program = this->programs[number];
        return Pipelines::HashProgram(program.words, program.entry, program.constants);
    };
    return IdentityOf(hash(pipeline.vertex), hash(pipeline.pixel), pipeline.desc);
}

ListMarker::~ListMarker() {
    if (this->m_file) {
        CloseHandle(this->m_file);
    }
}

std::optional<std::vector<uint64_t>> ListMarker::Open(const std::string& file) {
    // Nobody else may open it: what a client that runs has is not what a former one left.
    const HANDLE handle = CreateFileA(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    const bool isLeft = GetLastError() == ERROR_ALREADY_EXISTS;

    if (handle == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }

    this->m_file = handle;
    this->m_fileName = file;
    std::array<uint64_t, SLOTS> slots = {};
    DWORD bytes = 0;

    if (isLeft && !ReadFile(handle, slots.data(), sizeof(slots), &bytes, nullptr)) {
        slots = {};
    }

    for (uint32_t i = 0; i < SLOTS; i++) {
        this->Set(i, 0);
    }

    if (!isLeft || slots[0] == ENDED) {
        return std::nullopt;
    }

    std::vector<uint64_t> left(slots.begin(), slots.end());
    std::erase(left, 0);
    return left;
}

void ListMarker::Set(uint32_t slot, uint64_t pipeline) {
    if (this->m_file && slot < SLOTS) {
        // The system has it from here on, whatever becomes of the client.
        OVERLAPPED place = {};
        place.Offset = slot * sizeof(pipeline);
        DWORD bytes = 0;
        WriteFile(this->m_file, &pipeline, sizeof(pipeline), &bytes, &place);
    }
}

void ListMarker::Remove() {
    if (this->m_file) {
        // Another client may open it before it is gone, and it may not go at all.
        this->Set(0, ENDED);
        CloseHandle(std::exchange(this->m_file, nullptr));
        DeleteFileA(this->m_fileName.c_str());
    }
}

} // namespace GxVk
