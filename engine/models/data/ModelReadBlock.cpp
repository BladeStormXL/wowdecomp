#include <algorithm>
#include <cmath>
#include <vector>
#include "engine/formats/names/FileNames.h"
#include "engine/models/data/ModelReadParts.h"

// The model block: what the stock files and the newer ones lay out the same way, but for two records.

namespace ModelReading {

namespace {

using namespace Formats::Models;

// Where the arrays of the header are.
constexpr size_t AT_NAME = 0x08;
constexpr size_t AT_LOOPS = 0x14;
constexpr size_t AT_SEQUENCES = 0x1C;
constexpr size_t AT_SEQUENCE_LOOKUP = 0x24;
constexpr size_t AT_BONES = 0x2C;
constexpr size_t AT_KEY_BONES = 0x34;
constexpr size_t AT_VERTICES = 0x3C;
constexpr size_t AT_COLORS = 0x48;
constexpr size_t AT_TEXTURES = 0x50;
constexpr size_t AT_TEXTURE_WEIGHTS = 0x58;
constexpr size_t AT_TEXTURE_TRANSFORMS = 0x60;
constexpr size_t AT_TEXTURE_REPLACEMENTS = 0x68;
constexpr size_t AT_MATERIALS = 0x70;
constexpr size_t AT_BONE_COMBOS = 0x78;
constexpr size_t AT_TEXTURE_COMBOS = 0x80;
constexpr size_t AT_COORD_COMBOS = 0x88;
constexpr size_t AT_WEIGHT_COMBOS = 0x90;
constexpr size_t AT_TRANSFORM_COMBOS = 0x98;
constexpr size_t AT_BOUNDS = 0xA0;
constexpr size_t AT_COLLISION_BOUNDS = 0xBC;
constexpr size_t AT_COLLISION_INDICES = 0xD8;
constexpr size_t AT_COLLISION_POSITIONS = 0xE0;
constexpr size_t AT_COLLISION_NORMALS = 0xE8;
constexpr size_t AT_ATTACHMENTS = 0xF0;
constexpr size_t AT_ATTACHMENT_LOOKUP = 0xF8;
constexpr size_t AT_EVENTS = 0x100;
constexpr size_t AT_LIGHTS = 0x108;
constexpr size_t AT_CAMERAS = 0x110;
constexpr size_t AT_CAMERA_LOOKUP = 0x118;
constexpr size_t AT_RIBBONS = 0x120;
constexpr size_t AT_EMITTERS = 0x128;
constexpr size_t AT_COMBINERS = 0x130;

constexpr size_t VERTEX_SIZE = 0x30;
constexpr size_t COLOR_SIZE = 0x28;
constexpr size_t TEXTURE_SIZE = 0x10;
constexpr size_t TEXTURE_WEIGHT_SIZE = 0x14;
constexpr size_t TEXTURE_TRANSFORM_SIZE = 0x3C;
constexpr size_t MATERIAL_SIZE = 4;
constexpr size_t EVENT_SIZE = 0x24;
constexpr size_t LIGHT_SIZE = 0x9C;
constexpr size_t EMITTER_EXTRA_SIZE = 0x1C;
constexpr size_t EMITTER_OLD_EXTRA_SIZE = 12;

/// The blends a version of the files may ask for.
constexpr uint16_t LAST_STOCK_BLEND = 6;
constexpr uint16_t LAST_NEWER_BLEND = 7;

/// Whether a point can be moved and measured: its square, and the sums of a few of them, stay numbers.
bool IsUsable(const C3Vector& point) {
    constexpr float LARGEST = 1.0e18f;
    return std::fabs(point.x) < LARGEST && std::fabs(point.y) < LARGEST && std::fabs(point.z) < LARGEST;
}

/** One reading of a model block into one arena. */
class BlockReader {
    public:
    BlockReader(const Source& source, const BlockLayout& layout, const ModelChunks* chunks, const ModelReadContext& context, ModelReadNotes& notes, Arena& arena)
        : m_source(source), m_block(source.block), m_layout(layout), m_chunks(chunks), m_context(context), m_notes(notes), m_arena(arena), m_names(arena.Ceiling()) {}

    std::unique_ptr<ModelData> Read();

    private:
    bool ReadSkeleton();
    bool ReadTextures();
    bool ReadMaterials();
    bool ReadColorsAndTransforms();
    bool ReadCollision();
    bool ReadEvents();
    bool ReadLights();
    bool ReadCameras();
    bool ReadRibbons();
    bool ReadEmitters();
    bool ReadEmitterChunks(std::span<ModelEmitter> emitters);
    std::span<const ModelExtras::DepthFade> ReadDepthFades(Bytes chunk);
    bool ReadExtras();
    bool ReadFileLists();

    ArrayRef At(size_t at) const {
        return LoadArray(m_block, at);
    }

    /// The text of an array of characters of the block: up to its first zero.
    bool Text(ArrayRef array, std::string_view part, std::string_view& text) const {
        if (!CheckArray(m_source, array, 1, part)) {
            return false;
        }

        text = this->TextOf(array);
        return true;
    }

    /// The same for an array that was checked.
    std::string_view TextOf(ArrayRef array) const {
        const Bytes bytes = m_block.subspan(array.count ? array.offset : 0, array.count);
        const auto zero = std::find(bytes.begin(), bytes.end(), std::byte(0));
        return Formats::Characters(bytes.first(static_cast<size_t>(zero - bytes.begin())));
    }

    /// A file named by number, with its name when a table gives one.
    ModelFile FileByNumber(uint32_t id) {
        ModelFile file;
        file.id = id;

        if (id) {
            const std::string_view name = m_context.names ? m_context.names->Find(id) : std::string_view();
            file.name = m_names.Add(name);
            m_notes.filesWithoutName += name.empty();
        }

        return file;
    }

    bool BoneExists(uint32_t bone) const {
        return bone < m_model->skeleton->bones.Count();
    }

    const Source& m_source;
    const Bytes m_block;
    const BlockLayout& m_layout;
    const ModelChunks* const m_chunks;
    const ModelReadContext& m_context;
    ModelReadNotes& m_notes;
    Arena& m_arena;
    std::unique_ptr<ModelData> m_model;
    Names m_names;
    TrackContext m_tracks;
    std::vector<PendingKeys> m_pending;
    ModelExtras* m_extras = nullptr;
};

bool BlockReader::ReadFileLists() {
    if (!m_chunks) {
        return true;
    }

    m_model->filesByNumber = !m_chunks->textureFiles.empty() || !m_chunks->skinFiles.empty();
    m_model->skinFiles = m_arena.Copy<uint32_t>(m_chunks->skinFiles, m_chunks->skinFiles.size() / 4);

    if (!m_model->skinFiles.empty() && m_model->skinFiles.size() < m_model->skinCount) {
        return m_source.Refuse("skins", "the model has " + std::to_string(m_model->skinCount) + " skins and names the files of " + std::to_string(m_model->skinFiles.size()));
    }

    const size_t keysFiles = m_chunks->keysFiles.size() / 8;
    const std::span<SkeletonData::KeysFile> files = m_arena.Make<SkeletonData::KeysFile>(keysFiles);

    for (size_t i = 0; i < keysFiles; i++) {
        files[i].id = Load<uint16_t>(m_chunks->keysFiles, i * 8);
        files[i].variation = Load<uint16_t>(m_chunks->keysFiles, i * 8 + 2);
        files[i].file = Load<uint32_t>(m_chunks->keysFiles, i * 8 + 4);
    }

    m_model->keysFiles = files;
    m_model->boneSetFiles = m_arena.Copy<uint32_t>(m_chunks->boneSetFiles, m_chunks->boneSetFiles.size() / 4);
    return true;
}

bool BlockReader::ReadSkeleton() {
    m_model->skeletonFile = m_chunks ? m_chunks->skeletonFile : 0;

    if (m_model->skeletonFile) {
        if (!m_context.skeleton) {
            return m_source.Refuse("skeleton", "the model has its skeleton in the file " + std::to_string(m_model->skeletonFile) + ", which was not given to the reader");
        }

        m_model->skeleton = m_context.skeleton;
        return true;
    }

    m_model->ownSkeleton = std::make_unique<SkeletonData>();
    SkeletonData& skeleton = *m_model->ownSkeleton;
    m_model->skeleton = &skeleton;
    SkeletonArrays arrays;
    arrays.loops = arrays.sequences = arrays.bones = arrays.attachments = m_source;
    arrays.loopsAt = this->At(AT_LOOPS);
    arrays.sequencesAt = this->At(AT_SEQUENCES);
    arrays.sequenceLookupAt = this->At(AT_SEQUENCE_LOOKUP);
    arrays.bonesAt = this->At(AT_BONES);
    arrays.keyBonesAt = this->At(AT_KEY_BONES);
    arrays.attachmentsAt = this->At(AT_ATTACHMENTS);
    arrays.attachmentLookupAt = this->At(AT_ATTACHMENT_LOOKUP);
    arrays.newerSequences = m_layout.newer;
    std::vector<PendingKeys> pending;

    if (!ReadSequences(arrays, m_arena, m_notes, skeleton) || !ReadBonesAndAttachments(arrays, m_arena, m_notes, pending, false, skeleton)) {
        return false;
    }

    skeleton.lateKeys = FinishPending(m_arena, pending, skeleton.sequences.size());
    skeleton.keysFiles = m_model->keysFiles;
    skeleton.boneSetFiles = m_model->boneSetFiles;
    return true;
}

bool BlockReader::ReadTextures() {
    const ArrayRef array = this->At(AT_TEXTURES);

    if (!CheckArray(m_source, array, TEXTURE_SIZE, "textures")) {
        return false;
    }

    const std::span<ModelTexture> textures = m_arena.Make<ModelTexture>(array.count);
    const Bytes numbers = m_chunks ? m_chunks->textureFiles : Bytes();

    for (uint32_t i = 0; i < array.count; i++) {
        const size_t at = array.offset + static_cast<size_t>(i) * TEXTURE_SIZE;
        ModelTexture& texture = textures[i];
        texture.kind = Load<uint32_t>(m_block, at);
        texture.flags = Load<uint32_t>(m_block, at + 4);
        const ArrayRef nameAt = LoadArray(m_block, at + 8);

        if (!CheckArray(m_source, nameAt, 1, "textures")) {
            return false;
        }

        if (!numbers.empty()) {
            const bool listed = static_cast<size_t>(i) * 4 + 4 <= numbers.size();
            m_notes.texturesWithoutNumber += !listed;
            texture.file = this->FileByNumber(listed ? Load<uint32_t>(numbers, static_cast<size_t>(i) * 4) : 0);
        } else {
            texture.file.name = m_names.Add(this->TextOf(nameAt));
        }
    }

    m_model->textures = textures;

    if (!ReadWords(m_source, m_arena, this->At(AT_TEXTURE_REPLACEMENTS), "texture replacements", m_model->textureReplacements)) {
        return false;
    }

    for (size_t i = 0; i < m_model->textureReplacements.size(); i++) {
        const uint16_t texture = m_model->textureReplacements[i];

        if (texture != 0xFFFF && texture >= textures.size()) {
            return m_source.Refuse("texture replacements", "kind " + std::to_string(i) + " names texture " + std::to_string(texture) + " of " + std::to_string(textures.size()));
        }
    }

    return true;
}

bool BlockReader::ReadMaterials() {
    const ArrayRef array = this->At(AT_MATERIALS);

    if (!CheckArray(m_source, array, MATERIAL_SIZE, "materials")) {
        return false;
    }

    const std::span<ModelFileMaterial> materials = m_arena.Make<ModelFileMaterial>(array.count);
    const uint16_t lastBlend = m_layout.newer ? LAST_NEWER_BLEND : LAST_STOCK_BLEND;

    for (uint32_t i = 0; i < array.count; i++) {
        const size_t at = array.offset + static_cast<size_t>(i) * MATERIAL_SIZE;
        materials[i].flags = Load<uint16_t>(m_block, at);
        materials[i].blend = Load<uint16_t>(m_block, at + 2);

        if (materials[i].blend > lastBlend) {
            return m_source.Refuse("materials", "material " + std::to_string(i) + " has the blend " + std::to_string(materials[i].blend) + ", and the last one is " + std::to_string(lastBlend), at + 2);
        }

        if (materials[i].blend >= 5) {
            materials[i].flags |= ModelFileMaterial::F_UNLIT;
        }
    }

    m_model->materials = materials;

    // The lists a skin reads through: checked here, so that a model whose lists are damaged is refused at once.
    for (const size_t at : { AT_BONE_COMBOS, AT_TEXTURE_COMBOS, AT_COORD_COMBOS, AT_WEIGHT_COMBOS, AT_TRANSFORM_COMBOS }) {
        if (!CheckArray(m_source, this->At(at), 2, "lists of the skins")) {
            return false;
        }
    }

    if (m_model->flags & ModelData::F_OWN_COMBINERS) {
        return ReadWords(m_source, m_arena, this->At(AT_COMBINERS), "texture combiners", m_model->textureCombiners);
    }

    return true;
}

bool BlockReader::ReadColorsAndTransforms() {
    const ArrayRef colorsAt = this->At(AT_COLORS);
    const ArrayRef weightsAt = this->At(AT_TEXTURE_WEIGHTS);
    const ArrayRef transformsAt = this->At(AT_TEXTURE_TRANSFORMS);

    if (!CheckArray(m_source, colorsAt, COLOR_SIZE, "colors") || !CheckArray(m_source, weightsAt, TEXTURE_WEIGHT_SIZE, "texture weights")
        || !CheckArray(m_source, transformsAt, TEXTURE_TRANSFORM_SIZE, "texture transforms")) {
        return false;
    }

    const std::span<ModelColor> colors = m_arena.Make<ModelColor>(colorsAt.count);

    for (uint32_t i = 0; i < colorsAt.count; i++) {
        const size_t at = colorsAt.offset + static_cast<size_t>(i) * COLOR_SIZE;

        if (!ReadTrack(m_tracks, at, colors[i].color, "colors") || !ReadTrack(m_tracks, at + TRACK_SIZE, colors[i].alpha, "colors")) {
            return false;
        }
    }

    const std::span<ModelTrack<ModelFixed16>> weights = m_arena.Make<ModelTrack<ModelFixed16>>(weightsAt.count);

    for (uint32_t i = 0; i < weightsAt.count; i++) {
        if (!ReadTrack(m_tracks, weightsAt.offset + static_cast<size_t>(i) * TEXTURE_WEIGHT_SIZE, weights[i], "texture weights")) {
            return false;
        }
    }

    const std::span<ModelTextureTransform> transforms = m_arena.Make<ModelTextureTransform>(transformsAt.count);

    for (uint32_t i = 0; i < transformsAt.count; i++) {
        const size_t at = transformsAt.offset + static_cast<size_t>(i) * TEXTURE_TRANSFORM_SIZE;

        if (!ReadTrack(m_tracks, at, transforms[i].translation, "texture transforms") || !ReadTrack(m_tracks, at + TRACK_SIZE, transforms[i].rotation, "texture transforms")
            || !ReadTrack(m_tracks, at + 2 * TRACK_SIZE, transforms[i].scale, "texture transforms")) {
            return false;
        }
    }

    m_model->colors = colors;
    m_model->textureWeights = weights;
    m_model->textureTransforms = transforms;
    return true;
}

bool BlockReader::ReadCollision() {
    m_model->bounds.b = Load<C3Vector>(m_block, AT_BOUNDS);
    m_model->bounds.t = Load<C3Vector>(m_block, AT_BOUNDS + 12);
    m_model->radius = Load<float>(m_block, AT_BOUNDS + 24);
    m_model->collisionBounds.b = Load<C3Vector>(m_block, AT_COLLISION_BOUNDS);
    m_model->collisionBounds.t = Load<C3Vector>(m_block, AT_COLLISION_BOUNDS + 12);
    m_model->collisionRadius = Load<float>(m_block, AT_COLLISION_BOUNDS + 24);
    const ArrayRef positions = this->At(AT_COLLISION_POSITIONS);
    const ArrayRef normals = this->At(AT_COLLISION_NORMALS);

    if (!ReadWords(m_source, m_arena, this->At(AT_COLLISION_INDICES), "collision", m_model->collisionIndices) || !CheckArray(m_source, positions, sizeof(C3Vector), "collision")
        || !CheckArray(m_source, normals, sizeof(C3Vector), "collision")) {
        return false;
    }

    const size_t faces = m_model->collisionIndices.size() / 3;

    if (m_model->collisionIndices.size() % 3 || normals.count < faces) {
        return m_source.Refuse("collision", std::to_string(m_model->collisionIndices.size()) + " corners with " + std::to_string(normals.count) + " normals: not three corners and a normal a face");
    }

    for (size_t i = 0; i < m_model->collisionIndices.size(); i++) {
        if (m_model->collisionIndices[i] >= positions.count) {
            return m_source.Refuse("collision", "corner " + std::to_string(i) + " is the point " + std::to_string(m_model->collisionIndices[i]) + " of " + std::to_string(positions.count));
        }
    }

    m_model->collisionPositions = m_arena.Copy<C3Vector>(m_block.subspan(positions.count ? positions.offset : 0), positions.count);
    // Who walks the normals finds three corners for each.
    m_notes.collisionNormalsPastFaces += static_cast<uint32_t>(normals.count - faces);
    m_model->collisionNormals = m_arena.Copy<C3Vector>(m_block.subspan(faces ? normals.offset : 0), faces);

    for (const std::span<const C3Vector> points : { m_model->collisionPositions, m_model->collisionNormals }) {
        for (const C3Vector& point : points) {
            if (!IsUsable(point)) {
                return m_source.Refuse("collision", "a point or a normal is no number, or too large to compute with");
            }
        }
    }

    return true;
}

bool BlockReader::ReadEvents() {
    const ArrayRef array = this->At(AT_EVENTS);

    if (!CheckArray(m_source, array, EVENT_SIZE, "events")) {
        return false;
    }

    const std::span<ModelEvent> events = m_arena.Make<ModelEvent>(array.count);

    for (uint32_t i = 0; i < array.count; i++) {
        const size_t at = array.offset + static_cast<size_t>(i) * EVENT_SIZE;
        ModelEvent& event = events[i];
        event.id = Load<uint32_t>(m_block, at);
        event.data = Load<uint32_t>(m_block, at + 4);
        event.bone = Load<uint16_t>(m_block, at + 8);
        event.unknown = Load<uint16_t>(m_block, at + 0xA);
        event.position = Load<C3Vector>(m_block, at + 0xC);

        if (!this->BoneExists(event.bone)) {
            return m_source.Refuse("events", "event " + std::to_string(i) + " is on bone " + std::to_string(event.bone) + " of " + std::to_string(m_model->skeleton->bones.Count()), at + 8);
        }

        if (!ReadTimeTrack(m_tracks, at + 0x18, event.enabled, "events")) {
            return false;
        }
    }

    m_model->events = events;
    return true;
}

bool BlockReader::ReadLights() {
    const ArrayRef array = this->At(AT_LIGHTS);

    if (!CheckArray(m_source, array, LIGHT_SIZE, "lights")) {
        return false;
    }

    const std::span<ModelLight> lights = m_arena.Make<ModelLight>(array.count);

    for (uint32_t i = 0; i < array.count; i++) {
        const size_t at = array.offset + static_cast<size_t>(i) * LIGHT_SIZE;
        ModelLight& light = lights[i];
        light.type = Load<uint16_t>(m_block, at);
        light.bone = Load<uint16_t>(m_block, at + 2);
        light.position = Load<C3Vector>(m_block, at + 4);

        if (light.bone != 0xFFFF && !this->BoneExists(light.bone)) {
            return m_source.Refuse("lights", "light " + std::to_string(i) + " is on bone " + std::to_string(light.bone) + " of " + std::to_string(m_model->skeleton->bones.Count()), at + 2);
        }

        if (!ReadTrack(m_tracks, at + 0x10, light.ambientColor, "lights") || !ReadTrack(m_tracks, at + 0x24, light.ambientIntensity, "lights") || !ReadTrack(m_tracks, at + 0x38, light.diffuseColor, "lights")
            || !ReadTrack(m_tracks, at + 0x4C, light.diffuseIntensity, "lights") || !ReadTrack(m_tracks, at + 0x60, light.attenuationStart, "lights")
            || !ReadTrack(m_tracks, at + 0x74, light.attenuationEnd, "lights") || !ReadTrack(m_tracks, at + 0x88, light.visible, "lights")) {
            return false;
        }
    }

    m_model->lights = lights;
    return true;
}

bool BlockReader::ReadCameras() {
    const ArrayRef array = this->At(AT_CAMERAS);

    if (!CheckArray(m_source, array, m_layout.cameraSize, "cameras")) {
        return false;
    }

    const std::span<ModelCamera> cameras = m_arena.Make<ModelCamera>(array.count);

    for (uint32_t i = 0; i < array.count; i++) {
        size_t at = array.offset + static_cast<size_t>(i) * m_layout.cameraSize;
        ModelCamera& camera = cameras[i];
        camera.type = Load<uint32_t>(m_block, at);
        at += 4;

        if (!m_layout.newer) {
            camera.fieldOfView = Load<float>(m_block, at);
            at += 4;
        }

        camera.farClip = Load<float>(m_block, at);
        camera.nearClip = Load<float>(m_block, at + 4);
        camera.positionBase = Load<C3Vector>(m_block, at + 8 + TRACK_SIZE);
        camera.targetPositionBase = Load<C3Vector>(m_block, at + 8 + 2 * TRACK_SIZE + 12);

        if (!ReadTrack(m_tracks, at + 8, camera.positions, "cameras") || !ReadTrack(m_tracks, at + 8 + TRACK_SIZE + 12, camera.targetPositions, "cameras")
            || !ReadTrack(m_tracks, at + 8 + 2 * TRACK_SIZE + 24, camera.roll, "cameras")) {
            return false;
        }

        if (m_layout.newer) {
            if (!ReadTrack(m_tracks, at + 8 + 3 * TRACK_SIZE + 24, camera.fieldOfViewTrack, "cameras")) {
                return false;
            }

            for (const ModelKeys<ModelSplineKey<float>>& keys : camera.fieldOfViewTrack.sequences) {
                if (!keys.values.empty()) {
                    camera.fieldOfView = keys.values[0].value;
                    break;
                }
            }
        }
    }

    m_model->cameras = cameras;

    if (!ReadWords(m_source, m_arena, this->At(AT_CAMERA_LOOKUP), "camera lookup", m_model->cameraLookup)) {
        return false;
    }

    for (size_t i = 0; i < m_model->cameraLookup.size(); i++) {
        if (m_model->cameraLookup[i] != 0xFFFF && m_model->cameraLookup[i] >= cameras.size()) {
            return m_source.Refuse("camera lookup", "entry " + std::to_string(i) + " names camera " + std::to_string(m_model->cameraLookup[i]) + " of " + std::to_string(cameras.size()));
        }
    }

    return true;
}

bool BlockReader::ReadRibbons() {
    const ArrayRef array = this->At(AT_RIBBONS);

    if (!CheckArray(m_source, array, RIBBON_SIZE, "ribbons")) {
        return false;
    }

    const std::span<ModelRibbon> ribbons = m_arena.Make<ModelRibbon>(array.count);

    for (uint32_t i = 0; i < array.count; i++) {
        const size_t at = array.offset + static_cast<size_t>(i) * RIBBON_SIZE;
        ModelRibbon& ribbon = ribbons[i];
        ribbon.id = Load<uint32_t>(m_block, at);
        ribbon.bone = Load<uint16_t>(m_block, at + 4);
        ribbon.unknown = Load<uint16_t>(m_block, at + 6);
        ribbon.position = Load<C3Vector>(m_block, at + 8);
        ribbon.edgesPerSecond = Load<float>(m_block, at + 0x74);
        ribbon.edgeLifetime = Load<float>(m_block, at + 0x78);
        ribbon.gravity = Load<float>(m_block, at + 0x7C);
        ribbon.textureRows = Load<uint16_t>(m_block, at + 0x80);
        ribbon.textureCols = Load<uint16_t>(m_block, at + 0x82);
        ribbon.priorityPlane = Load<int16_t>(m_block, at + 0xAC);

        if (m_layout.newer) {
            ribbon.colorNumber = Load<int8_t>(m_block, at + 0xAE);
            const int8_t place = Load<int8_t>(m_block, at + 0xAF);

            // The file names a place in the list of texture transforms of the batches, read when the model says so.
            if ((m_model->flags & ModelData::F_RIBBON_TEXTURE_TRANSFORMS) && place >= 0) {
                const ArrayRef combos = this->At(AT_TRANSFORM_COMBOS);

                if (!CheckArray(m_source, combos, 2, "ribbons")) {
                    return false;
                }

                const bool listed = static_cast<uint32_t>(place) < combos.count;
                const uint16_t transform = listed ? Load<uint16_t>(m_block, combos.offset + static_cast<size_t>(place) * 2) : 0xFFFF;

                if (transform < m_model->textureTransforms.size()) {
                    ribbon.textureTransform = transform;
                } else {
                    m_notes.ribbonTransformsPastEnd += !listed || transform != 0xFFFF;
                }
            }
        }

        if (!this->BoneExists(ribbon.bone)) {
            return m_source.Refuse("ribbons", "ribbon " + std::to_string(i) + " is on bone " + std::to_string(ribbon.bone) + " of " + std::to_string(m_model->skeleton->bones.Count()), at + 4);
        }

        if (!ReadWords(m_source, m_arena, LoadArray(m_block, at + 0x14), "ribbons", ribbon.textures) || !ReadWords(m_source, m_arena, LoadArray(m_block, at + 0x1C), "ribbons", ribbon.materials)
            || !ReadTrack(m_tracks, at + 0x24, ribbon.color, "ribbons") || !ReadTrack(m_tracks, at + 0x38, ribbon.alpha, "ribbons") || !ReadTrack(m_tracks, at + 0x4C, ribbon.heightAbove, "ribbons")
            || !ReadTrack(m_tracks, at + 0x60, ribbon.heightBelow, "ribbons") || !ReadTrack(m_tracks, at + 0x84, ribbon.textureSlot, "ribbons") || !ReadTrack(m_tracks, at + 0x98, ribbon.visible, "ribbons")) {
            return false;
        }
    }

    const auto drawn = [&](const ModelRibbon& ribbon) {
        return std::ranges::all_of(ribbon.textures, [&](uint16_t texture) { return texture < m_model->textures.size(); })
            && std::ranges::all_of(ribbon.materials, [&](uint16_t material) { return material < m_model->materials.size(); });
    };
    const auto left = std::ranges::stable_partition(ribbons, drawn);
    m_notes.ribbonsLeftOut += static_cast<uint32_t>(left.size());
    m_model->ribbons = ribbons.first(ribbons.size() - left.size());
    return true;
}

bool BlockReader::ReadEmitters() {
    const ArrayRef array = this->At(AT_EMITTERS);

    if (!CheckArray(m_source, array, m_layout.emitterSize, "emitters")) {
        return false;
    }

    const std::span<ModelEmitter> emitters = m_arena.Make<ModelEmitter>(array.count);

    for (uint32_t i = 0; i < array.count; i++) {
        const size_t at = array.offset + static_cast<size_t>(i) * m_layout.emitterSize;
        ModelEmitter& emitter = emitters[i];
        const auto number = [&](size_t offset) { return Load<float>(m_block, at + offset); };
        emitter.id = Load<uint32_t>(m_block, at);
        emitter.flags = Load<uint32_t>(m_block, at + 4);
        emitter.newer = m_layout.newer;
        emitter.position = Load<C3Vector>(m_block, at + 8);
        emitter.bone = Load<uint16_t>(m_block, at + 0x14);
        const uint16_t texture = Load<uint16_t>(m_block, at + 0x16);
        emitter.blend = Load<uint8_t>(m_block, at + 0x28);
        emitter.emitterType = Load<uint8_t>(m_block, at + 0x29);
        emitter.color = Load<uint16_t>(m_block, at + 0x2A);
        emitter.textureScale[0] = Load<uint8_t>(m_block, at + 0x2C);
        emitter.textureScale[1] = Load<uint8_t>(m_block, at + 0x2D);
        emitter.priorityPlane = Load<int16_t>(m_block, at + 0x2E);
        emitter.rows = Load<uint16_t>(m_block, at + 0x30);
        emitter.cols = Load<uint16_t>(m_block, at + 0x32);
        emitter.lifeVariation = number(0xAC);
        emitter.emissionRateVariation = number(0xC4);
        emitter.scaleVariation = Load<C2Vector>(m_block, at + 0x134);
        emitter.tailLength = number(0x15C);
        emitter.twinkleSpeed = number(0x160);
        emitter.twinklePercent = number(0x164);
        emitter.twinkleScaleMin = number(0x168);
        emitter.twinkleScaleMax = number(0x16C);
        emitter.inheritVelocityScale = number(0x170);
        emitter.drag = number(0x174);
        emitter.baseSpin = number(0x178);
        emitter.baseSpinVariation = number(0x17C);
        emitter.spin = number(0x180);
        emitter.spinVariation = number(0x184);
        emitter.tumble.b = Load<C3Vector>(m_block, at + 0x188);
        emitter.tumble.t = Load<C3Vector>(m_block, at + 0x194);
        emitter.wind = Load<C3Vector>(m_block, at + 0x1A0);
        emitter.windTime = number(0x1AC);
        emitter.followSpeed1 = number(0x1B0);
        emitter.followScale1 = number(0x1B4);
        emitter.followSpeed2 = number(0x1B8);
        emitter.followScale2 = number(0x1BC);

        if (m_layout.newer && (emitter.flags & ModelEmitter::F_SEVERAL_TEXTURES)) {
            emitter.textureCount = 3;
            emitter.textures[0] = texture & 0x1F;
            emitter.textures[1] = (texture >> 5) & 0x1F;
            emitter.textures[2] = (texture >> 10) & 0x1F;
        } else {
            emitter.textures[0] = texture;
            m_notes.stockEmittersSeveralTextures += (emitter.flags & ModelEmitter::F_SEVERAL_TEXTURES) != 0;
        }

        if (m_layout.newer) {
            for (size_t j = 0; j < 4; j++) {
                emitter.scrollMiddle[j / 2][j % 2] = Load<uint16_t>(m_block, at + 0x1DC + j * 2);
                emitter.scrollRange[j / 2][j % 2] = Load<uint16_t>(m_block, at + 0x1E4 + j * 2);
            }
        }

        if (!this->BoneExists(emitter.bone)) {
            return m_source.Refuse("emitters", "emitter " + std::to_string(i) + " is on bone " + std::to_string(emitter.bone) + " of " + std::to_string(m_model->skeleton->bones.Count()), at + 0x14);
        }

        std::string_view geometry;
        std::string_view recursion;

        if (!this->Text(LoadArray(m_block, at + 0x18), "emitters", geometry) || !this->Text(LoadArray(m_block, at + 0x20), "emitters", recursion)) {
            return false;
        }

        emitter.geometryModel.name = m_names.Add(geometry);
        emitter.recursionModel.name = m_names.Add(recursion);
        const ArrayRef spline = LoadArray(m_block, at + 0x1C0);

        if (!CheckArray(m_source, spline, sizeof(C3Vector), "emitters")) {
            return false;
        }

        emitter.spline = m_arena.Copy<C3Vector>(m_block.subspan(spline.count ? spline.offset : 0), spline.count);

        if (!ReadTrack(m_tracks, at + 0x34, emitter.speed, "emitters") || !ReadTrack(m_tracks, at + 0x48, emitter.variation, "emitters") || !ReadTrack(m_tracks, at + 0x5C, emitter.latitude, "emitters")
            || !ReadTrack(m_tracks, at + 0x70, emitter.longitude, "emitters") || !ReadTrack(m_tracks, at + 0x84, emitter.gravity, "emitters") || !ReadTrack(m_tracks, at + 0x98, emitter.life, "emitters")
            || !ReadTrack(m_tracks, at + 0xB0, emitter.emissionRate, "emitters") || !ReadTrack(m_tracks, at + 0xC8, emitter.width, "emitters") || !ReadTrack(m_tracks, at + 0xDC, emitter.length, "emitters")
            || !ReadTrack(m_tracks, at + 0xF0, emitter.zSource, "emitters") || !ReadLifeTrack(m_tracks, at + 0x104, emitter.colorTrack, "emitters")
            || !ReadLifeTrack(m_tracks, at + 0x114, emitter.alphaTrack, "emitters") || !ReadLifeTrack(m_tracks, at + 0x124, emitter.scaleTrack, "emitters")
            || !ReadLifeTrack(m_tracks, at + 0x13C, emitter.headCells, "emitters") || !ReadLifeTrack(m_tracks, at + 0x14C, emitter.tailCells, "emitters")
            || !ReadTrack(m_tracks, at + 0x1C8, emitter.visible, "emitters")) {
            return false;
        }
    }

    if (m_chunks && !this->ReadEmitterChunks(emitters)) {
        return false;
    }

    for (ModelEmitter& emitter : emitters) {
        for (uint32_t i = 0; i < emitter.textureCount; i++) {
            if (emitter.textures[i] >= m_model->textures.size()) {
                emitter.textures[i] = ModelEmitter::NO_TEXTURE;
                m_notes.emitterTexturesPastEnd++;
            }
        }
    }

    // Once what lies beside the block is read, which counts them all.
    const auto made = [](const ModelEmitter& emitter) { return emitter.emitterType >= ModelEmitter::TYPE_PLANE && emitter.emitterType <= ModelEmitter::TYPE_SPLINE; };
    const auto left = std::ranges::stable_partition(emitters, made);
    m_notes.emittersLeftOut += static_cast<uint32_t>(left.size());
    m_model->emitters = emitters.first(emitters.size() - left.size());
    return true;
}

bool BlockReader::ReadEmitterChunks(std::span<ModelEmitter> emitters) {
    const ModelChunks& chunks = *m_chunks;
    const size_t materials = m_model->materials.size();

    for (size_t i = 0; i < emitters.size(); i++) {
        ModelEmitter& emitter = emitters[i];

        if (i * 4 + 4 <= chunks.emitterGeometry.size()) {
            emitter.geometryModel = this->FileByNumber(Load<uint32_t>(chunks.emitterGeometry, i * 4));
        } else {
            m_notes.emitterGeometryShort += !chunks.emitterGeometry.empty();
        }

        if (i * 4 + 4 <= chunks.emitterRecursion.size()) {
            emitter.recursionModel = this->FileByNumber(Load<uint32_t>(chunks.emitterRecursion, i * 4));
        } else {
            m_notes.emitterRecursionShort += !chunks.emitterRecursion.empty();
        }

        if ((materials + i) * 2 + 2 <= chunks.materialExtras.size()) {
            emitter.materialExtra[0] = Load<uint8_t>(chunks.materialExtras, (materials + i) * 2);
            emitter.materialExtra[1] = Load<uint8_t>(chunks.materialExtras, (materials + i) * 2 + 1);
        } else {
            m_notes.materialExtrasShort += !chunks.materialExtras.empty();
        }

        // The newer chunk of extras, below, stands for the older one.
        if (!chunks.emitterExtras.empty()) {
            continue;
        }

        if ((i + 1) * EMITTER_OLD_EXTRA_SIZE <= chunks.emitterExtrasOld.size()) {
            emitter.extraZSource = Load<float>(chunks.emitterExtrasOld, i * EMITTER_OLD_EXTRA_SIZE);
            emitter.hasExtras = true;
            emitter.colorScale = Load<float>(chunks.emitterExtrasOld, i * EMITTER_OLD_EXTRA_SIZE + 4);
            emitter.alphaScale = Load<float>(chunks.emitterExtrasOld, i * EMITTER_OLD_EXTRA_SIZE + 8);
        } else {
            m_notes.emitterOldExtrasShort += !chunks.emitterExtrasOld.empty();
        }
    }

    if (materials * 2 <= chunks.materialExtras.size() && !chunks.materialExtras.empty()) {
        m_model->materialExtras = m_arena.Copy<uint16_t>(chunks.materialExtras, materials);
    } else {
        m_notes.materialExtrasShort += !chunks.materialExtras.empty();
    }

    // The two chunks below are blocks of their own: an array at their start, with offsets from it.
    if (!chunks.emitterExtras.empty()) {
        Source source = m_source;
        source.block = chunks.emitterExtras;
        source.place = chunks.emitterExtrasPlace;
        source.chunk = Formats::Tag("EXP2", Formats::TagOrder::AsRead);

        if (source.block.size() < 8) {
            return source.Refuse("emitter extras", "the chunk is shorter than its array");
        }

        const ArrayRef array = LoadArray(source.block, 0);

        if (!CheckArray(source, array, EMITTER_EXTRA_SIZE, "emitter extras")) {
            return false;
        }

        TrackContext context = m_tracks;
        context.source = source;
        m_notes.emitterExtrasShort += array.count < emitters.size() ? static_cast<uint32_t>(emitters.size() - array.count) : 0;

        for (size_t i = 0; i < std::min<size_t>(emitters.size(), array.count); i++) {
            const size_t at = array.offset + i * EMITTER_EXTRA_SIZE;
            emitters[i].extraZSource = Load<float>(source.block, at);
            emitters[i].hasExtras = true;
            emitters[i].colorScale = Load<float>(source.block, at + 4);
            emitters[i].alphaScale = Load<float>(source.block, at + 8);

            if (!ReadLifeTrack(context, at + 0xC, emitters[i].alphaCutoff, "emitter extras")) {
                return false;
            }
        }
    }

    if (!chunks.emitterGeosets.empty()) {
        Source source = m_source;
        source.block = chunks.emitterGeosets;
        source.place = chunks.emitterGeosetsPlace;
        source.chunk = Formats::Tag("PGD1", Formats::TagOrder::AsRead);

        if (source.block.size() < 8) {
            return source.Refuse("emitter geosets", "the chunk is shorter than its array");
        }

        const ArrayRef array = LoadArray(source.block, 0);

        if (!CheckArray(source, array, 2, "emitter geosets")) {
            return false;
        }

        m_notes.emitterGeosetsShort += array.count < emitters.size() ? static_cast<uint32_t>(emitters.size() - array.count) : 0;

        for (size_t i = 0; i < std::min<size_t>(emitters.size(), array.count); i++) {
            emitters[i].geoset = Load<uint16_t>(source.block, array.offset + i * 2);
        }
    }

    return true;
}

/// The records that say something of a material of the model, the first of each. The walk of the chunks has checked that they are whole.
std::span<const ModelExtras::DepthFade> BlockReader::ReadDepthFades(Bytes chunk) {
    constexpr size_t RECORD_SIZE = 0x10;
    static_assert(sizeof(ModelExtras::DepthFade) == RECORD_SIZE);
    const auto isGiven = [](float number) { return std::isfinite(number) && number > 0.0f; };
    const std::span<ModelExtras::DepthFade> fades = m_arena.Make<ModelExtras::DepthFade>(chunk.size() / RECORD_SIZE);
    std::vector<bool> isNamed(m_model->materials.size());
    size_t kept = 0;

    for (size_t i = 0; i < fades.size(); i++) {
        const auto fade = Load<ModelExtras::DepthFade>(chunk, i * RECORD_SIZE);

        if (isGiven(fade.rate) && isGiven(fade.power) && fade.material < isNamed.size() && !isNamed[fade.material]) {
            isNamed[fade.material] = true;
            fades[kept++] = fade;
        }
    }

    return fades.first(kept);
}

bool BlockReader::ReadExtras() {
    if (!m_chunks) {
        return true;
    }

    const ModelChunks& chunks = *m_chunks;
    const bool any = !chunks.edgeFades.empty() || !chunks.lightDetails.empty() || !chunks.texturedLights.empty() || !chunks.level.empty() || !chunks.physics.empty()
        || !chunks.furnitureCollision.empty() || !chunks.depthFades.empty() || !chunks.dpiv.empty() || !chunks.waterfall.empty() || !chunks.alphaByDistance.empty()
        || !chunks.parentSequenceBounds.empty() || !chunks.parentEvents.empty() || !chunks.parentSequencesLeftOut.empty() || !chunks.parentTextureWeights.empty() || chunks.physicsFile;

    if (!any) {
        return true;
    }

    ModelExtras& extras = m_arena.Make<ModelExtras>(1)[0];
    m_extras = &extras;
    extras.physicsFile = chunks.physicsFile;
    extras.edgeFades = m_arena.Copy<ModelExtras::EdgeFade>(chunks.edgeFades, chunks.edgeFades.size() / sizeof(ModelExtras::EdgeFade));
    extras.lightDetails = m_arena.Copy<ModelExtras::LightDetail>(chunks.lightDetails, chunks.lightDetails.size() / sizeof(ModelExtras::LightDetail));
    extras.texturedLights = m_arena.Copy<ModelExtras::TexturedLight>(chunks.texturedLights, chunks.texturedLights.size() / sizeof(ModelExtras::TexturedLight));
    extras.physics = m_arena.Copy<std::byte>(chunks.physics, chunks.physics.size());
    extras.furnitureCollision = m_arena.Copy<std::byte>(chunks.furnitureCollision, chunks.furnitureCollision.size());
    extras.depthFades = this->ReadDepthFades(chunks.depthFades);
    extras.unknownDpiv = m_arena.Copy<std::byte>(chunks.dpiv, chunks.dpiv.size());
    extras.waterfall = m_arena.Copy<std::byte>(chunks.waterfall, chunks.waterfall.size());
    extras.waterfallVersion = chunks.waterfallVersion;
    extras.alphaByDistance = m_arena.Copy<std::byte>(chunks.alphaByDistance, chunks.alphaByDistance.size());

    if (chunks.level.size() >= sizeof(ModelExtras::Level)) {
        extras.level = m_arena.Copy<ModelExtras::Level>(chunks.level, 1).data();
    }

    // What a model gives for the sequences of another: blocks of their own, an array at their start.
    const auto block = [&](Bytes data, uint64_t place, const char (&tag)[5], std::string_view part, Source& source, ArrayRef& array, size_t stride) {
        source = m_source;
        source.block = data;
        source.place = place;
        source.chunk = Formats::Tag(tag, Formats::TagOrder::AsRead);

        if (data.size() < 8) {
            return source.Refuse(part, "the chunk is shorter than its array");
        }

        array = LoadArray(data, 0);
        return CheckArray(source, array, stride, part);
    };
    Source source;
    ArrayRef array;

    if (!chunks.parentSequenceBounds.empty()) {
        if (!block(chunks.parentSequenceBounds, chunks.parentSequenceBoundsPlace, "PSBC", "bounds of the parent's sequences", source, array, sizeof(ModelExtras::BoundsOfParent))) {
            return false;
        }

        extras.parentSequenceBounds = m_arena.Copy<ModelExtras::BoundsOfParent>(source.block.subspan(array.count ? array.offset : 0), array.count);
    }

    if (!chunks.parentSequencesLeftOut.empty()) {
        if (!block(chunks.parentSequencesLeftOut, chunks.parentSequencesLeftOutPlace, "PABC", "sequences of the parent left out", source, array, 2)) {
            return false;
        }

        extras.parentSequencesLeftOut = m_arena.Copy<uint16_t>(source.block.subspan(array.count ? array.offset : 0), array.count);
    }

    // The lists of keys of these tracks are in their chunk when they fit in it.
    TrackContext context = m_tracks;
    context.allHeld = true;
    ModelTrackCounts counts;
    context.counts = &counts;

    if (!chunks.parentEvents.empty()) {
        if (!block(chunks.parentEvents, chunks.parentEventsPlace, "PEDC", "events of the parent", source, array, TIME_TRACK_SIZE)) {
            return false;
        }

        context.source = source;
        const std::span<ModelTimeTrack> tracks = m_arena.Make<ModelTimeTrack>(array.count);

        for (uint32_t i = 0; i < array.count; i++) {
            if (!ReadTimeTrack(context, array.offset + static_cast<size_t>(i) * TIME_TRACK_SIZE, tracks[i], "events of the parent")) {
                return false;
            }
        }

        extras.parentEvents = tracks;
    }

    if (!chunks.parentTextureWeights.empty()) {
        if (!block(chunks.parentTextureWeights, chunks.parentTextureWeightsPlace, "PADC", "texture weights of the parent", source, array, TEXTURE_WEIGHT_SIZE)) {
            return false;
        }

        context.source = source;
        const std::span<ModelTrack<ModelFixed16>> tracks = m_arena.Make<ModelTrack<ModelFixed16>>(array.count);

        for (uint32_t i = 0; i < array.count; i++) {
            if (!ReadTrack(context, array.offset + static_cast<size_t>(i) * TEXTURE_WEIGHT_SIZE, tracks[i], "texture weights of the parent")) {
                return false;
            }
        }

        extras.parentTextureWeights = tracks;
    }

    return true;
}

std::unique_ptr<ModelData> BlockReader::Read() {
    m_model = std::make_unique<ModelData>();
    m_model->flags = Load<uint32_t>(m_block, HEADER_FLAGS);
    m_notes.transformsByBone += m_layout.newer && (m_model->flags & ModelData::F_TEXTURE_TRANSFORMS_BY_BONE);
    m_model->skinCount = Load<uint32_t>(m_block, HEADER_SKIN_PROFILES);
    const ArrayRef vertices = this->At(AT_VERTICES);
    std::string_view name;

    if (!this->Text(this->At(AT_NAME), "name", name) || !CheckArray(m_source, vertices, VERTEX_SIZE, "vertices") || !this->ReadFileLists() || !this->ReadSkeleton()) {
        return nullptr;
    }

    m_model->name = m_names.Add(name);
    m_model->vertexCount = vertices.count;
    m_tracks.source = m_source;
    m_tracks.arena = &m_arena;
    // The lists of the model are for the sequences of its own skeleton file. One past them is not for the first of the parent.
    m_tracks.sequences = m_model->skeleton->sequences.first(m_model->skeleton->sequences.size() - m_model->skeleton->parentSequences.size());
    m_tracks.loopCount = static_cast<uint32_t>(m_model->skeleton->globalLoops.size());
    m_tracks.counts = &m_model->tracks;
    m_tracks.notes = &m_notes;
    m_tracks.pending = &m_pending;
    m_tracks.part = ModelLateKeys::PART_MODEL;

    if (!this->ReadTextures() || !this->ReadMaterials() || !this->ReadColorsAndTransforms() || !this->ReadCollision() || !this->ReadEvents() || !this->ReadLights() || !this->ReadCameras()
        || !this->ReadRibbons() || !this->ReadEmitters() || !this->ReadExtras()) {
        return nullptr;
    }

    m_model->extras = m_extras;
    m_model->lateKeys = FinishPending(m_arena, m_pending, m_model->skeleton->sequences.size());
    m_model->names = m_names.Finish(m_arena);
    return std::move(m_model);
}

} // namespace

std::unique_ptr<ModelData> ReadModelBlock(const Source& source, const BlockLayout& layout, const ModelChunks* chunks, const ModelReadContext& context, ModelReadNotes& notes) {
    const Bytes block = source.block;
    const size_t headerSize = block.size() >= HEADER_SIZE && (Load<uint32_t>(block, HEADER_FLAGS) & FLAG_TEXTURE_COMBINER_COMBOS) ? HEADER_SIZE + 8 : HEADER_SIZE;

    if (block.size() < headerSize) {
        source.Refuse("header", "the block of " + std::to_string(block.size()) + " bytes is shorter than its header of " + std::to_string(headerSize));
        return nullptr;
    }

    // What the model keeps is the block without its vertices, and a little more for each list of keys.
    const ArrayRef vertices = LoadArray(block, AT_VERTICES);
    const uint64_t vertexBytes = std::min<uint64_t>(static_cast<uint64_t>(vertices.count) * VERTEX_SIZE, block.size());
    size_t capacity = static_cast<size_t>(block.size() - vertexBytes) * 3 / 2 + 4096;

    // The first size is a guess; the second is what the first read needed.
    for (uint32_t pass = 0; pass < 2; pass++) {
        Arena arena(capacity, MemoryCeiling(std::max(block.size(), chunks ? chunks->fileBytes : 0)));
        ModelReadNotes attempt = notes;
        BlockReader reader(source, layout, chunks, context, attempt, arena);
        std::unique_ptr<ModelData> model = reader.Read();

        if (!model) {
            return nullptr;
        }

        if (arena.Spilled()) {
            capacity = arena.Needed();
            notes.blocksMadeTwice++;
            continue;
        }

        model->block = arena.Finish();
        attempt.blocksMadeTwice = notes.blocksMadeTwice;
        attempt.blockBytes += model->block.size;
        notes = attempt;
        return model;
    }

    source.Refuse("memory", "the second read needed more than the first");
    return nullptr;
}

bool FindModelBlock(Bytes file, Source& source, bool& chunked) {
    source.block = {};
    source.place = 0;
    source.chunk = 0;
    chunked = false;

    if (file.size() >= 4 && Load<uint32_t>(file) == MAGIC_MD20) {
        source.block = file;
        return true;
    }

    constexpr uint32_t BLOCK = Formats::Tag("MD21", Formats::TagOrder::AsRead);
    Formats::ChunkWalk walk(file);

    for (Formats::Chunk chunk; walk.Next(chunk);) {
        if (chunk.tag == BLOCK) {
            source.block = chunk.data;
            source.place = chunk.place;
            source.chunk = BLOCK;
            chunked = true;
            return true;
        }
    }

    return false;
}

bool FindSkinNeeds(Bytes modelFile, ReadReport& report, SkinNeeds& needs) {
    bool chunked = false;
    needs.source.report = &report;
    needs.source.format = "model";

    if (!FindModelBlock(modelFile, needs.source, chunked) || needs.source.block.size() < HEADER_SIZE) {
        return report.Refuse("skin: the file of its model has no model block");
    }

    needs.source.report = &report;
    needs.source.format = "model";
    const Bytes block = needs.source.block;
    needs.vertices = LoadArray(block, AT_VERTICES);
    needs.boneCombos = LoadArray(block, AT_BONE_COMBOS);
    needs.textureCombos = LoadArray(block, AT_TEXTURE_COMBOS);
    needs.coordCombos = LoadArray(block, AT_COORD_COMBOS);
    needs.weightCombos = LoadArray(block, AT_WEIGHT_COMBOS);
    needs.transformCombos = LoadArray(block, AT_TRANSFORM_COMBOS);
    return CheckArray(needs.source, needs.vertices, VERTEX_SIZE, "vertices") && CheckArray(needs.source, needs.boneCombos, 2, "lists of the skins")
        && CheckArray(needs.source, needs.textureCombos, 2, "lists of the skins") && CheckArray(needs.source, needs.coordCombos, 2, "lists of the skins")
        && CheckArray(needs.source, needs.weightCombos, 2, "lists of the skins") && CheckArray(needs.source, needs.transformCombos, 2, "lists of the skins");
}

} // namespace ModelReading
