#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>
#include "engine/models/data/ModelRead.h"

using Formats::Bytes;
using Formats::ReadReport;

/**
 * What the check of the models needs that does not touch the archives nor the rest of the client: the use of what a
 * reader accepted, the sink that receives the geometry of a skin, and the damage done to a copy of a file. A program
 * that links the readers alone uses the same.
 */

/** Bytes that end where a page nobody may read starts: a read past their end stops the program at once. */
class ModelGuardedBytes {
    public:
    explicit ModelGuardedBytes(size_t size);
    ~ModelGuardedBytes();
    ModelGuardedBytes(const ModelGuardedBytes&) = delete;
    ModelGuardedBytes& operator=(const ModelGuardedBytes&) = delete;

    Bytes All() const {
        return { bytes, size };
    }

    std::byte* bytes;
    size_t size;

    private:
    std::byte* m_base;
};

class ModelRandom {
    public:
    explicit ModelRandom(uint64_t seed = 0x2545F4914F6CDD1Dull) : m_state(seed) {}

    uint32_t Next() {
        m_state = m_state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<uint32_t>(m_state >> 32);
    }

    uint32_t Below(uint64_t bound) {
        return bound ? static_cast<uint32_t>(this->Next() % bound) : 0;
    }

    private:
    uint64_t m_state;
};

/**
 * A copy of a file with one kind of damage, in a block that ends exactly where it ends: cut short, a chunk of
 * another length, bytes changed, counts and offsets made too large, small numbers put where the lists that name other
 * things are.
 *
 * @param chunksStart    where the chunks of the file start, or SIZE_MAX for a file without chunks
 */
std::unique_ptr<ModelGuardedBytes> ModelDamage(Bytes file, size_t chunksStart, ModelRandom& random);

/** A number made of what was read, the same in every run and for every build whose readers give the same. */
class ModelDigest {
    public:
    template <class T>
        requires std::is_arithmetic_v<T> || std::is_enum_v<T>
    void Add(T value) {
        uint64_t word = 0;
        memcpy(&word, &value, sizeof(value));
        m_value = (m_value ^ word) * 1099511628211ull;
        m_value ^= m_value >> 29;
    }

    /// Eight bytes at a time. A word that is an address of the block `base` starts counts as its distance from there.
    void Add(Bytes bytes, uintptr_t base = 0) {
        for (size_t at = 0; at < bytes.size(); at += 8) {
            uint64_t word = 0;
            memcpy(&word, bytes.data() + at, std::min<size_t>(8, bytes.size() - at));
            this->Add(base && word - base <= bytes.size() ? word - base : word);
        }

        this->Add(bytes.size());
    }

    uint64_t Value() const {
        return m_value;
    }

    private:
    uint64_t m_value = 14695981039346656037ull;
};

/** Receives the geometry of a skin in memory of its own, and checks what it is given. */
class ModelCheckSink : public ModelGeometrySink {
    public:
    std::span<ModelVertex> MakeVertices(uint32_t count) override;
    std::span<uint16_t> MakeIndices(uint32_t count) override;
    void Take(const ModelSkin& skin, const ModelSkinGeometry& geometry) override;
    void Drop() override;

    std::vector<ModelVertex> vertices;
    std::vector<uint16_t> indices;
    ModelSkinGeometry geometry;
    uint32_t taken = 0;
    uint32_t dropped = 0;
    uint32_t asked = 0;
    /// What Take was given is not what was made, or is not whole.
    bool fault = false;
};

/**
 * Uses what a reader accepted as the client will: every span is read to its end, every number that names something
 * else is followed, and tracks are read at a few times. False, with a line printed, when something does not hold.
 */
bool ModelUse(const SkeletonData& skeleton, ModelRandom& random);
bool ModelUse(const ModelData& model, ModelRandom& random);
bool ModelUse(const ModelSkin& skin, const ModelCheckSink& sink, const ModelData& model);
bool ModelUse(const ModelSequenceKeys& keys, const ModelTrackCounts& counts);
bool ModelUse(const BoneSetData& set);

/**
 * Whether two reads of one file gave the same block. Two words are the same when their bytes are, or when each is an
 * address of its own block, as far from its start. `why` says where they part.
 *
 * The same bytes may be a fault still: an address of one of the blocks, which the other then points into. A word of
 * data can look like one by chance. `inOneBlock` gets the first such word; a third read, compared with the one in
 * doubt while all the blocks are there, tells the two apart: data is the same again, an address is not.
 */
bool ModelSameBlock(const ModelBlock& a, const ModelBlock& b, std::string& why, std::string& inOneBlock);

/**
 * Reads small files made to ask for much memory or much time, each with a twin that is whole. False, with a line
 * marked, when one is read, takes the memory it asks for, or when a twin is refused.
 */
bool ModelCrafted();

namespace Formats {
class FileNames;
}

/** One file kept for the damaged copies, with what it is read with. */
struct ModelSample {
    enum KIND : uint32_t { MODEL, SKIN, MODEL_UNDER_SKIN, KEYS, SKELETON, SKELETON_KEYS, BONE_SET, KIND_COUNT };

    KIND kind = MODEL;
    Bytes file;
    /// The file of the model of a skin, and the model as it was read; the skeleton of a file of its own.
    Bytes modelFile;
    const ModelData* model = nullptr;
    const SkeletonData* skeleton = nullptr;
    const Formats::FileNames* names = nullptr;
    uint32_t sequence = 0;
};

/**
 * Reads one damaged copy of a sample and uses what the reader accepted. For MODEL_UNDER_SKIN the damage is done to
 * the file of the model, and the skin is read whole against it.
 *
 * @param accepted    whether the reader accepted the copy
 * @return            false, with a line printed, when what was accepted is not safe
 */
bool ModelReadDamaged(const ModelSample& sample, ModelRandom& random, bool& accepted);
