#include "engine/graphics/device/vulkan/Bones.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <xmmintrin.h>

namespace GxVk {

static constexpr uint32_t BONE_BYTES = GXVK_BONE_ROWS * 4 * sizeof(float);
/// What the buffers start with: some 750 KB of bones, more than a city's street needs.
static constexpr uint32_t FIRST_BONES = 16384;
static constexpr uint32_t FIRST_INSTANCES = 8192;

uint64_t Bones::s_generation = 0;

bool Bones::Create(Context& context, Frames& frames) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->Begin();
    return true;
}

void Bones::Destroy() {
    if (this->m_context) {
        for (Slot& slot : this->m_slots) {
            this->m_context->DestroyBuffer(slot.bones);
            this->m_context->DestroyBuffer(slot.instances);
        }
    }

    s_generation++;
    *this = Bones();
}

void Bones::Begin() {
    s_generation++;
    this->m_slot = static_cast<uint32_t>(this->m_frames->Current() % FRAMES_IN_FLIGHT);
    this->m_boneCount = 0;
    this->m_instanceCount = 0;
    this->m_outOfMemory = false;
    const Slot& slot = this->m_slots[this->m_slot];
    this->m_places = { slot.bones.address, slot.instances.address };
}

/**
 * Makes a buffer of as many elements as asked for, or of fewer when there is no memory for it: an empty buffer is of use
 * whatever its size, since those it replaces stay until the GPU has read them.
 *
 * @param capacity  the elements asked for; receives those there is room for
 * @param least     fewer are of no use
 * @param extra     elements added to those, which nobody fills
 */
Buffer Bones::CreateBuffer(uint32_t& capacity, uint32_t least, uint32_t extra, uint32_t elementBytes, const char* name) {
    Buffer buffer;

    // Once a submission, or each model would try again.
    while (!this->m_outOfMemory) {
        buffer = this->m_context->CreateBuffer(static_cast<VkDeviceSize>(capacity + extra) * elementBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, BufferMemory::Upload, name);

        if (buffer.handle) {
            break;
        }

        this->m_outOfMemory = capacity <= least;
        capacity = std::max(capacity / 2, least);
    }

    return buffer;
}

/**
 * Gives the submission another buffer of bones, empty.
 */
bool Bones::ReserveBones(uint32_t capacity, uint32_t least) {
    Slot& slot = this->m_slots[this->m_slot];

    // As much as the other frames have: they are alike.
    for (const Slot& other : this->m_slots) {
        capacity = std::max(capacity, other.boneCapacity);
    }

    capacity = std::max(capacity, FIRST_BONES);
    Buffer buffer = this->CreateBuffer(capacity, least, GXVK_BONES, BONE_BYTES, "Bones");

    if (!buffer.handle) {
        return false;
    }

    this->m_frames->Retire(slot.bones);
    slot.bones = buffer;
    slot.boneCapacity = capacity;
    this->m_boneCount = 0;
    this->m_places.rows = buffer.address;
    s_generation++;
    return true;
}

bool Bones::ReserveInstances(uint32_t capacity, uint32_t least) {
    Slot& slot = this->m_slots[this->m_slot];

    for (const Slot& other : this->m_slots) {
        capacity = std::max(capacity, other.instanceCapacity);
    }

    capacity = std::max(capacity, FIRST_INSTANCES);
    Buffer buffer = this->CreateBuffer(capacity, least, 0, sizeof(uint32_t), "Bone instances");

    if (!buffer.handle) {
        return false;
    }

    this->m_frames->Retire(slot.instances);
    slot.instances = buffer;
    slot.instanceCapacity = capacity;
    this->m_instanceCount = 0;
    this->m_places.instances = buffer.address;
    return true;
}

/**
 * Copies a model's bones where there is room for them, and says so in its place.
 */
void Bones::Write(GxBonePlace& place, uint32_t first, const C44Matrix* bones, uint32_t count) {
    // The three rows a program reads of each matrix, bit for bit. The memory may be write combined: in order, never read.
    float* rows = reinterpret_cast<float*>(this->m_slots[this->m_slot].bones.mapped + static_cast<size_t>(first) * BONE_BYTES);

    for (uint32_t i = 0; i < count; i++, rows += GXVK_BONE_ROWS * 4) {
        const float* matrix = &bones[i].a0;
        __m128 a = _mm_loadu_ps(matrix);
        __m128 b = _mm_loadu_ps(matrix + 4);
        __m128 c = _mm_loadu_ps(matrix + 8);
        __m128 d = _mm_loadu_ps(matrix + 12);
        _MM_TRANSPOSE4_PS(a, b, c, d);
        _mm_store_ps(rows, a);
        _mm_store_ps(rows + 4, b);
        _mm_store_ps(rows + 8, c);
    }

    place.first = first;
    place.generation = s_generation;
}

bool Bones::Place(GxBonePlace& place, const C44Matrix* bones, uint32_t count) {
    if (place.generation == s_generation) {
        return true;
    }

    place.generation = 0;

    if (this->m_boneCount + count > this->m_slots[this->m_slot].boneCapacity && !this->ReserveBones((this->m_boneCount + count) * 2, count)) {
        return false;
    }

    this->Write(place, this->m_boneCount, bones, count);
    this->m_boneCount += count;
    return true;
}

void Bones::PlaceEarly(GxBonePlace& place, const C44Matrix* bones, uint32_t count) {
    // Nothing else is shared: the loop that runs the jobs orders the copies before the draws.
    const uint32_t first = std::atomic_ref<uint32_t>(this->m_boneCount).fetch_add(count, std::memory_order_relaxed);

    // Without room the number still grows: the buffer that Place makes then has room for all that asked.
    if (first + count <= this->m_slots[this->m_slot].boneCapacity) {
        this->Write(place, first, bones, count);
    }
}

bool Bones::AddInstances(const uint32_t* firstBones, uint32_t count, uint32_t& record) {
    if (this->m_instanceCount + count > this->m_slots[this->m_slot].instanceCapacity && !this->ReserveInstances((this->m_instanceCount + count) * 2, count)) {
        return false;
    }

    record = this->m_instanceCount;
    memcpy(this->m_slots[this->m_slot].instances.mapped + static_cast<size_t>(record) * sizeof(uint32_t), firstBones, count * sizeof(uint32_t));
    this->m_instanceCount += count;
    return true;
}

} // namespace GxVk
