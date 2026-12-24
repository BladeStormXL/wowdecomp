#include "engine/models/ModelKeysLoad.h"
#include <utility>
#include "engine/models/ModelSkeletonFile.h"
#include "engine/models/data/ModelRead.h"

// See ModelKeysLoad.h.

ModelKeysLoad::ModelKeysLoad(std::string fileName, std::shared_ptr<const ModelData> model, std::shared_ptr<const ModelSkeletonFile> skeletonFile)
    : fileName(std::move(fileName)), m_model(std::move(model)), m_skeletonFile(std::move(skeletonFile)) {
}

ModelKeysLoad::~ModelKeysLoad() = default;

std::byte* ModelKeysLoad::Make(uint32_t count, const void* anchor) {
    this->size = count;

    if (anchor) {
        this->stockFile.reset(static_cast<std::byte*>(OsAllocNear(anchor, count)));
        return this->stockFile.get();
    }

    return this->file.Make(count) ? this->file.bytes.get() : nullptr;
}

void ModelKeysLoad::Read(void* load) {
    static_cast<ModelKeysLoad*>(load)->Read();
}

void ModelKeysLoad::Read() {
    const std::span<const std::byte> bytes(this->stockFile ? this->stockFile.get() : this->file.bytes.get(), this->size);
    Formats::ReadReport report;
    report.file = this->fileName;

    for (Part& part : this->parts) {
        if (part.wantsModel) {
            part.model = ReadModelSequenceKeys(bytes, *this->m_model, part.sequence, report);
        }

        if (part.wantsSkeleton && !report.Refused()) {
            part.skeleton = ReadSkeletonSequenceKeys(bytes, *this->m_model->skeleton, part.sequence, report);
        }

        if (report.Refused()) {
            this->refusal = report.Text();
            return;
        }
    }

    // The keys have a block of their own.
    this->file = ModelFileBytes();
}
