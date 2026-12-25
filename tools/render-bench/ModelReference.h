#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "engine/models/data/ModelRead.h"

using Formats::Bytes;
using Formats::ReadReport;

class CM2Model;
class CM2Shared;
class M2Data;
class M2SkinProfile;

/** What differs between two readings of the same files: how many times, and the first file it was seen in. */
struct ModelDifferences {
    std::map<std::string, std::pair<uint64_t, std::string>> found;
    /// What differs for a reason that is known and written beside its count.
    std::map<std::string, std::pair<uint64_t, std::string>> explained;
    const std::string* file = nullptr;
    uint64_t fieldsCompared = 0;
    uint64_t listsCompared = 0;
    uint64_t keyBytesCompared = 0;
    uint64_t valuesCompared = 0;
    uint64_t valuesDifferent = 0;

    bool Same(bool same, const char* what) {
        fieldsCompared++;

        if (!same) {
            auto& entry = found[what];

            if (!entry.first++) {
                entry.second = *file;
            }
        }

        return same;
    }

    void Explain(const char* what) {
        auto& entry = explained[what];

        if (!entry.first++) {
            entry.second = *file;
        }
    }

    void Print() const;
};

/**
 * A stock model as the client reads it today: the bytes of the file with every offset turned into a place in memory,
 * what the loading of a skin checks, and the keys of a sequence put in place when its file arrives. It is compared
 * here with what the readers of ModelRead.h make of the same bytes.
 */
class ModelReference {
    public:
    ModelReference();
    ~ModelReference();

    /// Reads a copy of the file as the client does. False when the client refuses it.
    bool Load(Bytes file, size_t roomForKeys);
    /// How long the last Load took, without the copy.
    double seconds = 0.0;

    /// Every member of the model and of its skeleton, and every list of keys the file holds.
    void Compare(const ModelData& model, ModelDifferences& differences);
    /// Reads a copy of a skin as the client does. False when the client refuses it; `why` is then its reason.
    bool LoadSkin(Bytes file, const char*& why);
    /// The sections, the batches, and the vertices and indices as the client sends them to the card.
    void CompareSkin(const ModelSkin& skin, const ModelSkinGeometry& geometry, const ModelData& model, ModelDifferences& differences);
    /// Puts the keys of a sequence in place from its file as the client does, and compares the lists of that sequence.
    void CompareKeys(uint32_t sequence, Bytes file, const ModelData& model, const ModelSequenceKeys* modelKeys, const ModelSequenceKeys* skeletonKeys, ModelDifferences& differences);
    /// The value of every track at several times of several sequences, by the client's functions and by
    /// ModelTracks.h: the same bits. `sequence` is the one whose keys were just put in place, or -1 for those the
    /// file of the model holds.
    void CompareValues(const ModelData& model, int64_t sequence, const ModelSequenceKeys* modelKeys, const ModelSequenceKeys* skeletonKeys, ModelDifferences& differences);

    const M2Data& Data() const { return *m_data; }

    private:
    struct Walk;

    std::vector<std::byte> m_bytes;
    std::vector<std::byte> m_skinBytes;
    size_t m_fileSize = 0;
    size_t m_keysAt = 0;
    M2Data* m_data = nullptr;
    M2SkinProfile* m_skin = nullptr;
    CM2Shared* m_shared = nullptr;
    CM2Model* m_instance = nullptr;
    std::vector<uint32_t> m_loops;
};
