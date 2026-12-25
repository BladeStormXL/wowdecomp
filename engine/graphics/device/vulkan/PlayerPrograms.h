#pragma once

#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/vulkan/Pipelines.h"

namespace GxVk {

class GroundPipelines;
class TranslatedPrograms;

/** The two programs of a draw, once somebody has them. */
struct FoundPrograms {
    enum class State {
        Ready,
        /// Ask again: they are on their way.
        Later,
        /// There are none for this kind, and there will be none for this device.
        Never,
    };

    State state = State::Never;
    /// Both, when they are ready.
    const Program* vertex = nullptr;
    const Program* pixel = nullptr;
};

/**
 * Two programs of the player's files, for a device. It never waits: both are asked for before one of them is looked at.
 */
FoundPrograms FindPlayerPrograms(TranslatedPrograms& programs, Pipelines& pipelines, const ModernPrograms::ProgramPair& chosen);
/// The same, with the programs made by the thread of `maker`: for who has many of them.
FoundPrograms FindPlayerPrograms(TranslatedPrograms& programs, GroundPipelines& maker, const ModernPrograms::ProgramPair& chosen);

/// From the view to the clip space of this device, where up is the other way than in the one the caller has.
ModernPrograms::Matrix TurnOver(ModernPrograms::Matrix viewToClip);

} // namespace GxVk
