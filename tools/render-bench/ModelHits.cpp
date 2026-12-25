#include "tools/render-bench/ModelHits.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "engine/graphics/device/Gx.h"
#include "engine/math/C44Matrix.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelDraws.h"
#include "engine/models/ModelFilePrograms.h"
#include "engine/models/data/ModelData.h"
#include "game/world/World.h"

// See ModelHits.h.

namespace {

class Random {
    public:
    /// From -1 to 1.
    float Next() {
        return static_cast<float>(static_cast<int32_t>(this->Bits() >> 8) - 0x800000) * (1.0f / 0x800000);
    }

    uint32_t Bits() {
        m_state = m_state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<uint32_t>(m_state >> 32);
    }

    private:
    uint64_t m_state = 0x9E3779B97F4A7C15ull;
};

struct Way {
    uint32_t mode;
    int32_t twoPass;
};

constexpr Way WAYS[] = {
    { CM2Model::HIT_TEST_RENDER, 0 },
    { CM2Model::HIT_TEST_OPAQUE, 0 },
    { CM2Model::HIT_TEST_NON_OPAQUE, 0 },
    { CM2Model::HIT_TEST_RENDER, 1 },
};

C3Vector PlaceOf(const CM2Model& model) {
    return C3Vector(model.m_matrixF4.d0, model.m_matrixF4.d1, model.m_matrixF4.d2);
}

/// The models of the frame, in an order that does not depend on when their files came.
std::vector<CM2Model*> FindModels(const CM2Scene& scene) {
    std::vector<CM2Model*> models;

    for (CM2Model* model = scene.m_modelList; model; model = model->m_sceneNext) {
        if (model->m_runtimeFlags & M2_FLAGS::M2_INITIALIZED && model->m_frameStamp == scene.m_frameStamp) {
            models.push_back(model);
        }
    }

    std::ranges::sort(models, [](const CM2Model* a, const CM2Model* b) {
        if (const int names = strcmp(a->m_shared->m_fileName, b->m_shared->m_fileName)) {
            return names < 0;
        }

        const C3Vector placeA = PlaceOf(*a);
        const C3Vector placeB = PlaceOf(*b);
        return placeA.x != placeB.x ? placeA.x < placeB.x : placeA.y != placeB.y ? placeA.y < placeB.y : placeA.z < placeB.z;
    });

    return models;
}

} // namespace

bool ModelHitsWrite(const char* path, const char* scene, uint32_t count) {
    CM2Scene& models = *World::s_m2Scene;
    const std::vector<CM2Model*> drawn = FindModels(models);
    FILE* const file = drawn.empty() ? nullptr : fopen(path, "wb");

    if (!file) {
        return false;
    }

    Random random;
    uint32_t hits[std::size(WAYS)] = {};

    for (uint32_t i = 0; i < count; i++) {
        const CM2Model& aimed = *drawn[random.Bits() % drawn.size()];
        const float spread = std::max(aimed.m_shared->Model().radius, 0.5f);
        const C3Vector place = PlaceOf(aimed);
        const C3Vector start(0.0f, 0.0f, 0.0f);
        // Past it, for those behind to count too.
        const C3Vector end((place.x + random.Next() * spread) * 2.0f, (place.y + random.Next() * spread) * 2.0f, (place.z + random.Next() * spread) * 2.0f);
        fprintf(file, "%u", i);

        for (uint32_t way = 0; way < std::size(WAYS); way++) {
            models.BeginHitTest();

            for (uint32_t number = 0; number < drawn.size(); number++) {
                // Some before others, as the game puts a creature before a tree.
                drawn[number]->AddToHitList(WAYS[way].mode, number % 3, drawn[number]);
            }

            float at = 1.0f;
            const void* const hit = models.EndHitTest(start, end, at, WAYS[way].twoPass);
            const auto found = std::ranges::find(drawn, hit);

            if (found == drawn.end()) {
                fputs(" -", file);
                continue;
            }

            hits[way]++;
            fprintf(file, " %u:%s:%08x", static_cast<uint32_t>(found - drawn.begin()), (*found)->m_shared->m_fileNameWithoutPath, std::bit_cast<uint32_t>(at));
        }

        fputc('\n', file);
    }

    printf("%s: %u lines on %zu models: %u hit one, %u an opaque part, %u another part, %u with the second try\n", scene, count, drawn.size(), hits[0], hits[1], hits[2], hits[3]);
    return fclose(file) == 0 && hits[0];
}

bool ModelSeenWrite(const char* path) {
    const std::vector<CM2Model*> drawn = FindModels(*World::s_m2Scene);
    FILE* const file = fopen(path, "wb");

    if (!file) {
        return false;
    }

    C44Matrix projection;
    GxXformProjNative(projection);
    fputs("file\tworld x\ty\tz\tacross\tdown\tyards\tradius\topacity\tbatches\tnot drawn\tby the newer client's programs\n", file);

    for (const CM2Model* const model : drawn) {
        const C3Vector place = PlaceOf(*model);
        const C44Matrix& world = model->m_worldTransform;
        const float w = place.x * projection.a3 + place.y * projection.b3 + place.z * projection.c3 + projection.d3;
        const float across = (place.x * projection.a0 + place.y * projection.b0 + place.z * projection.c0 + projection.d0) / w;
        const float down = (place.x * projection.a1 + place.y * projection.b1 + place.z * projection.c1 + projection.d1) / w;
        const float size = sqrtf(world.a0 * world.a0 + world.a1 * world.a1 + world.a2 * world.a2);
        const std::vector<bool>& leftOut = model->m_shared->GetDraws().leftOut;
        fprintf(file, "%s\t%.2f\t%.2f\t%.2f\t%.3f\t%.3f\t%.1f\t%.2f\t%.2f\t%zu\t%u\t%u\n", model->m_shared->m_fileName, world.d0, world.d1, world.d2, w > 0.0f ? across : 9.0f, w > 0.0f ? down : 9.0f,
            sqrtf(place.x * place.x + place.y * place.y + place.z * place.z), model->m_shared->Model().radius * size, model->m_alpha, leftOut.size(), static_cast<uint32_t>(std::ranges::count(leftOut, true)),
            static_cast<uint32_t>(ModelFilePrograms::WasTaken(*model)));
    }

    fclose(file);
    return true;
}
