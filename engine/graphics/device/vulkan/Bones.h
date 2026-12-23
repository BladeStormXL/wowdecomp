#ifndef ENGINE_SOURCE_GX_VULKAN_BONES_H
#define ENGINE_SOURCE_GX_VULKAN_BONES_H

#include <cstdint>
#include "engine/graphics/device/Types.h"
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/math/C44Matrix.h"

namespace GxVk {

/**
 * The bones of all the models a submission draws, one after the other in one mapped buffer, and beside it the instance
 * table: for each instance of each draw, the number of its model's first bone.
 *
 * Each frame in flight has its own two buffers. They are only ever added to while the submission is recorded, since the
 * draws already recorded read them later. A buffer that is full is replaced by a larger one: the old one lives as long as
 * the submission, and the models it holds are written again when they are drawn again.
 */
class Bones {
    public:
    bool Create(Context& context, Frames& frames);
    /**
     * Destroys the buffers. The GPU no longer reads them.
     */
    void Destroy();

    /**
     * Starts over in the buffers of the submission whose recording starts: the GPU has run the last one that used them.
     */
    void Begin();

    /// CGxDevice::PlaceBones.
    bool Place(GxBonePlace& place, const C44Matrix* bones, uint32_t count);
    /// CGxDevice::PlaceBonesEarly.
    void PlaceEarly(GxBonePlace& place, const C44Matrix* bones, uint32_t count);

    /**
     * Adds the instances of a draw to the table.
     *
     * @param firstBones  for each instance, the number of its model's first bone
     * @param record      receives the number of the first instance: the draw's firstInstance
     * @return false when there is no memory for them
     */
    bool AddInstances(const uint32_t* firstBones, uint32_t count, uint32_t& record);

    /// Where the buffers are now: what a program that reads them has in c31.
    BonePlaces Places() const { return this->m_places; }

    private:
    struct Slot {
        Buffer bones;
        /// The bones there is room for; a few more follow, for a vertex that names a bone its model does not have.
        uint32_t boneCapacity = 0;
        Buffer instances;
        uint32_t instanceCapacity = 0;
    };

    void Write(GxBonePlace& place, uint32_t first, const C44Matrix* bones, uint32_t count);
    Buffer CreateBuffer(uint32_t& capacity, uint32_t least, uint32_t extra, uint32_t elementBytes, const char* name);
    bool ReserveBones(uint32_t capacity, uint32_t least);
    bool ReserveInstances(uint32_t capacity, uint32_t least);

    /// The number of the content of the bones' buffer, in all the devices of the process: a place of another number is no
    /// longer good. 0 is no place.
    static uint64_t s_generation;

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Slot m_slots[FRAMES_IN_FLIGHT];
    uint32_t m_slot = 0;
    /// The bones asked for so far: more than there is room for when PlaceEarly found none. Several jobs add to it at once.
    uint32_t m_boneCount = 0;
    uint32_t m_instanceCount = 0;
    /// No buffer could be made, however small: the models left without a place are not drawn in this submission.
    bool m_outOfMemory = false;
    BonePlaces m_places = {};
};

} // namespace GxVk

#endif
