#include "engine/graphics/device/vulkan/PlayerPrograms.h"
#include "engine/graphics/device/vulkan/ProgramNeeds.h"
#include "engine/graphics/device/vulkan/TranslatedPrograms.h"

namespace GxVk {

FoundPrograms FindPlayerPrograms(TranslatedPrograms& programs, Pipelines& pipelines, const ModernPrograms::ProgramPair& chosen) {
    const auto vertex = programs.Find(chosen.vertex);
    const auto pixel = programs.Find(chosen.pixel);

    if ((vertex && !HasNeeds(pipelines.GetFeatures(), *vertex)) || (pixel && !HasNeeds(pipelines.GetFeatures(), *pixel))) {
        return {};
    }

    if (!vertex || !pixel) {
        return { FoundPrograms::State::Later };
    }

    const Program* const vertexProgram = pipelines.GetProgram(vertex->data(), vertex->size_bytes(), "main", nullptr, 0);
    const Program* const pixelProgram = pipelines.GetProgram(pixel->data(), pixel->size_bytes(), "main", nullptr, 0);
    return { vertexProgram && pixelProgram ? FoundPrograms::State::Ready : FoundPrograms::State::Never, vertexProgram, pixelProgram };
}

ModernPrograms::Matrix TurnOver(ModernPrograms::Matrix viewToClip) {
    for (uint32_t row = 0; row < 4; row++) {
        viewToClip.m[row * 4 + 1] = -viewToClip.m[row * 4 + 1];
    }

    return viewToClip;
}

} // namespace GxVk
