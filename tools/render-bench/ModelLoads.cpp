#include "tools/render-bench/ModelLoads.h"

#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <span>
#include <string>
#include <vector>
#include "engine/base/Handle.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/images/Types.h"
#include "engine/math/geometry/CFacet.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelGeometry.h"
#include "engine/models/ModelSkeletonFile.h"
#include "engine/models/data/ModelData.h"
#include "engine/services/AsyncFile.h"
#include "engine/services/WorldFileNames.h"
#include "tools/render-bench/Clock.h"
#include "tools/render-bench/Startup.h"

namespace {

/// Files of the list the cases are played with.
constexpr size_t CASE_FILES = 48;
constexpr uint32_t DAMAGED_COPIES = 400;
constexpr uint32_t DAMAGED_KEYS = 200;

/// The making of the original's structures stops a build with assertions on a damaged file, where the others refuse it.
#if defined(WOWDECOMP_ASSERTIONS)
constexpr bool STOCK_DAMAGE = false;
#else
constexpr bool STOCK_DAMAGE = true;
#endif

CM2Scene* s_scene;
bool s_right = true;

void Expect(bool condition, const char* what) {
    printf("%s: %s\n", condition ? "ok" : "WRONG", what);
    fflush(stdout);
    s_right = s_right && condition;
}

CM2Model* Ask(const std::string& name) {
    return s_scene->CreateModel(name.c_str(), 0);
}

/// Has the calls of the files that are read made, until none is asked for any more. @return seconds of the main thread
double Finish() {
    double busy = 0.0;

    while (true) {
        const double start = ClockRealSeconds();
        AsyncFileReadPollHandler(nullptr, nullptr);
        busy += ClockRealSeconds() - start;

        if (!AsyncFileReadIsReading()) {
            return busy;
        }

        AsyncFileReadWaitForRead(1);
    }
}

/// Has the files no model uses any more freed, which the client does ten seconds later.
void Collect() {
    s_scene->m_cache->GarbageCollect(TRUE);
}

double Megabytes() {
    PROCESS_MEMORY_COUNTERS process = {};
    process.cb = sizeof(process);
    K32GetProcessMemoryInfo(GetCurrentProcess(), &process, sizeof(process));
    return static_cast<double>(process.PagefileUsage) / 1048576.0;
}

std::vector<std::string> Names(const std::string& list) {
    std::vector<std::string> names;

    if (const int every = atoi(list.c_str()); every > 0) {
        std::vector<std::string> all;
        StartupListFiles(".m2", all);

        for (size_t i = 0; i < all.size(); i += every) {
            names.push_back(all[i]);
        }

        return names;
    }

    std::ifstream file(list);

    for (std::string line; std::getline(file, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }

        const std::string name = line.substr(line.find_last_of('\t') + 1);

        if (name.size() > 3 && name.ends_with(".m2")) {
            names.push_back(name);
        }
    }

    return names;
}

bool IsReady(const CM2Model* model) {
    return model && model->m_shared->GetLoadState() == ModelLoadState::Ready;
}

/// What a file offers fits together.
bool IsWhole(const CM2Model* model) {
    const CM2Shared& shared = *model->m_shared;
    const ModelData* const data = shared.GetModelData();
    const ModelSkin* const skin = shared.GetSkin();
    const ModelGeometryStore* const geometry = shared.GetGeometry();

    if (shared.GetLoadState() != ModelLoadState::Ready) {
        return !data && !skin && !geometry && shared.GetTextures().empty();
    }

    return data && data->skeleton && skin && geometry && geometry->Vertices().size() == skin->vertexCount && geometry->Indices().size() == skin->indexCount && shared.GetTextures().size() == data->textures.size();
}

/// Loads the same files again and again: what a file held goes with it. Their textures stay, which are not its own.
void LoadAgain(const std::vector<std::string>& names) {
    constexpr uint32_t TIMES = 100;
    std::vector<HTEXTURE> kept;
    double grown = 0.0;

    for (size_t i = 0; i < names.size(); i += 6) {
        double before = 0.0;

        for (uint32_t time = 0; time < TIMES + 20; time++) {
            CM2Model* const model = Ask(names[i]);

            if (!model) {
                break;
            }

            Finish();

            if (!time) {
                for (const HTEXTURE texture : model->m_shared->GetTextures()) {
                    if (texture) {
                        kept.push_back(std::bit_cast<HTEXTURE>(HandleDuplicate(std::bit_cast<HOBJECT>(texture))));
                    }
                }
            } else if (time == 20) {
                before = Megabytes();
            }

            model->Release();
            Collect();
        }

        grown += before != 0.0 ? Megabytes() - before : 0.0;
    }

    for (const HTEXTURE texture : kept) {
        HandleClose(std::bit_cast<HOBJECT>(texture));
    }

    printf("%u loads of each of %zu files: %.1f MB more\n", TIMES, (names.size() + 5) / 6, grown);
    Expect(grown < 4.0, "a file that is let go gives its memory back");
}

/// Asks a model all that the game may ask of one that is not there, or not whole.
void Question(CM2Model* model) {
    TSGrowableArray<CFacet> facets;
    M2BoneSequenceInfo sequence;
    M2SequenceInfo info;
    CAaBox everywhere;
    everywhere.b = C3Vector(-1000.0f, -1000.0f, -1000.0f);
    everywhere.t = C3Vector(1000.0f, 1000.0f, 1000.0f);
    model->SetWorldTransform(C44Matrix());
    model->SetBoneSequence(M2_KEY_BONE_NONE, 4, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
    model->GetBoundingBox();
    model->GetBoundingSphere();
    model->GetMaxBoundingBoxPlusAttachments();
    model->GetCurrentBoundingBox();
    model->GetCurrentBoundingSphere();
    model->GetCollisionFacets(everywhere, C44Matrix(), facets);
    model->GetBoneSequenceInfo(M2_KEY_BONE_NONE, sequence);
    model->GetBoneSequenceId(M2_KEY_BONE_NONE);
    model->GetBoneSequenceSpeed(M2_KEY_BONE_NONE);
    model->GetBonePivot(M2_KEY_BONE_NONE);
    model->GetSequenceInfo(0, 0, info);
    model->HasSequence(0);
    model->HasEvent(0x50504324);
    model->GetEventPosition(0x50504324);
    model->GetEventWorldTransform(0x50504324);
    model->GetNumBatches();
    model->GetNumPrimitives();
    model->HasCamera(0);
    model->GetCameraById(0);
    model->Animate();

    if (model->HasAttachment(0) || !(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
        model->GetAttachmentPivot(0);
        model->GetAttachmentPosition(0);
    }

    model->GetAttachmentWorldTransform(0);
    model->GetAttachmentWorldScale(0);
}

/// A file in the layout of the stock client: only its skin says how many bones a draw may name.
bool IsStock(const CM2Shared& shared) {
    return shared.GetSkin() && shared.GetSkin()->boneCountMax;
}

/// The bytes of the structures of a file.
size_t OwnBytes(const CM2Shared& shared) {
    const ModelData* const model = shared.GetModelData();

    if (!model) {
        return 0;
    }

    return model->block.size + (model->ownSkeleton ? model->ownSkeleton->block.size : 0) + shared.GetSkin()->block.size + shared.GetGeometry()->Vertices().size_bytes() + shared.GetGeometry()->Indices().size_bytes();
}

/// The bytes of a texture on the card, in the format of its file, without its largest levels.
struct TextureWeight {
    uint64_t all = 0;
    uint64_t withoutLargest = 0;
    uint64_t withoutTwoLargest = 0;
    uint32_t side = 0;
};

/// @return false for a file that is not there, or that is no texture
bool WeighTexture(const std::string& name, TextureWeight& weight) {
    constexpr uint32_t HEADER_BYTES = offsetof(BLPHeader, m_extended);
    SFileImpl* file = nullptr;

    if (!SFileOpenFile(name.c_str(), &file)) {
        return false;
    }

    const auto header = std::make_unique<BLPHeader>();
    const bool read = SFileGetFileSize(file, nullptr) >= HEADER_BYTES && SFileReadFile(file, header.get(), HEADER_BYTES, nullptr, nullptr, 0) && !memcmp(&header->magic, "BLP2", 4);
    SFileCloseFile(file);

    if (!read) {
        return false;
    }

    weight.side = std::max(header->width, header->height);
    std::vector<uint64_t> levels;

    for (uint32_t i = 0; i < BLP_MIP_SLOTS && header->mipOffsets[i] && header->mipSizes[i]; i++) {
        const uint64_t pixels = uint64_t{ std::max(header->width >> i, 1u) } * std::max(header->height >> i, 1u);
        // What is not compressed in the file has four bytes for a pixel on the card.
        levels.push_back(header->colorEncoding == COLOR_DXT ? header->mipSizes[i] : pixels * 4);

        if (!header->hasMips || weight.side >> i <= 1) {
            break;
        }
    }

    // The last level stays, however few there are.
    for (size_t i = 0; i < levels.size(); i++) {
        const bool last = i + 1 == levels.size();
        weight.all += levels[i];
        weight.withoutLargest += i >= 1 || last ? levels[i] : 0;
        weight.withoutTwoLargest += i >= 2 || last ? levels[i] : 0;
    }

    return true;
}

/// Prints what files take, each counted once: on the card, their geometry and their textures; in the main memory, the rest.
void Weigh(const std::set<const CM2Shared*>& files) {
    constexpr double MB = 1048576.0;
    uint64_t vertices = 0;
    uint64_t indices = 0;
    uint64_t models = 0;
    uint64_t skins = 0;
    std::set<std::string> textures;

    for (const CM2Shared* const shared : files) {
        const ModelData* const model = shared->GetModelData();

        if (!model) {
            continue;
        }

        vertices += shared->GetGeometry()->Vertices().size_bytes();
        indices += shared->GetGeometry()->Indices().size_bytes();
        models += model->block.size + (model->ownSkeleton ? model->ownSkeleton->block.size : 0);
        skins += shared->GetSkin()->block.size;

        for (const ModelTexture& texture : model->textures) {
            std::string name = model->Name(texture.file);

            if (name.empty() && texture.file.id) {
                char found[260];
                WorldFileNames::Find(texture.file.id, "blp", found, sizeof(found));
                name = found;
            }

            if (!name.empty()) {
                std::transform(name.begin(), name.end(), name.begin(), [](char c) { return c == '/' ? '\\' : c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
                textures.insert(name);
            }
        }
    }

    TextureWeight sum;
    uint32_t missing = 0;
    std::map<uint32_t, std::pair<uint32_t, uint64_t>> sides;

    for (const std::string& name : textures) {
        TextureWeight weight;

        if (!WeighTexture(name, weight)) {
            missing++;
            continue;
        }

        sum.all += weight.all;
        sum.withoutLargest += weight.withoutLargest;
        sum.withoutTwoLargest += weight.withoutTwoLargest;
        sides[weight.side].first++;
        sides[weight.side].second += weight.all;
    }

    printf("weight of %zu files: vertices %.1f MB, indices %.1f MB; in the main memory: models %.1f MB, skins %.1f MB, the copy of the geometry %.1f MB\n", files.size(), vertices / MB, indices / MB, models / MB, skins / MB, (vertices + indices) / MB);
    printf("  %zu textures, %u of them not there: %.1f MB with all levels, %.1f MB without the largest, %.1f MB without the two largest\n", textures.size(), missing, sum.all / MB, sum.withoutLargest / MB, sum.withoutTwoLargest / MB);

    for (const auto& [side, count] : sides) {
        printf("  %u of a side of %u: %.1f MB\n", count.first, side, count.second / MB);
    }
}

// ---- Many files at once

void LoadAll(const std::vector<std::string>& names, bool weigh) {
    std::vector<CM2Model*> models(names.size());
    Finish();
    const double memoryBefore = Megabytes();
    const double start = ClockRealSeconds();

    for (size_t i = 0; i < names.size(); i++) {
        models[i] = Ask(names[i]);
    }

    const double asked = ClockRealSeconds() - start;
    const double busy = Finish();
    const double all = ClockRealSeconds() - start;
    const double memory = Megabytes() - memoryBefore;
    uint32_t missing = 0;
    uint32_t states[3] = {};
    uint32_t initialized = 0;
    uint32_t stock = 0;
    uint32_t apart = 0;
    uint32_t otherFile = 0;
    std::set<const CM2Shared*> seen;
    size_t ownBytes = 0;

    for (size_t i = 0; i < names.size(); i++) {
        const CM2Model* const model = models[i];

        if (!model) {
            missing++;
            continue;
        }

        const CM2Shared& shared = *model->m_shared;
        states[static_cast<size_t>(shared.GetLoadState())]++;

        if (seen.insert(&shared).second) {
            ownBytes += OwnBytes(shared);
        }

        initialized += (model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED) != 0;
        stock += IsStock(shared);
        apart += !IsWhole(model);
        // A name that is in no archive is given an opened file of the same name.
        otherFile += _stricmp(shared.m_fileName, names[i].c_str()) != 0;
    }

    printf("%zu files: %u not there, %u ready, %u refused, %u still loading; %u models initialized, %u of stock files\n", names.size(), missing, states[1], states[2], states[0], initialized, stock);
    printf("  %.2f s in all, %.3f s of the main thread to ask and %.3f s for the calls; %.1f MB more in the program\n", all, asked, busy, memory);
    printf("  %u models were given another file of the same name in another folder\n", otherFile);
    printf("  %.1f MB of structures\n", static_cast<double>(ownBytes) / 1048576.0);

    if (weigh) {
        Weigh(seen);
    }

    Expect(!states[0], "no file is left loading");
    Expect(!apart, "what a file offers fits together, and a refused one offers nothing");

    for (CM2Model* const model : models) {
        if (model) {
            model->Release();
        }
    }

    Collect();
    printf("  %.1f MB more once they are released\n", Megabytes() - memoryBefore);
}

// ---- The life of one file

void PlayCases(const std::vector<std::string>& names) {
    std::mt19937 random(1);

    for (uint32_t round = 0; round < 8; round++) {
        for (const std::string& name : names) {
            CM2Model* const model = Ask(name);

            if (!model) {
                continue;
            }

            // Somewhere between the first read and the last call.
            const double until = ClockRealSeconds() + (random() % 1500) * 0.000001;

            while (ClockRealSeconds() < until) {
                AsyncFileReadPollHandler(nullptr, nullptr);
            }

            model->Release();

            if (random() & 1) {
                Collect();
            }
        }
    }

    Collect();
    Finish();
    Expect(!AsyncFileReadIsReading(), "models released while their files load");

    bool same = true;
    bool ready = true;

    for (const std::string& name : names) {
        CM2Model* const first = Ask(name);
        CM2Model* const second = Ask(name);

        if (!first || !second) {
            continue;
        }

        same = same && first->m_shared == second->m_shared;
        // Released and asked again before it is read.
        CM2Shared* const shared = first->m_shared;
        first->Release();
        second->Release();
        CM2Model* const again = Ask(name);
        same = same && again->m_shared == shared;
        CM2Model* const waited = Ask(name);
        waited->IsLoaded(1, 0);
        ready = ready && waited->m_shared->GetLoadState() != ModelLoadState::Loading && IsWhole(waited);
        Question(waited);
        Question(again);
        again->Release();
        waited->Release();
    }

    Expect(same, "a file asked for twice, or again after its release, is one file");
    Expect(ready, "a wait for a file ends with it ready, or refused");
    Finish();
    Collect();
}

// ---- What the game asks of a model that is Ready

/** What became of the models of one kind of file. */
struct Asked {
    uint32_t models = 0;
    uint32_t withoutBones = 0;
    uint32_t withoutSequences = 0;
    uint32_t manyBones = 0;
    uint32_t mostBones = 0;
    uint32_t withCollision = 0;
    uint32_t rays = 0;
    uint32_t hits = 0;
    /// Sequences played once the file of their keys came, and the calls that said on which bone.
    uint32_t late = 0;
    uint32_t lateCalls = 0;
    /// The first that are wrong, and how.
    std::vector<std::string> wrong;

    void Wrong(const std::string& name, const char* what) {
        if (this->wrong.size() < 12) {
            this->wrong.push_back(name + ": " + what);
        }
    }

    void Print(const char* kind) const {
        printf("%s: %u models moved, %u without bones, %u without sequences, %u with more than 256 bones (%u at most); %u with collision, %u of %u rays to their triangles hit; %u late sequences played, %u said on which bone\n", kind, this->models, this->withoutBones, this->withoutSequences,
            this->manyBones, this->mostBones, this->withCollision, this->hits, this->rays, this->late, this->lateCalls);

        for (const std::string& line : this->wrong) {
            printf("  WRONG: %s\n", line.c_str());
        }
    }
};

bool IsFinite(const C44Matrix& matrix) {
    float values[16];
    memcpy(values, &matrix, sizeof(values));
    return std::all_of(std::begin(values), std::end(values), [](float value) { return std::isfinite(value); });
}

/// Sends rays from outside the model to the middle of some of its triangles, on both sides: something is hit on the way, or they are.
void SendRays(CM2Model& model, const ModelData& data, Asked& asked) {
    const size_t triangles = data.collisionIndices.size() / 3;
    const size_t every = std::max<size_t>(triangles / 8, 1);

    for (size_t i = 0; i < triangles; i += every) {
        const C3Vector a = data.collisionPositions[data.collisionIndices[i * 3]] * model.m_worldTransform;
        const C3Vector b = data.collisionPositions[data.collisionIndices[i * 3 + 1]] * model.m_worldTransform;
        const C3Vector c = data.collisionPositions[data.collisionIndices[i * 3 + 2]] * model.m_worldTransform;
        const C3Vector middle((a.x + b.x + c.x) / 3.0f, (a.y + b.y + c.y) / 3.0f, (a.z + b.z + c.z) / 3.0f);
        const C3Vector u(b.x - a.x, b.y - a.y, b.z - a.z);
        const C3Vector v(c.x - a.x, c.y - a.y, c.z - a.z);
        C3Vector normal(u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x);
        const float length = std::sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);

        // A sliver is hit or not as the rounding goes.
        if (!(length > 0.001f)) {
            continue;
        }

        const float reach = 5.0f / length;
        normal = C3Vector(normal.x * reach, normal.y * reach, normal.z * reach);
        const C3Vector front(middle.x + normal.x, middle.y + normal.y, middle.z + normal.z);
        const C3Vector back(middle.x - normal.x, middle.y - normal.y, middle.z - normal.z);
        void* hit = nullptr;

        for (uint32_t side = 0; side < 2 && !hit; side++) {
            float at = 1.0f;
            s_scene->BeginHitTest();
            model.AddToHitList(CM2Model::HIT_TEST_COLLISION, 0, &model);
            hit = s_scene->EndHitTestCollisionWorld(side ? back : front, side ? front : back, at);
        }

        asked.rays++;
        asked.hits += hit == &model;
    }
}

/// Plays sequences whose keys are not there yet, on a bone the game knows by a number where there is one: once they come, the bone
/// reports the one it plays, and what it played before is said to end on that bone.
void PlayLate(CM2Model& model, const std::string& name, Asked& asked) {
    constexpr uint32_t TIMES = 4;
    constexpr uint32_t NOT_SAID = 0xFFFFFFFE;
    const CM2Shared& shared = *model.m_shared;
    const SkeletonData& skeleton = *shared.Model().skeleton;
    uint32_t boneId = M2_KEY_BONE_NONE;

    for (uint32_t i = 1; i < skeleton.bones.Count() && boneId == M2_KEY_BONE_NONE; i++) {
        const uint32_t id = static_cast<uint32_t>(skeleton.bones.keyBone[i]);

        if (id != M2_KEY_BONE_NONE && skeleton.bones.parent[i] != ModelBones::NO_PARENT && model.FindBone(id) == i) {
            boneId = id;
        }
    }

    static uint32_t s_said;
    model.SetSequenceCallback([](CM2Model*, uint32_t bone, uint32_t, int32_t interrupted, uint32_t, uint64_t) { s_said = interrupted ? bone : s_said; }, 0);
    const M2ModelBone& bone = model.m_bones[boneId == M2_KEY_BONE_NONE ? 0 : model.FindBone(boneId)];

    for (uint32_t i = 0, played = 0; i < skeleton.sequences.size() && played < TIMES; i++) {
        if (shared.GetKeysState(i) != ModelKeysState::Apart) {
            continue;
        }

        const bool plays = bone.sequence.m_sequenceIndex != 0xFFFF && !bone.sequence.m_finished;
        s_said = NOT_SAID;
        model.SetBoneSequence(boneId, skeleton.sequences[i].id, skeleton.sequences[i].variation, 0, 1.0f, 1, 1);
        Finish();

        if (shared.GetKeysState(i) != ModelKeysState::Here) {
            continue;
        }

        played++;
        asked.late++;
        const uint16_t now = bone.sequence.m_sequenceIndex;

        if (now >= skeleton.sequences.size() || skeleton.sequences[now].id != bone.sequenceId || skeleton.sequences[now].variation != bone.variationIndex) {
            asked.Wrong(name, "a bone reports another sequence than the late one it plays");
        }

        if (plays) {
            asked.lateCalls += s_said != NOT_SAID;

            if (s_said != boneId) {
                asked.Wrong(name, "a late sequence says that what played before ends on another bone");
            }
        }
    }

    model.SetSequenceCallback(nullptr, 0);
}

/// All that moves, that culls and that collides, of each model of the list.
void MoveAll(const std::vector<std::string>& names) {
    Asked asked[2];
    double seconds = 0.0;
    CAaBox everywhere;
    everywhere.b = C3Vector(-1.0e6f, -1.0e6f, -1.0e6f);
    everywhere.t = C3Vector(1.0e6f, 1.0e6f, 1.0e6f);

    for (const std::string& name : names) {
        CM2Model* const model = Ask(name);

        if (!model) {
            continue;
        }

        Finish();

        if (IsReady(model)) {
            const ModelData& data = model->m_shared->Model();
            const uint32_t bones = data.skeleton->bones.Count();
            Asked& kind = asked[!IsStock(*model->m_shared)];
            kind.models++;
            kind.withoutBones += !bones;
            kind.withoutSequences += data.skeleton->sequences.empty();
            kind.manyBones += bones > 256;
            kind.mostBones = std::max(kind.mostBones, bones);

            if (!(model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED)) {
                kind.Wrong(name, "not initialized");
            }

            Question(model);
            model->SetWorldTransform(C3Vector(40.0f, -20.0f, 8.0f), 0.4f, 1.0f);

            for (size_t i = 0; i < std::min<size_t>(data.skeleton->sequences.size(), 4) + 1; i++) {
                for (const uint32_t delta : { 1u, 40u, 900u }) {
                    model->SetAnimating(1);
                    s_scene->AdvanceTime(delta);
                    const double start = ClockRealSeconds();
                    s_scene->Animate(C3Vector(0.0f, 0.0f, 0.0f));
                    seconds += ClockRealSeconds() - start;
                }

                for (uint32_t bone = 0; bone < std::max(bones, 1u); bone++) {
                    if (!IsFinite(model->m_boneMatrices[bone])) {
                        kind.Wrong(name, "a bone matrix is not a number");
                        break;
                    }
                }

                if (i < data.skeleton->sequences.size()) {
                    model->SetBoneSequence(M2_KEY_BONE_NONE, data.skeleton->sequences[i].id, data.skeleton->sequences[i].variation, 0, 1.0f, 1, 1);
                    Finish();
                }
            }

            PlayLate(*model, name, kind);
            TSGrowableArray<CFacet> facets;
            model->GetCollisionFacets(everywhere, C44Matrix(), facets);

            if (facets.Count() != data.collisionIndices.size() / 3) {
                kind.Wrong(name, "the triangles a box around it meets are not all of its collision");
            }

            if (!data.collisionIndices.empty()) {
                kind.withCollision++;
                SendRays(*model, data, kind);
            }
        }

        model->Release();
        Collect();
    }

    asked[0].Print("stock files");
    asked[1].Print("newer files");
    printf("  %.3f s to animate them, 3 frames a sequence\n", seconds);
    Expect(asked[0].wrong.empty() && asked[1].wrong.empty(), "models that are ready move, and have their collision");
    Expect(asked[0].hits == asked[0].rays && asked[1].hits == asked[1].rays, "rays find the collision of the models");
}

// ---- The keys that come later

/// Asks for the keys of every sequence that has them in a file of its own. @return    how many files were asked for
uint32_t AskForKeys(CM2Shared& shared, uint32_t& withoutFile) {
    uint32_t asked = 0;

    for (uint32_t i = 0; i < shared.GetModelData()->skeleton->sequences.size(); i++) {
        if (shared.GetKeysState(i) == ModelKeysState::Apart) {
            if (shared.LoadLowPrioritySequence(static_cast<uint16_t>(i))) {
                asked++;
            } else {
                withoutFile++;
            }
        }
    }

    return asked;
}

/// Whether the keys that are there are where a track of the model, or of its skeleton, looks for them.
bool KeysFit(const CM2Shared& shared) {
    const ModelData& model = *shared.GetModelData();
    const SkeletonData& skeleton = *model.skeleton;

    for (uint32_t i = 0; i < skeleton.sequences.size(); i++) {
        const ModelKeysState state = shared.GetKeysState(i);
        const bool held = skeleton.sequences[i].flags & ModelSequence::F_KEYS_HELD;
        const bool late = !held && state == ModelKeysState::Here;
        const ModelSequenceKeys* const ofModel = shared.GetSequenceKeys(i);
        const ModelSequenceKeys* const ofSkeleton = shared.GetSkeletonKeys(i);
        const bool modelWants = i < model.lateKeys.size() && !model.lateKeys[i].empty();
        const bool skeletonWants = i < skeleton.lateKeys.size() && !skeleton.lateKeys[i].empty();

        if (state == ModelKeysState::Loading || (late && ((modelWants && !ofModel) || (skeletonWants && !ofSkeleton))) || (ofModel && ofModel->sequence != i) || (ofSkeleton && ofSkeleton->sequence != i)) {
            return false;
        }
    }

    return true;
}

/// @return    the files that name their keys after themselves
std::vector<std::string> LoadKeys(const std::vector<std::string>& names) {
    std::vector<std::string> byName;
    std::set<uint32_t> skeletons;
    uint32_t withSkeleton = 0;
    uint32_t files = 0;
    uint32_t withoutFile = 0;
    uint32_t here = 0;
    uint32_t refused = 0;
    bool fit = true;
    bool twice = true;
    const double start = ClockRealSeconds();

    for (const std::string& name : names) {
        CM2Model* const model = Ask(name);

        if (!model) {
            continue;
        }

        Finish();
        CM2Shared& shared = *model->m_shared;

        if (IsReady(model)) {
            uint32_t nameless = 0;
            const uint32_t asked = AskForKeys(shared, nameless);
            // While the first is on its way, a second request finds nothing to ask for.
            uint32_t again = 0;
            twice = twice && !AskForKeys(shared, again) && again == nameless;
            Finish();
            fit = fit && KeysFit(shared);
            files += asked;
            withoutFile += nameless;

            if (asked && shared.GetModelData()->keysFiles.empty() && !shared.m_skeletonFile) {
                byName.push_back(name);
            }

            if (shared.m_skeletonFile) {
                withSkeleton++;
                skeletons.insert(shared.m_skeletonFile->file);
            }

            const std::span<const ModelSequence> sequences = shared.GetModelData()->skeleton->sequences;

            for (uint32_t i = 0; i < sequences.size(); i++) {
                here += !(sequences[i].flags & ModelSequence::F_KEYS_HELD) && shared.GetKeysState(i) == ModelKeysState::Here;
                refused += shared.GetKeysState(i) == ModelKeysState::Refused;
            }
        }

        model->Release();
        Collect();
    }

    printf("keys: %u files read in %.2f s for %u sequences; %u sequences without a file, %u refused; %u models use %zu skeletons of their own file\n", files, ClockRealSeconds() - start, here, withoutFile, refused, withSkeleton, skeletons.size());
    Expect(fit, "the keys that came are where the tracks look for them");
    Expect(twice, "keys asked for twice are read once");
    return byName;
}

void PlayKeysCases(const std::vector<std::string>& names) {
    std::mt19937 random(3);
    bool fit = true;

    for (uint32_t round = 0; round < 12; round++) {
        for (const std::string& name : names) {
            CM2Model* const model = Ask(name);
            CM2Model* const other = Ask(name);

            if (!model || !other) {
                continue;
            }

            model->IsLoaded(1, 0);

            if (IsReady(model)) {
                uint32_t withoutFile = 0;
                model->SetBoneSequence(M2_KEY_BONE_NONE, 26 + random() % 30, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
                AskForKeys(*model->m_shared, withoutFile);
                other->SetBoneSequence(M2_KEY_BONE_NONE, 26 + random() % 30, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
            }

            const double until = ClockRealSeconds() + (random() % 1500) * 0.000001;

            while (ClockRealSeconds() < until) {
                AsyncFileReadPollHandler(nullptr, nullptr);
            }

            model->Release();

            if (random() & 1) {
                // The other goes on, and gets its keys.
                Finish();
                fit = fit && (!IsReady(other) || KeysFit(*other->m_shared));
                other->Animate();
            }

            other->Release();
            Collect();
        }
    }

    Finish();
    Collect();
    Expect(fit, "models released while the keys of their sequences load");
}

// ---- Files that miss, and damaged ones

std::vector<char> ReadWhole(const std::string& name) {
    SFileImpl* file = nullptr;

    if (!SFileOpenFile(name.c_str(), &file)) {
        return {};
    }

    std::vector<char> bytes(SFileGetFileSize(file, nullptr));

    if (!bytes.empty() && !SFileReadFile(file, bytes.data(), static_cast<uint32_t>(bytes.size()), nullptr, nullptr, 0)) {
        bytes.clear();
    }

    SFileCloseFile(file);
    return bytes;
}

void WriteWhole(const std::string& path, const std::vector<char>& bytes) {
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

/// Loads a copy of a model that stands in the run folder. A path that starts so is taken from the disk.
ModelLoadState LoadLoose(const std::string& name) {
    CM2Model* const model = Ask("\\\\model-loads\\" + name + ".m2");

    if (!model) {
        return ModelLoadState::Refused;
    }

    Finish();
    const ModelLoadState state = model->m_shared->GetLoadState();
    s_right = s_right && IsWhole(model);
    Question(model);
    model->Release();
    Collect();
    return state;
}

/// Lets the client read the copies that are written to model-loads in the run folder.
void OpenCopies() {
    CreateDirectoryA("model-loads", nullptr);
    char folder[MAX_PATH] = {};
    GetCurrentDirectoryA(sizeof(folder), folder);
    SFile::SetBasePath((std::string(folder) + "\\").c_str());
}

void LoadDamaged(const std::vector<std::string>& names) {
    std::mt19937 random(2);
    uint32_t made = 0;
    uint32_t counts[3] = {};
    uint32_t untouched = 0;
    uint32_t untouchedReady = 0;
    uint32_t skinless = 0;
    uint32_t skinlessRefused = 0;

    for (uint32_t i = 0; i < DAMAGED_COPIES; i++) {
        const std::string& source = names[i % names.size()];
        const std::string base = source.substr(0, source.size() - 3);
        std::vector<char> model = ReadWhole(source);
        std::vector<char> skin = ReadWhole(base + "00.skin");

        // A newer file names its skin by number: only the others find the copy of theirs.
        if (model.size() < 64 || skin.empty() || model[0] != 'M' || model[2] != '2' || model[3] != '0') {
            continue;
        }

        const std::string name = "copy" + std::to_string(i);
        const std::string path = "model-loads\\" + name;
        const uint32_t kind = i / static_cast<uint32_t>(names.size()) % 6;
        std::vector<char>& hurt = random() & 1 ? model : skin;

        if (kind == 2) {
            hurt.resize(random() % hurt.size());
        } else if (kind >= 3) {
            for (uint32_t k = 0; k < 1u << (2 * (kind - 3)); k++) {
                // The start of a file holds the counts and the places of its lists.
                hurt[random() % std::min<size_t>(hurt.size(), random() & 1 ? 320 : hurt.size())] = static_cast<char>(random());
            }
        }

        WriteWhole(path + ".m2", model);
        DeleteFileA((path + "00.skin").c_str());

        if (kind != 1) {
            WriteWhole(path + "00.skin", skin);
        }

        // The other skins the file may be drawn with are not there.
        const ModelLoadState state = LoadLoose(name);
        made++;
        counts[static_cast<size_t>(state)]++;
        untouched += kind == 0;
        untouchedReady += kind == 0 && state == ModelLoadState::Ready;
        skinless += kind == 1;
        skinlessRefused += kind == 1 && state == ModelLoadState::Refused;
        DeleteFileA((path + ".m2").c_str());
        DeleteFileA((path + "00.skin").c_str());
    }

    printf("%u copies: %u ready, %u refused, %u still loading; %u of %u ready with nothing changed, %u of %u refused without their skin\n", made, counts[1], counts[2], counts[0], untouchedReady, untouched, skinlessRefused, skinless);
    Expect(!counts[0] && untouchedReady == untouched && skinlessRefused == skinless, "copies with bytes missing or changed");
}

/// Where the bytes of a chunk of a newer file stand. Nothing when it has no such chunk.
std::span<char> ChunkOf(std::vector<char>& file, const char* tag) {
    for (size_t place = 0; place + 8 <= file.size();) {
        uint32_t bytes = 0;
        memcpy(&bytes, file.data() + place + 4, sizeof(bytes));

        if (bytes > file.size() - place - 8) {
            break;
        }

        if (!memcmp(file.data() + place, tag, 4)) {
            return std::span<char>(file).subspan(place + 8, bytes);
        }

        place += 8 + bytes;
    }

    return {};
}

/// Copies of newer files, which name the others by number: with the number of one that is not there, or with bytes missing or
/// changed.
void LoadDamagedNewer(const std::vector<std::string>& names) {
    std::mt19937 random(4);
    std::vector<std::string> newer;

    for (const std::string& name : names) {
        std::vector<char> file = ReadWhole(name);

        if (!ChunkOf(file, "MD21").empty() && newer.size() < CASE_FILES) {
            newer.push_back(name);
        }
    }

    // What becomes of a copy that names a file that is not there.
    struct Case {
        const char* tag;
        const char* what;
        ModelLoadState expected;
        uint32_t made;
        uint32_t right;
    };

    Case cases[] = { { nullptr, "with nothing changed", ModelLoadState::Ready, 0, 0 }, { "SFID", "without their skin", ModelLoadState::Refused, 0, 0 }, { "SKID", "without their skeleton", ModelLoadState::Refused, 0, 0 },
        { "TXID", "without their textures", ModelLoadState::Ready, 0, 0 } };
    bool right = true;
    uint32_t copy = 0;

    for (const std::string& source : newer) {
        for (Case& now : cases) {
            std::vector<char> file = ReadWhole(source);

            if (now.tag) {
                const std::span<char> numbers = ChunkOf(file, now.tag);

                if (numbers.empty()) {
                    continue;
                }

                // No file has such a number.
                for (size_t i = 0; i + 4 <= numbers.size(); i += 4) {
                    const uint32_t number = 0x7FFFFFF0;
                    memcpy(numbers.data() + i, &number, sizeof(number));
                }
            }

            const std::string name = "newer" + std::to_string(copy++);
            WriteWhole("model-loads\\" + name + ".m2", file);
            now.made++;
            now.right += LoadLoose(name) == now.expected;
            DeleteFileA(("model-loads\\" + name + ".m2").c_str());
        }
    }

    for (const Case& now : cases) {
        printf("%u of %u newer copies %s are %s\n", now.right, now.made, now.what, now.expected == ModelLoadState::Ready ? "ready" : "refused");
        right = right && now.right == now.made;
    }

    uint32_t counts[3] = {};

    for (uint32_t i = 0; i < DAMAGED_COPIES && !newer.empty(); i++) {
        std::vector<char> file = ReadWhole(newer[i % newer.size()]);

        if (i & 1) {
            file.resize(random() % file.size());
        } else {
            for (uint32_t k = 0; k < 1u << (random() % 6); k++) {
                file[random() % std::min<size_t>(file.size(), random() & 1 ? 400 : file.size())] = static_cast<char>(random());
            }
        }

        const std::string name = "newer" + std::to_string(copy++);
        WriteWhole("model-loads\\" + name + ".m2", file);
        counts[static_cast<size_t>(LoadLoose(name))]++;
        DeleteFileA(("model-loads\\" + name + ".m2").c_str());
    }

    printf("newer copies with bytes missing or changed: %u ready, %u refused, %u still loading\n", counts[1], counts[2], counts[0]);
    Expect(right && !counts[0], "newer copies that name files that are not there, or with bytes missing or changed");
}

/// Stock models whose files of keys are damaged: the model stays, without them.
void LoadDamagedKeys(const std::vector<std::string>& names) {
    std::mt19937 random(4);
    uint32_t made = 0;
    uint32_t here = 0;
    uint32_t refused = 0;
    bool right = true;

    for (uint32_t i = 0; i < DAMAGED_KEYS && !names.empty(); i++) {
        const std::string& source = names[i % names.size()];
        const std::string base = source.substr(0, source.size() - 3);
        const std::string name = "keys" + std::to_string(i);
        const std::string path = "model-loads\\" + name;
        std::vector<std::string> written;
        const auto copy = [&](const std::string& end, bool hurt) {
            std::vector<char> bytes = ReadWhole(base + end);

            if (bytes.empty()) {
                return false;
            }

            if (hurt && random() & 1) {
                bytes.resize(1 + random() % bytes.size());
            } else if (hurt) {
                for (uint32_t k = 0; k < 64; k++) {
                    bytes[random() % bytes.size()] = static_cast<char>(random());
                }
            }

            WriteWhole(path + end, bytes);
            written.push_back(path + end);
            return true;
        };

        copy(".m2", false);

        for (const char* const skin : { "00.skin", "01.skin", "02.skin", "03.skin" }) {
            copy(skin, false);
        }

        CM2Model* const model = Ask("\\\\model-loads\\" + name + ".m2");
        Finish();

        if (IsReady(model)) {
            CM2Shared& shared = *model->m_shared;
            const std::span<const ModelSequence> sequences = shared.GetModelData()->skeleton->sequences;

            for (const ModelSequence& sequence : sequences) {
                char end[32];
                snprintf(end, sizeof(end), "%04d-%02d.anim", sequence.id, sequence.variation);

                if (!(sequence.flags & (ModelSequence::F_KEYS_HELD | ModelSequence::F_ALIAS))) {
                    copy(end, true);
                }
            }

            uint32_t withoutFile = 0;
            AskForKeys(shared, withoutFile);
            model->SetBoneSequence(M2_KEY_BONE_NONE, 26, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1);
            Finish();
            right = right && KeysFit(shared);
            made++;

            for (uint32_t s = 0; s < sequences.size(); s++) {
                here += !(sequences[s].flags & ModelSequence::F_KEYS_HELD) && shared.GetKeysState(s) == ModelKeysState::Here;
                refused += shared.GetKeysState(s) == ModelKeysState::Refused;
            }

            Question(model);
        }

        if (model) {
            model->Release();
        }

        Collect();

        for (const std::string& file : written) {
            DeleteFileA(file.c_str());
        }
    }

    printf("%u models with damaged files of keys: %u sequences with their keys, %u refused\n", made, here, refused);
    Expect(right, "files of keys with bytes missing or changed");
}

} // namespace

MODEL_LOADS_STATE ModelLoadsPaint(const std::string& list, bool end) {
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, { 0x40, 0x40, 0x40, 0xFF });
    s_scene = M2CreateScene();
    const std::vector<std::string> names = Names(list);

    if (names.empty()) {
        printf("no model in %s\n", list.c_str());
        return MODEL_LOADS_WRONG;
    }

    if (end) {
        for (const std::string& name : names) {
            Ask(name);
        }

        printf("%zu files on their way at the end\n", names.size());
        return MODEL_LOADS_RIGHT;
    }

    LoadAll(names, true);
    // The second time, the files are in the memory of the system.
    LoadAll(names, false);
    std::vector<std::string> some;

    for (size_t i = 0; i < names.size(); i += std::max<size_t>(names.size() / CASE_FILES, 1)) {
        some.push_back(names[i]);
    }

    MoveAll(names);
    PlayCases(some);
    LoadAgain(some);
    const std::vector<std::string> withKeys = LoadKeys(names);
    PlayKeysCases(some);
    PlayKeysCases(std::vector<std::string>(withKeys.begin(), withKeys.begin() + std::min(withKeys.size(), CASE_FILES)));
    OpenCopies();
    LoadDamagedNewer(names);

    if (STOCK_DAMAGE) {
        LoadDamaged(some);
        LoadDamagedKeys(withKeys);
    } else {
        puts("damaged stock files: not in a build with assertions");
    }

    return s_right ? MODEL_LOADS_RIGHT : MODEL_LOADS_WRONG;
}
