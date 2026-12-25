// Runs the Vulkan layer of Gx on the machine's GPU: adapters, frames, uploads, the bindless set, pipelines and their
// cache, a window that is resized, minimized and restored, and the pixels read back. Exits with 0 when every check holds
// and the validation layer (WOW_VK_VALIDATION=1) has said nothing.
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <new>
#include <string>
#include <thread>
#include <vector>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/WorldTables.h"
#include "engine/models/M2BoneError.h"
#include "engine/storm/storm.h"
#include "tools/gx-vulkan-test/Test.h"
#include "tools/gx-vulkan-test/TriangleSpirv.h"

using namespace GxVk;

static uint32_t s_failures = 0;
static uint32_t s_validation = 0;
static std::atomic<uint64_t> s_allocations = 0;
uint32_t s_assertions = 0;
uint32_t s_logLines = 0;

void* operator new(size_t size) {
    s_allocations++;

    if (void* memory = malloc(size ? size : 1)) {
        return memory;
    }

    throw std::bad_alloc();
}

void operator delete(void* memory) noexcept {
    free(memory);
}

void operator delete(void* memory, size_t) noexcept {
    free(memory);
}

/// The layer's log: the client's goes to a file through Storm.
void CGxDevice::Log(const char* format, ...) {
    char line[2048];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    printf("  %s\n", line);
    s_validation += strncmp(line, "Vulkan validation", 17) == 0;
    s_logLines++;
}

#ifdef WOWDECOMP_DEBUG_FEATURES
/// The layer adds the GPU's time to the counters of the client, which the test has not.
void GxPerfAdd(EGxPerfCounter, uint32_t) {
}
#endif

#ifdef WOWDECOMP_ASSERTIONS
/// An assertion that does not hold ends the client; the checks make one fail on purpose.
int32_t STORMAPI SErrDisplayError(uint32_t, const char*, int32_t, const char*, int32_t, uint32_t, uint32_t) {
    s_assertions++;
    return 0;
}
#endif

void Expect(bool condition, const char* what) {
    printf("%s: %s\n", condition ? "ok" : "FAILED", what);
    s_failures += !condition;
}

static HWND MakeWindow(int32_t width, int32_t height) {
    WNDCLASSA type = {};
    type.lpfnWndProc = &DefWindowProcA;
    type.hInstance = GetModuleHandleA(nullptr);
    type.lpszClassName = "GxVulkanTest";
    RegisterClassA(&type);
    HWND window = CreateWindowExA(0, type.lpszClassName, "GxVulkanTest", WS_OVERLAPPEDWINDOW, 60, 60, width, height, nullptr, nullptr, type.hInstance, nullptr);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    return window;
}

static void Pump() {
    MSG message;

    while (PeekMessageA(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
}

bool Test::Create(HWND window, const char* cacheFile) {
    if (!this->context.Create() || !this->frames.Create(this->context) || !this->bindless.Create(this->context, this->frames)
        || !this->pipelines.Create(this->context, this->bindless, cacheFile) || !this->swapchain.Create(this->context, this->frames, window)) {
        return false;
    }

    this->makers.Create(this->pipelines, this->frames, nullptr, nullptr);
    this->frames.m_onBegin = [](VkCommandBuffer commands, void* param) { static_cast<Bindless*>(param)->Bind(commands); };
    this->frames.m_onBeginParam = &this->bindless;
    const uint32_t constants[1] = { 0 };
    this->desc.vertex = this->pipelines.GetProgram(TRIANGLE_VERTEX, sizeof(TRIANGLE_VERTEX), "main", nullptr, 0);
    this->desc.pixel = this->pipelines.GetProgram(TRIANGLE_FRAGMENT, sizeof(TRIANGLE_FRAGMENT), "main", constants, 1);
    this->desc.attributeCount = 2;
    this->desc.attributes[0] = { GXVK_INPUT_POSITION, 0, 0, VK_FORMAT_R32G32B32_SFLOAT };
    // The program does not read it.
    this->desc.attributes[1] = { GXVK_INPUT_TEXCOORD0, 0, 0, VK_FORMAT_R32G32_SFLOAT };
    this->desc.colorFormat = VK_FORMAT_B8G8R8A8_UNORM;
    this->desc.depthFormat = this->context.m_depthFormat;
    this->MakeTargets(256, 256);
    return this->desc.vertex && this->desc.pixel;
}

void Test::Destroy() {
    this->context.DestroyBuffer(this->readback);
    this->frames.Retire(this->color);
    this->frames.Retire(this->samples);
    this->frames.Retire(this->depth);
    this->swapchain.Destroy();
    this->makers.Destroy();
    this->pipelines.Destroy();
    this->bindless.Destroy();
    this->frames.Destroy();
    this->context.Destroy();
}

void Test::MakeTargets(uint32_t width, uint32_t height, VkSampleCountFlagBits samples) {
    this->frames.Retire(this->color);
    this->frames.Retire(this->depth);
    this->frames.Retire(this->samples);
    this->frames.Retire(this->readback);
    ImageDesc image;
    image.width = width;
    image.height = height;
    image.format = VK_FORMAT_B8G8R8A8_UNORM;
    image.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    image.name = "Back buffer";
    this->color = this->context.CreateImage(image);
    image.samples = samples;

    if (samples != VK_SAMPLE_COUNT_1_BIT) {
        image.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        image.name = "Samples";
        this->samples = this->context.CreateImage(image);
    }

    image.format = this->context.m_depthFormat;
    image.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    image.name = "Depth";
    this->depth = this->context.CreateImage(image);
    this->readback = this->context.CreateBuffer(static_cast<VkDeviceSize>(width) * height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Readback, "Readback");
}

VkCommandBuffer Test::BeginPass() {
    const VkCommandBuffer commands = this->frames.Commands();
    Transition(commands, this->color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    Transition(commands, this->depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
        VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

    VkRenderingAttachmentInfo color = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = this->color.targetViews[0];
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = { { 0.0f, 0.0f, 1.0f, 1.0f } };

    if (this->samples.handle) {
        Transition(commands, this->samples, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        color.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        color.resolveImageView = color.imageView;
        color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.imageView = this->samples.targetViews[0];
    }

    VkRenderingAttachmentInfo depth = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    depth.imageView = this->depth.targetViews[0];
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth.clearValue.depthStencil = { 1.0f, 0 };
    VkRenderingInfo rendering = { VK_STRUCTURE_TYPE_RENDERING_INFO };
    rendering.renderArea = { { 0, 0 }, { this->color.width, this->color.height } };
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    rendering.pDepthAttachment = &depth;
    vkCmdBeginRendering(commands, &rendering);

    const VkViewport viewport = { 0.0f, 0.0f, static_cast<float>(this->color.width), static_cast<float>(this->color.height), 0.0f, 1.0f };
    const float blendConstants[4] = {};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &rendering.renderArea);
    vkCmdSetCullMode(commands, VK_CULL_MODE_NONE);
    vkCmdSetPrimitiveTopology(commands, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);
    vkCmdSetDepthTestEnable(commands, VK_TRUE);
    vkCmdSetDepthWriteEnable(commands, VK_TRUE);
    vkCmdSetDepthCompareOp(commands, VK_COMPARE_OP_LESS_OR_EQUAL);
    vkCmdSetDepthBiasEnable(commands, VK_FALSE);
    vkCmdSetDepthBias(commands, 0.0f, 0.0f, 0.0f);
    vkCmdSetBlendConstants(commands, blendConstants);
    return commands;
}

/**
 * Clears to blue, then draws the triangle: orange in the lower left half, twice as dark as its registers say.
 */
void Test::Draw(VkPrimitiveTopology topology, uint32_t draws) {
    const VkCommandBuffer commands = this->BeginPass();
    vkCmdSetPrimitiveTopology(commands, topology);
    this->desc.topology = topology;
    SamplerDesc sampler;

    for (uint32_t i = 0; i < draws; i++) {
        static constexpr float VERTICES[3][3] = { { -1.0f, -1.0f, 0.5f }, { -1.0f, 1.0f, 0.5f }, { 1.0f, 1.0f, 0.5f } };
        static constexpr float REGISTERS[2][4] = { { 0.0f, 0.0f, 0.0f, 0.0f }, { 1.0f, 0.5f, 0.0f, 1.0f } };
        static constexpr float PIXEL[4] = { 0.5f, 0.5f, 0.5f, 1.0f };
        const Slice vertices = this->frames.Upload(sizeof(VERTICES), sizeof(VERTICES[0]));
        const Slice registers = this->frames.Upload(sizeof(REGISTERS), 16);
        const Slice pixel = this->frames.Upload(sizeof(PIXEL), 16);
        memcpy(vertices.data, VERTICES, sizeof(VERTICES));
        memcpy(registers.data, REGISTERS, sizeof(REGISTERS));
        memcpy(pixel.data, PIXEL, sizeof(PIXEL));

        // Every other draw blends: the layer looks the pipeline up, not only compares it to the last one.
        this->desc.blend = i & 1;
        this->desc.source = VK_BLEND_FACTOR_ONE;
        this->desc.destination = VK_BLEND_FACTOR_ZERO;
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, this->pipelines.Get(this->desc));
        const VkDeviceSize stride = sizeof(VERTICES[0]);
        vkCmdBindVertexBuffers2(commands, 0, 1, &vertices.buffer, &vertices.offset, nullptr, &stride);
        Push push = {};
        push.vertexRegisters = registers.address;
        push.pixelRegisters = pixel.address;
        push.stages[0] = this->bindless.Sampler(sampler) << GXVK_STAGE_SAMPLER_SHIFT;
        vkCmdPushConstants(commands, this->bindless.Layout(), Bindless::PUSH_STAGES, 0, sizeof(push), &push);
        vkCmdDraw(commands, 3, 1, 0, 0);
    }

    vkCmdEndRendering(commands);
}

void Test::ReadBack() {
    VkCommandBuffer commands = this->frames.Commands();
    Transition(commands, this->color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy region = {};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { this->color.width, this->color.height, 1 };
    vkCmdCopyImageToBuffer(commands, this->color.handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, this->readback.handle, 1, &region);
    VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(commands, &dependency);
    this->frames.Finish();
}

static bool Near(const uint8_t* pixel, int32_t blue, int32_t green, int32_t red) {
    const bool close = abs(pixel[0] - blue) <= 1 && abs(pixel[1] - green) <= 1 && abs(pixel[2] - red) <= 1 && pixel[3] == 255;

    if (!close) {
        printf("  pixel (B, G, R, A) %u %u %u %u, not %d %d %d 255\n", pixel[0], pixel[1], pixel[2], pixel[3], blue, green, red);
    }

    return close;
}

static bool TrianglePixels(const Test& test) {
    return Near(test.Pixel(test.color.width / 4, test.color.height * 3 / 4), 0, 64, 128) && Near(test.Pixel(test.color.width * 3 / 4, test.color.height / 4), 255, 0, 0);
}

/**
 * What the desktop shows of the window: a copy of its client area, made by the compositor.
 */
static bool WindowShows(HWND window) {
    RECT client;
    GetClientRect(window, &client);
    HDC screen = GetDC(window);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, client.right, client.bottom);
    HGDIOBJ old = SelectObject(memory, bitmap);
    // 2 is PW_RENDERFULLCONTENT, which the headers keep for Windows 8.1 and later: it includes what the GPU drew.
    PrintWindow(window, memory, PW_CLIENTONLY | 2);
    const COLORREF triangle = GetPixel(memory, client.right / 4, client.bottom * 3 / 4);
    const COLORREF clear = GetPixel(memory, client.right * 3 / 4, client.bottom / 4);
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(window, screen);
    printf("  window: %06lx %06lx\n", triangle, clear);
    // Half of 255 rounds either way.
    return abs(GetRValue(triangle) - 128) <= 1 && abs(GetGValue(triangle) - 64) <= 1 && GetBValue(triangle) == 0 && clear == RGB(0, 0, 255);
}

static void CheckWindow(Test& test, HWND window) {
    bool shown = true;
    bool minimized = false;
    bool restored = false;

    for (uint32_t frame = 0; frame < 90; frame++) {
        if (frame == 15) {
            SetWindowPos(window, nullptr, 0, 0, 500, 400, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        } else if (frame == 30) {
            // The size of the window: the image is copied, not stretched.
            RECT client;
            GetClientRect(window, &client);
            test.MakeTargets(client.right, client.bottom);
        } else if (frame == 45) {
            ShowWindow(window, SW_SHOWMINNOACTIVE);
        } else if (frame == 50) {
            ShowWindow(window, SW_SHOWNOACTIVATE);
        }

        Pump();
        test.Draw(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, 4);
        const bool presented = test.swapchain.Present(test.color, frame >= 60 && frame < 75);

        if (frame >= 45 && frame < 50) {
            minimized |= !presented;
        } else if (frame >= 55) {
            restored |= presented;
            shown &= presented;
        } else if (frame < 45) {
            shown &= presented;
        }
    }

    Expect(shown, "every frame of a visible window is presented, resized and with either vertical sync");
    Expect(minimized && restored, "a minimized window presents nothing, a restored one does");
    Sleep(100);
    Expect(WindowShows(window), "the window shows the triangle");
    test.ReadBack();
    Expect(TrianglePixels(test), "the back buffer holds the triangle after its presentation");
}

static void CheckUploads(Test& test) {
    bool aligned = true;
    bool mapped = true;

    for (uint32_t i = 0; i < 4000; i++) {
        const uint32_t stride = 12 + (i % 7) * 4;
        const Slice slice = test.frames.Upload(1 + i * 7 % 60000, stride);
        aligned &= slice.offset % stride == 0;
        mapped &= slice.data != nullptr;
        memset(slice.data, i, 1);
    }

    const Slice large = test.frames.Upload(40ull * 1024 * 1024, 16);
    memset(large.data, 0x5A, 40ull * 1024 * 1024);
    Expect(aligned && mapped && large.data && large.address, "uploads fill several blocks, at any alignment and above a block's size");

    // Copied to video memory in the uploads, read back in the draws of the same submission.
    Buffer video = test.context.CreateBuffer(4096, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, BufferMemory::Device, "Video");
    Buffer back = test.context.CreateBuffer(4096, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Readback, "Back");
    const VkBufferCopy in = { large.offset, 0, 4096 };
    const VkBufferCopy out = { 0, 0, 4096 };
    vkCmdCopyBuffer(test.frames.Commands(), video.handle, back.handle, 1, &out);
    vkCmdCopyBuffer(test.frames.Uploads(), large.buffer, video.handle, 1, &in);
    const uint64_t submission = test.frames.Current();
    Expect(!test.frames.Done(submission), "the submission being recorded is not done");
    test.frames.Retire(video);
    test.frames.Finish();
    Expect(test.frames.Done(submission) && back.mapped[0] == 0x5A && back.mapped[4095] == 0x5A, "the uploads run before the draws of their submission");
    test.context.DestroyBuffer(back);

    for (uint32_t i = 0; i < 8; i++) {
        test.frames.Submit();
    }

    const uint64_t recording = test.frames.Current();
    test.frames.Wait(recording);
    Expect(test.frames.Done(recording) && test.frames.Current() == recording + 1, "waiting for the submission being recorded submits it");
}

static void CheckBindless(Test& test) {
    const uint32_t a = test.bindless.AddImage(test.color.view);
    const uint32_t b = test.bindless.AddImage(test.color.view);
    test.bindless.RemoveImage(a);
    const uint32_t c = test.bindless.AddImage(test.color.view);
    Expect(a && b && c && a != b && c != a && c != b, "a slot is not given again while its submission may use it");
    test.frames.Finish();
    Expect(test.bindless.AddImage(test.color.view) == a, "it is given again once the submission has run");
    SamplerDesc sampler;
    sampler.wrapU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.mips = true;
    sampler.mip = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler.anisotropy = 64;
    const uint32_t wrapped = test.bindless.Sampler(sampler);
    sampler.compare = true;
    Expect(wrapped != test.bindless.Sampler(sampler), "two descriptions have two samplers");
    sampler.compare = false;
    Expect(wrapped == test.bindless.Sampler(sampler), "a description keeps its sampler");
}

/**
 * A model file of one triangle, as it is in memory once loaded.
 */
struct ModelFile {
    M2Data data = {};
    M2SkinProfile skin = {};
    M2Vertex vertices[3] = {};
    uint16_t combos[2] = { 0, 1 };
    uint16_t skinVertices[3] = { 0, 1, 2 };
    ubyte4 skinBones[3] = {};
    M2SkinSection section = {};
    uint32_t number = 0;

    explicit ModelFile(uint32_t bones) {
        this->data.bones.count = bones;
        this->data.vertices.count = 3;
        this->data.vertices.Set(this->vertices);
        this->data.boneCombos.count = 2;
        this->data.boneCombos.Set(this->combos);
        this->skin.vertices.count = 3;
        this->skin.vertices.Set(this->skinVertices);
        this->skin.bones.count = 3;
        this->skin.bones.Set(this->skinBones);
        this->skin.skinSections.count = 1;
        this->skin.skinSections.Set(&this->section);
        this->section.vertexCount = 3;
        this->section.boneCount = 2;
        this->section.boneInfluences = 1;

        // Each vertex has all its weight on the second bone of the palette.
        for (uint32_t i = 0; i < 3; i++) {
            this->vertices[i].m_weights.b[0] = 255;
            this->skinBones[i].b[0] = 1;
        }
    }

    bool Refused() {
        this->number = 0;
        return M2FindBoneError(this->data, this->skin, this->number) != nullptr;
    }
};

static void CheckModelFiles() {
    Expect(!ModelFile(2).Refused(), "a model file is taken");
    ModelFile large(300);
    large.combos[1] = 255;
    Expect(!large.Refused(), "so is one of more than 256 bones whose vertices name the first 256");
    large.combos[1] = 256;
    Expect(large.Refused() && large.number == 256, "one whose vertices name a bone past them is refused");
    large.vertices[0].m_weights = large.vertices[1].m_weights = large.vertices[2].m_weights = {};
    Expect(!large.Refused(), "unless they have no weight on it");
    large.skinVertices[1] = 3;
    Expect(large.Refused(), "one that names a vertex past the end is refused");

    ModelFile still(2);
    still.section.boneInfluences = 0;
    still.section.boneComboIndex = 1;
    Expect(!still.Refused(), "a section can follow one bone");
    still.combos[1] = 2;
    Expect(still.Refused(), "but not one the model does not have");
    still.combos[1] = 0;
    still.section.boneComboIndex = 2;
    Expect(still.Refused(), "nor one past the end of the palettes");
}

static void CheckPipelines(Test& test) {
    PipelineDesc desc = test.desc;
    desc.blend = false;
    desc.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    const VkPipeline list = test.pipelines.Get(desc);
    desc.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    desc.source = VK_BLEND_FACTOR_SRC_ALPHA;
    desc.attributeCount = 1;
    Expect(list && list == test.pipelines.Get(desc), "what is dynamic, off or not read does not make another pipeline");
    desc.blend = true;
    const VkPipeline blended = test.pipelines.Get(desc);
    desc.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    const VkPipeline lines = test.pipelines.Get(desc);
    desc.pixel = nullptr;
    desc.colorFormat = VK_FORMAT_UNDEFINED;
    const VkPipeline depthOnly = test.pipelines.Get(desc);
    desc.attributeCount = 0;
    const VkPipeline noData = test.pipelines.Get(desc);
    Expect(blended && lines && depthOnly && noData && blended != list && lines != blended && depthOnly != lines && noData != depthOnly, "what is not dynamic does");

    const uint32_t one = 1;
    const uint32_t zero = 0;
    const Program* halved = test.pipelines.GetProgram(TRIANGLE_FRAGMENT, sizeof(TRIANGLE_FRAGMENT), "main", &one, 1);
    Expect(halved && halved != test.desc.pixel && test.desc.pixel == test.pipelines.GetProgram(TRIANGLE_FRAGMENT, sizeof(TRIANGLE_FRAGMENT), "main", &zero, 1),
        "the same words are the same program, other constants another one");

    const Program* compute = test.pipelines.GetProgram(TRIANGLE_COMPUTE, sizeof(TRIANGLE_COMPUTE), "main", nullptr, 0);
    const VkPipeline pipeline = compute ? test.pipelines.GetCompute(compute) : VK_NULL_HANDLE;
    Expect(pipeline && pipeline == test.pipelines.GetCompute(compute), "a compute pipeline is made once");
    Buffer result = test.context.CreateBuffer(64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, BufferMemory::Readback, "Compute result");
    Push push = {};
    push.vertexRegisters = result.address;
    VkCommandBuffer commands = test.frames.Commands();
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdPushConstants(commands, test.bindless.Layout(), Bindless::PUSH_STAGES, 0, sizeof(push), &push);
    vkCmdDispatch(commands, 1, 1, 1);
    test.frames.Finish();
    const float expected[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
    Expect(memcmp(result.mapped, expected, sizeof(expected)) == 0, "a compute program writes through a buffer's address");
    test.context.DestroyBuffer(result);
}

static void CheckDrawCost(Test& test) {
    constexpr uint32_t DRAWS = 2000;

    // Each slot takes its upload blocks first.
    for (uint32_t i = 0; i < 4; i++) {
        test.Draw(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, DRAWS);
        test.frames.Submit();
    }

    test.frames.Finish();
    const uint64_t before = s_allocations;
    const auto start = std::chrono::steady_clock::now();
    test.Draw(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, DRAWS);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const uint64_t allocations = s_allocations - before;
    test.ReadBack();
    printf("  %u draws recorded in %.2f ms, %llu allocations\n", DRAWS, ms, static_cast<unsigned long long>(allocations));
    Expect(allocations == 0, "recording draws allocates nothing");
    Expect(TrianglePixels(test), "they drew the triangle");
}

#ifdef WOWDECOMP_DEBUG_FEATURES
/// A card with room for one object of 64 MB: another one waits for the thread that destroys the first.
static void CheckFullMemory() {
    constexpr VkDeviceSize BYTES = 64ull * 1024 * 1024;
    SetEnvironmentVariableA("WOW_VK_HEAP", "100");
    Context context;
    Frames frames;

    if (!context.Create() || !frames.Create(context)) {
        Expect(false, "a device with little memory is made");
        return;
    }

    ImageDesc desc;
    desc.format = VK_FORMAT_R8G8B8A8_UNORM;
    desc.width = 4096;
    desc.height = 4096;
    desc.mips = 1;
    desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    desc.texture = true;
    desc.name = "Full memory";
    const auto wait = [&] { context.m_releases->Add([] { Sleep(30); }); };
    const auto onCard = [&](VmaAllocation allocation) {
        VkMemoryPropertyFlags flags = 0;
        vmaGetAllocationMemoryProperties(context.m_allocator, allocation, &flags);
        return (flags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) != 0;
    };
    Buffer buffer = context.CreateBuffer(BYTES, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Full memory");
    Expect(buffer.handle && onCard(buffer.allocation), "the first object has room");
    Image image = context.CreateImage(desc);
    Expect(!image.handle || !onCard(image.allocation), "the second has none while the first is in use");
    context.DestroyImage(image);
    wait();
    frames.Release(buffer);
    image = context.CreateImage(desc);
    Expect(image.handle && onCard(image.allocation), "an image waits for what is being destroyed");
    wait();
    context.m_releases->Add(image);
    buffer = context.CreateBuffer(BYTES, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Full memory");
    Expect(buffer.handle && onCard(buffer.allocation), "and so does a buffer");
    frames.Release(buffer);
    frames.Destroy();
    context.Destroy();
    SetEnvironmentVariableA("WOW_VK_HEAP", nullptr);
}
#endif

/// GxVulkanTest [folder with the shaders of a player's files]
int main(int count, char** arguments) {
    setvbuf(stdout, nullptr, _IONBF, 0);

    if (count == 4 && !strcmp(arguments[1], "-translate")) {
        return TranslateOnly(arguments[2], arguments[3]);
    }

    if (count == 4 && !strcmp(arguments[1], "-die")) {
        return TranslateAndDie(arguments[2], arguments[3]);
    }

    // A hang is a failure, not a wait.
    std::thread([] {
        Sleep(180000);
        printf("FAILED: still running after 180 seconds\n");
        TerminateProcess(GetCurrentProcess(), 3);
    }).detach();

    char folder[MAX_PATH] = {};
    GetTempPathA(sizeof(folder), folder);
    const std::string cacheFile = std::string(folder) + "GxVulkanTest\\pipelines.bin";
    DeleteFileA(cacheFile.c_str());
    std::vector<VkPhysicalDeviceProperties> adapters;
    Expect(Context::EnumerateAdapters(adapters), "the adapters are listed without a device");
    CheckLayouts();
    HWND window = MakeWindow(320, 240);
    WorldTables tables;

    {
        Test test;

        if (!test.Create(window, cacheFile.c_str())) {
            printf("FAILED: the device could not be made\n");
            return 2;
        }

        printf("  %u slots for images, %llu KB of the card in use\n", test.context.m_maxImageSlots, static_cast<unsigned long long>(test.context.VideoMemoryInUse().used / 1024));
        Expect(Context::EnumerateAdapters(adapters) && strcmp(adapters[0].deviceName, test.context.m_properties.deviceName) == 0, "and with one, the chosen one first");
        Expect(test.context.Samples(1) == VK_SAMPLE_COUNT_1_BIT && test.context.Samples(4) == VK_SAMPLE_COUNT_4_BIT && test.context.Samples(5) == VK_SAMPLE_COUNT_4_BIT,
            "sample counts are rounded down to what the GPU has");
        CheckWindow(test, window);
        CheckUploads(test);
        CheckBindless(test);
        CheckModelFiles();
        CheckPipelines(test);
        CheckWorldTables(test);
        CheckParticles(test);
        CheckBlends(test);
        CheckWorldPipelines(test);
        CheckGamePipelines(test, std::string(folder) + "GxVulkanTest\\pipelines.list");
        CheckModelDrawnBatches();
        CheckModelMaterials();
        CheckGround(test);
        CheckGroundLighting(test);
        CheckPlayerGround(test, count > 1 ? arguments[1] : nullptr);
        CheckBuildings(test, count > 1 ? arguments[1] : nullptr);
        CheckDrawCost(test);
        LeaveWorldTables(test, tables);
        printf("  %u pipelines made in %.2f ms\n", test.pipelines.m_created, test.pipelines.m_createdMs);
        test.Destroy();
    }

    // A second device in the same process, on the cache the first one wrote; then on one another driver would have.
    for (uint32_t run = 0; run < 2; run++) {
        FILE* file = fopen(cacheFile.c_str(), "r+b");
        Expect(file != nullptr, "the pipeline cache is on disk");

        if (file) {
            if (run == 1) {
                fseek(file, 8, SEEK_SET);
                fputs("junk", file);
            }

            fclose(file);
        }

        Test test;

        if (!test.Create(window, cacheFile.c_str())) {
            printf("FAILED: the device could not be made again\n");
            return 2;
        }

        test.Draw(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP, 2);
        test.swapchain.Present(test.color, false);
        test.ReadBack();
        Expect(TrianglePixels(test), "a device made again draws the triangle");

        if (run == 0) {
            CheckRestoredTables(test, tables);
        }

        printf("  %u pipelines made in %.2f ms\n", test.pipelines.m_created, test.pipelines.m_createdMs);
        test.Destroy();
    }

#ifdef WOWDECOMP_DEBUG_FEATURES
    CheckFullMemory();
#endif
    DestroyWindow(window);
    DeleteFileA(cacheFile.c_str());
    Expect(s_validation == 0, "the validation layer said nothing");
    printf("%s: %u failures\n", s_failures ? "FAILED" : "PASSED", s_failures);
    return s_failures ? 1 : 0;
}
