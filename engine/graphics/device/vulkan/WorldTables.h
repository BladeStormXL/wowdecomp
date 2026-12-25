#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <span>
#include <thread>
#include <vector>
#include "engine/graphics/device/Types.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/graphics/device/vulkan/ParticleStyles.h"
#include "engine/graphics/device/vulkan/Table.h"
#include "engine/graphics/device/world-programs/Records.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/c4vector.h"

namespace GxVk {

/**
 * The rows a program reads of the matrix of one bone.
 */
struct BoneGpu {
    float4 rows[GXVK_BONE_ROWS];
};

/**
 * Numbers given out and taken back. One comes back once the GPU has run the last submission of the frame it was let go in: the
 * records of that frame may still name it.
 */
class Numbers {
    public:
    /// 0 when all are taken.
    uint32_t Take(uint32_t limit);
    void Free(uint32_t number);
    /// @param submission  the last one that read the tables of the frame
    void EndFrame(uint64_t submission);
    void Collect(Frames& frames);
    /// All the numbers ever given are below this one.
    uint32_t End() const { return this->m_end; }
    /// Those that did not come back yet.
    uint32_t Taken() const { return this->m_end - 1 - static_cast<uint32_t>(this->m_free.size()); }

    private:
    struct Leaving {
        uint64_t submission = 0;
        std::vector<uint32_t> numbers;
    };

    uint32_t m_end = 1;
    std::vector<uint32_t> m_free;
    /// Let go in the frame being made.
    std::vector<uint32_t> m_left;
    std::deque<Leaving> m_leaving;
};

/**
 * The tables our world programs read (Records.h), and the root that says where they are.
 *
 * What a frame adds has a set of tables of its own, used from one present to the next. A set is used again once the GPU has run
 * the last submission that read it, and another one is made when none is free. Materials, styles and the numbers of the textures
 * live longer: the CPU keeps a copy, so that they come back after a lost device.
 *
 * The bones are there for the vertex programs of the client too (CGxDevice::DrawBones), with a table of instances of their own.
 */
class WorldTables {
    public:
    bool Create(Context& context, Frames& frames);
    /**
     * Destroys what is on the GPU, which no longer reads it. Materials and numbers stay, for the next Create.
     */
    void Destroy();

    // From any thread.
    uint32_t AddView(const ViewGpu& view);
    uint32_t AddShadow(const ShadowGpu& shadow);
    uint32_t AddLight(LightGpu light, std::span<const LocalLightGpu> locals);
    /// WorldRenderer::AddLights.
    uint32_t AddLights(std::span<LightGpu> lights, std::span<const LocalLightGpu> locals);
    uint32_t AddObjects(std::span<const ObjectGpu> objects);
    uint32_t AddParameters(std::span<const C4Vector> rows);
    uint32_t AddInstances(std::span<const InstanceGpu> instances);
    /// CGxDevice::PlaceBonesEarly: from the threads of a loop, during which nothing else uses the bones.
    void PlaceBonesEarly(GxBonePlace& place, const C44Matrix* bones, uint32_t count);
    uint32_t CreateMaterial(const MaterialGpu& material);
    void DestroyMaterial(uint32_t number);
    /// WorldRenderer::CreateParticleStyle.
    uint32_t CreateParticleStyle(std::span<const ParticleRowGpu> rows);
    void DestroyParticleStyle(uint32_t number);
    /// A texture's number. Its slot is that of the white texture until SetTexture gives it another.
    uint32_t CreateTexture();
    void DestroyTexture(uint32_t number);

    // On the main thread.
    /// CGxDevice::PlaceBones.
    bool PlaceBones(GxBonePlace& place, const C44Matrix* bones, uint32_t count);
    /**
     * The instances of a draw of CGxDevice::DrawBones.
     *
     * @param firstBones  for each one, the number of its model's first bone
     */
    uint32_t AddBoneInstances(std::span<const uint32_t> firstBones);
    /// WorldRenderer::AddParticles.
    bool AddParticles(ParticleRoom& room, uint32_t particles, uint32_t emitters);
    /// WorldRenderer::IsCurrent.
    bool IsCurrent(const ParticleRoom& room) const;
    /// Where the commands of the particles are for a draw recorded now, by their numbers.
    VkBuffer ParticleCommands() const { return this->m_frame ? this->m_frame->particleCommands.Memory().handle : VK_NULL_HANDLE; }
    void SetTexture(uint32_t number, uint32_t slot);
    /// Its image as SetTexture gave it: 0 while it has none.
    uint32_t TextureSlot(uint32_t number);
    /**
     * Has the textures of the materials drawn in the next frame known as used at this time. One frame in many is enough, and the others
     * cost nothing.
     */
    void MarkTextures(uint32_t time);
    /// The time of the last frame of MarkTextures in which a material used a texture; 0 when none did, as for the number 0 of the
    /// textures no record names.
    uint32_t LastUse(uint32_t texture);
    /// @param kind  GXVK_SAMPLER_*, or'ed
    void SetSampler(uint32_t kind, uint32_t slot);
    /**
     * The address of the root for a draw recorded now, with everything that was added so far in its place.
     *
     * @return 0 when there is no memory for it: there is nothing to draw with
     */
    VkDeviceAddress Root();
    /**
     * Where the bones are for a draw recorded now by a vertex program of the client.
     */
    BonePlaces BonesForDraw();
    /**
     * Ends a frame: what it added is forgotten once the GPU has read it.
     */
    void EndFrame();

    /**
     * The number of a record as the programs know it. In builds with assertions the number that was given says its frame too, and
     * one of another frame stops the client.
     */
    uint32_t Resolve(uint32_t number) const;

    /** For the tools: what has a number, and the room for the light settings of all the frames under way. */
    struct Counts {
        uint32_t materials = 0;
        uint32_t textures = 0;
        uint32_t lightRoom = 0;
    };

    Counts Count();

    private:
    struct Frame {
        Table<ViewGpu> views { 64, GXVK_TABLE_RECORDS };
        Table<ShadowGpu> shadows { 64, GXVK_TABLE_RECORDS };
        Table<LightGpu> lights { 1024, GXVK_TABLE_RECORDS };
        Table<LocalLightGpu> locals { 1024, GXVK_TABLE_RECORDS };
        Table<ObjectGpu> objects { 8192, GXVK_TABLE_RECORDS };
        Table<InstanceGpu> instances { 16384, GXVK_TABLE_RECORDS };
        Table<C4Vector> parameters { 16384, GXVK_TABLE_ROWS };
        /// A vertex can name a bone its model does not have: the last model of the table needs some after its own.
        Table<BoneGpu> bones { 16384, GXVK_TABLE_ROWS / GXVK_BONE_ROWS - GXVK_BONES, GXVK_BONES };
        Table<uint32_t> boneInstances { 8192, GXVK_TABLE_ROWS };
        Table<ParticleGpu> particles { 16384, GXVK_TABLE_RECORDS };
        Table<ParticleEmitterGpu> emitters { 1024, GXVK_TABLE_RECORDS };
        Table<ParticleCommand> particleCommands { 1024, GXVK_TABLE_RECORDS, 0, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT };
        /// The slots by number, and the numbers whose slot is not yet written there.
        Buffer textures;
        std::vector<uint32_t> changedTextures;
        /// A root has named the tables in this frame.
        bool named = false;
        /// A texture that draws of this frame may have read has another image now.
        bool textureReplaced = false;
        /// The last submission that reads the set.
        uint64_t lastUse = 0;
    };

    /// Adds a number to a list of those that changed, which stays short when nothing is drawn for long.
    /// @param numbers  how many there are in all
    static void AddChanged(std::vector<uint32_t>& list, uint32_t number, size_t numbers);
    template<typename Record>
    uint32_t Add(Table<Record> Frame::*table, std::span<const Record> records);
    /// On the main thread, to a table that only a loop of ours or this adds to.
    template<typename Record, typename Write>
    uint32_t AddAlone(Table<Record> Frame::*table, size_t count, Write&& write);
    /// Makes room for more records in a table of the frame, if this is the main thread.
    template<typename Record>
    bool Grow(Table<Record>& table, size_t count);
    uint32_t Tagged(uint32_t number) const;
    void Begin(Frame& frame, const Frame* before);
    void DestroyFrame(Frame& frame);
    void MarkMaterials(std::span<const InstanceGpu> instances);
    void EndMarks();
    bool SyncMaterials();
    bool SyncTextures(Frame& frame);
    bool WriteRoot(Frame& frame);

    /// The frame the places of the bones are good for, in all the devices of the process. 0 is no place.
    static uint64_t s_boneGeneration;

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    /// Where tables may grow.
    std::thread::id m_mainThread;
    std::vector<std::unique_ptr<Frame>> m_sets;
    Frame* m_frame = nullptr;
    uint32_t m_frameNumber = 0;

    /// Over what follows, up to the root.
    std::mutex m_mutex;
    std::vector<MaterialGpu> m_materials { MaterialGpu() };
    Numbers m_materialNumbers;
    /// Those that are not yet on the GPU.
    std::vector<uint32_t> m_newMaterials;
    std::vector<uint32_t> m_textures { 0 };
    Numbers m_textureNumbers;
    ParticleStyles m_styles;
    /// The materials drawn in the frame of MarkTextures, and the last use of each texture they told.
    std::vector<bool> m_drawnMaterials;
    std::vector<uint32_t> m_textureUses;
    uint32_t m_markTime = 0;
    bool m_markNext = false;
    std::atomic<bool> m_marking = false;

    Buffer m_materialBuffer;
    uint32_t m_materialCapacity = 0;
    /// A material, a style or a texture changed since the last root: without it a draw takes no lock.
    std::atomic<bool> m_changed = true;
    /// There is no memory for what changed: nothing is drawn, and no draw of this frame asks again.
    bool m_syncRefused = false;
    Retry m_syncRetry;

    TablesGpu m_tables = {};
    VkDeviceAddress m_root = 0;
    /// The submission whose memory holds the root; 0 when a new one is needed.
    uint64_t m_rootSubmission = 0;
};

} // namespace GxVk
