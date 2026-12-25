#include "engine/models/ModelBoneSets.h"
#include <algorithm>
#include <string>
#include <unordered_map>
#include <utility>
#include "engine/base/Jobs.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/models/ModelFileLoad.h"
#include "engine/models/data/ModelRead.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/WorldFileNames.h"

// See ModelBoneSets.h.

namespace {

/// Those a model has. The table does not keep them alive. For the main thread.
std::unordered_map<uint32_t, std::weak_ptr<ModelBoneSetFile>> s_files;

/// As the pictures of characters: a face comes with its skin.
constexpr uint8_t PRIORITY = 130;

} // namespace

/// The argument of the read. It keeps the file: a model may let go of it before the read is over.
struct ModelBoneSetFile::Load {
    std::shared_ptr<ModelBoneSetFile> set;
    std::string fileName;
    ModelFileBytes file;
    /// Why the file cannot be used; empty while nothing is wrong with it.
    std::string refusal;
    std::vector<uint16_t> places;
    std::vector<C44Matrix> matrices;
};

ModelBoneSetFile::ModelBoneSetFile(uint32_t number)
    : m_number(number) {
}

ModelBoneSetFile::~ModelBoneSetFile() = default;

std::shared_ptr<ModelBoneSetFile> ModelBoneSetFile::Of(uint32_t number) {
    JOBS_ASSERT_SERIAL();
    std::shared_ptr<ModelBoneSetFile> set = s_files[number].lock();

    if (!set) {
        std::erase_if(s_files, [](const auto& entry) { return entry.second.expired(); });
        set = std::make_shared<ModelBoneSetFile>(number);
        s_files[number] = set;
        set->Start(set);
    }

    return set;
}

void ModelBoneSetFile::Start(const std::shared_ptr<ModelBoneSetFile>& self) {
    char name[260];
    WorldFileNames::Find(this->m_number, "bone", name, sizeof(name));
    std::unique_ptr<Load> load = std::make_unique<Load>();
    load->set = self;
    load->fileName = name;
    SFileImpl* file = nullptr;

    if (!SFileOpenFile(name, &file)) {
        CGxDevice::Log("Bone set refused: %s: the file is not there", load->fileName.c_str());
        return;
    }

    const uint32_t size = SFileGetFileSize(file, nullptr);
    CAsyncObject* const object = size && load->file.Make(size) ? AsyncFileReadAllocObject() : nullptr;

    if (!object) {
        CGxDevice::Log("Bone set refused: %s: the file is empty, or there is no memory for it", load->fileName.c_str());
        SFileCloseFile(file);
        return;
    }

    object->file = file;
    object->buffer = load->file.bytes.get();
    object->size = size;
    object->userPostloadCallback = &ModelBoneSetFile::Finish;
    object->userParseCallback = &ModelBoneSetFile::Parse;
    object->userParseArg = load.get();
    object->priority = PRIORITY;
    object->userArg = load.release();
    this->m_reading = object;
    AsyncFileReadObject(object, 0);
}

void ModelBoneSetFile::Parse(void* argument) {
    Load& load = *static_cast<Load*>(argument);
    Formats::ReadReport report;
    report.file = load.fileName;
    const std::unique_ptr<BoneSetData> data = ReadBoneSet(load.file.All(), report);

    if (!data) {
        load.refusal = report.Text();
        return;
    }

    for (size_t i = 0; i < data->bones.size(); i++) {
        const uint16_t bone = data->bones[i];
        const std::span<const float> rows = data->matrices.subspan(i * 16, 16);

        if (bone >= load.places.size()) {
            load.places.resize(bone + size_t{ 1 });
        }

        load.places[bone] = static_cast<uint16_t>(i + 1);
        load.matrices.push_back(C44Matrix(rows[0], rows[1], rows[2], rows[3], rows[4], rows[5], rows[6], rows[7], rows[8], rows[9], rows[10], rows[11], rows[12], rows[13], rows[14], rows[15]));
    }
}

void ModelBoneSetFile::Finish(void* argument) {
    JOBS_ASSERT_SERIAL();
    const std::unique_ptr<Load> load(static_cast<Load*>(argument));
    ModelBoneSetFile& set = *load->set;

    if (set.m_reading->readFailed) {
        load->refusal = load->fileName + ": the file could not be read";
    }

    AsyncFileReadDestroyObject(set.m_reading);
    set.m_reading = nullptr;

    if (!load->refusal.empty()) {
        CGxDevice::Log("Bone set refused: %s", load->refusal.c_str());
        return;
    }

    set.m_places = std::move(load->places);
    set.m_matrices = std::move(load->matrices);
}

void ModelBoneSetFile::Wait() const {
    if (this->m_reading) {
        AsyncFileReadWait(this->m_reading);
    }
}

void ModelBoneSets::Ask(std::span<const uint32_t> files) {
    const Files& last = this->m_next.empty() ? this->m_worn : this->m_next;

    if (std::ranges::equal(files, last, {}, {}, [](const std::shared_ptr<ModelBoneSetFile>& file) { return file->Number(); })) {
        return;
    }

    Files next;
    next.reserve(files.size());

    for (const uint32_t file : files) {
        next.push_back(ModelBoneSetFile::Of(file));
    }

    this->m_next = std::move(next);
}

bool ModelBoneSets::AreRead(bool wait) const {
    for (const std::shared_ptr<ModelBoneSetFile>& file : this->m_next) {
        if (wait) {
            file->Wait();
        }

        if (!file->IsRead()) {
            return false;
        }
    }

    return true;
}

void ModelBoneSets::Update() {
    if (!this->m_next.empty() && this->AreRead(false)) {
        this->m_worn = std::exchange(this->m_next, {});
    }
}
