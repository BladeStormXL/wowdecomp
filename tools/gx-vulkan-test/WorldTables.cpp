// The tables our world programs read: what a program finds in them, as they grow, without memory, with several threads that add
// at once, and from one frame and one device to the next.
#include <array>
#include <atomic>
#include <bit>
#include <cstring>
#include <memory>
#include <set>
#include <thread>
#include <vector>
#include "engine/graphics/device/vulkan/WorldTables.h"
#include "tools/gx-vulkan-test/Test.h"
#include "Shaders/ReadTables.h"

using namespace GxVk;

extern uint32_t s_assertions;
extern uint32_t s_logLines;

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
};

static_assert(sizeof(ReadPush) == 48);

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
    uint32_t image = 0;
    uint32_t sampler = 0;
};

/**
 * A record whose every word is a number of its own, right as a float and as an integer.
 */
template<typename Record>
static Record Filled(uint32_t seed) {
    std::array<uint32_t, sizeof(Record) / sizeof(uint32_t)> words;

    for (uint32_t i = 0; i < words.size(); i++) {
        words[i] = std::bit_cast<uint32_t>(static_cast<float>(seed * 1000 + i + 1));
    }

    return std::bit_cast<Record>(words);
}

/**
 * One reading of the tables, recorded now and looked at once the GPU has run it.
 */
class Reading {
    public:
    Reading(Test& test, WorldTables& tables, ReadPush push, VkDeviceAddress boneRows = 0) : m_test(test) {
        this->m_results = test.context.CreateBuffer(sizeof(ReadResults), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, BufferMemory::Readback, "Read tables");
        const Program* program = test.pipelines.GetProgram(Shaders::ReadTables, sizeof(Shaders::ReadTables), "ReadTables", nullptr, 0);

        // The program reads a row of the bones each time.
        if (!boneRows) {
            const Slice row = test.frames.Upload(sizeof(C4Vector), 16);
            memset(row.data, 0, sizeof(C4Vector));
            boneRows = row.address;
        }

        push.tables.address = tables.Root(boneRows);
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
static bool Same(const Record& a, const Record& b) {
    return memcmp(&a, &b, sizeof(Record)) == 0;
}

static void CheckMembers(Test& test, WorldTables& tables) {
    // Each table has a record before the one that is read.
    const ViewGpu view = Filled<ViewGpu>(1);
    const ShadowGpu shadow = Filled<ShadowGpu>(2);
    LightGpu light = Filled<LightGpu>(3);
    const LocalLightGpu locals[3] = { Filled<LocalLightGpu>(4), Filled<LocalLightGpu>(5), Filled<LocalLightGpu>(6) };
    const ObjectGpu objects[2] = { Filled<ObjectGpu>(7), Filled<ObjectGpu>(8) };
    const C4Vector rows[2] = { Filled<C4Vector>(9), Filled<C4Vector>(10) };
    const MaterialGpu material = Filled<MaterialGpu>(11);
    tables.AddView(Filled<ViewGpu>(20));
    tables.AddShadow(Filled<ShadowGpu>(21));
    light.shadow = 0;
    tables.AddLight(light, locals);
    tables.CreateMaterial(Filled<MaterialGpu>(22));

    ReadPush push;
    push.view = tables.AddView(view);
    push.shadow = tables.AddShadow(shadow);
    light.shadow = push.shadow;
    push.light = tables.AddLight(light, locals);
    const InstanceGpu instances[2] = { {}, { tables.AddObjects(objects) + 1, push.light, tables.CreateMaterial(material), tables.AddParameters(rows) + 1 } };
    push.instance = tables.AddInstances(instances) + 1;
    push.local = 5;

    // A texture that has a slot, sampled with a kind of its own; the bones' rows are any buffer.
    tables.CreateTexture();
    const uint32_t texture = tables.CreateTexture();
    tables.SetTexture(texture, 77);
    tables.SetSampler(GXVK_SAMPLER_WRAP_U | GXVK_SAMPLER_COMPARE, 88);
    push.textureWord = texture | (GXVK_SAMPLER_WRAP_U | GXVK_SAMPLER_COMPARE) << GXVK_TEXTURE_SAMPLER_SHIFT;
    push.boneRow = 1;
    const Slice bones = test.frames.Upload(sizeof(rows), 16);
    memcpy(bones.data, rows, sizeof(rows));

    const Reading reading(test, tables, push, bones.address);
    // Submitted in the middle of the frame: what was added stays good.
    test.frames.Submit();
    const Reading again(test, tables, push);
    test.frames.Finish();

    const ReadResults& read = reading.Results();
    light.shadow = tables.Resolve(light.shadow);
    light.firstLocal = 4;
    light.localCount = 3;
    Expect(Same(read.view, view), "a program reads every member of a view");
    Expect(Same(read.shadow, shadow), "of a shadow");
    Expect(Same(read.light, light) && Same(read.local, locals[1]), "of a light, which finds its local lights");
    Expect(Same(read.object, objects[1]) && Same(read.parameter, rows[1]), "of an object and its parameters");
    Expect(read.instance.object == tables.Resolve(instances[1].object) && read.instance.light == tables.Resolve(instances[1].light) && read.instance.material == instances[1].material
            && read.instance.parameters == tables.Resolve(instances[1].parameters),
        "of an instance");
    Expect(Same(read.material, material), "of a material");
    Expect(read.image == 77 && read.sampler == 88 && Same(read.boneRow, rows[1]), "the slots of a texture word, and the rows of the bones");
    Expect(Same(again.Results().view, view) && Same(again.Results().object, objects[1]) && Same(again.Results().material, material), "numbers stay good after a submission");
}

static void CheckGrowth(Test& test, WorldTables& tables) {
    const ObjectGpu first = Filled<ObjectGpu>(30);
    InstanceGpu instance = {};
    instance.object = tables.AddObjects({ &first, 1 });
    ReadPush push;
    push.instance = tables.AddInstances({ &instance, 1 });
    const Reading before(test, tables, push);

    // More than any table of a frame starts with, twice in one submission.
    const std::vector<ObjectGpu> many(40000, Filled<ObjectGpu>(31));
    uint32_t jobNumber = 1;
    std::thread([&] { jobNumber = tables.AddObjects(many); }).join();
    const uint32_t grown = tables.AddObjects(many);
    const uint32_t again = tables.AddObjects(many);
    Expect(!jobNumber && grown && again == grown + many.size(), "a thread finds no room for many records, the main thread makes it, twice");
    const Reading after(test, tables, push);
    instance.object = again + static_cast<uint32_t>(many.size()) - 1;
    push.instance = tables.AddInstances({ &instance, 1 });
    const Reading last(test, tables, push);
    test.frames.Finish();
    Expect(Same(before.Results().object, first) && Same(after.Results().object, first), "a record is read before and after the table grew, by the same number");
    Expect(Same(last.Results().object, many[0]), "so is the last one of the larger table");
    Expect(tables.AddParameters(std::vector<C4Vector>(16)), "another table has room of its own");
}

/**
 * Several threads add short runs of records to a small table, over and over, while the main thread makes it grow.
 */
static void CheckThreads(Test& test) {
    static constexpr uint32_t THREADS = 4;
    static constexpr uint32_t RUNS = 5000;
    static constexpr uint32_t RUN = 3;
    Table<InstanceGpu> table(16, GXVK_TABLE_RECORDS);
    table.Begin(test.context, test.frames, 0);
    std::vector<uint32_t> numbers(THREADS * RUNS);
    std::atomic<uint32_t> working = THREADS;
    std::vector<std::thread> threads;

    for (uint32_t thread = 0; thread < THREADS; thread++) {
        threads.emplace_back([&, thread] {
            for (uint32_t run = 0; run < RUNS; run++) {
                const uint32_t id = thread * RUNS + run;
                const InstanceGpu records[RUN] = { { id, 0, 1, 2 }, { id, 1, 3, 4 }, { id, 2, 5, 6 } };

                while (!(numbers[id] = table.Add(records))) {
                    std::this_thread::yield();
                }
            }

            working--;
        });
    }

    uint32_t growths = 0;

    while (working) {
        // As the main thread does when it finds no room, and more often.
        growths += table.Grow(test.context, test.frames, 1000);
        test.frames.Uploads();
        std::this_thread::yield();

        if (growths == 14) {
            break;
        }
    }

    while (working) {
        if (table.Asked() > table.Memory().size / sizeof(InstanceGpu)) {
            growths += table.Grow(test.context, test.frames, RUN);
        }

        std::this_thread::yield();
    }

    for (std::thread& thread : threads) {
        thread.join();
    }

    Buffer copy = test.context.CreateBuffer(table.Memory().size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Readback, "Table copy");
    const VkBufferCopy region = { 0, 0, table.Memory().size };
    vkCmdCopyBuffer(test.frames.Commands(), table.Memory().handle, copy.handle, 1, &region);
    test.frames.Finish();
    const std::span<const InstanceGpu> records = MappedRecords<InstanceGpu>(copy);
    bool right = true;

    for (uint32_t id = 0; id < numbers.size(); id++) {
        for (uint32_t i = 0; i < RUN; i++) {
            const InstanceGpu& record = records[numbers[id] + i];
            right &= record.object == id && record.light == i && record.material == i * 2 + 1 && record.parameters == i * 2 + 2;
        }
    }

    printf("  %u records of %u threads, %u growths\n", THREADS * RUNS * RUN, THREADS, growths);
    Expect(right && Same(records[0], InstanceGpu()), "threads that add at once, while the table grows, each find their records at their numbers");
    test.context.DestroyBuffer(copy);
    table.Destroy(test.context);
}

static void CheckNoMemory(Test& test, WorldTables& tables) {
    const VkDeviceSize limit = test.context.m_maxBufferBytes;
    const ObjectGpu object = Filled<ObjectGpu>(40);
    ReadPush push;
    InstanceGpu instance = {};
    instance.object = tables.AddObjects({ &object, 1 });
    push.instance = tables.AddInstances({ &instance, 1 });

    // No buffer of more than a megabyte from here, and more objects than the frame before left room for.
    test.context.m_maxBufferBytes = 1024 * 1024;
    const std::vector<ObjectGpu> many(300000);
    Expect(!tables.AddObjects(many) && !tables.AddObjects(many), "records there is no memory for have no number");
    const Reading reading(test, tables, push);
    test.frames.Finish();
    Expect(Same(reading.Results().object, object), "those that were there are still read");
    Expect(!tables.AddParameters(std::vector<C4Vector>(GXVK_TABLE_ROWS)), "nor have more than a program can read");

    test.context.m_maxBufferBytes = 8;
    WorldTables none;
    none.Create(test.context, test.frames);
    const uint32_t material = none.CreateMaterial(Filled<MaterialGpu>(41));
    Expect(!none.AddObjects({ &object, 1 }) && !none.Root(0) && material, "without any memory there is no root to draw with");
    test.context.m_maxBufferBytes = limit;
    none.EndFrame();
    instance.object = none.AddObjects({ &object, 1 });
    instance.material = material;
    push.instance = none.AddInstances({ &instance, 1 });
    const Reading back(test, none, push);
    test.frames.Finish();
    Expect(Same(back.Results().object, object) && Same(back.Results().material, Filled<MaterialGpu>(41)), "it comes back with the memory, and the material too");
    none.Destroy();
}

/**
 * Frames that ask for more than there is memory for, over and over.
 */
static void CheckLittleMemory(Test& test) {
    static constexpr uint32_t ROOM = 1000;
    static constexpr uint32_t FRAMES = 200;
    const VkDeviceSize limit = test.context.m_maxBufferBytes;
    Table<ObjectGpu> table(64, GXVK_TABLE_RECORDS);
    table.Begin(test.context, test.frames, ROOM);
    const VkBuffer buffer = table.Memory().handle;
    // Not even a buffer as large as the one there is.
    test.context.m_maxBufferBytes = ROOM * sizeof(ObjectGpu) / 2;
    const std::vector<ObjectGpu> fits(ROOM - 1);
    const uint32_t lines = s_logLines;
    bool kept = table.Capacity() == ROOM;

    for (uint32_t i = 0; i < FRAMES; i++) {
        table.Begin(test.context, test.frames, ROOM * 2);
        kept &= table.Add(fits) == 1 && !table.Add({ fits.data(), 1 }) && !table.Grow(test.context, test.frames, 1);
        kept &= table.Capacity() == ROOM && table.Memory().handle == buffer;
    }

    Expect(kept, "without memory for more a table keeps the room it has");
    printf("  %u lines of the log in %u frames\n", s_logLines - lines, FRAMES);
    Expect(s_logLines - lines < FRAMES / 4, "and does not ask for it in every frame");
    test.context.m_maxBufferBytes = limit;
    uint32_t frames = 0;

    while (table.Capacity() < ROOM * 2 && frames < 2 * FRAMES) {
        table.Begin(test.context, test.frames, ROOM * 2);
        frames++;
    }

    Expect(table.Capacity() >= ROOM * 2, "it grows once there is memory again");
    test.frames.Finish();
    table.Destroy(test.context);
}

/**
 * The number of a material, let go in a frame that draws nothing while an earlier frame still reads it.
 */
static void CheckNumbers(Test& test) {
    WorldTables tables;
    tables.Create(test.context, test.frames);
    const MaterialGpu material = Filled<MaterialGpu>(80);
    const uint32_t number = tables.CreateMaterial(material);
    const InstanceGpu instance = { 0, 0, number, 0 };
    ReadPush push;
    push.instance = tables.AddInstances({ &instance, 1 });
    const Reading reading(test, tables, push);
    // Its draw is not even submitted.
    tables.EndFrame();
    tables.DestroyMaterial(number);
    tables.EndFrame();
    const uint32_t other = tables.CreateMaterial(Filled<MaterialGpu>(81));
    const Reading next(test, tables, {});
    test.frames.Finish();
    Expect(other != number && Same(reading.Results().material, material), "a number is not given again while a draw of any frame may read it");
    tables.EndFrame();
    Expect(tables.CreateMaterial(material) == number, "it is once the GPU is done");

    // A root that could not be written is not taken for the one before.
    const VkDeviceSize limit = test.context.m_maxBufferBytes;
    const Slice rows = test.frames.Upload(sizeof(C4Vector), 16);
    memset(rows.data, 0, sizeof(C4Vector));
    const VkDeviceAddress root = tables.Root(0);
    test.context.m_maxBufferBytes = 8;

    // To the last bytes of the block of memory under way.
    for (const VkDeviceSize size : { 1024, 16 }) {
        while (test.frames.Upload(size, 16).data) {
        }
    }

    const bool refused = !tables.Root(rows.address) && !tables.Root(rows.address);
    test.context.m_maxBufferBytes = limit;
    const VkDeviceAddress written = tables.Root(rows.address);
    Expect(root && refused && written && written != root, "without memory for a root there is none, until there is memory again");
    test.frames.Finish();
    tables.Destroy();
}

static void CheckFrames(Test& test, WorldTables& tables) {
    // A number comes back after as many submissions as may wait for the GPU, and one or two more.
    static constexpr uint32_t FRAMES = 2 * FRAMES_IN_FLIGHT + 6;
    std::vector<std::unique_ptr<Reading>> readings;
    uint32_t numbers[FRAMES];
    MaterialGpu material = Filled<MaterialGpu>(50);
    uint32_t materialNumber = tables.CreateMaterial(material);
    uint32_t oldMaterials[FRAMES];

    // FRAMES_IN_FLIGHT frames wait for the GPU while another one is made: each reads what it added.
    for (uint32_t i = 0; i < FRAMES; i++) {
        tables.EndFrame();
        const ObjectGpu object = Filled<ObjectGpu>(60 + i);
        const InstanceGpu instance = { tables.AddObjects({ &object, 1 }), 0, materialNumber, 0 };
        ReadPush push;
        push.instance = tables.AddInstances({ &instance, 1 });
        numbers[i] = tables.Resolve(instance.object);
        readings.push_back(std::make_unique<Reading>(test, tables, push));

        // Replaced after a draw that reads it.
        oldMaterials[i] = materialNumber;
        material = Filled<MaterialGpu>(51 + i);
        tables.DestroyMaterial(materialNumber);
        materialNumber = tables.CreateMaterial(material);
        test.frames.Submit();
    }

    test.frames.Finish();
    bool objects = true;
    bool materials = true;

    for (uint32_t i = 0; i < FRAMES; i++) {
        objects &= numbers[i] == 1 && Same(readings[i]->Results().object, Filled<ObjectGpu>(60 + i));
        materials &= Same(readings[i]->Results().material, Filled<MaterialGpu>(50 + i)) && (!i || oldMaterials[i] != oldMaterials[i - 1]);
    }

    Expect(objects, "each frame starts over and reads its own records, with others under way");
    Expect(materials, "a material that is replaced has another number, and the draws before read the old one");
    const size_t given = std::set<uint32_t>(oldMaterials, oldMaterials + FRAMES).size();
    printf("  %zu numbers for %u materials, %u frames under way\n", given, FRAMES, static_cast<uint32_t>(FRAMES_IN_FLIGHT));
    Expect(given <= FRAMES_IN_FLIGHT + 3, "its number is given again once the GPU is done with it");

    // Past what the table starts with.
    std::vector<uint32_t> many;

    for (uint32_t i = 0; i < 5000; i++) {
        many.push_back(tables.CreateMaterial(Filled<MaterialGpu>(100 + i)));
    }

    const auto readMaterial = [&](uint32_t number) {
        const InstanceGpu instance = { 0, 0, number, 0 };
        ReadPush push;
        push.instance = tables.AddInstances({ &instance, 1 });
        return std::make_unique<Reading>(test, tables, push);
    };
    const auto first = readMaterial(many.front());
    const auto last = readMaterial(many.back());
    const auto kept = readMaterial(materialNumber);
    test.frames.Finish();
    Expect(Same(first->Results().material, Filled<MaterialGpu>(100)) && Same(last->Results().material, Filled<MaterialGpu>(5099)) && Same(kept->Results().material, material),
        "the table of the materials grows, and keeps those it had");

    for (const uint32_t number : many) {
        tables.DestroyMaterial(number);
    }
}

static void CheckTextures(Test& test, WorldTables& tables) {
    const uint32_t texture = tables.CreateTexture();
    const uint32_t other = tables.CreateTexture();

    // Far more changes than textures before anything is drawn.
    for (uint32_t i = 0; i < 1000; i++) {
        tables.SetTexture(other, 1000 + i);
        tables.SetTexture(texture, 2000 + i);
    }

    tables.SetTexture(texture, 5);
    ReadPush push;
    push.textureWord = texture;
    const Reading before(test, tables, push);
    push.textureWord = other;
    const Reading changed(test, tables, push);
    tables.SetTexture(other, 6);
    push.textureWord = other;
    const Reading added(test, tables, push);
    tables.SetTexture(texture, 7);
    push.textureWord = texture;
    const Reading after(test, tables, push);
    tables.DestroyTexture(texture);
    tables.EndFrame();
    const Reading gone(test, tables, push);
    push.textureWord = other;
    const Reading kept(test, tables, push);
    test.frames.Finish();
    Expect(changed.Results().image == 1999, "of many slots a texture had, it has the last one");
    Expect(before.Results().image == 5 && added.Results().image == 6, "a texture has its slot for the draws that follow");
    Expect(after.Results().image == 7, "another image gives it another slot, and the draws before keep the old one");
    Expect(gone.Results().image == 0 && kept.Results().image == 6, "one that is destroyed is white");
}

void CheckWorldTables(Test& test) {
    WorldTables tables;
    tables.Create(test.context, test.frames);
    CheckMembers(test, tables);
    tables.EndFrame();
    CheckGrowth(test, tables);
    CheckThreads(test);
    tables.EndFrame();
    CheckNoMemory(test, tables);
    CheckLittleMemory(test);
    CheckNumbers(test);
    CheckFrames(test, tables);
    CheckTextures(test, tables);

#ifdef WOWDECOMP_ASSERTIONS
    const uint32_t number = tables.AddView({});
    Expect(tables.Resolve(number) && !s_assertions, "a number of the frame is taken");
    tables.EndFrame();
    Expect(!tables.Resolve(number) && s_assertions == 1, "one of another frame is an assertion");
#endif

    test.frames.Finish();
    tables.Destroy();
}

/// The material and the texture that outlive their device.
static uint32_t s_material = 0;
static uint32_t s_texture = 0;

void LeaveWorldTables(Test& test, WorldTables& tables) {
    tables.Create(test.context, test.frames);
    s_material = tables.CreateMaterial(Filled<MaterialGpu>(70));
    s_texture = tables.CreateTexture();
    tables.SetTexture(s_texture, 9);
    tables.Root(0);
    test.frames.Finish();
    tables.Destroy();
    Expect(!tables.AddView({}) && !tables.Root(0), "without a device nothing is added");
}

void CheckRestoredTables(Test& test, WorldTables& tables) {
    tables.Create(test.context, test.frames);
    const InstanceGpu instance = { 0, 0, s_material, 0 };
    ReadPush push;
    push.instance = tables.AddInstances({ &instance, 1 });
    push.textureWord = s_texture;
    const Reading reading(test, tables, push);
    test.frames.Finish();
    Expect(Same(reading.Results().material, Filled<MaterialGpu>(70)) && reading.Results().image == 9, "materials and the numbers of textures outlive a device");
    tables.Destroy();
}
