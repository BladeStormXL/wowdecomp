#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>
#include "engine/graphics/device/vulkan/WorldTables.h"
#include "tools/gx-vulkan-test/Test.h"
#include "Shaders/ReadTables.h"

// What a program reads in the tables (ReadTables.hlsl), and records to look for there.

using namespace GxVk;

/// ReadPush of ReadTables.hlsl.
struct ReadPush {
    GpuPointer<TablesGpu> tables;
    uint32_t view = 0;
    uint32_t pass = 0;
    GpuPointer<uint32_t> results;
    uint32_t shadow = 0;
    uint32_t light = 0;
    uint32_t local = 0;
    uint32_t instance = 0;
    uint32_t textureWord = 0;
    uint32_t boneRow = 0;
    uint32_t particle = 0;
    uint32_t emitter = 0;
};

static_assert(sizeof(ReadPush) == 56);

/// What the program writes, in its order.
struct ReadResults {
    ViewGpu view;
    ShadowGpu shadow;
    LightGpu light;
    LocalLightGpu local;
    ObjectGpu object;
    InstanceGpu instance;
    MaterialGpu material;
    C4Vector parameter;
    C4Vector boneRow;
    ParticleGpu particle;
    ParticleEmitterGpu emitter;
    ParticleStyleGpu style;
    uint32_t image = 0;
    uint32_t sampler = 0;
    uint32_t slots = 0;
};

/**
 * A record whose every word is a number of its own, right as a float and as an integer. The bones of an object are a number the
 * tables give: there are none.
 */
template<typename Record>
Record Filled(uint32_t seed) {
    std::array<uint32_t, sizeof(Record) / sizeof(uint32_t)> words;

    for (uint32_t i = 0; i < words.size(); i++) {
        words[i] = std::bit_cast<uint32_t>(static_cast<float>(seed * 1000 + i + 1));
    }

    Record record = std::bit_cast<Record>(words);

    if constexpr (std::is_same_v<Record, ObjectGpu>) {
        record.firstBone = 0;
    }

    return record;
}

/**
 * One reading of the tables, recorded now and looked at once the GPU has run it.
 */
class Reading {
    public:
    Reading(Test& test, WorldTables& tables, ReadPush push) : m_test(test) {
        this->m_results = test.context.CreateBuffer(sizeof(ReadResults), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, BufferMemory::Readback, "Read tables");
        const Program* program = test.pipelines.GetProgram(Shaders::ReadTables, sizeof(Shaders::ReadTables), "ReadTables", nullptr, 0);

        push.tables.address = tables.Root();
        push.results.address = this->m_results.address;
        push.view = tables.Resolve(push.view);
        push.shadow = tables.Resolve(push.shadow);
        push.light = tables.Resolve(push.light);
        push.instance = tables.Resolve(push.instance);

        if (push.tables.address) {
            const VkCommandBuffer commands = test.frames.Commands();
            vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, test.pipelines.GetCompute(program));
            vkCmdPushConstants(commands, test.bindless.Layout(), Bindless::PUSH_STAGES, 0, sizeof(push), &push);
            vkCmdDispatch(commands, 1, 1, 1);
        }
    }

    ~Reading() {
        this->m_test.context.DestroyBuffer(this->m_results);
    }

    Reading(const Reading&) = delete;

    /// The GPU has to be done.
    const ReadResults& Results() const { return MappedRecords<ReadResults>(this->m_results)[0]; }

    private:
    Test& m_test;
    Buffer m_results;
};

template<typename Record>
bool Same(const Record& a, const Record& b) {
    return memcmp(&a, &b, sizeof(Record)) == 0;
}

/// A style of Filled(seed), with a row of its own after it.
inline std::vector<ParticleRowGpu> FilledStyle(uint32_t seed) {
    const auto rows = std::bit_cast<std::array<ParticleRowGpu, GXVK_STYLE_ROWS>>(Filled<ParticleStyleGpu>(seed));
    std::vector<ParticleRowGpu> style(rows.begin(), rows.end());
    style.push_back(Filled<ParticleRowGpu>(seed));
    return style;
}

/// @return the number of an emitter that has nothing but a style
inline uint32_t AddEmitter(WorldTables& tables, uint32_t style) {
    ParticleRoom room;

    if (!tables.AddParticles(room, 1, 1)) {
        return 0;
    }

    ParticleEmitterGpu emitter = {};
    emitter.style = style;
    room.emitters[0] = emitter;
    return room.firstEmitter;
}
