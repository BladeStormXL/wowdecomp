// Compares the structures C++ and HLSL share, member by member: where the compiled programs read them, and where C++ writes them.
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <map>
#include <set>
#include <span>
#include <string>
#include <vector>
#include <spirv/unified1/spirv.hpp11>
#include "engine/graphics/device/shader-translator/Fixed.h"
#include "engine/graphics/device/world-programs/Records.h"
#include "tools/gx-vulkan-test/Test.h"
#include "Shaders/FixedPs.h"
#include "Shaders/FixedVs.h"
#include "Shaders/ParticleVs.h"
#include "Shaders/ReadTables.h"
#include "Shaders/WorldPs.h"
#include "Shaders/WorldTwoStreamsPs.h"
#include "Shaders/WorldTwoStreamsVs.h"
#include "Shaders/WorldVs.h"

using namespace GxVk;

/// The place of each member of a structure, by its name, and the size of the structure.
struct Layout {
    std::map<std::string, uint32_t> members;
    /// 0 when the program has no array of it.
    uint32_t size = 0;
};

/// The structures of a program, by their names.
using Layouts = std::map<std::string, Layout>;

/**
 * The text of an instruction: four characters a word, the first in the low bits, up to a zero.
 */
static std::string Text(std::span<const uint32_t> words) {
    std::string text;

    for (const uint32_t word : words) {
        for (uint32_t shift = 0; shift < 32; shift += 8) {
            const char character = static_cast<char>(word >> shift & 0xFF);

            if (!character) {
                return text;
            }

            text += character;
        }
    }

    return text;
}

static Layouts ReadLayouts(std::span<const uint32_t> spirv) {
    std::map<uint32_t, std::string> names;
    std::map<uint32_t, std::map<uint32_t, std::string>> memberNames;
    std::map<uint32_t, std::map<uint32_t, uint32_t>> offsets;
    std::map<uint32_t, uint32_t> strides;
    std::map<uint32_t, uint32_t> elements;

    for (size_t at = 5; at < spirv.size(); at += spirv[at] >> spv::WordCountShift) {
        const std::span<const uint32_t> words = spirv.subspan(at, spirv[at] >> spv::WordCountShift);

        switch (static_cast<spv::Op>(words[0] & spv::OpCodeMask)) {
            case spv::Op::OpName: names[words[1]] = Text(words.subspan(2)); break;
            case spv::Op::OpMemberName: memberNames[words[1]][words[2]] = Text(words.subspan(3)); break;
            case spv::Op::OpTypeArray: elements[words[1]] = words[2]; break;

            case spv::Op::OpMemberDecorate:
                if (static_cast<spv::Decoration>(words[3]) == spv::Decoration::Offset) {
                    offsets[words[1]][words[2]] = words[4];
                }

                break;

            case spv::Op::OpDecorate:
                if (static_cast<spv::Decoration>(words[2]) == spv::Decoration::ArrayStride) {
                    strides[words[1]] = words[3];
                }

                break;

            default: break;
        }
    }

    Layouts layouts;

    for (const auto& [id, places] : offsets) {
        std::string name = names[id];

        // The push constants are "type.PushConstant.<name>".
        name.erase(0, name.rfind('.') + 1);

        for (const auto& [member, offset] : places) {
            layouts[name].members[memberNames[id][member]] = offset;
        }
    }

    for (const auto& [array, element] : elements) {
        if (offsets.contains(element) && strides.contains(array)) {
            layouts[names[element]].size = strides[array];
        }
    }

    return layouts;
}

#define PLACE(type, member) { #member, static_cast<uint32_t>(offsetof(type, member)) }

static const Layouts s_layouts = {
    { "ViewGpu", { { PLACE(ViewGpu, viewProjection), PLACE(ViewGpu, toView), PLACE(ViewGpu, eye), PLACE(ViewGpu, time), PLACE(ViewGpu, fogGrid), PLACE(ViewGpu, fogSampler), PLACE(ViewGpu, fogFarEnd), PLACE(ViewGpu, spare) }, sizeof(ViewGpu) } },
    { "ShadowGpu", { { PLACE(ShadowGpu, toMap), PLACE(ShadowGpu, maps), PLACE(ShadowGpu, cutoff), PLACE(ShadowGpu, mapDirection), PLACE(ShadowGpu, texelSize), PLACE(ShadowGpu, rule),
        PLACE(ShadowGpu, fitted), PLACE(ShadowGpu, softRadius), PLACE(ShadowGpu, spare) }, sizeof(ShadowGpu) } },
    { "LightGpu", { { PLACE(LightGpu, sunDirection), PLACE(LightGpu, rule), PLACE(LightGpu, sunColor), PLACE(LightGpu, shadow), PLACE(LightGpu, ambient), PLACE(LightGpu, inside), PLACE(LightGpu, ambientBelow), PLACE(LightGpu, specular),
        PLACE(LightGpu, fogColor), PLACE(LightGpu, fogDensity), PLACE(LightGpu, fogScale), PLACE(LightGpu, fogOffset), PLACE(LightGpu, firstLocal), PLACE(LightGpu, localCount) },
        sizeof(LightGpu) } },
    { "LocalLightGpu", { { PLACE(LocalLightGpu, position), PLACE(LocalLightGpu, range), PLACE(LocalLightGpu, color), PLACE(LocalLightGpu, kind), PLACE(LocalLightGpu, direction),
        PLACE(LocalLightGpu, cone), PLACE(LocalLightGpu, attenuation), PLACE(LocalLightGpu, texture) }, sizeof(LocalLightGpu) } },
    { "ObjectGpu", { { PLACE(ObjectGpu, toWorld), PLACE(ObjectGpu, scale), PLACE(ObjectGpu, color), PLACE(ObjectGpu, firstBone), PLACE(ObjectGpu, flags) }, sizeof(ObjectGpu) } },
    { "InstanceGpu", { { PLACE(InstanceGpu, object), PLACE(InstanceGpu, light), PLACE(InstanceGpu, material), PLACE(InstanceGpu, parameters) }, sizeof(InstanceGpu) } },
    { "MaterialGpu", { { PLACE(MaterialGpu, flags), PLACE(MaterialGpu, alphaTest), PLACE(MaterialGpu, spare), PLACE(MaterialGpu, textures), PLACE(MaterialGpu, colors) }, sizeof(MaterialGpu) } },
    { "ParticleGpu", { { PLACE(ParticleGpu, age), PLACE(ParticleGpu, position), PLACE(ParticleGpu, velocity), PLACE(ParticleGpu, seeds) }, sizeof(ParticleGpu) } },
    { "ParticleEmitterGpu", { { PLACE(ParticleEmitterGpu, toView), PLACE(ParticleEmitterGpu, firstParticle), PLACE(ParticleEmitterGpu, style), PLACE(ParticleEmitterGpu, light),
        PLACE(ParticleEmitterGpu, flags), PLACE(ParticleEmitterGpu, texture), PLACE(ParticleEmitterGpu, planeScale), PLACE(ParticleEmitterGpu, life), PLACE(ParticleEmitterGpu, alphaScale),
        PLACE(ParticleEmitterGpu, sizeScale), PLACE(ParticleEmitterGpu, alphaTest), PLACE(ParticleEmitterGpu, spare) }, sizeof(ParticleEmitterGpu) } },
    { "ParticleRowGpu", { { PLACE(ParticleRowGpu, words) }, sizeof(ParticleRowGpu) } },
    { "TablesGpu", { { PLACE(TablesGpu, views), PLACE(TablesGpu, shadows), PLACE(TablesGpu, lights), PLACE(TablesGpu, locals), PLACE(TablesGpu, objects), PLACE(TablesGpu, instances),
        PLACE(TablesGpu, materials), PLACE(TablesGpu, parameters), PLACE(TablesGpu, textures), PLACE(TablesGpu, boneRows),
        PLACE(TablesGpu, particles), PLACE(TablesGpu, emitters), PLACE(TablesGpu, styles), PLACE(TablesGpu, spare), PLACE(TablesGpu, samplers) } } },
    { "WorldPush", { { PLACE(WorldPush, tables), PLACE(WorldPush, view), PLACE(WorldPush, pass), PLACE(WorldPush, spare) } } },
    { "FixedVertex", { { PLACE(FixedVertex, world), PLACE(FixedVertex, view), PLACE(FixedVertex, projection), PLACE(FixedVertex, texture), PLACE(FixedVertex, diffuse),
        PLACE(FixedVertex, ambient), PLACE(FixedVertex, specular), PLACE(FixedVertex, emissive), PLACE(FixedVertex, power), PLACE(FixedVertex, globalAmbient), PLACE(FixedVertex, fog),
        PLACE(FixedVertex, pointSize), PLACE(FixedVertex, pointScale), PLACE(FixedVertex, clipPlanes), PLACE(FixedVertex, lights) } } },
    { "FixedLight", { { PLACE(FixedLight, diffuse), PLACE(FixedLight, specular), PLACE(FixedLight, ambient), PLACE(FixedLight, position), PLACE(FixedLight, direction),
        PLACE(FixedLight, attenuation), PLACE(FixedLight, spot) }, sizeof(FixedLight) } },
    { "FixedPixel", { { PLACE(FixedPixel, textureFactor), PLACE(FixedPixel, fogColor), PLACE(FixedPixel, constants) } } },
    { "PushConstants", { { PLACE(Push, vertexRegisters), PLACE(Push, pixelRegisters), PLACE(Push, stages), PLACE(Push, fixedState) } } },
};

/**
 * Compares the structures of a program with those of C++. One that C++ does not list is the program's own.
 */
static bool SameLayouts(const char* program, std::span<const uint32_t> spirv, size_t& compared) {
    bool same = true;

    for (const auto& [name, layout] : ReadLayouts(spirv)) {
        const auto expected = s_layouts.find(name);

        if (expected == s_layouts.end()) {
            continue;
        }

        compared++;

        if (layout.members != expected->second.members || (layout.size && layout.size != expected->second.size)) {
            printf("  %s: %s is not laid out as in C++\n", program, name.c_str());
            same = false;
        }
    }

    return same;
}

/**
 * Whether a program says of every image and sampler it takes from the tables that its slot may differ within a draw. A GPU may
 * give the right picture without it, so no picture shows that it was forgotten.
 */
static bool SlotsMayDiffer(std::span<const uint32_t> spirv) {
    std::set<uint32_t> tables;
    std::set<uint32_t> marked;
    std::vector<uint32_t> taken;

    for (size_t at = 5; at < spirv.size(); at += spirv[at] >> spv::WordCountShift) {
        const std::span words = spirv.subspan(at);

        switch (static_cast<spv::Op>(words[0] & spv::OpCodeMask)) {
            case spv::Op::OpDecorate:
                if (static_cast<spv::Decoration>(words[2]) == spv::Decoration::NonUniform) {
                    marked.insert(words[1]);
                }

                break;

            case spv::Op::OpVariable:
                if (static_cast<spv::StorageClass>(words[3]) == spv::StorageClass::UniformConstant) {
                    tables.insert(words[2]);
                }

                break;

            case spv::Op::OpAccessChain:
                if (tables.contains(words[3])) {
                    taken.push_back(words[2]);
                }

                break;

            default: break;
        }
    }

    return !taken.empty() && std::all_of(taken.begin(), taken.end(), [&](uint32_t id) { return marked.contains(id); });
}

void CheckLayouts() {
    size_t tables = 0;
    size_t fixed = 0;
    size_t world = 0;
    size_t particles = 0;
    size_t twoStreams = 0;
    Expect(SameLayouts("ReadTables", Shaders::ReadTables, tables) && tables == 11, "the records are laid out alike in C++ and in a program");
    Expect(SameLayouts("WorldVs", Shaders::WorldVs, world) && world == 12, "so are they in a program of the world, and its push constants");
    Expect(SameLayouts("ParticleVs", Shaders::ParticleVs, particles) && particles == 12, "and in that of the particles");
    Expect(SameLayouts("FixedVs", Shaders::FixedVs, fixed) && SameLayouts("FixedPs", Shaders::FixedPs, fixed) && fixed == 8, "so are the blocks of the fixed function programs");
    Expect(SameLayouts("WorldTwoStreamsVs", Shaders::WorldTwoStreamsVs, twoStreams) && twoStreams == 12, "and in the one of two streams");
    twoStreams = 0;
    Expect(SameLayouts("WorldTwoStreamsPs", Shaders::WorldTwoStreamsPs, twoStreams) && twoStreams, "whose pixels read records too");
    Expect(SlotsMayDiffer(Shaders::WorldPs), "the instances of a draw may have different textures and maps, for the program too");
    Expect(SlotsMayDiffer(Shaders::WorldTwoStreamsPs), "and for the one of two streams");
}
