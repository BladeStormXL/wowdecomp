#include "engine/graphics/device/vulkan/ProgramNeeds.h"
#include <spirv/unified1/spirv.hpp11>

namespace GxVk {

static bool HasCapability(const Features& features, spv::Capability capability) {
    switch (capability) {
        // Every device has these.
        case spv::Capability::Matrix:
        case spv::Capability::Shader:
        case spv::Capability::Sampled1D:
        case spv::Capability::Image1D:
        case spv::Capability::SampledBuffer:
        case spv::Capability::ImageBuffer:
        case spv::Capability::ImageQuery:
        case spv::Capability::DerivativeControl:
        // The client does not start without these (Features).
        case spv::Capability::ClipDistance:
        case spv::Capability::DrawParameters:
        case spv::Capability::PhysicalStorageBufferAddresses:
        case spv::Capability::RuntimeDescriptorArray:
        case spv::Capability::ShaderNonUniform:
        case spv::Capability::SampledImageArrayNonUniformIndexing:
        case spv::Capability::VulkanMemoryModel:
        case spv::Capability::DemoteToHelperInvocation:
        // Both come with sampleRateShading.
        case spv::Capability::SampleRateShading:
        case spv::Capability::InterpolationFunction:
            return true;
        case spv::Capability::SampledImageArrayDynamicIndexing:
            return features.dynamicImageIndexing;
        case spv::Capability::StorageImageReadWithoutFormat:
        case spv::Capability::StorageImageWriteWithoutFormat:
            return features.storageWithoutFormat;
        default:
            return false;
    }
}

bool HasNeeds(const Features& features, std::span<const uint32_t> spirv) {
    constexpr size_t HEADER_WORDS = 5;

    if (spirv.size() <= HEADER_WORDS || spirv[0] != spv::MagicNumber) {
        return false;
    }

    // The capabilities come before everything else.
    for (size_t at = HEADER_WORDS; at + 1 < spirv.size() && spirv[at] == (2u << 16 | static_cast<uint32_t>(spv::Op::OpCapability)); at += 2) {
        if (!HasCapability(features, static_cast<spv::Capability>(spirv[at + 1]))) {
            return false;
        }
    }

    return true;
}

} // namespace GxVk
