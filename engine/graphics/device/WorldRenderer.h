#pragma once

#include <cstdint>
#include <span>
#include "engine/graphics/device/Types.h"
#include "engine/graphics/device/world-programs/Records.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/c4vector.h"

class CGxBuf;
class CGxTex;

/**
 * The number of a material: it lives until it is destroyed, and outlives a lost device. 0 is none.
 */
struct MaterialNumber {
    uint32_t value = 0;
};

/**
 * What chooses the pipeline of a draw. The instances of the draw all share it.
 */
struct WorldPipeline {
    /// GXVK_FORMULA_*: what the program computes.
    uint32_t formula = 0;
    EGxVertexBufferFormat vertices = GxVertexBufferFormats_Last;
    /// It says whether the alpha is tested too (MaterialGpu::alphaTest): not with GxBlend_Opaque, for the GPU to refuse early the
    /// pixels that are hidden.
    EGxBlend blend = GxBlend_Opaque;
    /// Whether the lights of the instances may have a shadow (LightGpu::shadow): without this none is received. A program that
    /// looks for one takes longer for a pixel, even where there is none.
    bool shadow = false;
    /// As GxRs_Culling: 0 for both sides, 1 and 2 for the side culled.
    uint32_t culling = 1;
    bool depthTest = true;
    bool depthWrite = true;
    EGxCmp depthFunc = GxCmp_LEqual;

    bool operator==(const WorldPipeline&) const = default;
};

/**
 * One draw: a range of the triangles of two buffers, seen from one view.
 */
struct WorldDraw {
    WorldPipeline pipeline;
    CGxBuf* vertices = nullptr;
    /// Indices of 16 bits.
    CGxBuf* indices = nullptr;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    /// Added to each index.
    int32_t firstVertex = 0;
    /// From AddView.
    uint32_t view = 0;
    /// WorldPush::pass.
    uint32_t pass = 0;
    /// The opacity of GxBlend_ConstantAlpha, not read by the other blends.
    float blendFactor = 1.0f;
};

/**
 * Draws the world with our own programs, from records (Records.h), between the draws of the rest of the client and in their
 * order.
 *
 * What is added is good until the end of the frame, from one present to the next, whatever is submitted in between: several
 * draws may name it.
 *
 * The bones are no exception: ObjectGpu::firstBone is what CGxDevice::PlaceBones gives (GxBonePlace::first). A model whose bones
 * change within the frame gets another place, and the objects that name the first keep the pose they were added with.
 *
 * 0 is no number: there was no room, or no memory. A draw with no view or no first instance is not drawn, but nothing looks at
 * the numbers inside a record, where 0 has a meaning: without a light a surface has the colours of its vertices and no fog,
 * without a material it is white and has no alpha test, without an object it is a point, and without parameters these are
 * zeros. And 0 + i is the number of a record that belongs to something else. Whoever gets 0 for something it needs leaves the
 * draw out.
 *
 * The functions to add are for any thread, several at once. On the main thread they make the room they need. On another they
 * give 0 when there is none, and the caller adds the records again on the main thread, once its loop is over.
 */
class WorldRenderer {
    public:
    virtual uint32_t AddView(const GxVk::ViewGpu& view) = 0;
    virtual uint32_t AddShadow(const GxVk::ShadowGpu& shadow) = 0;
    /// The renderer writes firstLocal and localCount.
    virtual uint32_t AddLight(const GxVk::LightGpu& light, std::span<const GxVk::LocalLightGpu> locals) = 0;
    /// The number of the first; the others follow.
    virtual uint32_t AddObjects(std::span<const GxVk::ObjectGpu> objects) = 0;
    virtual uint32_t AddParameters(std::span<const C4Vector> rows) = 0;
    virtual uint32_t AddInstances(std::span<const GxVk::InstanceGpu> instances) = 0;

    /**
     * From any thread. A material never changes in place, since draws under way read it: ReplaceMaterial gives another number,
     * and the old one comes back once the GPU is done with it.
     */
    virtual MaterialNumber CreateMaterial(const GxVk::MaterialGpu& material) = 0;
    virtual void ReplaceMaterial(MaterialNumber& number, const GxVk::MaterialGpu& material) = 0;
    virtual void DestroyMaterial(MaterialNumber number) = 0;

    /**
     * The word that names a texture in a record: its number, which it keeps as long as it lives, and how it is sampled. From any
     * thread. Null is white.
     *
     * A texture of a file is safe. One whose image is replaced while a frame is made (one the game writes again) is not: draws
     * already recorded would show what comes after them.
     *
     * No draw may name a texture that is a target of the pass it is in, such as a shadow map while it is drawn: Vulkan forbids to
     * read it, and nothing here looks for it. Another target has to be set first.
     */
    virtual uint32_t TextureWord(CGxTex* texture) = 0;

    /**
     * Has a pipeline made ahead of its first draw, when what needs it is loaded. From any thread.
     *
     * @return true once it is ready; a draw that comes before waits for it
     */
    virtual bool PreparePipeline(const WorldPipeline& pipeline) = 0;

    /**
     * On the main thread.
     *
     * @param firstInstance  from AddInstances
     */
    virtual void DrawWorld(const WorldDraw& draw, uint32_t firstInstance, uint32_t count) = 0;

    protected:
    ~WorldRenderer() = default;
};

/**
 * Has a texture word repeat the texture past its edges, or hold the color of the edge. TextureWord takes that from the texture,
 * but in the newer files it is a choice of the material, and two of them may share a texture: SetBuildingMaterial makes it.
 */
inline uint32_t WrapTextureWord(uint32_t word, bool wrapU, bool wrapV) {
    const uint32_t wrap = (wrapU ? GXVK_SAMPLER_WRAP_U : 0) | (wrapV ? GXVK_SAMPLER_WRAP_V : 0);
    return (word & ~((GXVK_SAMPLER_WRAP_U | GXVK_SAMPLER_WRAP_V) << GXVK_TEXTURE_SAMPLER_SHIFT)) | wrap << GXVK_TEXTURE_SAMPLER_SHIFT;
}

/**
 * Writes a matrix as the three rows a record holds. It has no projection: its last column is (0, 0, 0, 1).
 */
inline void SetRows(GxVk::float3x4& rows, const C44Matrix& matrix) {
    const float values[12] = { matrix.a0, matrix.b0, matrix.c0, matrix.d0, matrix.a1, matrix.b1, matrix.c1, matrix.d1, matrix.a2, matrix.b2, matrix.c2, matrix.d2 };

    for (uint32_t i = 0; i < 12; i++) {
        rows[i] = values[i];
    }
}
