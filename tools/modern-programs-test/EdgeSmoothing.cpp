// The checks of the smoothing of the edges that need no graphics device: what it needs by size, the steps and what each of
// them waits for, the entry of each setting, the record, and with a player's files that every program reads and writes what
// its step says.

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <spirv/unified1/spirv.hpp11>
#include <vector>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/EdgeSmoothing.h"
#include "engine/graphics/device/modern-programs/ProgramList.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Blocks.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

uint32_t g_failures = 0;

void Expect(bool right, const char* what, uint32_t of = 0) {
    if (!right) {
        g_failures++;
        printf("wrong: smoothing: %s (%u)\n", what, of);
    }
}

void CheckParts() {
    std::array<SmoothingPartDescription, SMOOTHING_OWN_PARTS> parts;

    Expect(DescribeSmoothingParts({}, 1920, 1080, parts) == 7, "the default smooths");
    const uint64_t bytes[] = { 960 * 1080, 1920 * 1080 / 4 * 4, 345600 * 4, 1920 * 1080 / 2 * 8, (960 * 541 + 1) * 4, 64, 16 };
    uint64_t sum = 0;

    for (uint32_t i = 0; i < parts.size(); i++) {
        Expect(static_cast<uint32_t>(parts[i].part) == i + 1 && parts[i].picture == (i == 0) && !parts[i].name.empty(), "the parts come in their order", i);
        Expect(parts[i].bytes == bytes[i], "the bytes of a part", i);
        sum += bytes[i];
    }

    Expect(parts[0].width == 960 && parts[0].height == 1080, "two pixels share a texel of the edges");
    Expect(SmoothingBytes({}, 1920, 1080) == sum, "the bytes of all the parts");
    Expect(DescribeSmoothingParts({}, 1920, 1080, std::span(parts).first(6)) == 0, "too little room gives nothing");

    for (const uint32_t mode : { 0u, 1u, 2u, 3u, 5u }) {
        const SmoothingSettings off = { mode };
        Expect(DescribeSmoothingParts(off, 1920, 1080, parts) == 0 && SmoothingBytes(off, 1920, 1080) == 0 && !PlanSmoothing(off, 1920, 1080).drawn && PlanSmoothing(off, 1920, 1080).stepCount == 0,
            "another way of smoothing needs nothing and draws nothing", mode);
    }

    Expect(!HasSmoothing({}, 0, 1080) && !HasSmoothing({}, 1920, 0) && !HasSmoothing({}, 16385, 16) && HasSmoothing({}, 16384, 16384), "the sizes that are smoothed");

    // Whatever the size: the head of every square of the picture and of the line under it has its place, no buffer is empty, and
    // no indirect dispatch passes what every device takes.
    for (const auto& [width, height] : std::vector<std::pair<uint32_t, uint32_t>>{ { 1, 1 }, { 1, 2 }, { 3, 2 }, { 1279, 719 }, { 1280, 721 }, { 3840, 2160 }, { 7680, 4320 }, { 16384, 16384 } }) {
        Expect(DescribeSmoothingParts({}, width, height, parts) == 7, "a size is described", width);
        const uint64_t line = (width + 1) / 2;
        Expect(parts[4].bytes / 4 >= line * (height / 2) + line, "the heads of the line under the picture have a place", width);
        Expect(parts[4].bytes / 4 > line * (height / 2) + width / 2, "the head beside the last pixel has a place", width);
        Expect(std::ranges::all_of(parts, [](const SmoothingPartDescription& part) { return part.bytes >= 1; }) && parts[3].bytes >= 8, "no part is empty", width);
        Expect((parts[1].bytes / 4 + 127) / 128 <= 65535 && (parts[2].bytes / 4 + 31) / 32 <= 65535, "a list never asks for too many groups", width);
        Expect(parts[3].bytes / 8 < 1u << 26 || width == 16384, "a colour to mix is numbered in 26 bits", width);
    }
}

void CheckPlan() {
    using enum SmoothingStage;

    const SmoothingPlan plan = PlanSmoothing({}, 1920, 1080);
    const SmoothingStage order[] = { Clear, FindEdges, CountCandidates, FollowShapes, CountSquares, Mix };
    Expect(plan.drawn && plan.stepCount == 6, "the steps of a frame");

    uint32_t written = PartBit(SmoothingPart::Colour);

    for (uint32_t i = 0; i < plan.stepCount; i++) {
        const SmoothingStep& step = plan.steps[i];
        Expect(step.stage == order[i], "the order of the steps", i);
        Expect(step.program.container.empty() == (i == 0) && (i == 0 || step.program.stage == Stage::Compute), "every step but the first is a compute program", i);
        Expect((step.reads & ~written) == 0, "a step reads only what is written before it", i);
        Expect(step.indirect == ((step.reads & PartBit(SmoothingPart::Groups)) != 0), "an indirect step reads its groups", i);
        Expect(((step.writes & PartBit(SmoothingPart::Colour)) != 0) == (i == 5), "the last step alone writes the picture", i);
        written |= step.writes;
    }

    Expect(written == (1u << SMOOTHING_PARTS) - 1, "every part is written");
    Expect(plan.steps[1].groups == std::array<uint32_t, 3>{ 69, 39, 1 }, "a group finds the edges of 28 pixels");
    Expect(PlanSmoothing({}, 1, 1).steps[1].groups == std::array<uint32_t, 3>{ 1, 1, 1 } && PlanSmoothing({}, 28, 29).steps[1].groups == std::array<uint32_t, 3>{ 1, 2, 1 }, "the groups are rounded up");
    Expect(plan.steps[2].groups == std::array<uint32_t, 3>{ 2, 1, 1 } && plan.steps[4].groups == std::array<uint32_t, 3>{ 1, 2, 1 }, "the two counts differ by their groups");
    Expect(plan.steps[3].indirect && plan.steps[5].indirect && !plan.steps[1].indirect, "two steps are run by a count");

    // The defaults, then each setting alone.
    const auto entries = [](const SmoothingSettings& settings) {
        const SmoothingPlan of = PlanSmoothing(settings, 1920, 1080);
        return std::array<uint32_t, 3>{ of.steps[1].program.entry, of.steps[3].program.entry, of.steps[5].program.entry };
    };

    Expect(entries({}) == std::array<uint32_t, 3>{ 24, 0, 0 }, "the entries of the defaults");
    Expect(entries({ 4, 0 }) == std::array<uint32_t, 3>{ 0, 0, 0 } && entries({ 4, 1 })[0] == 8 && entries({ 4, 2 })[0] == 16 && entries({ 4, 9 })[0] == 24, "the entries by quality");
    Expect(entries({ 4, 3, true }) == std::array<uint32_t, 3>{ 28, 4, 0 }, "the entries that are sharper");
    Expect(entries({ 4, 3, false, true }) == std::array<uint32_t, 3>{ 26, 2, 2 }, "the entries that count with 16 bits");
}

void CheckRecord() {
    Bytes record(RECORD_BYTES);
    Expect(FillSmoothingRecord(77, 0x1230, 9, record) && !FillSmoothingRecord(77, 0x1230, 9, std::span(record).first(RECORD_BYTES - 1)), "the size of the record");
    Expect(ImageAt(record, 0) == 77 && AddressAt(record, 0) == 0x1230 && SamplerAt(record, 0) == 9, "what the record names");
}

/// What a module does with the bindings of what programs write, as PartBit bits.
struct Access {
    uint32_t reads = 0;
    uint32_t writes = 0;
    bool others = false;
};

Access AccessOf(const std::vector<uint32_t>& module) {
    std::map<uint32_t, uint32_t> sets;
    std::map<uint32_t, uint32_t> bindings;
    // From a variable, and what is reached or loaded through it, to its binding.
    std::map<uint32_t, uint32_t> from;
    Access access;

    for (size_t at = 5; at < module.size() && (module[at] >> 16) != 0; at += module[at] >> 16) {
        const std::span<const uint32_t> i = std::span(module).subspan(at, std::min<size_t>(module[at] >> 16, module.size() - at));
        const auto bit = [&](uint32_t id) { return from.count(id) ? 1u << from[id] : 0u; };

        switch (static_cast<spv::Op>(i[0] & 0xFFFF)) {
            case spv::Op::OpDecorate:
                if (i[2] == static_cast<uint32_t>(spv::Decoration::DescriptorSet)) {
                    sets[i[1]] = i[3];
                } else if (i[2] == static_cast<uint32_t>(spv::Decoration::Binding)) {
                    bindings[i[1]] = i[3];
                }
                break;
            case spv::Op::OpVariable:
                if (sets.count(i[2]) && sets[i[2]] == WRITTEN_SET) {
                    access.others |= bindings[i[2]] >= SMOOTHING_PARTS;
                    from[i[2]] = std::min(bindings[i[2]], SMOOTHING_PARTS);
                }
                break;
            case spv::Op::OpAccessChain:
            case spv::Op::OpInBoundsAccessChain:
            case spv::Op::OpLoad:
                if (from.count(i[3])) {
                    from[i[2]] = from[i[3]];
                    // Loading the handle of an image reads nothing of it; what is read is marked below.
                    access.reads |= static_cast<spv::Op>(i[0] & 0xFFFF) == spv::Op::OpLoad && !bindings.count(i[3]) ? bit(i[3]) : 0;
                }
                break;
            case spv::Op::OpImageRead:
                access.reads |= bit(i[3]);
                break;
            case spv::Op::OpStore:
            case spv::Op::OpImageWrite:
                access.writes |= bit(i[1]);
                break;
            case spv::Op::OpAtomicIAdd:
            case spv::Op::OpAtomicExchange:
                access.reads |= bit(i[3]);
                access.writes |= bit(i[3]);
                break;
            default:
                break;
        }
    }

    return access;
}

} // namespace

uint32_t RunSmoothingChecks() {
    g_failures = 0;
    CheckParts();
    CheckPlan();
    CheckRecord();
    return g_failures;
}

uint32_t RunSmoothingFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;

    g_failures = 0;

    // The files of the folder by name.
    std::map<std::string, Bytes> files;
    std::error_code error;

    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
        const std::string name = entry.path().stem().string();

        if (entry.is_regular_file() && entry.path().extension() == ".bls" && name.starts_with("cmaa2_")) {
            files[name] = ReadFile(entry.path());
        }
    }

    // The count is one program for two steps: what it does to the lists is only to ask for their size.
    std::set<std::pair<std::string_view, uint32_t>> checked;
    std::set<uint32_t> capabilities;

    for (uint32_t number = 0; number < SMOOTHING_QUALITIES * 4; number++) {
        const SmoothingPlan plan = PlanSmoothing({ SMOOTHING_CMAA2, number / 4, (number & 1) != 0, (number & 2) != 0 }, 1920, 1080);

        for (uint32_t i = 1; i < plan.stepCount; i++) {
            const SmoothingStep& step = plan.steps[i];

            if (!checked.insert({ step.program.container, step.program.entry }).second) {
                continue;
            }

            Container container;
            Bytes program;
            Translation translation;
            std::string message;
            TranslateOptions options;
            const auto file = files.find(std::string(step.program.container));
            Expect(OptionsOf({}, step.program, options), "a program of the smoothing is in the list", step.program.entry);

            if (file == files.end() || !container.Open(file->second, &message) || !container.Program(step.program.entry, program, &message) || !Translate(program, options, translation, &message)) {
                Expect(false, "a program of the smoothing is in the folder and translates", step.program.entry);
                printf("       %.*s: %s\n", static_cast<int>(step.program.container.size()), step.program.container.data(), message.c_str());
                continue;
            }

            Expect(translation.stage == Stage::Compute, "the programs of the smoothing are compute programs", step.program.entry);
            Expect(!validator.Available() || validator.Validate(translation.spirv, message), "a program of the smoothing is valid once translated", step.program.entry);

            const Reads reads = ReadsOf(translation.spirv, translation.stage);
            const Access access = AccessOf(translation.spirv);
            const bool samples = (step.reads & PartBit(SmoothingPart::Colour)) != 0;
            const uint32_t throughBindings = step.reads & ~PartBit(SmoothingPart::Colour) & ~(step.indirect ? PartBit(SmoothingPart::Groups) : 0u);
            Expect(reads.places == (samples ? std::set<uint32_t>{ 100 } : std::set<uint32_t>{}), "the picture is all a program takes from its record", i);
            Expect(!access.others && access.reads == throughBindings && access.writes == step.writes, "a program reads and writes what its step says", i);

            if (access.reads != throughBindings || access.writes != step.writes) {
                printf("       %.*s %u: reads %x, not %x; writes %x, not %x\n", static_cast<int>(step.program.container.size()), step.program.container.data(), step.program.entry,
                    access.reads, throughBindings, access.writes, step.writes);
            }

            capabilities.insert(reads.capabilities.begin(), reads.capabilities.end());
        }
    }

    Expect(checked.size() == 16 + 4 + 2 + 1, "every program of the smoothing is checked", static_cast<uint32_t>(checked.size()));
    printf("smoothing programs of the folder: %zu checked; capabilities:", checked.size());

    for (const uint32_t capability : capabilities) {
        printf(" %u", capability);
    }

    printf("\n");
    return g_failures;
}

} // namespace ModernProgramsTest
