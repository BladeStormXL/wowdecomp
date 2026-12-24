#pragma once

#include <memory>
#include "engine/graphics/device/vulkan/GroundPrograms.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"

namespace GxVk {

/**
 * The programs of the newer client that draw the ground, from the player's files: they have none for a kind whose files are not
 * there, or that asks for more than the card has. The blocks and the records are filled by modern-programs/Ground.h.
 *
 * It lives through lost devices, as the programs it was given do.
 */
std::shared_ptr<GroundPrograms> MakePlayerGroundPrograms(std::shared_ptr<TranslatedPrograms> programs);

} // namespace GxVk
