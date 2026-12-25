#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include "engine/graphics/device/gpu-resources/CGxShader.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/particles/ParticleSystem2.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/models/M2ElementSort.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelDraws.h"

namespace {
    // Under it, a sort by comparison costs less than the counts of a sort by digits.
    constexpr uint32_t DIGITS_FROM = 64;
    constexpr uint32_t DIGIT_BITS = 8;
    constexpr uint32_t DIGIT_VALUES = 1 << DIGIT_BITS;

    constexpr uint32_t KEY_WORDS = 3;

    /** Makes room without the elements of before, which nobody reads any more. */
    void MakeRoom(TSGrowableArray<M2SortItem>& array, uint32_t count) {
        if (array.m_count < count) {
            array.m_count = 0;
            array.SetCount(count);
        }
    }

    uint64_t PackWords(uint32_t high, uint32_t low) {
        return static_cast<uint64_t>(high) << 32 | low;
    }

    /**
     * @return a number in the order of the floats; the two zeros give the same
     */
    uint32_t FloatSortBits(float value) {
        const uint32_t bits = std::bit_cast<uint32_t>(value + 0.0f);
        return (bits & 0x80000000) ? ~bits : bits | 0x80000000;
    }

    /**
     * @return a number for the file of a texture, for the elements that show it to follow each other
     */
    uint64_t TextureSortNumber(HTEXTURE texture) {
        if (!texture) {
            return 0;
        }

        const char* name = TextureGetFilename(texture);
        size_t left = strlen(name);
        uint64_t hash = left;

        while (left) {
            const size_t size = std::min(left, sizeof(uint64_t));
            uint64_t part = 0;
            memcpy(&part, name, size);
            hash = M2MixHash(hash, part);
            name += size;
            left -= size;
        }

        return hash;
    }

    /**
     * @return the hash of the name of a program; 0 without programs
     */
    uint32_t ProgramSortNumber(const CGxShader* program) {
        return program ? program->m_hashval : 0;
    }

    uint32_t ParticleMaterialNumber(const CParticleMat& material) {
        return static_cast<uint32_t>(material.blendMode) << 8 | ParticleFlagsToM2Flags(material.flags);
    }

    /**
     * Sorts by the first word, digit after digit from the last, which takes no comparison: their result is hard to foresee,
     * and a wrong guess costs the processor more than a move. Bits that are the same in all are left out. Those that tie
     * keep their order.
     */
    void SortByDigits(M2SortItem* items, uint32_t count, M2SortRoom& room) {
        uint64_t varying = 0;

        for (uint32_t i = 1; i < count; i++) {
            varying |= items[i].m_word ^ items[0].m_word;
        }

        uint32_t shifts[64 / DIGIT_BITS];
        uint32_t digits = 0;

        while (varying) {
            const uint32_t shift = std::countr_zero(varying);
            shifts[digits++] = shift;
            varying &= ~(static_cast<uint64_t>(DIGIT_VALUES - 1) << shift);
        }

        uint32_t places[64 / DIGIT_BITS][DIGIT_VALUES];
        memset(places, 0, digits * sizeof(places[0]));

        for (uint32_t i = 0; i < count; i++) {
            for (uint32_t digit = 0; digit < digits; digit++) {
                places[digit][(items[i].m_word >> shifts[digit]) & (DIGIT_VALUES - 1)]++;
            }
        }

        M2SortItem* from = items;
        M2SortItem* to = room.m_moved.m_data;
        STORM_ASSERT(room.m_moved.m_count >= count);

        for (uint32_t digit = 0; digit < digits; digit++) {
            uint32_t* place = places[digit];
            uint32_t next = 0;

            for (uint32_t value = 0; value < DIGIT_VALUES; value++) {
                const uint32_t first = next;
                next += place[value];
                place[value] = first;
            }

            for (uint32_t i = 0; i < count; i++) {
                to[place[(from[i].m_word >> shifts[digit]) & (DIGIT_VALUES - 1)]++] = from[i];
            }

            std::swap(from, to);
        }

        if (from != items) {
            memcpy(items, from, count * sizeof(M2SortItem));
        }
    }

    /** @param word  the word of the key that follows the one in the items */
    void SortFrom(M2SortItem* items, const M2SortKey* keys, uint32_t count, uint32_t word, M2SortRoom& room) {
        if (count < DIGITS_FROM) {
            std::sort(items, items + count, [keys, word](const M2SortItem& a, const M2SortItem& b) {
                if (a.m_word != b.m_word) {
                    return a.m_word < b.m_word;
                }

                const M2SortKey& keyA = keys[a.m_element];
                const M2SortKey& keyB = keys[b.m_element];

                for (uint32_t i = word; i < KEY_WORDS; i++) {
                    if (keyA.m_words[i] != keyB.m_words[i]) {
                        return keyA.m_words[i] < keyB.m_words[i];
                    }
                }

                return a.m_element < b.m_element;
            });

            return;
        }

        SortByDigits(items, count, room);

        for (uint32_t begin = 0, end; begin < count; begin = end) {
            end = begin + 1;

            while (end < count && items[end].m_word == items[begin].m_word) {
                end++;
            }

            if (end - begin == 1) {
                continue;
            }

            if (word == KEY_WORDS) {
                std::sort(items + begin, items + end, [](const M2SortItem& a, const M2SortItem& b) { return a.m_element < b.m_element; });
                continue;
            }

            if (end - begin >= DIGITS_FROM) {
                for (uint32_t i = begin; i < end; i++) {
                    items[i].m_word = keys[items[i].m_element].m_words[word];
                }

                SortFrom(items + begin, keys, end - begin, word + 1, room);
            } else {
                SortFrom(items + begin, keys, end - begin, word, room);
            }
        }
    }
}

void MakeOpaqueKey(const M2Element& element, M2SortItem& item, M2SortKey& key) {
    const CM2Model* model = element.m_model;
    uint32_t layer = 0;
    uint32_t state = 0;
    uint32_t pixels = 0;
    uint32_t batchState = 0;

    if (element.m_type <= M2_ELEMENT_DOODAD_BATCH) {
        const ModelFileMaterial& material = model->m_shared->Model().materials[element.m_batch->material];
        const uint32_t drawState = static_cast<uint32_t>(material.blend) << 8 | (material.flags & M2Material::FLAGS::RENDER_STATE_MASK);
        layer = element.m_batch->layer;

        if (element.m_type == M2_ELEMENT_BATCH) {
            state = ProgramSortNumber(element.m_effect->GetVertexShader(element.m_vertexPermute));
            pixels = ProgramSortNumber(element.m_effect->GetPixelShader(element.m_pixelPermute));
            batchState = static_cast<uint32_t>(element.m_skinSection->boneListPlace) << 16 | drawState;
        } else {
            state = drawState;
        }
    } else if (element.m_type == M2_ELEMENT_PARTICLE) {
        state = ParticleMaterialNumber(element.emitter->m_particle.material);
        pixels = static_cast<uint32_t>(TextureSortNumber(element.emitter->m_texture));
    }

    const uint64_t shared = model->m_shared->GetSortKey();
    item.m_word = PackWords(static_cast<uint32_t>(element.m_type) << 16 | layer, state);
    item.m_additive = 0;
    key.m_words[0] = PackWords(pixels, static_cast<uint32_t>(shared >> 32));
    key.m_words[1] = PackWords(static_cast<uint32_t>(shared), (element.m_flags & M2Element::FLAGS::OPTIMIZED) != 0);
    key.m_words[2] = PackWords(model->m_number, batchState);
}

void MakeGroupedKey(const M2Element& element, uint32_t formula, M2SortItem& item, M2SortKey& key) {
    // All in the first word but the last bits of the hash: the neighbours that tie are then nearly always one group.
    constexpr uint32_t FORMULA_SHIFT = 26;
    constexpr uint32_t BLEND_SHIFT = 23;
    constexpr uint32_t FLAGS_SHIFT = 18;
    static_assert(GXVK_FORMULAS <= 1 << (32 - FORMULA_SHIFT) && M2Material::FLAGS::RENDER_STATE_MASK < 1 << (BLEND_SHIFT - FLAGS_SHIFT));

    const CM2Model* model = element.m_model;
    const ModelFileMaterial& material = model->m_shared->Model().materials[element.m_batch->material];
    const uint32_t blend = material.blend & ((1 << (FORMULA_SHIFT - BLEND_SHIFT)) - 1);
    const uint32_t state = formula << FORMULA_SHIFT | blend << BLEND_SHIFT | (material.flags & M2Material::FLAGS::RENDER_STATE_MASK) << FLAGS_SHIFT;
    const bool joined = element.m_flags & M2Element::FLAGS::OPTIMIZED;
    const uint64_t owner = joined ? static_cast<uint64_t>(model->m_number) + 1 : 0;
    const uint32_t part = joined ? static_cast<uint32_t>(element.index) : model->GetDrawnBatches()[element.index].place;
    const uint64_t triangles = M2MixHash(M2MixHash(model->m_shared->GetSortKey(), owner), part);
    item.m_word = PackWords(static_cast<uint32_t>(element.m_type) << 16 | element.m_batch->layer, state | static_cast<uint32_t>(triangles >> (64 - FLAGS_SHIFT)));
    item.m_additive = 0;
    key.m_words[0] = triangles;
    key.m_words[1] = model->m_number;
    key.m_words[2] = 0;
}

void MakeTransparentKey(const M2Element& element, bool addParticles, M2SortItem& item, M2SortKey& key) {
    const CM2Model* model = element.m_model;
    const ModelData& data = model->m_shared->Model();
    const uint32_t notDepthOnly = !(element.m_flags & M2Element::FLAGS::DEPTH_ONLY);
    uint32_t layer = 0;
    uint32_t blend = M2BLEND_OPAQUE;
    uint32_t particle = M2SortItem::NOT_PARTICLE;

    if (element.m_type <= M2_ELEMENT_DOODAD_BATCH) {
        layer = element.m_batch->layer;
        blend = data.materials[element.m_batch->material].blend;
    } else if (element.m_type == M2_ELEMENT_RIBBON) {
        blend = ModelDraws::RibbonMaterial(data, model->m_shared->GetDraws().ribbons[element.index]).blend;
    } else if (element.m_type == M2_ELEMENT_PARTICLE) {
        const CParticleEmitter2* emitter = element.emitter;
        blend = addParticles ? static_cast<uint32_t>(M2BLEND_ADD) : ParticleBlendToM2Blend(emitter->m_particle.material.blendMode);
        particle = ParticleMaterialNumber(emitter->m_particle.material);
        key.m_texture = TextureSortNumber(emitter->m_texture);
    }

    // The newer files have a blend more, which is not a sum.
    const uint32_t gxBlend = blend < M2BLEND_COUNT ? s_blendModes[1][blend] : static_cast<uint32_t>(GxBlend_Alpha);
    const bool additive = gxBlend == GxBlend_Add || gxBlend == GxBlend_NoAlphaAdd;
    item.m_word = PackWords(~FloatSortBits(element.m_sortDepth), notDepthOnly);
    item.m_additive = (additive ? M2SortItem::ADDITIVE : 0) | particle;
    key.m_words[0] = PackWords(static_cast<uint32_t>(element.m_priorityPlane) ^ 0x80000000, ~FloatSortBits(element.m_depth));
    key.m_words[1] = model->m_shared->GetSortKey();
    key.m_words[2] = PackWords(model->m_number, static_cast<uint32_t>(element.m_type) << 16 | layer);
}

void MakeDoodadKey(const M2Element& element, uint32_t group, M2SortItem& item, M2SortKey& key) {
    const uint64_t shared = element.m_model->m_shared->GetSortKey();
    item.m_word = PackWords(element.m_batch->layer, static_cast<uint32_t>(shared >> 32));
    item.m_additive = 0;
    key.m_words[0] = PackWords(static_cast<uint32_t>(shared), element.index);
    key.m_words[1] = PackWords(group, element.m_model->m_number);
    key.m_words[2] = 0;
}

void MakeSortRoom(M2SortRoom& room, uint32_t count, bool additiveRuns) {
    if (count >= DIGITS_FROM) {
        MakeRoom(room.m_moved, count);
    }

    if (additiveRuns) {
        MakeRoom(room.m_run, 2 * count);
    }
}

void SortElements(M2SortItem* items, const M2SortKey* keys, uint32_t count, M2SortRoom& room) {
    SortFrom(items, keys, count, 0, room);
}

void SortAdditiveRuns(M2SortItem* items, const M2SortKey* keys, uint32_t count, M2SortRoom& room) {
    for (uint32_t begin = 0, end; begin < count; begin = end) {
        end = begin + 1;

        if (!(items[begin].m_additive & M2SortItem::ADDITIVE)) {
            continue;
        }

        while (end < count && (items[end].m_additive & M2SortItem::ADDITIVE)) {
            end++;
        }

        const uint32_t size = end - begin;

        if (size == 1) {
            continue;
        }

        // By material, then by texture in two halves, then by place, which m_element is here.
        STORM_ASSERT(room.m_run.m_count >= 2 * size);
        M2SortItem* run = room.m_run.m_data;
        M2SortItem* before = run + size;

        for (uint32_t i = 0; i < size; i++) {
            const M2SortItem& item = items[begin + i];
            const uint32_t material = item.m_additive & ~M2SortItem::ADDITIVE;
            const uint64_t texture = (material & M2SortItem::NOT_PARTICLE) ? 0 : keys[item.m_element].m_texture;
            run[i] = { PackWords(material, static_cast<uint32_t>(texture >> 32)), i, static_cast<uint32_t>(texture) };
            before[i] = item;
        }

        const auto isLess = [](const M2SortItem& a, const M2SortItem& b) {
            if (a.m_word != b.m_word) {
                return a.m_word < b.m_word;
            }

            return a.m_additive != b.m_additive ? a.m_additive < b.m_additive : a.m_element < b.m_element;
        };

        if (size >= DIGITS_FROM) {
            SortByDigits(run, size, room);
        }

        // Sorted by digits, only two textures whose numbers start the same can be out of order.
        if (!std::is_sorted(run, run + size, isLess)) {
            std::sort(run, run + size, isLess);
        }

        for (uint32_t i = 0; i < size; i++) {
            items[begin + i] = before[run[i].m_element];
        }
    }
}
