#include "tools/render-bench/ModelUse.h"
#include <windows.h>
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>
#include "engine/formats/Chunks.h"
#include "engine/models/data/ModelTracks.h"

// See ModelUse.h.

ModelGuardedBytes::ModelGuardedBytes(size_t size) : size(size) {
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    const size_t page = info.dwPageSize;
    const size_t pages = (size + page - 1) / page;
    m_base = static_cast<std::byte*>(VirtualAlloc(nullptr, (pages + 1) * page, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    DWORD old;
    VirtualProtect(m_base + pages * page, page, PAGE_NOACCESS, &old);
    bytes = m_base + pages * page - size;
}

ModelGuardedBytes::~ModelGuardedBytes() {
    VirtualFree(m_base, 0, MEM_RELEASE);
}

namespace {

struct ChunkPlace {
    size_t sizeAt;
    uint32_t size;
};

/// The file with one chunk made shorter, or longer by bytes of its own, and its size kept right.
std::vector<std::byte> Resize(Bytes file, size_t chunksStart, ModelRandom& random) {
    std::vector<ChunkPlace> places;
    Formats::ChunkWalk walk(file, chunksStart);

    for (Formats::Chunk chunk; walk.Next(chunk);) {
        places.push_back({ chunk.offset + 4, static_cast<uint32_t>(chunk.data.size()) });
    }

    if (places.empty()) {
        return {};
    }

    const ChunkPlace place = places[random.Below(places.size())];
    const uint32_t step = 1 + random.Below(random.Below(2) ? 8 : 512);
    const bool grow = random.Below(4) == 0;
    const uint32_t change = grow ? step : std::min(step, place.size);
    const size_t end = place.sizeAt + sizeof(uint32_t) + place.size;
    std::vector<std::byte> out(file.begin(), file.begin() + static_cast<ptrdiff_t>(end));

    if (grow) {
        for (uint32_t i = 0; i < change; i++) {
            out.push_back(place.size ? file[end - 1 - (i % place.size)] : std::byte(0));
        }
    } else {
        out.resize(out.size() - change);
    }

    out.insert(out.end(), file.begin() + static_cast<ptrdiff_t>(end), file.end());
    const uint32_t size = grow ? place.size + change : place.size - change;
    memcpy(out.data() + place.sizeAt, &size, sizeof(size));
    return out;
}

bool Fault(const char* what) {
    printf("fault: accepted with %s\n", what);
    return false;
}

/// Reads every byte of a span.
template <class T>
uint64_t Touch(std::span<const T> values) {
    uint64_t sum = 0;

    for (const std::byte byte : std::as_bytes(values)) {
        sum += static_cast<uint8_t>(byte);
    }

    return sum;
}

struct User {
    size_t sequences = 0;
    size_t loops = 0;
    ModelRandom* random = nullptr;
    std::vector<uint32_t> loopTimes;
    uint64_t sum = 0;
    bool whole = true;

    bool Head(const ModelTrackBase& track, size_t lists) {
        (void)lists;

        if (track.interpolation > ModelTrackBase::HERMITE || (track.loop != ModelTrackBase::NO_LOOP && track.loop >= loops)) {
            whole = Fault("a track whose interpolation or loop is not one");
        }

        return whole;
    }

    template <class T, class V>
    void Track(const ModelTrack<T>& track, const V& defaultValue) {
        if (!this->Head(track, track.sequences.size())) {
            return;
        }

        for (const ModelKeys<T>& keys : track.sequences) {
            if (keys.values.size() < keys.times.size()) {
                whole = Fault("a list of keys with fewer values than times");
                return;
            }

            sum += Touch(keys.times) + Touch(keys.values);
        }

        // Read at a few times, as the animation does, from any key.
        if (random) {
            for (uint32_t i = 0; i < 3; i++) {
                ModelTrackTime at;
                at.sequence = random->Below(sequences + 2);
                at.time = random->Below(2) ? random->Below(4000) : random->Next();
                at.loopTimes = loopTimes;
                uint32_t key = random->Next();
                const V value = ModelSampleTrack(track, at, key, defaultValue);
                sum += Touch(std::span<const V>(&value, 1));
            }
        }
    }

    void Times(const ModelTimeTrack& track) {
        if (!this->Head(track, track.sequences.size())) {
            return;
        }

        for (const std::span<const uint32_t> times : track.sequences) {
            sum += Touch(times);
        }
    }

    template <class T>
    void Life(const ModelLifeTrack<T>& track) {
        if (track.times.size() != track.values.size()) {
            whole = Fault("a value over the life of a particle with a count of times that is not its count of values");
            return;
        }

        sum += Touch(track.times) + Touch(track.values);
    }

    void Late(std::span<const std::span<const ModelLateKeys>> late, const ModelTrackCounts& counts) {
        if (!late.empty() && late.size() != sequences) {
            whole = Fault("lists of keys to read later for another count of sequences");
            return;
        }

        for (const std::span<const ModelLateKeys> lists : late) {
            for (const ModelLateKeys& list : lists) {
                const uint32_t count = list.kind == ModelLateKeys::TIMES_ALONE ? counts.timeTracks : list.kind < ModelLateKeys::TIMES_ALONE ? counts.byKind[list.kind] : 0;

                if (list.part >= ModelLateKeys::PART_COUNT || list.slot >= count) {
                    whole = Fault("a list of keys to read later for a track that is none");
                    return;
                }
            }
        }
    }
};

bool Names(std::span<const uint16_t> lookup, size_t count) {
    for (const uint16_t entry : lookup) {
        if (entry != 0xFFFF && entry >= count) {
            return false;
        }
    }

    return true;
}

User UserOf(const SkeletonData& skeleton, ModelRandom& random) {
    User user;
    user.sequences = skeleton.sequences.size();
    user.loops = skeleton.globalLoops.size();
    user.random = &random;

    for (const uint32_t length : skeleton.globalLoops) {
        user.loopTimes.push_back(random.Below(static_cast<uint64_t>(length) + 1));
    }

    return user;
}

} // namespace

std::unique_ptr<ModelGuardedBytes> ModelDamage(Bytes file, size_t chunksStart, ModelRandom& random) {
    size_t size = file.size();
    std::vector<std::byte> resized;
    const std::byte* source = file.data();

    switch (random.Below(5)) {
        case 0:
            size = random.Below(file.size() + 1);
            break;

        case 1:
        case 2:
            if (chunksStart <= file.size()) {
                resized = Resize(file, chunksStart, random);
            }

            if (!resized.empty()) {
                source = resized.data();
                size = resized.size();
            }

            break;

        default:
            break;
    }

    auto guarded = std::make_unique<ModelGuardedBytes>(size);
    ModelGuardedBytes& copy = *guarded;

    if (size) {
        memcpy(copy.bytes, source, size);
    }

    if ((!resized.empty() && random.Below(2)) || copy.size < 4) {
        return guarded;
    }

    const uint32_t kind = random.Below(6);
    const uint32_t count = 1 + random.Below(kind == 0 ? 16 : 4);

    for (uint32_t i = 0; i < count; i++) {
        const size_t at = random.Below(copy.size - 3);
        uint32_t word;

        switch (kind) {
            case 0: // any byte
                copy.bytes[at] = static_cast<std::byte>(random.Next());
                break;

            case 1: // a count or an offset far too large
                word = 0xFFFFFFFF - random.Below(4);
                memcpy(copy.bytes + (at & ~size_t(3)), &word, sizeof(word));
                break;

            case 2: // a count or an offset a little too large
                memcpy(&word, copy.bytes + (at & ~size_t(3)), sizeof(word));
                word += 1 + random.Below(64);
                memcpy(copy.bytes + (at & ~size_t(3)), &word, sizeof(word));
                break;

            case 3: // a small number anywhere, where the lists that name other things are
                word = random.Below(random.Below(2) ? 0x10000 : 0x200);
                memcpy(copy.bytes + (at & ~size_t(1)), &word, 2);
                break;

            case 4: // a count or an offset of the first bytes, where the headers are
                word = random.Below(2) ? random.Below(copy.size * 2 + 16) : 0xFFFFFFF0 + random.Below(16);
                memcpy(copy.bytes + (random.Below(std::min<size_t>(copy.size - 3, 0x140)) & ~size_t(3)), &word, sizeof(word));
                break;

            default: // a small number in the first bytes
                word = random.Below(0x10000);
                memcpy(copy.bytes + (random.Below(std::min<size_t>(copy.size - 3, 0x140)) & ~size_t(1)), &word, 2);
                break;
        }
    }

    return guarded;
}

std::span<ModelVertex> ModelCheckSink::MakeVertices(uint32_t count) {
    asked++;
    vertices.assign(count, ModelVertex());
    return vertices;
}

std::span<uint16_t> ModelCheckSink::MakeIndices(uint32_t count) {
    indices.assign(count, 0);
    return indices;
}

void ModelCheckSink::Take(const ModelSkin& skin, const ModelSkinGeometry& given) {
    taken++;
    geometry = given;
    fault = fault || given.vertices.data() != vertices.data() || given.vertices.size() != vertices.size() || given.indices.data() != indices.data() || given.indices.size() != indices.size()
        || skin.vertexCount != vertices.size() || skin.indexCount != indices.size() || given.sections.data() != skin.sections.data() || given.sections.size() != skin.sections.size();
}

void ModelCheckSink::Drop() {
    dropped++;
}

bool ModelUse(const SkeletonData& skeleton, ModelRandom& random) {
    User user = UserOf(skeleton, random);
    const ModelBones& bones = skeleton.bones;
    const uint32_t count = bones.Count();
    C4Quaternion identity;
    identity.x = identity.y = identity.z = 0.0f;
    identity.w = 1.0f;

    if (bones.keyBone.size() != count || bones.parent.size() != count || bones.distanceToParent.size() != count || bones.nameHash.size() != count || bones.pivot.size() != count
        || bones.translation.size() != count || bones.rotation.size() != count || bones.scale.size() != count) {
        return Fault("bones whose members do not have one count");
    }

    for (uint32_t i = 0; i < count; i++) {
        if (bones.parent[i] != ModelBones::NO_PARENT && bones.parent[i] >= i) {
            return Fault("a bone whose parent does not come before it");
        }

        user.Track(bones.translation[i], C3Vector(0.0f, 0.0f, 0.0f));
        user.Track(bones.rotation[i], identity);
        user.Track(bones.scale[i], C3Vector(1.0f, 1.0f, 1.0f));
    }

    for (const ModelAttachment& attachment : skeleton.attachments) {
        if (attachment.bone >= count) {
            return Fault("an attachment on a bone that is none");
        }

        user.Track(attachment.visible, uint8_t(1));
    }

    for (size_t i = 0; i < skeleton.sequences.size(); i++) {
        const ModelSequence& sequence = skeleton.sequences[i];

        if ((sequence.variationNext != 0xFFFF && sequence.variationNext >= skeleton.sequences.size()) || ((sequence.flags & ModelSequence::F_ALIAS) && sequence.aliasNext >= skeleton.sequences.size())) {
            return Fault("a sequence that leads to one that is none");
        }
    }

    if (!Names(skeleton.sequenceLookup, skeleton.sequences.size()) || !Names(skeleton.keyBones, count) || !Names(skeleton.attachmentLookup, skeleton.attachments.size())) {
        return Fault("a lookup of a skeleton that names nothing");
    }

    user.Late(skeleton.lateKeys, skeleton.tracks);
    user.sum += Touch(skeleton.globalLoops) + Touch(skeleton.keysFiles) + Touch(skeleton.boneSetFiles) + Touch(bones.keyBone) + Touch(bones.flags) + Touch(bones.pivot);
    return user.whole;
}

bool ModelUse(const ModelData& model, ModelRandom& random) {
    if (!model.skeleton || (model.ownSkeleton && model.skeleton != model.ownSkeleton.get())) {
        return Fault("a model without its skeleton");
    }

    if (model.ownSkeleton && !ModelUse(*model.ownSkeleton, random)) {
        return false;
    }

    User user = UserOf(*model.skeleton, random);
    const uint32_t bones = model.skeleton->bones.Count();
    const C3Vector zero(0.0f, 0.0f, 0.0f);
    C4Quaternion identity;
    identity.x = identity.y = identity.z = 0.0f;
    identity.w = 1.0f;

    if (model.names.empty() || model.names.front() || model.names.back() || model.name >= model.names.size()) {
        return Fault("names that do not start and end with a zero");
    }

    const auto named = [&](ModelFile file) { return file.name < model.names.size(); };

    for (const ModelTexture& texture : model.textures) {
        if (!named(texture.file)) {
            return Fault("a texture whose name is outside the names");
        }
    }

    if (!Names(model.textureReplacements, model.textures.size()) || !Names(model.cameraLookup, model.cameras.size())) {
        return Fault("a lookup of a model that names nothing");
    }

    for (const ModelFileMaterial& material : model.materials) {
        if (material.blend > 7) {
            return Fault("a material with a blend that is none");
        }
    }

    for (const ModelColor& color : model.colors) {
        user.Track(color.color, zero);
        user.Track(color.alpha, 1.0f);
    }

    for (const ModelTrack<ModelFixed16>& weight : model.textureWeights) {
        user.Track(weight, 1.0f);
    }

    for (const ModelTextureTransform& transform : model.textureTransforms) {
        user.Track(transform.translation, zero);
        user.Track(transform.rotation, identity);
        user.Track(transform.scale, zero);
    }

    for (const ModelEvent& event : model.events) {
        if (event.bone >= bones) {
            return Fault("an event on a bone that is none");
        }

        user.Times(event.enabled);
    }

    for (const ModelLight& light : model.lights) {
        if (light.bone != 0xFFFF && light.bone >= bones) {
            return Fault("a light on a bone that is none");
        }

        user.Track(light.ambientColor, zero);
        user.Track(light.ambientIntensity, 0.0f);
        user.Track(light.diffuseColor, zero);
        user.Track(light.diffuseIntensity, 0.0f);
        user.Track(light.attenuationStart, 0.0f);
        user.Track(light.attenuationEnd, 0.0f);
        user.Track(light.visible, uint8_t(1));
    }

    for (const ModelCamera& camera : model.cameras) {
        user.Track(camera.positions, zero);
        user.Track(camera.targetPositions, zero);
        user.Track(camera.roll, 0.0f);
        user.Track(camera.fieldOfViewTrack, 0.0f);
    }

    for (const ModelRibbon& ribbon : model.ribbons) {
        if (ribbon.bone >= bones || (ribbon.textureTransform != 0xFFFF && ribbon.textureTransform >= model.textureTransforms.size())) {
            return Fault("a ribbon on a bone, or with a texture transform, that is none");
        }

        user.sum += Touch(ribbon.textures) + Touch(ribbon.materials);
        user.Track(ribbon.color, zero);
        user.Track(ribbon.alpha, 1.0f);
        user.Track(ribbon.heightAbove, 0.0f);
        user.Track(ribbon.heightBelow, 0.0f);
        user.Track(ribbon.textureSlot, uint16_t(0));
        user.Track(ribbon.visible, uint8_t(1));
    }

    for (const ModelEmitter& emitter : model.emitters) {
        if (emitter.bone >= bones || !named(emitter.geometryModel) || !named(emitter.recursionModel) || emitter.textureCount < 1 || emitter.textureCount > ModelEmitter::MAX_TEXTURES) {
            return Fault("an emitter on a bone that is none, or with a name outside the names");
        }

        user.Track(emitter.speed, 0.0f);
        user.Track(emitter.variation, 0.0f);
        user.Track(emitter.latitude, 0.0f);
        user.Track(emitter.longitude, 0.0f);
        user.Track(emitter.gravity, 0.0f);
        user.Track(emitter.life, 0.0f);
        user.Track(emitter.emissionRate, 0.0f);
        user.Track(emitter.width, 0.0f);
        user.Track(emitter.length, 0.0f);
        user.Track(emitter.zSource, 0.0f);
        user.Track(emitter.visible, uint8_t(1));
        user.Life(emitter.colorTrack);
        user.Life(emitter.alphaTrack);
        user.Life(emitter.scaleTrack);
        user.Life(emitter.headCells);
        user.Life(emitter.tailCells);
        user.Life(emitter.alphaCutoff);
        user.sum += Touch(emitter.spline);
    }

    if (model.collisionIndices.size() % 3 || model.collisionNormals.size() < model.collisionIndices.size() / 3) {
        return Fault("a collision that is not three corners and a normal a face");
    }

    for (const uint16_t index : model.collisionIndices) {
        if (index >= model.collisionPositions.size()) {
            return Fault("a corner of the collision that is no point");
        }
    }

    if (!model.skinFiles.empty() && model.skinFiles.size() < model.skinCount) {
        return Fault("fewer files of skins than skins");
    }

    if (const ModelExtras* extras = model.extras) {
        user.sum += Touch(extras->edgeFades) + Touch(extras->lightDetails) + Touch(extras->texturedLights) + Touch(extras->physics) + Touch(extras->furnitureCollision) + Touch(extras->unknownDboc)
            + Touch(extras->unknownDpiv) + Touch(extras->waterfall) + Touch(extras->alphaByDistance) + Touch(extras->parentSequenceBounds) + Touch(extras->parentSequencesLeftOut);

        if (extras->level) {
            user.sum += Touch(std::span<const ModelExtras::Level>(extras->level, 1));
        }

        // These tracks have their lists whatever the sequences say, and as many as their file gives.
        User apart = user;
        apart.random = nullptr;

        for (const ModelTimeTrack& track : extras->parentEvents) {
            apart.Times(track);
        }

        for (const ModelTrack<ModelFixed16>& track : extras->parentTextureWeights) {
            apart.Track(track, 1.0f);
        }

        user.whole = user.whole && apart.whole;
    }

    user.Late(model.lateKeys, model.tracks);
    user.sum += Touch(model.names) + Touch(model.materials) + Touch(model.materialExtras) + Touch(model.textureCombiners) + Touch(model.collisionPositions) + Touch(model.collisionNormals)
        + Touch(model.skinFiles) + Touch(model.keysFiles) + Touch(model.boneSetFiles);
    return user.whole;
}

bool ModelUse(const ModelSkin& skin, const ModelCheckSink& sink, const ModelData& model) {
    if (sink.fault || sink.taken != 1 || sink.dropped) {
        return Fault("a geometry that was not handed over once, whole");
    }

    const uint32_t bones = model.skeleton->bones.Count();
    uint32_t firstIndex = 0;

    for (const ModelSection& section : skin.sections) {
        if (section.firstVertex + section.vertexCount > skin.vertexCount || section.firstIndex != firstIndex || section.firstIndex + section.indexCount > skin.indexCount || section.boneInfluences > 4) {
            return Fault("a section outside the geometry of its skin");
        }

        firstIndex += section.indexCount;

        // A model without bones still has the one matrix of the model itself.
        if (section.bone >= std::max<uint32_t>(bones, 1) || section.centerBone >= std::max<uint32_t>(bones, 1)) {
            return Fault("a section that follows a bone that is none");
        }

        for (uint32_t j = section.firstVertex; j < section.firstVertex + section.vertexCount; j++) {
            for (uint32_t k = 0; k < 4; k++) {
                if (section.boneInfluences && sink.vertices[j].weights[k] && sink.vertices[j].bones[k] >= bones) {
                    return Fault("a vertex with a weight on a bone that is none");
                }
            }
        }
    }

    if (firstIndex != skin.indexCount) {
        return Fault("indices that no section draws");
    }

    for (const uint16_t index : sink.indices) {
        if (index >= skin.vertexCount) {
            return Fault("an index that is no vertex");
        }
    }

    for (const ModelBatch& batch : skin.batches) {
        if (batch.section >= skin.sections.size() || batch.material >= model.materials.size() || batch.firstStage + batch.stageCount > skin.stages.size()
            || (batch.color != ModelBatch::NONE && batch.color >= model.colors.size())) {
            return Fault("a batch that names a section, a material, a colour or a texture that is none");
        }

        const bool stock = batch.flags & ModelBatch::F_STOCK_EFFECT;

        if (stock && batch.effect & ModelBatch::EFFECT_BY_NUMBER && (batch.effect & ~ModelBatch::EFFECT_BY_NUMBER) > 3) {
            return Fault("a stock batch with an effect the client does not have");
        }

        for (const ModelTextureStage& stage : skin.stages.subspan(batch.firstStage, batch.stageCount)) {
            if (stock == (stage.coordinates == ModelTextureStage::BY_EFFECT)) {
                return Fault("a stock batch whose coordinates are left to its effect, or a newer one whose are not");
            }
        }
    }

    for (const ModelTextureStage& stage : skin.stages) {
        if ((stage.weight != ModelTextureStage::NONE && stage.weight >= model.textureWeights.size()) || (stage.transform != ModelTextureStage::NONE && stage.transform >= model.textureTransforms.size())
            || (stage.coordinates > 1 && stage.coordinates != ModelTextureStage::ENVIRONMENT && stage.coordinates != ModelTextureStage::BY_EFFECT)) {
            return Fault("a texture of a batch with a weight, a transform or coordinates that are none");
        }
    }

    for (const ModelShadowBatch& shadow : skin.shadowBatches) {
        if (shadow.section >= skin.sections.size()) {
            return Fault("a shadow batch of a section that is none");
        }
    }

    return Touch(std::span<const ModelVertex>(sink.vertices)) + 1 != 0;
}

bool ModelUse(const ModelSequenceKeys& keys, const ModelTrackCounts& counts) {
    uint64_t sum = 0;
    bool whole = true;
    const auto use = [&](const auto& lists, ModelKeyKind kind) {
        if (lists.size() != counts.byKind[static_cast<size_t>(kind)]) {
            whole = Fault("keys of a sequence for another count of tracks");
        }

        for (const auto& list : lists) {
            if (list.values.size() < list.times.size()) {
                whole = Fault("a list of keys with fewer values than times");
            }

            sum += Touch(list.times) + Touch(list.values);
        }
    };
    use(keys.vectors, ModelKeyKind::Vector);
    use(keys.packedQuaternions, ModelKeyKind::PackedQuaternion);
    use(keys.quaternions, ModelKeyKind::Quaternion);
    use(keys.floats, ModelKeyKind::Float);
    use(keys.fixed16s, ModelKeyKind::Fixed16);
    use(keys.bytes, ModelKeyKind::Byte);
    use(keys.words, ModelKeyKind::Word);
    use(keys.splineVectors, ModelKeyKind::SplineVector);
    use(keys.splineFloats, ModelKeyKind::SplineFloat);

    if (keys.times.size() != counts.timeTracks) {
        whole = Fault("keys of a sequence for another count of tracks");
    }

    for (const std::span<const uint32_t> times : keys.times) {
        sum += Touch(times);
    }

    return whole && sum + 1 != 0;
}

bool ModelSameBlock(const ModelBlock& a, const ModelBlock& b, std::string& why, std::string& inOneBlock) {
    if (a.size != b.size) {
        why = "a block of " + std::to_string(a.size) + " bytes and one of " + std::to_string(b.size);
        return false;
    }

    const uintptr_t firstA = std::bit_cast<uintptr_t>(a.bytes.get());
    const uintptr_t firstB = std::bit_cast<uintptr_t>(b.bytes.get());

    for (size_t at = 0; at < a.size; at += 8) {
        uint64_t wordA = 0;
        uint64_t wordB = 0;
        memcpy(&wordA, a.bytes.get() + at, std::min<size_t>(8, a.size - at));
        memcpy(&wordB, b.bytes.get() + at, std::min<size_t>(8, b.size - at));

        if (wordA != wordB && (wordA - firstA != wordB - firstB || wordA - firstA > a.size)) {
            char text[128];
            snprintf(text, sizeof(text), "%016llX and %016llX at byte %zu of %zu", static_cast<unsigned long long>(wordA), static_cast<unsigned long long>(wordB), at, a.size);
            why = text;
            return false;
        }

        if (wordA == wordB && inOneBlock.empty() && (wordA - firstA <= a.size || wordB - firstB <= b.size)) {
            char text[128];
            snprintf(text, sizeof(text), "%016llX at byte %zu of %zu", static_cast<unsigned long long>(wordA), at, a.size);
            inOneBlock = text;
        }
    }

    return true;
}

bool ModelUse(const BoneSetData& set) {
    if (set.matrices.size() != set.bones.size() * 16) {
        return Fault("a set of bones without a matrix for each");
    }

    return Touch(set.bones) + Touch(set.matrices) + 1 != 0;
}

bool ModelReadDamaged(const ModelSample& sample, ModelRandom& random, bool& accepted) {
    ReadReport report;
    ModelReadNotes notes;
    bool whole = true;
    const bool byNumber = sample.model && sample.model->filesByNumber;
    const bool chunked = sample.kind == ModelSample::SKELETON || sample.kind == ModelSample::SKELETON_KEYS || sample.kind == ModelSample::BONE_SET
        || ((sample.kind == ModelSample::MODEL || sample.kind == ModelSample::MODEL_UNDER_SKIN || sample.kind == ModelSample::KEYS) && byNumber);
    const size_t chunksStart = !chunked ? SIZE_MAX : sample.kind == ModelSample::BONE_SET ? 4 : 0;
    const std::unique_ptr<ModelGuardedBytes> copy = ModelDamage(sample.kind == ModelSample::MODEL_UNDER_SKIN ? sample.modelFile : sample.file, chunksStart, random);
    accepted = false;

    switch (sample.kind) {
        case ModelSample::MODEL: {
            ModelReadContext context;
            context.names = sample.names;
            context.skeleton = sample.skeleton;
            context.notes = &notes;
            ModelFileFacts facts;
            ReadReport factsReport;
            ReadModelFacts(copy->All(), facts, factsReport);
            const std::unique_ptr<ModelData> model = ReadModel(copy->All(), context, report);
            accepted = model != nullptr;
            whole = !model || ModelUse(*model, random);
            break;
        }

        case ModelSample::SKIN:
        case ModelSample::MODEL_UNDER_SKIN: {
            ModelCheckSink sink;
            const Bytes skinBytes = sample.kind == ModelSample::SKIN ? copy->All() : sample.file;
            const Bytes modelBytes = sample.kind == ModelSample::SKIN ? sample.modelFile : copy->All();
            const std::unique_ptr<ModelSkin> skin = ReadModelSkin(skinBytes, modelBytes, *sample.model, &sink, report, &notes);
            accepted = skin != nullptr;

            if (skin) {
                whole = ModelUse(*skin, sink, *sample.model);
            } else if ((sink.asked && sink.dropped != 1) || sink.taken) {
                whole = Fault("a refused skin that did not give back what it asked for");
            }

            break;
        }

        case ModelSample::KEYS: {
            const std::unique_ptr<ModelSequenceKeys> modelKeys = ReadModelSequenceKeys(copy->All(), *sample.model, sample.sequence, report, &notes);
            ReadReport second;
            const std::unique_ptr<ModelSequenceKeys> skeletonKeys = ReadSkeletonSequenceKeys(copy->All(), *sample.model->skeleton, sample.sequence, second, &notes);
            accepted = modelKeys != nullptr;
            whole = (!modelKeys || ModelUse(*modelKeys, sample.model->tracks)) && (!skeletonKeys || ModelUse(*skeletonKeys, sample.model->skeleton->tracks));

            if (!skeletonKeys && !second.Refused()) {
                whole = Fault("keys refused without a reason");
            }

            break;
        }

        case ModelSample::SKELETON: {
            const std::unique_ptr<SkeletonData> skeleton = ReadSkeleton(copy->All(), report, &notes);
            accepted = skeleton != nullptr;
            whole = !skeleton || ModelUse(*skeleton, random);
            break;
        }

        case ModelSample::SKELETON_KEYS: {
            const std::unique_ptr<ModelSequenceKeys> keys = ReadSkeletonSequenceKeys(copy->All(), *sample.skeleton, sample.sequence, report, &notes);
            accepted = keys != nullptr;
            whole = !keys || ModelUse(*keys, sample.skeleton->tracks);
            break;
        }

        case ModelSample::BONE_SET: {
            const std::unique_ptr<BoneSetData> set = ReadBoneSet(copy->All(), report, &notes);
            accepted = set != nullptr;
            whole = !set || ModelUse(*set);
            break;
        }

        default:
            break;
    }

    if (!accepted && !report.Refused()) {
        whole = Fault("a file refused without a reason");
    }

    return whole;
}
