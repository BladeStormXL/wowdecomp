#pragma once

#include <cstdint>
#include <span>
#include "engine/graphics/device/vulkan/Context.h"

namespace GxVk {

/**
 * Whether the device was made with all that a SPIR-V module asks for, read from the capabilities it declares. For modules that were
 * not written for this client: a pipeline of one that needs more must not be made, a driver may do anything with it.
 *
 * @return false also for a capability this function does not know, and for words that are no module
 */
bool HasNeeds(const Features& features, std::span<const uint32_t> spirv);

} // namespace GxVk
