// The checks of the decals that need no graphics device: the shape of a sheet, the choice of programs, where a place falls in
// the box and on the textures by the filled rows, the records, and with a player's files what the programs read.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <set>
#include <vector>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Decal.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Blocks.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

uint32_t g_failures = 0;

void Expect(bool right, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: decals: %s\n", what);
    }
}

constexpr std::byte UNTOUCHED{ 0xA5 };
constexpr uint32_t NORMALS = 77;
constexpr DecalBlocks SOME_BLOCKS = { 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x1000 };

/// Fills memory of the right size, then memory one byte short, which must stay as it was.
template <typename Fill>
Bytes Filled(size_t size, const Fill& fill, const char* what) {
    Bytes bytes(size + 32, UNTOUCHED);
    const auto isUntouched = [](std::byte byte) { return byte == UNTOUCHED; };
    Expect(fill(std::span<std::byte>(bytes.data(), size)), what);
    Expect(std::all_of(bytes.begin() + static_cast<ptrdiff_t>(size), bytes.end(), isUntouched), "a fill wrote past its size");

    Bytes small(size, UNTOUCHED);
    Expect(!fill(std::span<std::byte>(small.data(), size - 1)), "a fill refuses memory that is too small");
    Expect(std::all_of(small.begin(), small.end(), isUntouched), "a refused fill writes nothing");
    bytes.resize(size);
    return bytes;
}

bool Close(double a, double b) {
    return std::abs(a - b) < 1.0e-3;
}

/// A sheet of 20 yards by 44, its first picture a quarter turned and its second one three times as fine.
std::vector<DecalVertex> SomeSheet() {
    std::vector<DecalVertex> sheet;

    for (uint32_t i = 0; i < 4; i++) {
        const float u = i & 1 ? 1.0f : 0.0f;
        const float v = i & 2 ? 1.0f : 0.0f;
        sheet.push_back({ { 3.0f - 20.0f * v, -10.0f + 44.0f * u, 0.5f }, { 0.0f, 0.0f, 1.0f }, { Vector2{ u, v }, Vector2{ 3.0f * u + 0.25f, 3.0f * v } } });
    }

    return sheet;
}

/// Twice as large, a quarter turned about z, and moved: x' = -2 y + 60, y' = 2 x + 10, z' = 2 z + 25.
ModelPlacement SomePlacement() {
    ModelPlacement copy;
    copy.toGround.m = { 0.0f, 2.0f, 0.0f, 0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 60.0f, 10.0f, 25.0f, 1.0f };
    return copy;
}

/// A place of the model in view space, by that placement and SomeFrame.
Vector3 InView(const Vector3& model) {
    const Vector3 ground = { -2.0f * model.y + 60.0f, 2.0f * model.x + 10.0f, 2.0f * model.z + 25.0f };
    return { 20.0f - ground.y, ground.z - 30.0f, ground.x - 10.0f };
}

ModelMaterial SomeMaterial(uint16_t shader, uint8_t textures, ModelBlend blend) {
    ModelMaterial material;
    material.shader = shader;
    material.textureCount = textures;
    material.blend = blend;
    material.pictures = { 31, 32, MODEL_NO_PICTURE, MODEL_NO_PICTURE };
    return material;
}

double Along(const Bytes& bytes, size_t row, double x, double y, double z) {
    return x * FloatAt(bytes, row, 0) + y * FloatAt(bytes, row, 1) + z * FloatAt(bytes, row, 2) + FloatAt(bytes, row, 3);
}

/// A shape made by one set of coordinates, the other one empty.
void CheckLaying(const std::vector<DecalVertex>& sheet) {
    for (const size_t empty : { size_t{ 0 }, size_t{ 1 } }) {
        std::vector<DecalVertex> other = sheet;

        for (DecalVertex& vertex : other) {
            vertex.coordinates[1] = vertex.coordinates[0];
            vertex.coordinates[empty] = {};
        }

        DecalShape shape;
        Expect(MakeDecalShape(other, shape), "one set of coordinates makes a shape");

        for (const uint16_t shader : { uint16_t{ 0x0010 }, uint16_t{ 0x4010 } }) {
            const ModelMaterial material = SomeMaterial(shader, 1, ModelBlend::Blended);
            Bytes filled(DECAL_SHEET_BYTES);
            const bool isFilled = FillDecalSheet(SomeFrame(), material, {}, {}, shape, SomePlacement(), filled);
            Expect(CanLayDecal(shape, material) == (empty != (shader == 0x4010 ? 1u : 0u)) && isFilled == CanLayDecal(shape, material), "the picture is laid by the set its shader takes, or not at all");
        }
    }
}

void CheckShape() {
    std::vector<DecalVertex> sheet = SomeSheet();
    DecalShape shape;
    Expect(MakeDecalShape(sheet, shape), "a flat sheet has a shape");
    // The first number grows along y of the model, so this is the first side of the box.
    Expect(Close(shape.size.x, 44.0) && Close(shape.size.y, 20.0) && Close(shape.size.z, 0.0), "the box is as large as the sheet");
    Expect(Close(shape.toModel.m[12], -7.0) && Close(shape.toModel.m[13], 12.0) && Close(shape.toModel.m[14], 0.5), "the box stands in the middle of the sheet");
    Expect(Close(shape.toModel.m[1], 1.0) && Close(shape.toModel.m[4], -1.0) && Close(shape.toModel.m[10], 1.0), "the box is turned as the first picture");

    std::vector<DecalVertex> other = sheet;
    other[3].place.z += 2.0f;
    Expect(!MakeDecalShape(other, shape), "a sheet that bends is refused");
    other = sheet;
    other[3].coordinates[0].x = 0.7f;
    Expect(!MakeDecalShape(other, shape), "a picture that is not laid evenly is refused");
    other = sheet;
    other[2].place = other[3].place = other[1].place;
    Expect(!MakeDecalShape(other, shape), "a line is refused");
    Expect(!MakeDecalShape(std::span(sheet).first(2), shape), "two vertices are refused");
    other = sheet;

    for (DecalVertex& vertex : other) {
        vertex.coordinates = {};
    }

    Expect(!MakeDecalShape(other, shape), "a sheet without coordinates is refused");
    CheckLaying(sheet);

    for (DecalVertex& vertex : sheet) {
        vertex.normal.z = -1.0f;
    }

    Expect(MakeDecalShape(sheet, shape) && Close(shape.toModel.m[10], -1.0), "the front is the side the normals look to");
}

DecalChoice Choose(uint16_t shader, uint8_t textures, ModelBlend blend) {
    ProgramPair programs;
    DecalKind kind;
    kind.shader = shader;
    kind.textureCount = textures;
    kind.blend = blend;
    const DecalChoice choice = ChooseDecalPrograms(kind, programs);
    Expect((choice == DecalChoice::Chosen) == !programs.pixel.container.empty(), "programs are named when they are chosen alone");
    return choice;
}

void CheckChoice() {
    // The four shaders the files have on such batches.
    Expect(Choose(0x4014, 2, ModelBlend::AddedOver) == DecalChoice::Chosen, "two textures doubled, the second on the second set");
    Expect(Choose(0x0010, 1, ModelBlend::Blended) == DecalChoice::Chosen, "one texture");
    Expect(Choose(0x0011, 2, ModelBlend::Blended) == DecalChoice::Chosen, "two textures");
    Expect(Choose(0x0000, 1, ModelBlend::Opaque) == DecalChoice::Chosen, "one opaque texture");
    Expect(Choose(0x8001, 2, ModelBlend::Blended) == DecalChoice::Shader, "a shader of the table of effects is refused");
    Expect(Choose(0x0018, 1, ModelBlend::Blended) == DecalChoice::Shader, "a mirror of the surroundings is refused");
    Expect(Choose(0x0010, 0, ModelBlend::Blended) == DecalChoice::Refused, "a batch without a texture is refused");
    Expect(Choose(0x0010, 1, static_cast<ModelBlend>(8)) == DecalChoice::Refused, "a blend past the last is refused");

    ProgramPair programs;
    DecalKind kind;
    kind.shader = 0x10;
    kind.blend = ModelBlend::Blended;

    for (uint32_t bits = 0; bits < 8; bits++) {
        kind.quality.fullLight = bits & 1;
        kind.quality.shadows = bits & 2;
        kind.quality.occlusion = false;
        kind.ways.lights = bits & 4 ? LightSource::Cells : LightSource::Screen;
        ChooseDecalPrograms(kind, programs);
        Expect(programs.pixel.entry == (bits & 1 ? 0u : 1u) + ((bits & 6) == 2 ? 4u : 0u) && programs.vertex.entry == 1, "the entries follow the light and the shadow");
        kind.unlit = true;
        ChooseDecalPrograms(kind, programs);
        Expect(programs.pixel.entry == ((bits & 6) == 2 ? 4u : 0u), "a decal without light has the programs of the full light");
        kind.unlit = false;
    }
}

/// Where the rows put a place, against where the sheet has it.
void CheckPlaces() {
    const SceneFrame frame = SomeFrame();
    const ModelPlacement copy = SomePlacement();
    const ModelMaterial material = SomeMaterial(0x4014, 2, ModelBlend::AddedOver);
    DecalShape shape;
    MakeDecalShape(SomeSheet(), shape);
    ModelState state;
    state.colour = { 0.25f, 0.5f, 0.75f };
    state.alpha = 0.5f;
    state.transforms[0].move = { 0.125f, 0.0f };
    state.transforms[1] = { { 0.0f, 2.0f }, { -1.0f, 0.0f }, { 0.5f, 0.375f } };
    DecalState decal;
    decal.reach = 3.0f;
    const Bytes sheet = Filled(DECAL_SHEET_BYTES, [&](std::span<std::byte> to) { return FillDecalSheet(frame, material, state, decal, shape, copy, to); }, "the sheet is filled");
    const Bytes box = Filled(DECAL_BOX_BYTES, [&](std::span<std::byte> to) { return FillDecalBox(frame, state, decal, shape, copy, to); }, "the box is filled");
    bool inBox = true;
    bool onPicture = true;

    for (const float u : { 0.0f, 0.3f, 1.0f }) {
        for (const float v : { 0.0f, 0.8f, 1.0f }) {
            for (const float over : { -1.5f, 0.0f, 0.75f }) {
                // The height is in units of the model, half a yard of the world each.
                const Vector3 place = InView({ 3.0f - 20.0f * v, -10.0f + 44.0f * u, 0.5f + over });
                const double x = Along(sheet, 0, place.x, place.y, place.z) * FloatAt(sheet, 7, 1);
                const double y = Along(sheet, 1, place.x, place.y, place.z) * FloatAt(sheet, 7, 2);
                const double z = Along(sheet, 2, place.x, place.y, place.z) * FloatAt(sheet, 7, 3);
                inBox = inBox && Close(x, u - 0.5) && Close(y, v - 0.5) && Close(z, over / 3.0);

                const double baseU = Along(sheet, 22, place.x, place.y, place.z);
                const double baseV = Along(sheet, 23, place.x, place.y, place.z);
                const auto laid = [&](size_t row) { return baseU * FloatAt(sheet, row, 0) + baseV * FloatAt(sheet, row, 1) + FloatAt(sheet, row, 3); };
                const double secondU = 3.0 * u + 0.25;
                const double secondV = 3.0 * v;
                onPicture = onPicture && Close(laid(10), u + 0.125) && Close(laid(11), v);
                onPicture = onPicture && Close(laid(12), 2.0 * secondV + 0.5) && Close(laid(13), -secondU + 0.375);
            }
        }
    }

    Expect(inBox, "a place of the screen falls where it is in the box");
    Expect(onPicture, "a place of the screen takes the point of both textures over it");

    // The vertices, through the rows of the vertex program, are the corners the pixel program cuts at.
    bool atCorners = true;

    for (const DecalBoxVertex& vertex : DecalBoxVertices()) {
        const double x = vertex.place[0] * FloatAt(box, 9, 0) + FloatAt(box, 10, 0);
        const double y = vertex.place[1] * FloatAt(box, 9, 1) + FloatAt(box, 10, 1);
        const double z = vertex.place[2] * FloatAt(box, 9, 2) + FloatAt(box, 10, 2);
        const double ground[3] = { Along(box, 15, x, y, z), Along(box, 16, x, y, z), Along(box, 17, x, y, z) };
        const double view[3] = { Along(box, 12, ground[0], ground[1], ground[2]), Along(box, 13, ground[0], ground[1], ground[2]), Along(box, 14, ground[0], ground[1], ground[2]) };

        for (size_t axis = 0; axis < 3; axis++) {
            atCorners = atCorners && Close(Along(sheet, axis, view[0], view[1], view[2]) * FloatAt(sheet, 7, axis + 1), vertex.place[axis]);
        }
    }

    Expect(atCorners, "the box that is drawn is the box that is cut");
    Expect(RowIs(box, 7, 0.25f, 0.5f, 0.75f, 0.5f), "the colour and the opacity of the batch");
    Expect(FloatAt(sheet, 8, 0) == (frame.frame.light.linear ? 4.5947938f : 2.0f) && FloatAt(sheet, 8, 3) == FloatAt(sheet, 8, 0), "the product is doubled, alpha included");
    Expect(FloatAt(sheet, 3, 0) != 0.0f && FloatAt(sheet, 9, 3) > 0.0f && FloatAt(sheet, 28, 1) == 0.0f && FloatAt(sheet, 28, 2) == 1.0f, "the form is a box, laid by the depth");
    Expect(RowIsNear(sheet, 35, 0.0f, 1.0f, 0.0f, 0.0f), "the front is up in view space and cuts nothing");

    // Alone, a texture on the second set lies by the second set and moves by the second transform.
    ModelMaterial alone = SomeMaterial(0x4010, 1, ModelBlend::Blended);
    Bytes one(DECAL_SHEET_BYTES);
    Expect(FillDecalSheet(frame, alone, state, decal, shape, copy, one), "a lone texture on the second set is filled");
    const Vector3 start = InView({ 3.0f, -10.0f, 0.5f });
    Expect(Close(Along(one, 22, start.x, start.y, start.z), 0.25) && FloatAt(one, 10, 1) == 2.0f && FloatAt(one, 8, 0) == 1.0f, "a lone texture on the second set");

    // What has no way back.
    ModelPlacement flat = copy;
    flat.toGround.m[10] = 0.0f;
    Bytes none(DECAL_SHEET_BYTES, UNTOUCHED);
    Expect(!FillDecalSheet(frame, material, state, decal, shape, flat, none) && !FillDecalBox(frame, state, decal, shape, flat, none), "a placement with a scale of 0 is refused");
    flat = copy;
    flat.bonesToView = true;
    Expect(!FillDecalSheet(frame, material, state, decal, shape, flat, none) && !FillDecalBox(frame, state, decal, shape, flat, none), "bones that lead to view space are refused");
    Expect(std::all_of(none.begin(), none.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "what is refused writes nothing");
}

void CheckMesh() {
    const auto vertices = DecalBoxVertices();
    const auto indices = DecalBoxIndices();
    bool outward = true;

    for (size_t i = 0; i < indices.size(); i += 3) {
        const float* a = vertices[indices[i]].place;
        const float* b = vertices[indices[i + 1]].place;
        const float* c = vertices[indices[i + 2]].place;
        const float p[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
        const float q[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        const float out = (p[1] * q[2] - p[2] * q[1]) * a[0] + (p[2] * q[0] - p[0] * q[2]) * a[1] + (p[0] * q[1] - p[1] * q[0]) * a[2];
        outward = outward && Close(out, 0.5);
    }

    Expect(outward, "the triangles of the box turn against the clock from outside");
}

void CheckSurface() {
    SceneFrame frame = SomeFrame();
    const ModelPlacement copy = SomePlacement();
    const ModelMaterial material = SomeMaterial(0x0010, 1, ModelBlend::Blended);
    ModelQuality quality;
    quality.fogGrid = true;
    const Bytes surface = Filled(DECAL_SURFACE_BYTES, [&](std::span<std::byte> to) { return FillDecalSurface(frame, material, {}, quality, copy, to); }, "the surface is filled");
    Expect(FloatAt(surface, 1, 3) == 0.0f, "a decal leaves the grid of fog to the fog over the screen");
}

Bytes PixelRecord(const SceneFrame& frame, const ModelMaterial& material, const DecalKind& kind) {
    return Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillDecalPixelRecord(frame, material, kind, NORMALS, SOME_BLOCKS, to); }, "the pixel record is filled");
}

void CheckRecords() {
    const SceneFrame frame = SomeFrame();
    const ModelMaterial material = SomeMaterial(0x4014, 2, ModelBlend::AddedOver);
    DecalKind kind = MakeDecalKind(material, {}, {});
    kind.quality.localLights = true;
    kind.ways.lights = LightSource::Screen;
    Bytes record = PixelRecord(frame, material, kind);
    Expect(AddressAt(record, 0) == 0x10 && AddressAt(record, 8) == 0x20 && AddressAt(record, 16) == 0x1000, "the blocks of the pixel stage");
    Expect(ImageAt(record, 0) == 31 && ImageAt(record, 1) == 32 && ImageAt(record, 2) == frame.white, "the textures, white for the third");
    Expect(ImageAt(record, 10) == frame.viewDepth && ImageAt(record, 13) == NORMALS && SamplerAt(record, 10) == frame.nearestSampler, "the depth and the normals");
    Expect(ImageAt(record, 11) == 4 && ImageAt(record, 23) == 5 && ImageAt(record, 12) == 3 && ImageAt(record, 16) == 7, "the light, the shadow and the fog of the screen");

    kind.ways.lights = LightSource::Cells;
    record = PixelRecord(frame, material, kind);
    Expect(ImageAt(record, 11) == frame.black && ImageAt(record, 23) == frame.black && ImageAt(record, 12) == frame.white, "without pictures of the light there is no lamp and no shadow");

    const Bytes vertex = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillDecalVertexRecord(frame, SOME_BLOCKS, to); }, "the vertex record is filled");
    Expect(AddressAt(vertex, 0) == 0x30 && AddressAt(vertex, 32) == 0x80, "the blocks of the vertex stage");
}

struct Wanted {
    ProgramName program;
    std::set<uint32_t> may;
    std::set<uint32_t> must;
};

/// What a record names: blocks from 0, pictures from 100. The samplers are named by all records.
std::set<uint32_t> Named(const Bytes& record, uint32_t black) {
    std::set<uint32_t> named;

    for (uint32_t i = 0; i < 16; i++) {
        named.insert(200 + i);

        if (AddressAt(record, i * sizeof(uint64_t)) != SOME_BLOCKS.unread) {
            named.insert(i);
        }
    }

    for (uint32_t i = 0; i < 64; i++) {
        if (ImageAt(record, i) != black) {
            named.insert(100 + i);
        }
    }

    return named;
}

} // namespace

uint32_t RunDecalChecks() {
    g_failures = 0;
    CheckShape();
    CheckChoice();
    CheckPlaces();
    CheckMesh();
    CheckSurface();
    CheckRecords();
    return g_failures;
}

uint32_t RunDecalFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;

    g_failures = 0;

    const SceneFrame frame = SomeFrame();
    const ModelMaterial material = SomeMaterial(0x4014, 2, ModelBlend::AddedOver);
    std::vector<Wanted> wanted;

    for (uint32_t bits = 0; bits < 4; bits++) {
        DecalKind kind = MakeDecalKind(material, {}, {});
        kind.quality.localLights = true;
        kind.quality.fullLight = bits & 1;
        kind.quality.shadows = bits & 2;
        kind.quality.occlusion = false;
        kind.ways.lights = LightSource::Screen;
        ProgramPair programs;
        ChooseDecalPrograms(kind, programs);
        std::set<uint32_t> must = { 0, 1, 100, 101, 102, 110, 113 };

        if (bits & 2) {
            must.insert(112);
        }

        wanted.push_back({ programs.pixel, Named(PixelRecord(frame, material, kind), frame.black), must });

        if (bits == 0) {
            Bytes record(RECORD_BYTES);
            FillDecalVertexRecord(frame, SOME_BLOCKS, record);
            std::set<uint32_t> may = Named(record, frame.black);
            may.insert({ 300, 301 });
            wanted.push_back({ programs.vertex, may, { 0, 4, 300, 301 } });
        }
    }

    uint32_t checked = 0;
    std::error_code error;

    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
        if (!entry.is_regular_file() || entry.path().filename() != "decal.bls") {
            continue;
        }

        const Bytes bytes = ReadFile(entry.path());
        Container container;

        if (!container.Open(bytes, nullptr)) {
            continue;
        }

        for (const Wanted& one : wanted) {
            if (one.program.stage != container.ProgramStage()) {
                continue;
            }

            std::vector<std::byte> program;
            Translation translation;
            std::string message;
            const bool read = container.Present(one.program.entry) && container.Program(one.program.entry, program, nullptr);
            const bool translated = read && Translate(program, {}, translation, &message) && translation.stage == one.program.stage && translation.readsRecords;
            Expect(translated, "a program of the decals is there, translates for its stage, and reads its record");

            if (!translated) {
                printf("       %s %u: %s\n", StageName(one.program.stage), one.program.entry, message.c_str());
                continue;
            }

            Expect(!validator.Available() || validator.Validate(translation.spirv, message), "a program of the decals is valid once translated");
            const Reads reads = ReadsOf(translation.spirv, one.program.stage);
            const bool within = std::includes(one.may.begin(), one.may.end(), reads.places.begin(), reads.places.end())
                && std::includes(reads.places.begin(), reads.places.end(), one.must.begin(), one.must.end());
            Expect(within, "a program of the decals reads what its record gives");

            if (!within) {
                printf("       %s %u reads:", StageName(one.program.stage), one.program.entry);

                for (const uint32_t place : reads.places) {
                    printf(" %u", place);
                }

                printf("\n");
            }

            checked++;
        }
    }

    Expect(checked == wanted.size(), "every program of the decals is checked once");
    printf("decal programs of the folder: %u checked\n", checked);
    return g_failures;
}

} // namespace ModernProgramsTest
