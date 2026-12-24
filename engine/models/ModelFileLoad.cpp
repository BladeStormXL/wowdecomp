#include "engine/models/ModelFileLoad.h"
#include <cstdio>
#include <cstring>
#include <iterator>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/formats/layouts/ModelChunks.h"
#include "engine/models/ModelGeometry.h"
#include "engine/models/ModelSkeletonFile.h"
#include "engine/models/data/ModelRead.h"
#include "engine/services/WorldFileNames.h"

// See ModelFileLoad.h.

namespace {

/// The name of a file without its extension.
std::string BaseOf(const std::string& fileName) {
    const size_t dot = fileName.rfind('.');
    return dot == std::string::npos ? fileName : fileName.substr(0, dot);
}

/**
 * The skin a file of the original is drawn with: the first whose draws name no more bones than a draw may. Its skins are
 * the last of the four the format has, in this order.
 *
 * @return    a number past the skins when none does
 */
uint32_t ChooseStockSkin(uint32_t skins, uint32_t namedBones) {
    static constexpr uint32_t BONES_OF_SKINS[] = { 256, 64, 53, 21 };
    constexpr uint32_t COUNT = static_cast<uint32_t>(std::size(BONES_OF_SKINS));

    for (uint32_t i = skins > COUNT ? skins - COUNT : 0; i < skins; i++) {
        if (BONES_OF_SKINS[COUNT + i - skins] <= namedBones) {
            return i;
        }
    }

    return skins;
}

} // namespace

bool ModelFileBytes::Make(uint32_t count) {
    this->bytes.reset(static_cast<std::byte*>(SIMD::AllocA16(count, __FILE__, __LINE__)));
    this->size = this->bytes ? count : 0;
    return this->bytes != nullptr;
}

bool ModelFileBytes::Read(const char* fileName) {
    SFileImpl* file = nullptr;

    if (!SFileOpenFile(fileName, &file)) {
        return false;
    }

    const uint32_t count = SFileGetFileSize(file, nullptr);
    const bool wasRead = count && this->Make(count) && SFileReadFile(file, this->bytes.get(), count, nullptr, nullptr, 0);
    SFileCloseFile(file);
    return wasRead;
}

ModelFileLoad::ModelFileLoad(const char* fileName, uint32_t namedBones)
    : fileName(fileName), m_namedBones(namedBones) {
}

ModelFileLoad::~ModelFileLoad() = default;

void ModelFileLoad::ReadModelFile(void* load) {
    static_cast<ModelFileLoad*>(load)->ReadModelFile();
}

void ModelFileLoad::ReadSkinFile(void* load) {
    static_cast<ModelFileLoad*>(load)->ReadSkinFile();
}

void ModelFileLoad::ReadModelFile() {
    Formats::ReadReport report;
    report.file = this->fileName;
    ModelFileFacts facts;

    if (!ReadModelFacts(this->modelFile.All(), facts, report)) {
        this->refusal = report.Text();
        return;
    }

    ModelReadContext context;

    if (facts.skeletonFile) {
        this->skeletonFile = GetModelSkeletonFile(facts.skeletonFile);
        context.skeleton = this->skeletonFile->data.get();

        if (!context.skeleton) {
            this->refusal = this->fileName + ": its skeleton: " + this->skeletonFile->refusal;
            return;
        }
    }

    // Only a file made of chunks names others by number.
    context.names = facts.chunked ? &WorldFileNames::All() : nullptr;
    this->model = ReadModel(this->modelFile.All(), context, report);

    if (!this->model) {
        this->refusal = report.Text();
        return;
    }

    const SkeletonData& skeleton = *this->model->skeleton;

    if (skeleton.parentFile && this->model->keysFiles.empty() && skeleton.keysFiles.empty()) {
        // One that is missing leaves the model without the files of its keys: it has those it holds.
        this->keysSkeletonFile = GetModelSkeletonFile(skeleton.parentFile);
    }

    const bool stock = facts.version == Formats::Models::STOCK_VERSION;
    // The skins of a newer file name every bone they use: the first is the whole model.
    const uint32_t skinNumber = stock ? ChooseStockSkin(this->model->skinCount, this->m_namedBones) : 0;

    if (skinNumber >= this->model->skinCount) {
        this->refusal = this->fileName + ": model: none of its " + std::to_string(this->model->skinCount) + " skins can be drawn";
        return;
    }

    if (skinNumber < this->model->skinFiles.size()) {
        char name[260];
        WorldFileNames::Find(this->model->skinFiles[skinNumber], "skin", name, sizeof(name));
        this->skinFileName = name;
    } else {
        char number[16];
        snprintf(number, sizeof(number), "%02u.skin", skinNumber);
        this->skinFileName = BaseOf(this->fileName) + number;
    }

    this->stockLayout = stock && !facts.chunked;

    if (this->stockLayout) {
        // The places of the original's structures are written over their offsets: they have bytes of their own, for the
        // reader of the skin finds the vertices in those of the file.
        if (!this->stockModel.Make(this->modelFile.size)) {
            this->refusal = this->fileName + ": model: no memory";
            return;
        }

        memcpy(this->stockModel.bytes.get(), this->modelFile.bytes.get(), this->modelFile.size);
    }
}

void ModelFileLoad::ReadSkinFile() {
    Formats::ReadReport report;
    report.file = this->skinFileName;
    this->geometry = MakeModelGeometry(this->fileName.c_str());
    this->skin = ReadModelSkin(this->skinFile.All(), this->modelFile.All(), *this->model, this->geometry.get(), report);

    if (!this->skin) {
        this->refusal = report.Text();
    }

    // Nothing needs the bytes of the model any more.
    this->modelFile = ModelFileBytes();
}
