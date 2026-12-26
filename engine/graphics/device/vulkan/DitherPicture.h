#pragma once

#include "engine/graphics/device/vulkan/Bindless.h"

namespace GxVk {

/**
 * A square picture of values spread evenly between 0 and 1, which repeats: what hides the steps between two shades, or between two slices
 * of depth. All stages read it.
 */
class DitherPicture {
    public:
    /// How wide and how high it is.
    static constexpr uint32_t SIZE = 128;

    /**
     * Makes it, the first time.
     *
     * @return false without memory for it
     */
    bool Make(Context& context, Frames& frames, Bindless& bindless);
    /// The card is done with it. The slot goes with the device.
    void Destroy(Context& context);
    /// 0 before Make.
    uint32_t Slot() const { return this->m_slot; }

    private:
    Image m_image;
    uint32_t m_slot = 0;
};

} // namespace GxVk
