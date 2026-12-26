#include "engine/graphics/device/modern-programs/Decal.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include "engine/graphics/device/modern-programs/SceneBlocks.h"

namespace ModernPrograms {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// The programs
// ---------------------------------------------------------------------------------------------------------------

constexpr std::string_view CONTAINER = "decal";

/// The entries of the pixel file: a sum of these. The three left out are for a second sheet under the first, for a stronger colour, and for a
/// picture laid along the world on three sides.
constexpr uint32_t PIXEL_SIMPLE_LIGHT = 1;
constexpr uint32_t PIXEL_SHADOW_MASK = 4;
/// Of the vertex file: the box is scaled and moved by two rows of the block. The other one takes a mesh as it is.
constexpr uint32_t VERTEX_BOX = 1;

/// The bits of a shader without a number of the table of effects, as in Model.cpp.
constexpr uint32_t SHADER_BY_NUMBER = 0x8000;
constexpr uint32_t SHADER_SECOND_SET = 0x4000;
constexpr uint32_t SHADER_MIRRORED = 0x88;

/// What the program must do to be the shader of a model.
struct Product {
    /// The textures: one, or two multiplied.
    uint32_t pictures;
    /// The result is doubled, alpha included.
    bool twice;
    /// The alpha is that of the textures. If not it is 1, which these programs give what is opaque alone.
    bool alpha;
};

/// By the number of the combiner (ModelPixelNumber).
std::optional<Product> FindProduct(uint32_t number) {
    switch (number) {
        case 0:
            return Product{ 1, false, false };
        case 1:
            return Product{ 1, false, true };
        case 2:
        case 6:
            return Product{ 2, false, true };
        case 3:
        case 7:
            return Product{ 2, true, true };
        case 4:
            return Product{ 2, true, false };
        case 5:
            return Product{ 2, false, false };
        default:
            return std::nullopt;
    }
}

std::optional<Product> FindProduct(uint16_t shader, uint8_t textureCount, ModelBlend blend) {
    if ((shader & SHADER_BY_NUMBER) || (shader & SHADER_MIRRORED)) {
        return std::nullopt;
    }

    ModelKind kind;
    kind.shader = shader;
    kind.textureCount = textureCount;
    kind.blend = blend;
    const std::optional<Product> product = FindProduct(ModelPixelNumber(kind));
    return product && (product->alpha || blend == ModelBlend::Opaque) ? product : std::nullopt;
}

/// Which set of coordinates lays a texture, and which transform moves it: the last one may have the second.
uint32_t SetOf(uint16_t shader, uint32_t picture, uint32_t pictures) {
    return (shader & SHADER_SECOND_SET) && picture + 1 == pictures ? 1 : 0;
}

// ---------------------------------------------------------------------------------------------------------------
// Places, with more digits than the blocks have
// ---------------------------------------------------------------------------------------------------------------

struct Three {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

Three operator+(const Three& a, const Three& b) {
    return { a.x + b.x, a.y + b.y, a.z + b.z };
}

Three operator-(const Three& a, const Three& b) {
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}

Three operator*(const Three& a, double b) {
    return { a.x * b, a.y * b, a.z * b };
}

double Dot(const Three& a, const Three& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Three Cross(const Three& a, const Three& b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

double Length(const Three& a) {
    return std::sqrt(Dot(a, a));
}

Three Wide(const Vector3& v) {
    return { v.x, v.y, v.z };
}

Vector3 Narrow(const Three& v) {
    return { static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z) };
}

bool IsFinite(const Three& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

/// Three axes and a move: a place is a row to the left of them.
struct Frame3 {
    std::array<Three, 3> axes;
    Three move;
};

Three Turned(const Three& v, const Frame3& by) {
    return by.axes[0] * v.x + by.axes[1] * v.y + by.axes[2] * v.z;
}

Frame3 Wide(const Matrix& matrix) {
    Frame3 wide;

    for (uint32_t row = 0; row < 3; row++) {
        wide.axes[row] = { At(matrix, row, 0), At(matrix, row, 1), At(matrix, row, 2) };
    }

    wide.move = { At(matrix, MATRIX_MOVE_ROW, 0), At(matrix, MATRIX_MOVE_ROW, 1), At(matrix, MATRIX_MOVE_ROW, 2) };
    return wide;
}

Frame3 Through(const Frame3& first, const Frame3& second) {
    Frame3 both;

    for (uint32_t row = 0; row < 3; row++) {
        both.axes[row] = Turned(first.axes[row], second);
    }

    both.move = Turned(first.move, second) + second.move;
    return both;
}

/// The box where the frame sees it.
struct PlacedBox {
    /// From the axes of the box, in units of the model, to view space.
    Frame3 toView;
    /// The way back: number i of a place is the dot of (place - toView.move) with this.
    std::array<Three, 3> back;
    /// The height is that of the sheet and of what it reaches.
    Vector3 size;
    /// The front of the sheet in view space.
    Vector3 front;
};

/// A box thinner than this has no inside.
constexpr double THINNEST = 1.0e-4;

std::optional<PlacedBox> PlaceBox(const SceneFrame& frame, const DecalState& decal, const DecalShape& shape, const ModelPlacement& copy) {
    if (copy.bonesToView) {
        return std::nullopt;
    }

    PlacedBox box;
    box.toView = Through(Through(Wide(shape.toModel), Wide(copy.toGround)), Wide(frame.frame.groundToView));
    const std::array<Three, 3>& axes = box.toView.axes;
    const double volume = Dot(axes[0], Cross(axes[1], axes[2]));
    const double height = Length(axes[2]);

    if (!std::isfinite(volume) || volume == 0.0 || !IsFinite(box.toView.move)) {
        return std::nullopt;
    }

    box.back = { Cross(axes[1], axes[2]) * (1.0 / volume), Cross(axes[2], axes[0]) * (1.0 / volume), Cross(axes[0], axes[1]) * (1.0 / volume) };

    if (!IsFinite(box.back[0]) || !IsFinite(box.back[1]) || !IsFinite(box.back[2])) {
        return std::nullopt;
    }

    // The reach is in yards of the world, the box in those of the model.
    const double reach = decal.reach > 0.0f ? static_cast<double>(decal.reach) : THINNEST;
    box.size = { shape.size.x, shape.size.y, static_cast<float>(shape.size.z + 2.0 * reach / height) };
    box.front = Narrow(axes[2] * (1.0 / height));
    return box.size.x > 0.0f && box.size.y > 0.0f ? std::optional(box) : std::nullopt;
}

/// The row of a block that gives @p along of a place in view space, @p along being in the axes of the box, and adds @p move.
Row RowBack(const PlacedBox& box, const Three& along, double move) {
    const Three row = box.back[0] * along.x + box.back[1] * along.y + box.back[2] * along.z;
    return WithW(Narrow(row), static_cast<float>(move - Dot(row, box.toView.move)));
}

// ---------------------------------------------------------------------------------------------------------------
// The blocks, row by row
// ---------------------------------------------------------------------------------------------------------------

/// Pixel stage, register 1. What is said to be for another form is read by none of the numbers written here, or changes nothing.
struct SheetBlock {
    /// From view space to the box, its middle at 0.
    Row toBox[3];
    /// x not 0: the alpha is taken as it is, and the third texture lies as the first two; 0: the alpha is multiplied with itself.
    Row source;
    /// The middle of a round form.
    Row middle;
    /// x, y, z: which colour of the textures gives red, green and blue.
    Row channels;
    /// y: the width of the edge of another form, which divides; z multiplies the colours, w the alpha.
    Row strength;
    /// y, z, w: 1 / the size of the box.
    Row sizes;
    /// What the product of the textures is multiplied with, alpha included.
    Row factor;
    /// x: how far over the sheet nothing fades yet; y and z: the hole of a round form; w above 0: the place is that of the depth on the
    /// screen, and not that of the surface drawn.
    Row fade;
    /// Two rows a texture: x and y multiply its coordinates, w is added.
    Row pictures[3][2];
    /// The same for the second sheet of the programs that have one.
    Row otherPictures[3][2];
    /// From view space to the coordinates.
    Row toCoordinates[2];
    /// From view space to the world, for what lies along the world.
    Row toWorld[3];
    Row unread0;
    /// y 0: the coordinates are those above, not the world; z: the form; w: its size is counted in shares of the box.
    Row form;
    /// The sides of a form of four, then what lays a picture on three sides.
    Row sides[4];
    Row threeSides[2];
    /// x, y, z: the front in view space; w above 0: what turns away from it loses the decal.
    Row front;
    /// Two curves of the edges of other forms.
    Row curves[2];
    /// How the third texture and the others are bent: 0 not.
    Row bent;
};

static_assert(sizeof(SheetBlock) == DECAL_SHEET_BYTES);
static_assert(offsetof(SheetBlock, sizes) == 7 * ROW_BYTES);
static_assert(offsetof(SheetBlock, pictures) == 10 * ROW_BYTES);
static_assert(offsetof(SheetBlock, toCoordinates) == 22 * ROW_BYTES);
static_assert(offsetof(SheetBlock, form) == 28 * ROW_BYTES);
static_assert(offsetof(SheetBlock, front) == 35 * ROW_BYTES);
static_assert(offsetof(SheetBlock, bent) == 38 * ROW_BYTES);

constexpr float SOURCE_MODEL = 1.0f;
constexpr float FORM_BOX = 1.0f;

/// Vertex stage, register 0.
struct BoxBlock {
    Row unread0;
    /// x: how much of the light is that of a room. Not read once the depth gives the place.
    Row room;
    Row unread1[5];
    Row colour;
    Row unread2;
    Row size;
    Row middle;
    Row unread3;
    /// Applied after the next three.
    Row toView[3];
    Row toGround[3];
};

static_assert(sizeof(BoxBlock) == DECAL_BOX_BYTES);
static_assert(offsetof(BoxBlock, colour) == 7 * ROW_BYTES);
static_assert(offsetof(BoxBlock, size) == 9 * ROW_BYTES);
static_assert(offsetof(BoxBlock, toView) == 12 * ROW_BYTES);

constexpr uint32_t PIXEL_SHEET_REGISTER = 1;
constexpr uint32_t VERTEX_BOX_REGISTER = 0;
/// The normals are read through the sampler of the depth.
constexpr uint32_t VIEW_DEPTH_IMAGE = 10;
constexpr uint32_t VIEW_DEPTH_SAMPLER = 10;
constexpr uint32_t NORMALS_IMAGE = 13;
/// The programs read three textures always.
constexpr uint32_t PICTURES = 3;

/// The textures are brought to linear light before they are multiplied, so the double is too, that of the alpha with it: as in the
/// programs of the models.
constexpr float TWICE = 2.0f;
constexpr float TWICE_LINEAR = 4.5947938f;

// ---------------------------------------------------------------------------------------------------------------
// The coordinates
// ---------------------------------------------------------------------------------------------------------------

/// x' = a x + b y + c, y' = d x + e y + f.
struct Flat {
    double a = 1.0, b = 0.0, c = 0.0;
    double d = 0.0, e = 1.0, f = 0.0;
};

/// @p first, then @p second.
Flat Through(const Flat& first, const Flat& second) {
    return { second.a * first.a + second.b * first.d, second.a * first.b + second.b * first.e, second.a * first.c + second.b * first.f + second.c,
        second.d * first.a + second.e * first.d, second.d * first.b + second.e * first.e, second.d * first.c + second.e * first.f + second.f };
}

std::optional<Flat> Back(const Flat& flat) {
    const double area = flat.a * flat.e - flat.b * flat.d;

    if (area == 0.0 || !std::isfinite(1.0 / area)) {
        return std::nullopt;
    }

    Flat back = { flat.e / area, -flat.b / area, 0.0, -flat.d / area, flat.a / area, 0.0 };
    back.c = -(back.a * flat.c + back.b * flat.f);
    back.f = -(back.d * flat.c + back.e * flat.f);
    return back;
}

Flat Wide(const DecalCoordinates& set) {
    return { set.u[0], set.u[1], set.u[2], set.v[0], set.v[1], set.v[2] };
}

Flat Wide(const ModelTextureTransform& transform) {
    return { transform.rowU.x, transform.rowU.y, transform.move.x, transform.rowV.x, transform.rowV.y, transform.move.y };
}

/// How far a vertex may be from the plane, of the length of the sheet, and from the even picture, of its span.
constexpr double FLATNESS = 1.0e-2;
constexpr double EVENNESS = 1.0e-2;

} // namespace

bool MakeDecalShape(std::span<const DecalVertex> vertices, DecalShape& shape) {
    if (vertices.size() < 3) {
        return false;
    }

    // The widest triangle from the first vertex: the plane.
    const Three first = Wide(vertices[0].place);
    Three far;
    Three wide;
    Three side;
    size_t farAt = 0;
    size_t sideAt = 0;
    Three normals;

    for (size_t i = 0; i < vertices.size(); i++) {
        const Three from = Wide(vertices[i].place) - first;
        normals = normals + Wide(vertices[i].normal);

        if (!IsFinite(from)) {
            return false;
        }

        if (Length(from) > Length(far)) {
            far = from;
            farAt = i;
        }
    }

    for (size_t i = 0; i < vertices.size(); i++) {
        const Three from = Wide(vertices[i].place) - first;
        const Three area = Cross(far, from);

        if (Length(area) > Length(wide)) {
            wide = area;
            side = from;
            sideAt = i;
        }
    }

    const double length = Length(far);

    if (length == 0.0 || Length(wide) < FLATNESS * length * length * 1.0e-2) {
        return false;
    }

    Three up = wide * (1.0 / Length(wide));

    // What gives the share of the two sides in a place of the plane.
    const double area = Dot(wide, wide);
    const Three farShare = Cross(side, wide) * (1.0 / area);
    const Three sideShare = Cross(wide, far) * (1.0 / area);
    std::array<std::array<Three, 2>, 2> slopes;
    std::array<bool, 2> isLaid = {};

    for (uint32_t set = 0; set < 2; set++) {
        const auto at = [&](size_t i, uint32_t axis) { const Vector2& c = vertices[i].coordinates[set]; return static_cast<double>(axis ? c.y : c.x); };

        for (uint32_t axis = 0; axis < 2; axis++) {
            const Three slope = farShare * (at(farAt, axis) - at(0, axis)) + sideShare * (at(sideAt, axis) - at(0, axis));
            double span = 0.0;
            double off = 0.0;

            for (size_t i = 0; i < vertices.size(); i++) {
                const Three from = Wide(vertices[i].place) - first;

                if (std::abs(Dot(from, up)) > FLATNESS * length) {
                    return false;
                }

                span = std::max(span, std::abs(at(i, axis) - at(0, axis)));
                off = std::max(off, std::abs(at(0, axis) + Dot(slope, from) - at(i, axis)));
            }

            if (!IsFinite(slope) || !(off <= EVENNESS * span)) {
                return false;
            }

            slopes[set][axis] = slope;
        }

        isLaid[set] = Length(Cross(slopes[set][0], slopes[set][1])) > 0.0;
    }

    if (!isLaid[0] && !isLaid[1]) {
        return false;
    }

    if (Dot(up, normals) < 0.0) {
        up = up * -1.0;
    }

    const Three slope = slopes[isLaid[0] ? 0 : 1][0];
    const Three right = slope * (1.0 / Length(slope));
    const std::array<Three, 3> axes = { right, Cross(up, right), up };
    std::array<double, 3> low = {};
    std::array<double, 3> high = {};

    for (const DecalVertex& vertex : vertices) {
        for (uint32_t axis = 0; axis < 3; axis++) {
            const double along = Dot(Wide(vertex.place) - first, axes[axis]);
            low[axis] = std::min(low[axis], along);
            high[axis] = std::max(high[axis], along);
        }
    }

    const Three fromFirst = axes[0] * ((low[0] + high[0]) * 0.5) + axes[1] * ((low[1] + high[1]) * 0.5) + axes[2] * ((low[2] + high[2]) * 0.5);
    const Three middle = first + fromFirst;

    for (uint32_t row = 0; row < MATRIX_SIDE; row++) {
        const Vector3 numbers = Narrow(row < 3 ? axes[row] : middle);
        shape.toModel.m[row * MATRIX_SIDE + 0] = numbers.x;
        shape.toModel.m[row * MATRIX_SIDE + 1] = numbers.y;
        shape.toModel.m[row * MATRIX_SIDE + 2] = numbers.z;
        shape.toModel.m[row * MATRIX_SIDE + 3] = row < 3 ? 0.0f : 1.0f;
    }

    shape.size = Narrow({ high[0] - low[0], high[1] - low[1], high[2] - low[2] });

    for (uint32_t set = 0; set < 2; set++) {
        for (uint32_t axis = 0; axis < 2; axis++) {
            const Vector2& start = vertices[0].coordinates[set];
            const Three& along = slopes[set][axis];
            std::array<float, 3>& row = axis ? shape.coordinates[set].v : shape.coordinates[set].u;
            row = { static_cast<float>(Dot(along, axes[0])), static_cast<float>(Dot(along, axes[1])), static_cast<float>((axis ? start.y : start.x) + Dot(along, fromFirst)) };
        }
    }

    return true;
}

DecalKind MakeDecalKind(const ModelMaterial& material, const ModelQuality& quality, const SceneWays& ways) {
    DecalKind kind;
    kind.shader = material.shader;
    kind.textureCount = material.textureCount;
    kind.blend = material.blend;
    kind.unlit = material.unlit;
    kind.quality = quality;
    kind.ways = ways;
    return kind;
}

DecalChoice ChooseDecalPrograms(const DecalKind& kind, ProgramPair& programs) {
    programs = {};

    if (!kind.projectedTextures) {
        return DecalChoice::Off;
    }

    if (kind.textureCount == 0 || kind.blend > ModelBlend::AddedOver) {
        return DecalChoice::Refused;
    }

    if (!FindProduct(kind.shader, kind.textureCount, kind.blend)) {
        return DecalChoice::Shader;
    }

    const bool readsMask = kind.ways.lights == LightSource::Screen && (kind.quality.shadows || kind.quality.occlusion);
    programs.vertex = { CONTAINER, VERTEX_BOX, Stage::Vertex };
    programs.pixel = { CONTAINER, (kind.quality.fullLight || kind.unlit ? 0 : PIXEL_SIMPLE_LIGHT) + (readsMask ? PIXEL_SHADOW_MASK : 0), Stage::Pixel };
    return DecalChoice::Chosen;
}

std::span<const DecalBoxVertex, DECAL_BOX_VERTICES> DecalBoxVertices() {
    // Corner i has its first axis from the bit 1 of i, its second from the bit 2, its third from the bit 4.
    static constexpr std::array<DecalBoxVertex, DECAL_BOX_VERTICES> VERTICES = [] {
        std::array<DecalBoxVertex, DECAL_BOX_VERTICES> vertices = {};

        for (uint32_t i = 0; i < DECAL_BOX_VERTICES; i++) {
            vertices[i] = { { i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 4 ? 0.5f : -0.5f }, { 0.0f, 0.0f, 1.0f } };
        }

        return vertices;
    }();
    return VERTICES;
}

std::span<const uint16_t, DECAL_BOX_INDICES> DecalBoxIndices() {
    static constexpr std::array<uint16_t, DECAL_BOX_INDICES> INDICES = {
        0, 4, 6, 0, 6, 2, // -x
        1, 3, 7, 1, 7, 5, // +x
        0, 1, 5, 0, 5, 4, // -y
        2, 6, 7, 2, 7, 3, // +y
        0, 2, 3, 0, 3, 1, // -z
        4, 5, 7, 4, 7, 6, // +z
    };
    return INDICES;
}

bool FillDecalSurface(const SceneFrame& frame, const ModelMaterial& material, const ModelState& state, const DecalState& decal, const ModelQuality& quality, const ModelPlacement& copy, std::span<std::byte> to) {
    struct Block {
        SurfaceBlock surface;
        std::byte light[MODEL_COPY_LIGHT_BYTES];
    } block;

    static_assert(sizeof(Block) == DECAL_SURFACE_BYTES);

    if (to.size() < sizeof(block) || !FillModelSurface(frame, material, state, quality, { &copy, 1 }, std::as_writable_bytes(std::span(&block, 1)))) {
        return false;
    }

    // A model reads the grid by what its batch is. Here it is where the decal stands in the frame that counts; what leads to white by
    // the list of fogs does without the grid either way.
    const bool leadsByList = (material.blend == ModelBlend::Multiplied || material.blend == ModelBlend::MultipliedTwice) && block.surface.fogUse.x == FOG_MIXES;
    block.surface.grid.w = decal.afterScreenFog && quality.fogGrid && !leadsByList ? SWITCH_ON : 0.0f;
    return Give(block, to);
}

bool FillDecalSheet(const SceneFrame& frame, const ModelMaterial& material, const ModelState& state, const DecalState& decal, const DecalShape& shape, const ModelPlacement& copy, std::span<std::byte> to) {
    const std::optional<Product> product = FindProduct(material.shader, material.textureCount, material.blend);
    const std::optional<PlacedBox> box = PlaceBox(frame, decal, shape, copy);

    if (!product || !box) {
        return false;
    }

    SheetBlock block;
    block.toBox[0] = RowBack(*box, { 1.0, 0.0, 0.0 }, 0.0);
    block.toBox[1] = RowBack(*box, { 0.0, 1.0, 0.0 }, 0.0);
    block.toBox[2] = RowBack(*box, { 0.0, 0.0, 1.0 }, 0.0);
    block.source.x = SOURCE_MODEL;
    block.channels = { 0.0f, 1.0f, 2.0f, 0.0f };
    block.strength = { 0.0f, 1.0f, 1.0f, 1.0f };
    block.sizes = { 0.0f, 1.0f / box->size.x, 1.0f / box->size.y, 1.0f / box->size.z };
    const float factor = !product->twice ? 1.0f : frame.frame.light.linear ? TWICE_LINEAR : TWICE;
    block.factor = { factor, factor, factor, factor };
    block.fade = { 0.0f, 1.0f, 0.0f, SWITCH_ON };

    // The level of detail of all textures comes from one set of coordinates: that of the first one. The second goes through it.
    const Flat base = Wide(shape.coordinates[SetOf(material.shader, 0, product->pictures)]);
    const std::optional<Flat> back = Back(base);

    if (!back) {
        return false;
    }

    for (uint32_t i = 0; i < PICTURES; i++) {
        Flat laid;

        if (i < product->pictures) {
            const uint32_t set = SetOf(material.shader, i, product->pictures);
            const bool sameSet = set == SetOf(material.shader, 0, product->pictures);
            laid = Through(sameSet ? Flat() : Through(*back, Wide(shape.coordinates[set])), Wide(state.transforms[set]));
        }

        block.pictures[i][0] = { static_cast<float>(laid.a), static_cast<float>(laid.b), 0.0f, static_cast<float>(laid.c) };
        block.pictures[i][1] = { static_cast<float>(laid.d), static_cast<float>(laid.e), 0.0f, static_cast<float>(laid.f) };
    }

    block.toCoordinates[0] = RowBack(*box, { base.a, base.b, 0.0 }, base.c);
    block.toCoordinates[1] = RowBack(*box, { base.d, base.e, 0.0 }, base.f);
    block.form = { 0.0f, 0.0f, FORM_BOX, 0.0f };
    block.front = WithW(box->front, decal.cutByNormal ? SWITCH_ON : 0.0f);
    return Give(block, to);
}

bool FillDecalBox(const SceneFrame& frame, const ModelState& state, const DecalState& decal, const DecalShape& shape, const ModelPlacement& copy, std::span<std::byte> to) {
    const std::optional<PlacedBox> box = PlaceBox(frame, decal, shape, copy);

    if (!box) {
        return false;
    }

    BoxBlock block;
    block.room.x = state.inRoom ? 1.0f : 0.0f;
    block.colour = WithW(state.colour, state.alpha);
    block.size = WithW(box->size, 0.0f);

    // The two matrices are one here: the box goes to view space at once, with the digits of the difference.
    const Frame3& view = box->toView;
    block.toView[0] = { static_cast<float>(view.axes[0].x), static_cast<float>(view.axes[1].x), static_cast<float>(view.axes[2].x), static_cast<float>(view.move.x) };
    block.toView[1] = { static_cast<float>(view.axes[0].y), static_cast<float>(view.axes[1].y), static_cast<float>(view.axes[2].y), static_cast<float>(view.move.y) };
    block.toView[2] = { static_cast<float>(view.axes[0].z), static_cast<float>(view.axes[1].z), static_cast<float>(view.axes[2].z), static_cast<float>(view.move.z) };

    for (uint32_t row = 0; row < 3; row++) {
        block.toGround[row] = BlockRow(Matrix(), row);
    }

    return Give(block, to);
}

bool FillDecalPixelRecord(const SceneFrame& frame, const ModelMaterial& material, const DecalKind& kind, uint32_t normals, const DecalBlocks& blocks, std::span<std::byte> to) {
    const std::optional<Product> product = FindProduct(material.shader, material.textureCount, material.blend);

    if (!product) {
        return false;
    }

    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);
    record.blocks[PIXEL_SURFACE_REGISTER] = blocks.surface;
    record.blocks[PIXEL_SHEET_REGISTER] = blocks.sheet;
    record.blocks[PIXEL_SCENE_REGISTER] = blocks.scene;
    record.blocks[PIXEL_SCREEN_REGISTER] = blocks.screen;
    record.blocks[PIXEL_EXTRA_LIGHT_REGISTER] = blocks.extraLight;
    record.blocks[PIXEL_LIGHT_REGISTER] = blocks.light;

    for (uint32_t i = 0; i < PICTURES; i++) {
        if (i < product->pictures && i < material.textureCount && material.pictures[i] != MODEL_NO_PICTURE) {
            record.images[i] = material.pictures[i];
            record.samplers[i] = PictureSampler(frame, material.clampU[i], material.clampV[i]);
        } else if (i > 0) {
            // What multiplies and changes nothing: the third one always.
            record.images[i] = i < product->pictures && product->twice ? frame.greyTwice : frame.white;
        } else if (material.blend == ModelBlend::Multiplied) {
            record.images[i] = frame.white;
        } else if (material.blend == ModelBlend::MultipliedTwice || material.blend == ModelBlend::Opaque) {
            record.images[i] = frame.grey;
        }
    }

    const bool onScreen = kind.ways.lights == LightSource::Screen;
    record.images[LIGHT0_IMAGE] = onScreen && kind.quality.localLights ? frame.frame.light0 : frame.black;
    record.images[LIGHT1_IMAGE] = onScreen && kind.quality.localLights ? frame.frame.light1 : frame.black;
    record.images[SHADOW_MASK_IMAGE] = onScreen ? frame.frame.shadowMask : frame.white;
    record.images[FOG_GRID_IMAGE] = frame.frame.fogGrid;
    record.images[VIEW_DEPTH_IMAGE] = frame.viewDepth;
    record.images[NORMALS_IMAGE] = normals;
    record.samplers[VIEW_DEPTH_SAMPLER] = frame.nearestSampler;
    return Give(record, to);
}

bool FillDecalVertexRecord(const SceneFrame& frame, const DecalBlocks& blocks, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);
    record.blocks[VERTEX_BOX_REGISTER] = blocks.box;
    record.blocks[VERTEX_PROJECTION_REGISTER] = blocks.projection;
    return Give(record, to);
}

} // namespace ModernPrograms
