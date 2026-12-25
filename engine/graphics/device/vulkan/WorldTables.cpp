#include "engine/graphics/device/vulkan/WorldTables.h"
#include <algorithm>
#include <cstring>
#include <xmmintrin.h>
#include "engine/storm/storm.h"

namespace GxVk {

static constexpr uint32_t FIRST_MATERIALS = 4096;
static constexpr uint32_t FIRST_TEXTURES = 4096;
/// The frame of a number, in the bits no number uses.
static constexpr uint32_t FRAME_SHIFT = 24;
static constexpr uint32_t FRAME_MASK = 0xFF;

uint64_t WorldTables::s_boneGeneration = 1;

static_assert(sizeof(C4Vector) == sizeof(float4));
static_assert(GXVK_TABLE_RECORDS <= 1u << FRAME_SHIFT && GXVK_TABLE_ROWS <= 1u << FRAME_SHIFT);
static_assert(GXVK_TABLE_ROWS <= GXVK_TEXTURE_NUMBER_MASK + 1);
static_assert(sizeof(ParticleCommand) == sizeof(VkDrawIndexedIndirectCommand));

uint32_t Numbers::Take(uint32_t limit) {
    if (!this->m_free.empty()) {
        const uint32_t number = this->m_free.back();
        this->m_free.pop_back();
        return number;
    }

    return this->m_end < limit ? this->m_end++ : 0;
}

void Numbers::Free(uint32_t number) {
    this->m_left.push_back(number);
}

void Numbers::EndFrame(uint64_t submission) {
    if (!this->m_left.empty()) {
        this->m_leaving.push_back({ submission, std::move(this->m_left) });
        this->m_left.clear();
    }
}

void Numbers::Collect(Frames& frames) {
    while (!this->m_leaving.empty() && frames.Done(this->m_leaving.front().submission)) {
        const std::vector<uint32_t>& numbers = this->m_leaving.front().numbers;
        this->m_free.insert(this->m_free.end(), numbers.begin(), numbers.end());
        this->m_leaving.pop_front();
    }
}

WorldTables::Counts WorldTables::Count() {
    const std::lock_guard lock(this->m_mutex);
    Counts counts = { this->m_materialNumbers.Taken(), this->m_textureNumbers.Taken() };

    for (const std::unique_ptr<Frame>& frame : this->m_sets) {
        counts.lightRoom += frame->lights.Capacity();
    }

    return counts;
}

bool WorldTables::Create(Context& context, Frames& frames) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_mainThread = std::this_thread::get_id();
    this->EndFrame();
    return true;
}

void WorldTables::Destroy() {
    if (!this->m_context) {
        return;
    }

    for (const std::unique_ptr<Frame>& frame : this->m_sets) {
        this->DestroyFrame(*frame);
    }

    this->m_sets.clear();
    this->m_frame = nullptr;
    s_boneGeneration++;
    this->m_context->DestroyBuffer(this->m_materialBuffer);
    this->m_materialCapacity = 0;
    this->m_changed = true;
    this->m_syncRefused = false;
    this->m_syncRetry.Worked();
    this->m_tables = {};
    this->m_root = 0;
    this->m_rootSubmission = 0;

    // The submissions are counted from the start by the next device.
    for (Numbers* numbers : { &this->m_materialNumbers, &this->m_textureNumbers }) {
        numbers->EndFrame(0);
        numbers->Collect(*this->m_frames);
    }

    this->m_styles.EndFrame(0);
    this->m_styles.Collect(*this->m_frames);
    this->m_styles.DestroyBuffer(*this->m_context);
    this->m_context = nullptr;
    this->m_frames = nullptr;
}

void WorldTables::DestroyFrame(Frame& frame) {
    frame.views.Destroy(*this->m_context);
    frame.shadows.Destroy(*this->m_context);
    frame.lights.Destroy(*this->m_context);
    frame.locals.Destroy(*this->m_context);
    frame.objects.Destroy(*this->m_context);
    frame.instances.Destroy(*this->m_context);
    frame.parameters.Destroy(*this->m_context);
    frame.bones.Destroy(*this->m_context);
    frame.boneInstances.Destroy(*this->m_context);
    frame.particles.Destroy(*this->m_context);
    frame.emitters.Destroy(*this->m_context);
    frame.particleCommands.Destroy(*this->m_context);
    this->m_context->DestroyBuffer(frame.textures);
}

void WorldTables::Begin(Frame& frame, const Frame* before) {
    const auto begin = [&](auto Frame::*table) { (frame.*table).Begin(*this->m_context, *this->m_frames, before ? (before->*table).Asked() : 0); };
    begin(&Frame::views);
    begin(&Frame::shadows);
    begin(&Frame::lights);
    begin(&Frame::locals);
    begin(&Frame::objects);
    begin(&Frame::instances);
    begin(&Frame::parameters);
    begin(&Frame::bones);
    begin(&Frame::boneInstances);
    begin(&Frame::particles);
    begin(&Frame::emitters);
    begin(&Frame::particleCommands);
    frame.named = false;
    frame.textureReplaced = false;
}

void WorldTables::EndFrame() {
    if (!this->m_context) {
        return;
    }

    const Frame* before = this->m_frame;
    // Any set may name what is let go now: a frame that drew nothing has no submission of its own to wait for.
    uint64_t lastUse = 0;

    for (const std::unique_ptr<Frame>& frame : this->m_sets) {
        lastUse = std::max(lastUse, frame->lastUse);
    }

    {
        const std::lock_guard lock(this->m_mutex);

        for (Numbers* numbers : { &this->m_materialNumbers, &this->m_textureNumbers }) {
            numbers->EndFrame(lastUse);
            numbers->Collect(*this->m_frames);
        }

        this->EndMarks();
        this->m_styles.EndFrame(lastUse);
        this->m_styles.Collect(*this->m_frames);
    }

    this->m_frame = nullptr;

    const auto find = [this](auto&& done) {
        const auto set = std::ranges::find_if(this->m_sets, [&](const std::unique_ptr<Frame>& frame) { return done(frame->lastUse); });
        this->m_frame = set == this->m_sets.end() ? nullptr : set->get();
    };
    find([this](uint64_t submission) { return this->m_frames->KnownDone(submission); });

    if (!this->m_frame) {
        find([this](uint64_t submission) { return this->m_frames->Done(submission); });
    }

    if (!this->m_frame) {
        this->m_frame = this->m_sets.emplace_back(std::make_unique<Frame>()).get();
    }

    this->Begin(*this->m_frame, before);
    s_boneGeneration++;
    this->m_frameNumber++;
    this->m_rootSubmission = 0;
    this->m_syncRefused = !this->m_syncRetry.Ready();
}

void WorldTables::AddChanged(std::vector<uint32_t>& list, uint32_t number, size_t numbers) {
    if (list.size() >= numbers * 2) {
        std::sort(list.begin(), list.end());
        list.erase(std::unique(list.begin(), list.end()), list.end());
    }

    list.push_back(number);
}

uint32_t WorldTables::Tagged(uint32_t number) const {
#ifdef WOWDECOMP_ASSERTIONS
    return number ? number | (this->m_frameNumber & FRAME_MASK) << FRAME_SHIFT : 0;
#else
    return number;
#endif
}

uint32_t WorldTables::Resolve(uint32_t number) const {
#ifdef WOWDECOMP_ASSERTIONS
    const bool numberOfThisFrame = !number || number >> FRAME_SHIFT == (this->m_frameNumber & FRAME_MASK);
    STORM_ASSERT(numberOfThisFrame);
    return numberOfThisFrame ? number & ((1u << FRAME_SHIFT) - 1) : 0;
#else
    return number;
#endif
}

template<typename Record>
uint32_t WorldTables::Add(Table<Record> Frame::*table, std::span<const Record> records) {
    if (!this->m_frame) {
        return 0;
    }

    Table<Record>& target = this->m_frame->*table;
    uint32_t number = target.Add(records);

    if (!number && !records.empty() && this->Grow(target, records.size())) {
        // Another thread may take the room that was just made: there is none left for this one then, as for any other.
        number = target.Add(records);
    }

    return number;
}

template<typename Record, typename Write>
uint32_t WorldTables::AddAlone(Table<Record> Frame::*table, size_t count, Write&& write) {
    if (!this->m_frame || !count) {
        return 0;
    }

    Table<Record>& target = this->m_frame->*table;
    const uint32_t number = target.AddAlone(count, write);
    return number || !this->Grow(target, count) ? number : target.AddAlone(count, write);
}

template<typename Record>
bool WorldTables::Grow(Table<Record>& table, size_t count) {
    if (std::this_thread::get_id() != this->m_mainThread || !table.Grow(*this->m_context, *this->m_frames, count)) {
        return false;
    }

    // The copy to the new buffer belongs to the submission being recorded.
    this->m_frame->lastUse = this->m_frames->Current();
    this->m_rootSubmission = 0;
    return true;
}

uint32_t WorldTables::AddView(const ViewGpu& view) {
    return this->Tagged(this->Add<ViewGpu>(&Frame::views, { &view, 1 }));
}

uint32_t WorldTables::AddShadow(const ShadowGpu& shadow) {
    return this->Tagged(this->Add<ShadowGpu>(&Frame::shadows, { &shadow, 1 }));
}

uint32_t WorldTables::AddLight(LightGpu light, std::span<const LocalLightGpu> locals) {
    light.firstLocal = 0;
    light.localCount = static_cast<uint32_t>(locals.size());
    return this->AddLights({ &light, 1 }, locals);
}

uint32_t WorldTables::AddLights(std::span<LightGpu> lights, std::span<const LocalLightGpu> locals) {
    const uint32_t firstLocal = this->Add<LocalLightGpu>(&Frame::locals, locals);

    // Without its local lights a setting would be another one.
    if (!firstLocal && !locals.empty()) {
        return 0;
    }

    for (LightGpu& light : lights) {
        light.shadow = this->Resolve(light.shadow);
        light.inside = this->Resolve(light.inside);
        light.firstLocal = light.localCount ? firstLocal + light.firstLocal : 0;
    }

    return this->Tagged(this->Add<LightGpu>(&Frame::lights, lights));
}

uint32_t WorldTables::AddObjects(std::span<const ObjectGpu> objects) {
#ifdef WOWDECOMP_ASSERTIONS
    std::vector<ObjectGpu> resolved(objects.begin(), objects.end());

    for (ObjectGpu& object : resolved) {
        object.firstBone = this->Resolve(object.firstBone);
    }

    objects = resolved;
#endif

    return this->Tagged(this->Add(&Frame::objects, objects));
}

uint32_t WorldTables::AddParameters(std::span<const C4Vector> rows) {
    return this->Tagged(this->Add(&Frame::parameters, rows));
}

void WorldTables::MarkTextures(uint32_t time) {
    this->m_markTime = time;
    this->m_markNext = true;
}

uint32_t WorldTables::LastUse(uint32_t texture) {
    const std::lock_guard lock(this->m_mutex);
    return texture && texture < this->m_textureUses.size() ? this->m_textureUses[texture] : 0;
}

void WorldTables::MarkMaterials(std::span<const InstanceGpu> instances) {
    const std::lock_guard lock(this->m_mutex);
    this->m_drawnMaterials.resize(this->m_materials.size());

    for (const InstanceGpu& instance : instances) {
        if (instance.material < this->m_drawnMaterials.size()) {
            this->m_drawnMaterials[instance.material] = true;
        }
    }
}

/**
 * At the end of a frame, with m_mutex held.
 */
void WorldTables::EndMarks() {
    if (this->m_marking) {
        this->m_textureUses.resize(this->m_textures.size());

        for (size_t material = 0; material < this->m_drawnMaterials.size(); material++) {
            if (!this->m_drawnMaterials[material]) {
                continue;
            }

            for (const uint32_t word : this->m_materials[material].textures) {
                // Zero is the word of a texture the material does not have.
                if (const uint32_t texture = word & GXVK_TEXTURE_NUMBER_MASK) {
                    this->m_textureUses[texture] = this->m_markTime;
                }
            }
        }

        this->m_drawnMaterials.clear();
    }

    this->m_marking = this->m_markNext;
    this->m_markNext = false;
}

uint32_t WorldTables::AddInstances(std::span<const InstanceGpu> instances) {
    if (this->m_marking.load(std::memory_order_relaxed)) {
        this->MarkMaterials(instances);
    }

#ifdef WOWDECOMP_ASSERTIONS
    std::vector<InstanceGpu> resolved(instances.begin(), instances.end());

    for (InstanceGpu& instance : resolved) {
        instance.object = this->Resolve(instance.object);
        instance.light = this->Resolve(instance.light);
        instance.parameters = this->Resolve(instance.parameters);
    }

    instances = resolved;
#endif

    return this->Tagged(this->Add(&Frame::instances, instances));
}

/**
 * Writes the three rows a program reads of each matrix, bit for bit.
 */
static void WriteBones(std::span<BoneGpu> target, const C44Matrix* bones) {
    for (size_t i = 0; i < target.size(); i++) {
        const float* matrix = &bones[i].a0;
        __m128 a = _mm_loadu_ps(matrix);
        __m128 b = _mm_loadu_ps(matrix + 4);
        __m128 c = _mm_loadu_ps(matrix + 8);
        __m128 d = _mm_loadu_ps(matrix + 12);
        _MM_TRANSPOSE4_PS(a, b, c, d);
        _mm_storeu_ps(target[i].rows[0], a);
        _mm_storeu_ps(target[i].rows[1], b);
        _mm_storeu_ps(target[i].rows[2], c);
    }
}

bool WorldTables::PlaceBones(GxBonePlace& place, const C44Matrix* bones, uint32_t count) {
    if (place.generation == s_boneGeneration) {
        return true;
    }

    const uint32_t first = this->AddAlone(&Frame::bones, count, [&](std::span<BoneGpu> target) { WriteBones(target, bones); });
    place.first = this->Tagged(first);
    place.generation = first ? s_boneGeneration : 0;
    return first != 0;
}

void WorldTables::PlaceBonesEarly(GxBonePlace& place, const C44Matrix* bones, uint32_t count) {
    if (!this->m_frame || place.generation == s_boneGeneration) {
        return;
    }

    // Without room the count still goes up: the table that PlaceBones makes then has room for all that asked.
    if (const uint32_t first = this->m_frame->bones.AddInLoop(count, [&](std::span<BoneGpu> target) { WriteBones(target, bones); })) {
        place.first = this->Tagged(first);
        place.generation = s_boneGeneration;
    }
}

uint32_t WorldTables::AddBoneInstances(std::span<const uint32_t> firstBones) {
#ifdef WOWDECOMP_ASSERTIONS
    std::vector<uint32_t> resolved(firstBones.begin(), firstBones.end());

    for (uint32_t& firstBone : resolved) {
        firstBone = this->Resolve(firstBone);
    }

    firstBones = resolved;
#endif

    return this->Tagged(this->AddAlone(&Frame::boneInstances, firstBones.size(), [&](std::span<uint32_t> target) { std::copy(firstBones.begin(), firstBones.end(), target.begin()); }));
}

bool WorldTables::AddParticles(ParticleRoom& room, uint32_t particles, uint32_t emitters) {
    room = {};
    const auto take = [](auto& target) { return [&target](auto records) { target = records; }; };
    room.firstParticle = this->AddAlone(&Frame::particles, particles, take(room.particles));
    room.firstEmitter = this->AddAlone(&Frame::emitters, emitters, take(room.emitters));
    room.firstCommand = this->Tagged(this->AddAlone(&Frame::particleCommands, emitters, take(room.commands)));
    return room.firstParticle && room.firstEmitter && room.firstCommand;
}

bool WorldTables::IsCurrent(const ParticleRoom& room) const {
    if (!this->m_frame || room.emitters.empty()) {
        return false;
    }

    const std::span<ParticleEmitterGpu> emitters = MappedRecords<ParticleEmitterGpu>(this->m_frame->emitters.Memory());
    return room.firstEmitter < emitters.size() && room.emitters.data() == &emitters[room.firstEmitter];
}

BonePlaces WorldTables::BonesForDraw() {
    if (!this->m_frame) {
        return {};
    }

    this->m_frame->lastUse = this->m_frames->Current();
    return { this->m_frame->bones.Memory().address, this->m_frame->boneInstances.Memory().address };
}

uint32_t WorldTables::CreateMaterial(const MaterialGpu& material) {
    const std::lock_guard lock(this->m_mutex);
    const uint32_t number = this->m_materialNumbers.Take(GXVK_TABLE_RECORDS);

    if (!number) {
        return 0;
    }

    if (number == this->m_materials.size()) {
        this->m_materials.push_back(material);
    } else {
        this->m_materials[number] = material;
    }

    AddChanged(this->m_newMaterials, number, this->m_materials.size());
    this->m_changed = true;
    return number;
}

void WorldTables::DestroyMaterial(uint32_t number) {
    if (number) {
        const std::lock_guard lock(this->m_mutex);
        this->m_materialNumbers.Free(number);
    }
}

uint32_t WorldTables::CreateParticleStyle(std::span<const ParticleRowGpu> rows) {
    const std::lock_guard lock(this->m_mutex);
    const uint32_t number = this->m_styles.Create(rows);

    if (this->m_styles.Changed()) {
        this->m_changed = true;
    }

    return number;
}

void WorldTables::DestroyParticleStyle(uint32_t number) {
    if (number) {
        const std::lock_guard lock(this->m_mutex);
        this->m_styles.Destroy(number);
    }
}

uint32_t WorldTables::CreateTexture() {
    const std::lock_guard lock(this->m_mutex);
    const uint32_t number = this->m_textureNumbers.Take(GXVK_TABLE_ROWS);

    if (number && number == this->m_textures.size()) {
        this->m_textures.push_back(0);
        this->m_changed = true;
    }

    return number;
}

void WorldTables::DestroyTexture(uint32_t number) {
    if (number) {
        this->SetTexture(number, 0);
        const std::lock_guard lock(this->m_mutex);
        this->m_textureNumbers.Free(number);
    }
}

uint32_t WorldTables::TextureSlot(uint32_t number) {
    const std::lock_guard lock(this->m_mutex);
    return number < this->m_textures.size() ? this->m_textures[number] : 0;
}

void WorldTables::SetTexture(uint32_t number, uint32_t slot) {
    const std::lock_guard lock(this->m_mutex);
    const uint32_t before = this->m_textures[number];

    if (before == slot) {
        return;
    }

    this->m_textures[number] = slot;

    for (const std::unique_ptr<Frame>& frame : this->m_sets) {
        AddChanged(frame->changedTextures, number, this->m_textures.size());
    }

    if (before && this->m_frame) {
        this->m_frame->textureReplaced = true;
    }

    this->m_changed = true;
}

void WorldTables::SetSampler(uint32_t kind, uint32_t slot) {
    if (this->m_tables.samplers[kind] != slot) {
        this->m_tables.samplers[kind] = slot;
        this->m_rootSubmission = 0;
    }
}

/**
 * Has the slots of all textures in the frame's table. A slot that no draw of the frame can have read is written in place;
 * else the table is made again, and the draws already recorded keep the old one.
 */
bool WorldTables::SyncTextures(Frame& frame) {
    const size_t count = this->m_textures.size();

    if (!frame.textures.handle || frame.textures.size / sizeof(uint32_t) < count || (frame.named && frame.textureReplaced)) {
        const size_t capacity = std::max<size_t>({ FIRST_TEXTURES, frame.textures.size / sizeof(uint32_t), count + count / 2 });
        Buffer buffer = this->m_context->CreateBuffer(capacity * sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, BufferMemory::Upload, "World textures");

        if (!buffer.handle) {
            return false;
        }

        std::copy(this->m_textures.begin(), this->m_textures.end(), MappedRecords<uint32_t>(buffer).begin());
        this->m_frames->Retire(frame.textures);
        frame.textures = buffer;
        this->m_rootSubmission = 0;
    } else {
        const std::span<uint32_t> slots = MappedRecords<uint32_t>(frame.textures);

        for (const uint32_t number : frame.changedTextures) {
            slots[number] = this->m_textures[number];
        }
    }

    frame.changedTextures.clear();
    frame.textureReplaced = false;
    return true;
}

/**
 * Copies the materials the GPU does not have yet: before the draws of the submission, to numbers none of the draws under way
 * reads.
 */
bool WorldTables::SyncMaterials() {
    const uint32_t count = static_cast<uint32_t>(this->m_materials.size());

    if (this->m_materialCapacity < count) {
        const uint32_t capacity = std::max({ FIRST_MATERIALS, count, std::min<uint32_t>(this->m_materialCapacity * 2, GXVK_TABLE_RECORDS) });
        Buffer buffer = this->m_context->CreateBuffer(static_cast<VkDeviceSize>(capacity) * sizeof(MaterialGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            BufferMemory::Device, "World materials");

        if (!buffer.handle) {
            return false;
        }

        this->m_frames->Retire(this->m_materialBuffer);
        this->m_materialBuffer = buffer;
        this->m_rootSubmission = 0;
        this->m_materialCapacity = capacity;
        this->m_newMaterials.resize(count);

        for (uint32_t i = 0; i < count; i++) {
            this->m_newMaterials[i] = i;
        }
    }

    if (this->m_newMaterials.empty()) {
        return true;
    }

    // A number that came back and was taken again before any draw is there twice, and one copy may write a place only once.
    std::ranges::sort(this->m_newMaterials);
    const auto [left, end] = std::ranges::unique(this->m_newMaterials);
    this->m_newMaterials.erase(left, end);
    const Slice slice = this->m_frames->Upload(this->m_newMaterials.size() * sizeof(MaterialGpu), alignof(MaterialGpu));

    if (!slice.data) {
        return false;
    }

    std::vector<VkBufferCopy> copies;
    VkDeviceSize source = 0;

    for (const uint32_t number : this->m_newMaterials) {
        memcpy(slice.data + source, &this->m_materials[number], sizeof(MaterialGpu));
        const VkDeviceSize destination = static_cast<VkDeviceSize>(number) * sizeof(MaterialGpu);

        // Those that follow each other are one copy.
        if (!copies.empty() && copies.back().dstOffset + copies.back().size == destination) {
            copies.back().size += sizeof(MaterialGpu);
        } else {
            copies.push_back({ slice.offset + source, destination, sizeof(MaterialGpu) });
        }

        source += sizeof(MaterialGpu);
    }

    vkCmdCopyBuffer(this->m_frames->Uploads(), slice.buffer, this->m_materialBuffer.handle, static_cast<uint32_t>(copies.size()), copies.data());
    this->m_newMaterials.clear();
    return true;
}

VkDeviceAddress WorldTables::Root() {
    if (!this->m_frame) {
        return 0;
    }

    Frame& frame = *this->m_frame;

    // The slots of a set that is used for the first time in its frame may be those of a frame long gone.
    if (this->m_changed || !frame.named) {
        if (this->m_syncRefused) {
            return 0;
        }

        const std::lock_guard lock(this->m_mutex);
        const VkDeviceAddress styles = this->m_styles.Address();
        this->m_changed = !this->SyncMaterials() || !this->m_styles.Sync(*this->m_context, *this->m_frames) || !this->SyncTextures(frame);

        if (this->m_styles.Address() != styles) {
            this->m_rootSubmission = 0;
        }

        if (this->m_changed) {
            this->m_syncRefused = true;
            this->m_syncRetry.Failed();
            return 0;
        }

        this->m_syncRetry.Worked();
    }

    if (this->m_rootSubmission != this->m_frames->Current()) {
        return this->WriteRoot(frame) ? this->m_root : 0;
    }

    return this->m_root;
}

bool WorldTables::WriteRoot(Frame& frame) {
    TablesGpu& tables = this->m_tables;
    // The root there is does not say what follows: when there is no memory for another, the next draw has to try again.
    this->m_rootSubmission = 0;
    tables.views.address = frame.views.Memory().address;
    tables.shadows.address = frame.shadows.Memory().address;
    tables.lights.address = frame.lights.Memory().address;
    tables.locals.address = frame.locals.Memory().address;
    tables.objects.address = frame.objects.Memory().address;
    tables.instances.address = frame.instances.Memory().address;
    tables.materials.address = this->m_materialBuffer.address;
    tables.parameters.address = frame.parameters.Memory().address;
    tables.textures.address = frame.textures.address;
    tables.boneRows.address = frame.bones.Memory().address;
    tables.particles.address = frame.particles.Memory().address;
    tables.emitters.address = frame.emitters.Memory().address;
    tables.styles.address = this->m_styles.Address();

    // Record 0 of a table is read where a draw names none: without memory for one of them no draw is safe.
    if (!tables.views.address || !tables.shadows.address || !tables.lights.address || !tables.locals.address || !tables.objects.address || !tables.instances.address
        || !tables.parameters.address || !tables.boneRows.address) {
        return false;
    }

    const Slice slice = this->m_frames->Upload(sizeof(TablesGpu), 16);

    if (!slice.data) {
        return false;
    }

    memcpy(slice.data, &tables, sizeof(TablesGpu));
    frame.named = true;
    frame.lastUse = this->m_frames->Current();
    this->m_root = slice.address;
    this->m_rootSubmission = this->m_frames->Current();
    return true;
}

} // namespace GxVk
