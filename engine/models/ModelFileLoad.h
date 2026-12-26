#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include "engine/base/SIMD.h"

class CM2Shared;
class ModelGeometryStore;
struct ModelData;
struct ModelSkeletonFile;
struct ModelSkin;

/** The bytes of a file. */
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
 * ReadModelFile and ReadSkinFile run on the thread that parses a file once it is read, and touch nothing but the load.
 * Between the two, and after them, it belongs to the main thread, which hands what was made to CM2Shared. While
 * ReadSkinFile runs, the main thread reads `model` too (CM2Shared::Model): neither of them changes it any more. It looks
 * at nothing else of the load before the read has ended. A file that is let go while a thread still works on its load leaves it to the end of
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

    /// Of ReadModelFile. The skeleton the model uses when it is of a file of its own; else null.
    std::shared_ptr<ModelSkeletonFile> skeletonFile;
    std::unique_ptr<const ModelData> model;
    std::string skinFileName;

    /// Of ReadSkinFile.
    std::unique_ptr<const ModelSkin> skin;
    std::unique_ptr<ModelGeometryStore> geometry;

    private:
    /// How many bones a draw may name: it chooses among the skins of a file of the original.
    const uint32_t m_namedBones;
};

/**
 * What it takes to load a lower level of detail of a file that is read: the skin is read as one of ModelFileLoad, then Read runs on the
 * thread that parses it. The vertices of the level are in the file of the model, whose bytes nothing has kept: Read reads them again.
 */
struct ModelLevelLoad {
    ModelLevelLoad();
    /// On the main thread: the geometry goes with it.
    ~ModelLevelLoad();
    ModelLevelLoad(const ModelLevelLoad&) = delete;
    ModelLevelLoad& operator=(const ModelLevelLoad&) = delete;

    /// The argument is the load.
    static void Read(void* load);

    /// Who asked, and for which level: for the main thread.
    CM2Shared* shared = nullptr;
    uint32_t level = 0;

    std::string fileName;
    std::string skinFileName;
    ModelFileBytes skinFile;
    std::shared_ptr<const ModelData> model;
    /// The skeleton of `model` may belong to it.
    std::shared_ptr<ModelSkeletonFile> skeletonFile;

    /// Of Read.
    std::string refusal;
    std::unique_ptr<const ModelSkin> skin;
    std::unique_ptr<ModelGeometryStore> geometry;
};
