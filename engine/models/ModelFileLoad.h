#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include "engine/base/SIMD.h"

class M2Data;
class M2SkinProfile;
class ModelGeometryStore;
struct ModelData;
struct ModelSkeletonFile;
struct ModelSkin;

/** The bytes of a file, at a place the original's structures and those of the processor may lie at. */
struct ModelFileBytes {
    struct Free {
        void operator()(std::byte* bytes) const {
            SIMD::FreeA16(bytes);
        }
    };

    std::unique_ptr<std::byte[], Free> bytes;
    uint32_t size = 0;

    /// False without memory for them.
    bool Make(uint32_t count);
    /// Reads a file whole, now: not on the main thread. False for one that is missing, empty or cannot be read.
    bool Read(const char* fileName);
    std::span<const std::byte> All() const {
        return std::span<const std::byte>(this->bytes.get(), this->size);
    }
};

/**
 * What it takes to load a file of models: the bytes that are read, and what the readers make of them.
 *
 * It is the argument of the reads, one after the other: the file of the model, then its skin, whose name the first gives.
 * ReadModelFile and ReadSkinFile run on the thread that parses a file once it is read, and touch nothing but the load;
 * the main thread does not look at it meanwhile. Between the two, and after them, it belongs to the main thread, which
 * hands what was made to CM2Shared. A file that is let go while a thread still works on its load leaves it to the end of
 * that read.
 */
class ModelFileLoad {
    public:
    ModelFileLoad(const char* fileName, uint32_t namedBones);
    /// On the main thread: the geometry goes with it.
    ~ModelFileLoad();
    ModelFileLoad(const ModelFileLoad&) = delete;
    ModelFileLoad& operator=(const ModelFileLoad&) = delete;

    /// Read modelFile, and skinFile.
    void ReadModelFile();
    void ReadSkinFile();
    /// The same, as a read calls them.
    static void ReadModelFile(void* load);
    static void ReadSkinFile(void* load);

    bool Refused() const {
        return !this->refusal.empty();
    }

    const std::string fileName;
    ModelFileBytes modelFile;
    ModelFileBytes skinFile;

    /// Why the file cannot be used, with its name; empty while nothing is wrong with it.
    std::string refusal;

    /// Of ReadModelFile. The model is in the original's layout: M2Data and M2SkinProfile are made of its files too.
    bool stockLayout = false;
    ModelFileBytes stockModel;
    /// The skeleton the model uses when it is of a file of its own; else null.
    std::shared_ptr<ModelSkeletonFile> skeletonFile;
    /// The skeleton whose list names the files of the keys, when neither the model nor its skeleton has one; else null.
    std::shared_ptr<const ModelSkeletonFile> keysSkeletonFile;
    std::unique_ptr<const ModelData> model;
    std::string skinFileName;

    /// Of ReadSkinFile.
    std::unique_ptr<const ModelSkin> skin;
    std::unique_ptr<ModelGeometryStore> geometry;

    private:
    /// How many bones a draw may name: it chooses among the skins of a file of the original.
    const uint32_t m_namedBones;
};
