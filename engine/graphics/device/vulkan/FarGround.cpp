#include "engine/graphics/device/vulkan/FarGround.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include "engine/graphics/device/modern-programs/Ground.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"

namespace GxVk {

namespace {

namespace Modern = ModernPrograms;

static_assert(sizeof(C3Vector) == FarGround::VERTEX_BYTES);

constexpr uint32_t PART_ALIGNMENT = 64;

constexpr uint32_t After(uint32_t offset, size_t bytes) {
    return (offset + static_cast<uint32_t>(bytes) + PART_ALIGNMENT - 1) & ~(PART_ALIGNMENT - 1);
}

// The blocks of a view, one after the other. Zeros come first, for the registers nothing is read from.
constexpr uint32_t UNREAD = 0;
constexpr uint32_t UNREAD_BYTES = 256;
constexpr uint32_t FOG_CHOICE = After(UNREAD, UNREAD_BYTES);
constexpr uint32_t SCENE = After(FOG_CHOICE, Modern::GROUND_FOG_CHOICE_BYTES);
constexpr uint32_t EXTRA_LIGHT = After(SCENE, Modern::GROUND_SCENE_BYTES);
constexpr uint32_t LIGHT = After(EXTRA_LIGHT, Modern::GROUND_EXTRA_LIGHT_BYTES);
constexpr uint32_t SCREEN = After(LIGHT, Modern::FAR_GROUND_LIGHT_BYTES);
constexpr uint32_t TURN = After(SCREEN, Modern::FAR_GROUND_SCREEN_BYTES);
constexpr uint32_t PROJECTION = After(TURN, Modern::FAR_GROUND_TURN_BYTES);
/// One a tile.
constexpr uint32_t TILE_PLACES = After(PROJECTION, Modern::GROUND_PROJECTION_BYTES);
constexpr uint32_t TILE_PLACE_BYTES = After(0, Modern::FAR_GROUND_PLACE_BYTES);
constexpr uint32_t VIEW_BYTES = TILE_PLACES + FAR_GROUND_MOST_TILES * TILE_PLACE_BYTES;

/// The passes a tile has records for.
constexpr uint32_t COLOURS = 0;
constexpr uint32_t PREPASS = 1;
constexpr uint32_t PASSES = 2;
constexpr uint32_t VIEW_RECORDS = FAR_GROUND_MOST_TILES * PASSES;

static_assert(Modern::RECORD_NUMBER_PUSH_OFFSET == 0);

/// The turn of a camera, seen from a place of its own.
Modern::Matrix LookFrom(Modern::Matrix turn, const C3Vector& place) {
    std::array<float, 16>& m = turn.m;

    for (uint32_t i = 0; i < 3; i++) {
        m[12 + i] = -(place.x * m[i] + place.y * m[4 + i] + place.z * m[8 + i]);
        m[i * 4 + 3] = 0.0f;
    }

    m[15] = 1.0f;
    return turn;
}

/// The space of the view starts at its camera, so the way to the view is a turn alone and no tile moves by the rounding of a place.
Modern::Frame FrameOf(const GroundView& view, const FarGroundTables& tables) {
    const auto screen = [&tables](GroundScreenPicture picture) { return tables.screenPictures[static_cast<uint32_t>(picture)]; };
    Modern::Frame frame;
    frame.groundToView = LookFrom(view.camera.turn, C3Vector(0.0f, 0.0f, 0.0f));
    frame.viewToClip = TurnOver(view.camera.viewToClip);
    frame.previousGroundToView = LookFrom(view.lastCamera.turn, view.lastCamera.place - view.camera.place);
    frame.previousViewToClip = TurnOver(view.lastCamera.viewToClip);
    frame.width = view.width;
    frame.height = view.height;
    frame.origin = { view.camera.place.x, view.camera.place.y, view.camera.place.z };
    frame.light = view.placeLight;
    frame.fogs = view.fogs;
    frame.shadowMask = screen(GroundScreenPicture::ShadowMask);
    frame.light0 = screen(GroundScreenPicture::Light0);
    frame.light1 = screen(GroundScreenPicture::Light1);
    frame.reflection = screen(GroundScreenPicture::Reflection);
    frame.fogGrid = screen(GroundScreenPicture::FogGrid);
    frame.layerSampler = frame.clampSampler = tables.clampSampler;
    return frame;
}

} // namespace

void FarGround::Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs, Ground::FindPicture find, void* param) {
    this->m_context = &context;
    this->m_frames = &frames;
    this->m_bindless = &bindless;
    this->m_translated = std::move(programs);
    this->m_find = find;
    this->m_findParam = param;
    this->m_pipelines.Create(pipelines);
    this->m_programs = FarGroundRenderer::Programs::Later;
    this->m_colours = this->m_prepass = {};
    this->m_lacks = 0;
    this->m_generation++;
}

void FarGround::Destroy() {
    if (!this->m_context) {
        return;
    }

    vkDeviceWaitIdle(this->m_context->m_device);
    this->m_pipelines.Destroy();

    this->Clear();
    this->m_views.clear();
    this->m_calls.clear();
    this->m_context->DestroyBuffer(this->m_blocks);
    this->m_context->DestroyBuffer(this->m_pixelRecords);
    this->m_context->DestroyBuffer(this->m_vertexRecords);
    vkDestroyDescriptorPool(this->m_context->m_device, this->m_pool, nullptr);
    this->m_pool = VK_NULL_HANDLE;
    this->m_set = VK_NULL_HANDLE;
    this->m_places = {};
    this->m_prepassTargets.reset();
    this->m_context = nullptr;
}

void FarGround::Update() {
    for (const View& view : this->m_views) {
        this->m_places.Free(view.place, 1, *this->m_frames);
    }

    this->m_views.clear();
    this->m_calls.clear();
    this->m_lacks -= this->m_lacks > 0;
}

FarGroundRenderer::Programs FarGround::FindPrograms() {
    using Programs = FarGroundRenderer::Programs;
    using State = FoundPrograms::State;

    if (!this->m_context) {
        return Programs::Later;
    }

    if (this->m_programs == Programs::Later) {
        this->m_colours = FindPlayerPrograms(*this->m_translated, this->m_pipelines, Modern::ChooseFarGroundPrograms({ .shadowMask = true, .prepass = false }));
        this->m_prepass = FindPlayerPrograms(*this->m_translated, this->m_pipelines, Modern::ChooseFarGroundPrograms({ .shadowMask = true, .prepass = true }));

        if (this->m_colours.state == State::Never || this->m_prepass.state == State::Never) {
            this->m_programs = Programs::Never;
        } else if (this->m_colours.state == State::Ready && this->m_prepass.state == State::Ready) {
            this->m_programs = Programs::Ready;
        }
    }

    return this->m_programs;
}

bool FarGround::MakeMemory() {
    if (this->m_set || this->m_lacks) {
        return this->m_set != VK_NULL_HANDLE;
    }

    // Until all of it is there.
    this->m_lacks = LACK_FRAMES;
    constexpr VkBufferUsageFlags USAGE = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    constexpr VkDeviceSize RECORDS = static_cast<VkDeviceSize>(PLACES) * VIEW_RECORDS * Modern::RECORD_BYTES;

    if (!this->m_blocks.handle) {
        this->m_blocks = this->m_context->CreateBuffer(static_cast<VkDeviceSize>(PLACES) * VIEW_BYTES, USAGE, BufferMemory::Device, "Far ground blocks");
    }

    if (!this->m_pixelRecords.handle) {
        this->m_pixelRecords = this->m_context->CreateBuffer(RECORDS, USAGE, BufferMemory::Device, "Far ground pixel records");
    }

    if (!this->m_vertexRecords.handle) {
        this->m_vertexRecords = this->m_context->CreateBuffer(RECORDS, USAGE, BufferMemory::Device, "Far ground vertex records");
    }

    if (!this->m_blocks.handle || !this->m_pixelRecords.handle || !this->m_vertexRecords.handle) {
        return false;
    }

    if (!this->m_pool) {
        constexpr std::array<VkDescriptorPoolSize, 2> SIZES = Bindless::RecordsPoolSizes(1);
        VkDescriptorPoolCreateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
        info.maxSets = 1;
        info.poolSizeCount = static_cast<uint32_t>(SIZES.size());
        info.pPoolSizes = SIZES.data();

        if (!Check(vkCreateDescriptorPool(this->m_context->m_device, &info, nullptr, &this->m_pool), "vkCreateDescriptorPool")) {
            this->m_pool = VK_NULL_HANDLE;
            return false;
        }

        // 0 is no place.
        this->m_places.Create(1, PLACES);
    }

    const VkDescriptorSetLayout layout = this->m_bindless->RecordsSetLayout();
    VkDescriptorSetAllocateInfo info = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    info.descriptorPool = this->m_pool;
    info.descriptorSetCount = 1;
    info.pSetLayouts = &layout;
    VkDescriptorSet set = VK_NULL_HANDLE;

    if (!Check(vkAllocateDescriptorSets(this->m_context->m_device, &info, &set), "vkAllocateDescriptorSets")) {
        return false;
    }

    const VkDescriptorBufferInfo buffers[] = { { this->m_pixelRecords.handle, 0, VK_WHOLE_SIZE }, { this->m_vertexRecords.handle, 0, VK_WHOLE_SIZE } };
    constexpr uint32_t BINDINGS[] = { GXVK_PIXEL_RECORDS_BINDING, GXVK_VERTEX_RECORDS_BINDING };
    VkWriteDescriptorSet writes[2] = {};

    for (uint32_t i = 0; i < 2; i++) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = BINDINGS[i];
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[i].pBufferInfo = &buffers[i];
    }

    vkUpdateDescriptorSets(this->m_context->m_device, 2, writes, 0, nullptr);
    this->m_set = set;
    this->m_lacks = 0;
    return true;
}

bool FarGround::TileMade(uint32_t number, const C3Vector& corner, HTEXTURE colours, HTEXTURE normals, std::span<const C3Vector> places, std::span<const uint16_t> indices) {
    this->TileGone(number);

    if (!this->m_context || places.empty() || indices.empty()) {
        return false;
    }

    Tile tile;
    tile.corner = corner;
    tile.colours.texture = colours;
    tile.normals.texture = normals;
    tile.indexOffset = places.size_bytes();
    tile.indexCount = static_cast<uint32_t>(indices.size());
    // A copy has a multiple of four bytes.
    const uint32_t bytes = static_cast<uint32_t>((places.size_bytes() + indices.size_bytes() + 3) & ~size_t(3));
    tile.buffer = this->m_context->CreateBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, BufferMemory::Device, "Far ground tile");

    if (!tile.buffer.handle) {
        return false;
    }

    const std::span<uint8_t> to = CopyTo(*this->m_frames, this->m_frames->Uploads(), tile.buffer, 0, bytes);

    if (to.empty()) {
        this->m_frames->Retire(tile.buffer);
        return false;
    }

    memcpy(to.data(), places.data(), places.size_bytes());
    memcpy(to.data() + tile.indexOffset, indices.data(), indices.size_bytes());
    this->m_tiles.emplace(number, tile);
    return true;
}

void FarGround::Leave(Tile& tile) {
    for (Picture* const picture : { &tile.colours, &tile.normals }) {
        if (picture->slot) {
            this->m_bindless->RemoveImage(picture->slot);
            picture->slot = 0;
        }
    }

    this->m_frames->Retire(tile.buffer);
}

void FarGround::TileGone(uint32_t number) {
    const auto found = this->m_tiles.find(number);

    if (found == this->m_tiles.end()) {
        return;
    }

    for (View& view : this->m_views) {
        bool isShown = false;

        for (Call& call : this->CallsOf(view)) {
            if (call.tile == number && call.indexCount) {
                call.indexCount = 0;
                isShown = true;
            }
        }

        view.tiles -= isShown;
    }

    this->Leave(found->second);
    this->m_tiles.erase(found);
}

void FarGround::Clear() {
    for (View& view : this->m_views) {
        view.callCount = 0;
        view.tiles = 0;
    }

    for (auto& [number, tile] : this->m_tiles) {
        this->Leave(tile);
    }

    this->m_tiles.clear();
}

bool FarGround::LookAt(Picture& picture, bool shown) {
    const GroundPicture image = this->m_find(this->m_findParam, picture.texture, shown);

    if (image.view == picture.image.view && image.number == picture.image.number) {
        return picture.slot != 0;
    }

    // What is recorded reads the former image by the former slot.
    if (picture.slot) {
        this->m_bindless->RemoveImage(picture.slot);
    }

    picture.image = image;
    picture.slot = image.view ? this->m_bindless->AddImage(image.view) : 0;

    // Without a free slot it is asked for again.
    if (!picture.slot) {
        picture.image = {};
    }

    return picture.slot != 0;
}

bool FarGround::IsReady(uint32_t number) {
    const auto found = this->m_tiles.find(number);

    if (found == this->m_tiles.end()) {
        return false;
    }

    // Both, whatever the first says: each look has its picture loaded.
    const bool hasColours = this->LookAt(found->second.colours, false);
    return this->LookAt(found->second.normals, false) && hasColours;
}

VkPipeline FarGround::FindPipeline(const FoundPrograms& programs, const TargetFormats& targets) {
    PipelineDesc desc;
    desc.vertex = programs.vertex;
    desc.pixel = programs.pixel;
    desc.records = true;
    desc.attributeCount = 1;
    desc.attributes[0] = { 0, 0, 0, VK_FORMAT_R32G32B32_SFLOAT };
    desc.SetTargets(targets);
    bool isRefused = false;
    const VkPipeline pipeline = this->m_pipelines.Get(desc, &isRefused);

    if (isRefused) {
        this->m_programs = FarGroundRenderer::Programs::Never;
    }

    return pipeline;
}

bool FarGround::Write(const Modern::Frame& frame, uint32_t place, std::span<const Tile* const> tiles) {
    const VkCommandBuffer uploads = this->m_frames->Uploads();
    const uint32_t count = static_cast<uint32_t>(tiles.size());
    const VkDeviceSize blocksAt = static_cast<VkDeviceSize>(place - 1) * VIEW_BYTES;
    const VkDeviceSize recordsAt = static_cast<VkDeviceSize>(place - 1) * VIEW_RECORDS * Modern::RECORD_BYTES;
    const uint32_t recordBytes = count * PASSES * Modern::RECORD_BYTES;
    const std::span<uint8_t> blockBytes = CopyTo(*this->m_frames, uploads, this->m_blocks, blocksAt, TILE_PLACES + count * TILE_PLACE_BYTES);
    const std::span<uint8_t> pixelBytes = CopyTo(*this->m_frames, uploads, this->m_pixelRecords, recordsAt, recordBytes);
    const std::span<uint8_t> vertexBytes = CopyTo(*this->m_frames, uploads, this->m_vertexRecords, recordsAt, recordBytes);

    if (blockBytes.empty() || pixelBytes.empty() || vertexBytes.empty()) {
        return false;
    }

    const std::span<std::byte> blocks = std::as_writable_bytes(blockBytes);
    std::ranges::fill(blocks.subspan(UNREAD, UNREAD_BYTES), std::byte(0));
    std::ranges::fill(blocks.subspan(EXTRA_LIGHT, Modern::GROUND_EXTRA_LIGHT_BYTES), std::byte(0));
    bool isWritten = Modern::FillGroundFogChoice(frame, blocks.subspan(FOG_CHOICE, Modern::GROUND_FOG_CHOICE_BYTES));
    isWritten &= Modern::FillGroundScene(frame, blocks.subspan(SCENE, Modern::GROUND_SCENE_BYTES));
    isWritten &= Modern::FillFarGroundLight(frame, blocks.subspan(LIGHT, Modern::FAR_GROUND_LIGHT_BYTES));
    isWritten &= Modern::FillFarGroundScreen(frame, blocks.subspan(SCREEN, Modern::FAR_GROUND_SCREEN_BYTES));
    isWritten &= Modern::FillFarGroundTurn(frame, blocks.subspan(TURN, Modern::FAR_GROUND_TURN_BYTES));
    isWritten &= Modern::FillGroundProjection(frame, blocks.subspan(PROJECTION, Modern::GROUND_PROJECTION_BYTES));

    const VkDeviceAddress address = this->m_blocks.address + blocksAt;
    Modern::FarGroundPixelBlocks pixel;
    pixel.screen = address + SCREEN;
    pixel.turn = address + TURN;
    pixel.fogChoice = address + FOG_CHOICE;
    pixel.scene = address + SCENE;
    pixel.extraLight = address + EXTRA_LIGHT;
    pixel.light = address + LIGHT;
    pixel.unread = address + UNREAD;
    Modern::FarGroundVertexBlocks vertex;
    vertex.projection = address + PROJECTION;
    vertex.unread = address + UNREAD;

    for (uint32_t i = 0; i < count; i++) {
        const Tile& from = *tiles[i];
        Modern::FarGroundTile tile;
        tile.corner = { from.corner.x, from.corner.y, from.corner.z };
        tile.colours = from.colours.slot;
        tile.normals = from.normals.slot;
        const uint32_t tilePlace = TILE_PLACES + i * TILE_PLACE_BYTES;
        isWritten &= Modern::FillFarGroundPlace(frame, tile, blocks.subspan(tilePlace, Modern::FAR_GROUND_PLACE_BYTES));
        vertex.place = address + tilePlace;

        for (uint32_t pass = 0; pass < PASSES; pass++) {
            const size_t record = static_cast<size_t>(i * PASSES + pass) * Modern::RECORD_BYTES;
            const Modern::FarGroundKind kind = { .shadowMask = true, .prepass = pass == PREPASS };
            isWritten &= Modern::FillFarGroundPixelRecord(frame, tile, kind, pixel, std::as_writable_bytes(pixelBytes.subspan(record, Modern::RECORD_BYTES)));
            isWritten &= Modern::FillFarGroundVertexRecord(frame, vertex, std::as_writable_bytes(vertexBytes.subspan(record, Modern::RECORD_BYTES)));
        }
    }

    return isWritten;
}

uint32_t FarGround::Prepare(const GroundView& view, const FarGroundTables& tables, const TargetFormats& targets, std::span<const FarGroundPiece> pieces) {
    if (!this->m_context || pieces.empty() || this->FindPrograms() != FarGroundRenderer::Programs::Ready) {
        return 0;
    }

    // A slot of 0 is a picture nobody has given yet: white, where most of them have to be black.
    if (std::ranges::find(tables.screenPictures, 0u) != tables.screenPictures.end()) {
        return 0;
    }

    View made;
    made.targets = targets;
    made.colours = this->FindPipeline(this->m_colours, targets);

    if (view.screenPasses) {
        made.prepass = this->m_prepassTargets ? this->FindPipeline(this->m_prepass, *this->m_prepassTargets) : VK_NULL_HANDLE;
    }

    if (!made.colours || (view.screenPasses && !made.prepass) || !this->MakeMemory()) {
        return 0;
    }

    std::vector<const Tile*>& tiles = this->m_shown;
    tiles.clear();
    // What a view that was not made ready left behind goes.
    made.firstCall = this->m_views.empty() ? 0 : this->m_views.back().firstCall + this->m_views.back().callCount;
    this->m_calls.resize(made.firstCall);

    for (const FarGroundPiece& piece : pieces) {
        const auto found = this->m_tiles.find(piece.tile);

        if (found == this->m_tiles.end()) {
            return 0;
        }

        Tile& tile = found->second;

        if (tiles.empty() || tiles.back() != &tile) {
            const bool hasColours = this->LookAt(tile.colours, true);

            if (!this->LookAt(tile.normals, true) || !hasColours || tiles.size() == FAR_GROUND_MOST_TILES) {
                return 0;
            }

            tiles.push_back(&tile);
        }

        if (!piece.indexCount || piece.firstIndex > tile.indexCount || piece.indexCount > tile.indexCount - piece.firstIndex) {
            return 0;
        }

        Call* const last = this->m_calls.size() == made.firstCall ? nullptr : &this->m_calls.back();

        if (last && last->tile == piece.tile && last->firstIndex + last->indexCount == piece.firstIndex) {
            last->indexCount += piece.indexCount;
            continue;
        }

        this->m_calls.push_back({ piece.tile, static_cast<uint32_t>(tiles.size() - 1) * PASSES, tile.buffer.handle, tile.indexOffset, piece.firstIndex, piece.indexCount });
    }

    made.place = this->m_places.Take(1, *this->m_frames);

    if (!made.place) {
        return 0;
    }

    made.callCount = static_cast<uint32_t>(this->m_calls.size()) - made.firstCall;

    for (Call& call : this->CallsOf(made)) {
        call.record += (made.place - 1) * VIEW_RECORDS;
    }

    made.tiles = static_cast<uint32_t>(tiles.size());

    if (!this->Write(FrameOf(view, tables), made.place, tiles)) {
        this->m_places.Free(made.place, 1, *this->m_frames);
        return 0;
    }

    this->m_views.push_back(made);
    return static_cast<uint32_t>(this->m_views.size());
}

FarGround::View* FarGround::Find(uint32_t view) {
    return view && view <= this->m_views.size() ? &this->m_views[view - 1] : nullptr;
}

uint32_t FarGround::Record(VkCommandBuffer commands, const View& view, VkPipeline pipeline, uint32_t pass) {
    if (!view.tiles) {
        return 0;
    }

    const VkPipelineLayout layout = this->m_bindless->RecordsLayout();
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, GXVK_RECORDS_SET, 1, &this->m_set, 0, nullptr);
    uint32_t bound = UINT32_MAX;

    for (const Call& call : this->CallsOf(view)) {
        if (!call.indexCount) {
            continue;
        }

        if (call.record != bound) {
            bound = call.record;
            const VkDeviceSize offset = 0;
            const VkDeviceSize stride = VERTEX_BYTES;
            const uint32_t record = call.record + pass;
            vkCmdBindVertexBuffers2(commands, 0, 1, &call.buffer, &offset, nullptr, &stride);
            vkCmdBindIndexBuffer(commands, call.buffer, call.indexOffset, VK_INDEX_TYPE_UINT16);
            vkCmdPushConstants(commands, layout, Bindless::PUSH_STAGES, Modern::RECORD_NUMBER_PUSH_OFFSET, sizeof(record), &record);
        }

        vkCmdDrawIndexed(commands, call.indexCount, 1, call.firstIndex, 0, 0);
    }

    return view.tiles;
}

uint32_t FarGround::Draw(VkCommandBuffer commands, uint32_t view) {
    const View* const found = this->Find(view);
    return found ? this->Record(commands, *found, found->colours, COLOURS) : 0;
}

uint32_t FarGround::DrawPrepass(VkCommandBuffer commands, uint32_t view) {
    View* const found = this->Find(view);

    if (!found || !found->prepass) {
        return 0;
    }

    found->isInPrepass = true;
    return this->Record(commands, *found, found->prepass, PREPASS);
}

bool FarGround::IsInPrepass(uint32_t view) const {
    return view && view <= this->m_views.size() && this->m_views[view - 1].isInPrepass;
}

const TargetFormats* FarGround::TargetsOf(uint32_t view) const {
    return view && view <= this->m_views.size() ? &this->m_views[view - 1].targets : nullptr;
}

uint64_t FarGround::Bytes() const {
    uint64_t bytes = this->m_blocks.size + this->m_pixelRecords.size + this->m_vertexRecords.size;

    for (const auto& [number, tile] : this->m_tiles) {
        bytes += tile.buffer.size;
    }

    return bytes;
}

} // namespace GxVk
