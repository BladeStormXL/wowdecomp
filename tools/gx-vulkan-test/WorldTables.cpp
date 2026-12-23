// The tables our world programs read: what a program finds in them, as they grow, without memory, with several threads that add
// at once, and from one frame and one device to the next.
#include <array>
#include <atomic>
#include <barrier>
#include <bit>
#include <cstring>
#include <iterator>
#include <memory>
#include <set>
#include <thread>
#include <type_traits>
#include <vector>
#include "engine/graphics/device/vulkan/WorldTables.h"
#include "tools/gx-vulkan-test/Test.h"
#include "Shaders/ReadTables.h"

using namespace GxVk;

extern uint32_t s_assertions;
extern uint32_t s_logLines;

/// The matrix of the client, whose own source needs half of the client.
C44Matrix::C44Matrix(float a0, float a1, float a2, float a3, float b0, float b1, float b2, float b3, float c0, float c1, float c2, float c3, float d0, float d1, float d2, float d3)
    : a0(a0), a1(a1), a2(a2), a3(a3), b0(b0), b1(b1), b2(b2), b3(b3), c0(c0), c1(c1), c2(c2), c3(c3), d0(d0), d1(d1), d2(d2), d3(d3) {}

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
    uint32_t slots = 0;
};

/**
 * A record whose every word is a number of its own, right as a float and as an integer. The bones of an object are a number the
 * tables give: there are none.
 */
template<typename Record>
static Record Filled(uint32_t seed) {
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
static bool Same(const Record& a, const Record& b) {
    return memcmp(&a, &b, sizeof(Record)) == 0;
}

/**
 * The matrices of a model, each with numbers of its own.
 */
static std::vector<C44Matrix> Pose(uint32_t seed, uint32_t count) {
    std::vector<C44Matrix> bones;

    for (uint32_t i = 0; i < count; i++) {
        const auto v = Filled<std::array<float, 16>>(seed * 100 + i % 97);
        bones.emplace_back(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], v[12], v[13], v[14], v[15]);
    }

    return bones;
}

/// The row of a bone a program reads, where the tables have it.
static uint32_t BoneRow(const WorldTables& tables, uint32_t bone, uint32_t row) {
    return tables.Resolve(bone) * GXVK_BONE_ROWS + row;
}

/// The same row, as a program has to find it: it multiplies a column.
static C4Vector Row(const C44Matrix& matrix, uint32_t row) {
    const C4Vector rows[GXVK_BONE_ROWS] = {
        std::bit_cast<C4Vector>(std::array { matrix.a0, matrix.b0, matrix.c0, matrix.d0 }),
        std::bit_cast<C4Vector>(std::array { matrix.a1, matrix.b1, matrix.c1, matrix.d1 }),
        std::bit_cast<C4Vector>(std::array { matrix.a2, matrix.b2, matrix.c2, matrix.d2 }),
    };
    return rows[row];
}

static void CheckMembers(Test& test, WorldTables& tables) {
    // Each table has a record before the one that is read.
    const ViewGpu view = Filled<ViewGpu>(1);
    const ShadowGpu shadow = Filled<ShadowGpu>(2);
    LightGpu light = Filled<LightGpu>(3);
    const LocalLightGpu locals[3] = { Filled<LocalLightGpu>(4), Filled<LocalLightGpu>(5), Filled<LocalLightGpu>(6) };
    ObjectGpu objects[2] = { Filled<ObjectGpu>(7), Filled<ObjectGpu>(8) };
    const C4Vector rows[2] = { Filled<C4Vector>(9), Filled<C4Vector>(10) };
    const MaterialGpu material = Filled<MaterialGpu>(11);
    tables.AddView(Filled<ViewGpu>(20));
    tables.AddShadow(Filled<ShadowGpu>(21));
    light.shadow = 0;
    light.inside = 0;
    const uint32_t inside = tables.AddLight(light, locals);
    tables.CreateMaterial(Filled<MaterialGpu>(22));
    const std::vector<C44Matrix> bones = Pose(12, 3);
    GxBonePlace place;
    tables.PlaceBones(place, bones.data(), 3);
    objects[1].firstBone = place.first + 2;

    ReadPush push;
    push.view = tables.AddView(view);
    push.shadow = tables.AddShadow(shadow);
    light.shadow = push.shadow;
    light.inside = inside;
    push.light = tables.AddLight(light, locals);
    const InstanceGpu instances[2] = { {}, { tables.AddObjects(objects) + 1, push.light, tables.CreateMaterial(material), tables.AddParameters(rows) + 1 } };
    push.instance = tables.AddInstances(instances) + 1;
    push.local = 5;

    // A texture that has a slot, sampled with a kind of its own.
    const uint32_t empty = tables.CreateTexture();
    const uint32_t texture = tables.CreateTexture();
    tables.SetTexture(texture, 77);
    tables.SetSampler(GXVK_SAMPLER_WRAP_U | GXVK_SAMPLER_COMPARE, 88);
    tables.SetSampler(0, 99);
    push.textureWord = texture | (GXVK_SAMPLER_WRAP_U | GXVK_SAMPLER_COMPARE) << GXVK_TEXTURE_SAMPLER_SHIFT;
    push.boneRow = BoneRow(tables, objects[1].firstBone, 1);

    const Reading reading(test, tables, push);
    ReadPush none = push;
    none.textureWord ^= texture ^ empty;
    const Reading emptied(test, tables, none);
    // Submitted in the middle of the frame: what was added stays good.
    test.frames.Submit();
    const Reading again(test, tables, push);
    test.frames.Finish();

    const ReadResults& read = reading.Results();
    light.shadow = tables.Resolve(light.shadow);
    light.inside = tables.Resolve(light.inside);
    light.firstLocal = 4;
    light.localCount = 3;
    objects[1].firstBone = tables.Resolve(objects[1].firstBone);
    Expect(Same(read.view, view), "a program reads every member of a view");
    Expect(Same(read.shadow, shadow), "of a shadow");
    Expect(Same(read.light, light) && Same(read.local, locals[1]), "of a light, which finds its local lights");
    Expect(Same(read.object, objects[1]) && Same(read.parameter, rows[1]), "of an object and its parameters");
    Expect(read.instance.object == tables.Resolve(instances[1].object) && read.instance.light == tables.Resolve(instances[1].light) && read.instance.material == instances[1].material
            && read.instance.parameters == tables.Resolve(instances[1].parameters),
        "of an instance");
    Expect(Same(read.material, material), "of a material");
    Expect(read.image == 77 && read.sampler == 88 && Same(read.boneRow, Row(bones[2], 1)), "the slots of a texture word, and the rows of the bones");
    Expect(read.slots == (77 | 88 << GXVK_STAGE_SAMPLER_SHIFT | GXVK_STAGE_COMPARE), "both slots for a pixel, which compares");
    Expect(emptied.Results().slots == 99 << GXVK_STAGE_SAMPLER_SHIFT, "a depth texture without an image is a white one: nothing compares");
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
 * The bones of a frame, with submissions in the middle of it and more bones than the table starts with.
 */
static void CheckBones(Test& test, WorldTables& tables) {
    tables.EndFrame();
    const std::vector<C44Matrix> pose = Pose(1, 100);
    const std::vector<C44Matrix> nextPose = Pose(2, 100);
    const auto read = [&](const GxBonePlace& place, uint32_t bone, uint32_t row) {
        ReadPush push;
        push.boneRow = BoneRow(tables, place.first + bone, row);
        return std::make_unique<Reading>(test, tables, push);
    };
    const auto shows = [](const std::unique_ptr<Reading>& reading, const std::vector<C44Matrix>& bones, uint32_t bone, uint32_t row) {
        return Same(reading->Results().boneRow, Row(bones[bone], row));
    };

    GxBonePlace first;
    GxBonePlace second;
    Expect(tables.PlaceBones(first, pose.data(), 100) && tables.PlaceBones(second, pose.data(), 50) && tables.Resolve(first.first) == 1 && second.first == first.first + 100,
        "the bones of two models are one after the other");
    const auto before = read(first, 99, 2);
    test.frames.Submit();

    // The same model, drawn again after the submission; then it moves.
    const GxBonePlace old = first;
    Expect(tables.PlaceBones(first, nextPose.data(), 100) && first.first == old.first && first.generation == old.generation, "a submission in the middle of the frame leaves the places good");
    first.generation = 0;
    Expect(tables.PlaceBones(first, nextPose.data(), 100) && first.first == second.first + 50, "bones that changed go to another place");
    const auto submitted = read(old, 99, 2);
    const auto moved = read(first, 99, 2);

    // A job finds no room, the main thread makes it.
    const std::vector<C44Matrix> many = Pose(3, 40000);
    const uint64_t rows = tables.BonesForDraw().rows;
    GxBonePlace early;
    GxBonePlace large;
    std::thread([&] {
        tables.PlaceBonesEarly(large, many.data(), 40000);
    }).join();
    const bool refused = !large.generation && !large.first;
    Expect(refused && tables.PlaceBones(large, many.data(), 40000) && large.generation == first.generation && tables.BonesForDraw().rows != rows,
        "a job finds no room for many bones, the main thread makes it");
    std::thread([&] { tables.PlaceBonesEarly(early, pose.data(), 100); }).join();
    Expect(early.generation == first.generation && early.first == large.first + 40000, "then a job has room too");
    const auto grown = read(old, 99, 2);
    const auto last = read(large, 39999, 0);
    test.frames.Submit();
    const auto afterAll = read(old, 0, 1);
    const auto movedAfterAll = read(first, 0, 1);
    const auto job = read(early, 42, 0);

    const uint32_t firstBones[3] = { old.first, first.first, large.first };
    const uint32_t instances = tables.AddBoneInstances(firstBones);
    Expect(instances && tables.AddBoneInstances({ firstBones, 2 }) == instances + 3 && tables.BonesForDraw().instances, "the instances of two draws follow each other");
    const uint64_t instancesBefore = tables.BonesForDraw().instances;
    Expect(tables.AddBoneInstances(std::vector<uint32_t>(10000, old.first)) == instances + 5 && tables.BonesForDraw().instances != instancesBefore, "and go on in a larger table");
    test.frames.Finish();
    Expect(shows(before, pose, 99, 2) && shows(submitted, pose, 99, 2) && shows(moved, nextPose, 99, 2), "a number finds the pose it was given for, before and after a submission");
    Expect(shows(grown, pose, 99, 2) && shows(last, many, 39999, 0), "and once the table has grown");
    Expect(shows(afterAll, pose, 0, 1) && shows(movedAfterAll, nextPose, 0, 1) && shows(job, pose, 42, 0), "in the submissions that follow too");

    tables.EndFrame();
    const uint64_t generation = first.generation;
    Expect(tables.PlaceBones(first, pose.data(), 100) && tables.Resolve(first.first) == 1 && first.generation != generation, "the next frame starts over");
    WorldTables other;
    other.Create(test.context, test.frames);
    GxBonePlace moving = first;
    Expect(other.PlaceBones(moving, pose.data(), 100) && moving.generation != first.generation, "no place is good for another device");
    test.frames.Finish();
    other.Destroy();
}

/**
 * Several jobs place the bones of many models at once, more than the table has room for.
 */
static void CheckBoneThreads(Test& test) {
    static constexpr uint32_t THREADS = 4;
    static constexpr uint32_t MODELS = 1600;
    static constexpr uint32_t BONES = 12;
    WorldTables tables;
    tables.Create(test.context, test.frames);
    std::vector<std::vector<C44Matrix>> poses;

    for (uint32_t i = 0; i < MODELS; i++) {
        poses.push_back(Pose(i, BONES));
    }

    std::vector<GxBonePlace> places(MODELS);
    std::barrier start(THREADS);
    std::vector<std::thread> threads;

    for (uint32_t thread = 0; thread < THREADS; thread++) {
        threads.emplace_back([&, thread] {
            start.arrive_and_wait();

            for (uint32_t i = thread; i < MODELS; i += THREADS) {
                tables.PlaceBonesEarly(places[i], poses[i].data(), BONES);
            }
        });
    }

    for (std::thread& thread : threads) {
        thread.join();
    }

    const auto readAll = [&] {
        std::vector<std::unique_ptr<Reading>> readings;

        for (uint32_t i = 0; i < MODELS; i++) {
            ReadPush push;
            push.boneRow = places[i].generation ? BoneRow(tables, places[i].first + i % BONES, i % GXVK_BONE_ROWS) : 0;
            readings.push_back(std::make_unique<Reading>(test, tables, push));
        }

        return readings;
    };
    const auto shows = [&](const std::vector<std::unique_ptr<Reading>>& readings, uint32_t i) { return Same(readings[i]->Results().boneRow, Row(poses[i][i % BONES], i % GXVK_BONE_ROWS)); };

    const std::vector<GxBonePlace> early = places;
    const auto before = readAll();
    bool kept = true;
    uint32_t refused = 0;

    for (uint32_t i = 0; i < MODELS; i++) {
        refused += !early[i].generation;
        kept &= tables.PlaceBones(places[i], poses[i].data(), BONES) && (!early[i].generation || places[i].first == early[i].first);
    }

    const auto after = readAll();
    test.frames.Finish();
    bool right = true;
    std::set<uint32_t> firsts;

    for (uint32_t i = 0; i < MODELS; i++) {
        right &= (!early[i].generation || shows(before, i)) && shows(after, i);
        firsts.insert(tables.Resolve(places[i].first));
    }

    bool apart = firsts.size() == MODELS && *firsts.begin() >= 1;

    for (auto first = firsts.begin(); std::next(first) != firsts.end(); ++first) {
        apart &= *std::next(first) - *first >= BONES;
    }

    printf("  %u models of %u threads, %u found no room\n", MODELS, THREADS, refused);
    Expect(kept && refused && refused < MODELS, "jobs that place bones at once fill the table, and the main thread places those that found no room");
    Expect(apart, "no two models share a bone");
    Expect(right, "each finds its pose, before and after the table grew");
    tables.Destroy();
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
    Expect(!none.AddObjects({ &object, 1 }) && !none.Root() && material, "without any memory there is no root to draw with");
    const std::vector<C44Matrix> pose = Pose(4, 40000);
    GxBonePlace place;
    GxBonePlace early;
    none.PlaceBonesEarly(early, pose.data(), 100);
    Expect(!none.PlaceBones(place, pose.data(), 100) && !place.generation && !early.generation, "nor a place for bones");

    // Room for what the bones start with, and no more.
    test.context.m_maxBufferBytes = 1024 * 1024;
    none.EndFrame();
    GxBonePlace large;
    Expect(none.PlaceBones(place, pose.data(), 100) && !none.PlaceBones(large, pose.data(), 40000) && !large.generation, "bones there is no memory for have no place");
    ReadPush bonePush;
    bonePush.boneRow = BoneRow(none, place.first + 99, 1);
    const Reading placed(test, none, bonePush);
    test.frames.Finish();
    Expect(Same(placed.Results().boneRow, Row(pose[99], 1)), "those that were there are still read");

    test.context.m_maxBufferBytes = limit;
    none.EndFrame();
    Expect(none.PlaceBones(large, pose.data(), 40000), "they have one once there is memory");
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
 * One frame that needs far more room than those that follow.
 */
static void CheckPeak(Test& test) {
    static constexpr uint32_t ROOM = 1000;
    Table<ObjectGpu> table(ROOM, GXVK_TABLE_RECORDS);
    table.Begin(test.context, test.frames, 0);
    const std::vector<ObjectGpu> peak(64 * ROOM);
    const std::vector<ObjectGpu> usual(3 * ROOM, Filled<ObjectGpu>(90));
    table.Grow(test.context, test.frames, peak.size());
    table.Add(peak);
    const uint32_t large = table.Capacity();
    bool stays = true;

    // A frame as large as the first one comes back now and then.
    for (uint32_t i = 0; i < 2000; i++) {
        table.Begin(test.context, test.frames, i % 200 ? usual.size() : peak.size());
        stays &= table.Capacity() == large;
        table.Add(usual);
    }

    uint32_t last = 0;

    for (uint32_t i = 0; i < 4000; i++) {
        table.Begin(test.context, test.frames, usual.size());
        last = table.Add(usual);

        if (i % 100 == 0) {
            test.frames.Submit();
        }
    }

    printf("  room for %u records, then for %u, %zu used\n", large, table.Capacity(), usual.size());
    Expect(stays && large >= peak.size() && last == 1 && table.Capacity() < large / 4 && table.Capacity() >= 2 * usual.size(), "a table gives back the room of a peak that does not return, and keeps some to spare");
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
    const VkDeviceAddress root = tables.Root();
    // The root has to say something else.
    tables.SetSampler(0, 1);
    test.context.m_maxBufferBytes = 8;

    // To the last bytes of the block of memory under way.
    for (const VkDeviceSize size : { 1024, 16 }) {
        while (test.frames.Upload(size, 16).data) {
        }
    }

    const bool refused = !tables.Root() && !tables.Root();
    test.context.m_maxBufferBytes = limit;
    const VkDeviceAddress written = tables.Root();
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
    CheckBones(test, tables);
    CheckBoneThreads(test);
    CheckThreads(test);
    tables.EndFrame();
    CheckNoMemory(test, tables);
    CheckLittleMemory(test);
    CheckPeak(test);
    CheckNumbers(test);
    CheckFrames(test, tables);
    CheckTextures(test, tables);

#ifdef WOWDECOMP_ASSERTIONS
    const uint32_t number = tables.AddView({});
    const std::vector<C44Matrix> bones = Pose(1, 1);
    GxBonePlace place;
    tables.PlaceBones(place, bones.data(), 1);
    ObjectGpu object = {};
    object.firstBone = place.first;
    Expect(tables.Resolve(number) && tables.AddObjects({ &object, 1 }) && !s_assertions, "a number of the frame is taken");
    tables.EndFrame();
    Expect(!tables.Resolve(number) && s_assertions == 1, "one of another frame is an assertion");
    tables.AddObjects({ &object, 1 });
    Expect(s_assertions == 2, "so are the bones of another frame in an object");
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
    tables.Root();
    test.frames.Finish();
    tables.Destroy();
    Expect(!tables.AddView({}) && !tables.Root(), "without a device nothing is added");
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
