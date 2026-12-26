#include "engine/graphics/device/vulkan/BuildingRendererVulkan.h"
#include <algorithm>
#include <cstddef>
#include <iterator>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/BuildingFormulas.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/device/vulkan/ScreenFogRendererVulkan.h"
#include "engine/graphics/device/vulkan/ScreenPassRendererVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/math/CImVector.h"
#include "engine/storm/storm.h"

using namespace GxVk;

void BuildingRendererVulkan::Create() {
    this->m_buildings.Create(this->m_device.m_vk, this->m_device.m_frames, this->m_device.m_bindless, this->m_device.m_pipelines, this->m_device.m_translated);
}

bool BuildingRendererVulkan::FindPictures(BuildingViewSurface& surface) {
    WorldTables& tables = this->m_device.m_world->Tables();
    bool isThere = true;

    for (uint32_t i = 0; i < surface.textures.size(); i++) {
        const uint32_t number = surface.textures[i] & GXVK_TEXTURE_NUMBER_MASK;
        const uint32_t slot = tables.TextureSlot(number);
        surface.material.pictures[i] = number ? slot : ModernPrograms::BUILDING_NO_PICTURE;
        isThere &= !number || slot;
    }

    return isThere;
}

BuildingStream BuildingRendererVulkan::FindStream(CGxBuf* buffer, uint32_t inVertex, uint32_t stride) {
    const CGxDeviceVulkan::BufferPlace place = buffer ? this->m_device.IBufPlace(buffer) : CGxDeviceVulkan::BufferPlace();
    return place.buffer ? BuildingStream{ place.buffer, place.offset + inVertex, stride } : BuildingStream();
}

bool BuildingRendererVulkan::HasPrograms() {
    return this->m_device.m_context && this->m_buildings.HasPrograms(this->m_device.m_frames.Current());
}

SunMapsView BuildingRendererVulkan::FindSunMaps(const BuildingSunMaps& sun) {
    SunMapsView view;

    for (uint32_t i = 0; i < sun.count; i++) {
        CGxDeviceVulkan::Texture* const texture = sun.textures[i] ? this->m_device.ITexture(sun.textures[i]) : nullptr;

        if (!texture) {
            return {};
        }

        view.images[i] = &texture->image;
        view.slots[i] = texture->slot;
        view.toMap[i] = sun.toMap[i];
    }

    view.count = sun.count;
    view.isFirstForMoving = sun.isFirstForMoving;
    view.isWhole = sun.isWhole;
    view.farthest = sun.farthest;
    return view;
}

uint32_t BuildingRendererVulkan::Prepare(const BuildingView& view) {
    JOBS_ASSERT_SERIAL();
    WorldRendererVulkan& world = *this->m_device.m_world;
    this->m_items.clear();
    this->m_states.clear();
    this->m_inPrepass.assign(view.parts.size(), 0);
    this->m_hasPictures.clear();
    this->m_counts = {};
    this->m_targets = {};
    this->m_begins = true;

    if (!world.CanRecord()) {
        this->m_counts.notReady = static_cast<uint32_t>(view.parts.size());
        return 0;
    }

    for (BuildingViewSurface& surface : view.surfaces) {
        this->m_hasPictures.push_back(this->FindPictures(surface));
    }

    for (const BuildingPart& part : view.parts) {
        BuildingItem& item = this->m_items.emplace_back();
        item.building = part.building;
        item.batch = part.batch;
        item.place = part.place;
        item.material = &view.surfaces[part.surface].material;
        item.light = &view.lights[part.light];
        item.isOutside = part.isOutside;
        item.vertices = this->FindStream(part.vertices, 0, sizeof(BuildingVertexGpu));

        if (part.hasFirstColors) {
            item.firstColours = part.firstColors ? this->FindStream(part.firstColors, 0, sizeof(CImVector)) : this->FindStream(part.vertices, offsetof(BuildingVertexGpu, firstColour), sizeof(BuildingVertexGpu));
        }

        item.layers = this->FindStream(part.layers, 0, sizeof(BuildingLayersVertex));
        const CGxDeviceVulkan::BufferPlace indices = this->m_device.IBufPlace(part.indices);
        item.indices = indices.buffer;
        item.firstIndex = static_cast<uint32_t>(indices.offset / sizeof(uint16_t)) + part.firstIndex;
        item.indexCount = part.indexCount;
        // What a buffer lacks is as a picture that is late: the next picture asks again.
        const bool lacksColors = part.hasFirstColors && !item.firstColours.buffer;
        const bool lacksLayers = !item.layers.buffer && ModernPrograms::BuildingVertexNeeds(item.material->shader) & (ModernPrograms::BUILDING_COORDINATES_3 | ModernPrograms::BUILDING_COORDINATES_4 | ModernPrograms::BUILDING_WEIGHTS);
        item.hasPictures = this->m_hasPictures[part.surface] && !lacksColors && !lacksLayers;
        WorldPipeline& states = this->m_states.emplace_back();
        states.culling = part.culling;
        states.depthWrite = item.material->blend <= ModernPrograms::BuildingBlend::CutOut;
    }

    BuildingPicture picture;
    picture.frame = view.frame;
    picture.frame.frame.layerSampler = world.MaterialSampler(true, true);
    picture.frame.frame.clampSampler = world.GroundSampler(false);
    picture.frame.clampUSampler = world.MaterialSampler(false, true);
    picture.frame.clampVSampler = world.MaterialSampler(true, false);
    picture.frame.clampBothSampler = world.MaterialSampler(false, false);
    picture.frame.shadowSampler = this->m_device.ISampler(GxTex_Linear, false, false, 1, true);
    picture.quality = view.quality;
    picture.ways = view.ways;
    picture.places = view.places;
    picture.lamps = view.lamps;
    picture.sun = this->FindSunMaps(view.sun);
    GxVk::ScreenPasses& passes = this->m_device.m_screenPasses->Passes();
    this->m_depthEqual = false;

    if (view.passes && passes.IsReady()) {
        picture.passes = true;
        picture.prepass = this->m_device.IPrepassFormats(passes);
        picture.frame.frame.shadowMask = passes.MaskSlot();
        picture.frame.frame.light0 = passes.LightSlot();
        // Nothing draws a second picture of lights.
        picture.frame.frame.light1 = GxVk::Bindless::BLACK_SLOT;
        this->m_depthEqual = view.depthEqual && !passes.HasOwnDepth();
        this->m_device.m_screenFog->Give(picture.frame, picture.quality);
    }

    this->m_targets = world.CurrentFormats();
    this->m_submission = this->m_device.m_frames.Current();
    this->m_counts.drawn = this->m_buildings.Prepare(picture, this->m_targets, this->m_items);

    if (this->m_buildings.NeedsSunMaps()) {
        // A clear that waits for its pass goes on waiting.
        if (this->m_device.m_inPass) {
            this->m_device.IPassEnd();
        }

        this->m_buildings.DrawSunMaps(this->m_device.m_frames.Commands());
        this->m_device.IStateInvalidate();
    }

    const BuildingsLeftOut& left = this->m_buildings.LeftOut();
    this->m_counts.loading = left.loading;
    this->m_counts.refused = left.refused + left.otherShader;
    this->m_counts.notReady = left.noPictures + left.noRoom;
    return this->m_counts.drawn;
}

bool BuildingRendererVulkan::IsCurrent() const {
    if (!this->m_device.m_context || this->m_submission != this->m_device.m_frames.Current()) {
        return false;
    }

    // The prepass of the picture it was made ready for is a part of that picture.
    if (this->m_device.m_prepass.passes) {
        const CGxDeviceVulkan::Targets& colours = this->m_device.m_targets;
        return this->m_targets == GxVk::TargetFormats{ colours.color.image ? colours.color.image->format : VK_FORMAT_UNDEFINED, colours.depth.image ? colours.depth.image->format : VK_FORMAT_UNDEFINED, colours.samples };
    }

    return this->m_targets == this->m_device.m_world->CurrentFormats();
}

void BuildingRendererVulkan::Draw(uint32_t part) {
    this->Record(part, false);
}

void BuildingRendererVulkan::DrawPrepass(uint32_t part) {
    if (this->IsInPrepass(part)) {
        this->Record(part, true);
    }
}

void BuildingRendererVulkan::Record(uint32_t part, bool prepass) {
    JOBS_ASSERT_SERIAL();
    STORM_ASSERT(this->CanDraw(part));

    if (!this->CanDraw(part)) {
        return;
    }

    const VkCommandBuffer commands = this->m_device.m_frames.Commands();

    WorldPipeline states = this->m_states[part];

    // The prepass has written its depth, to the bit: only where its draw was really recorded.
    if (!prepass && this->m_depthEqual && this->m_inPrepass[part]) {
        states.depthWrite = false;
        states.depthFunc = GxCmp_Equal;
    }

    if (!this->m_device.m_world->BeginStates(commands, states)) {
        return;
    }

    CGxDeviceVulkan::DrawState& state = *this->m_device.m_drawState;

    if (this->m_begins) {
        this->m_begins = false;
        this->m_buildings.Begin(commands);
        // The next draw of anything else binds its own.
        CGxDeviceVulkan::DrawState::Bound& bound = state.bound;
        bound.pipeline = VK_NULL_HANDLE;
        std::ranges::fill(bound.vertexBuffers, VkBuffer(VK_NULL_HANDLE));
        bound.indexBuffer = VK_NULL_HANDLE;
        bound.world = {};
        state.pushMin = 0;
        state.pushMax = sizeof(Push);
    }

    if (prepass) {
        this->m_buildings.DrawPrepass(commands, part);
        this->m_inPrepass[part] = 1;
    } else {
        this->m_buildings.Draw(commands, part);
    }

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, 1);
    GxPerfAdd(GxPerf_Primitives, this->m_items[part].indexCount / 3);
#endif
}
