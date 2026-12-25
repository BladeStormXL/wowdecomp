#include "engine/graphics/device/modern-programs/SunMaps.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include "engine/graphics/device/modern-programs/SceneBlocks.h"

namespace ModernPrograms {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// What the readers of a map do around a place, as their programs have it
// ---------------------------------------------------------------------------------------------------------------

/// A place is moved along its normal before it is looked up: by this, plus this share of its distance along the view.
constexpr double NORMAL_MOVE = 0.1;
constexpr double NORMAL_MOVE_BY_DEPTH = 0.01;
/// How far from a place the points are read, in texels: the five points are one texel away on both axes; the 32 are in a
/// disc of one texel that the program spreads by 4 / (the number of the map + 1).
constexpr double FIVE_POINTS_REACH = 1.41421356;
constexpr double SOFT_POINTS_SPREAD = 4.0;
/// How wide they make the edge of a straight shadow, 10 to 90 percent of it, in texels of the map: the mean over all the ways
/// the edge can lie in the map, with the filter and the stairs of the map. Computed with the points of FillShadowMask.
constexpr double FIVE_POINTS_EDGE = 2.68;
constexpr std::array<double, MAX_SHADOW_MAPS> SOFT_POINTS_EDGE = { 5.48, 2.85, 2.04, 1.68 };
/// The batches that read the maps themselves go this far from a place, in texels, and do not move along the normal.
constexpr double DIRECT_POINTS_REACH = 1.41421356;
/// The filter reads half a texel further, and the square stands on a grid of whole texels.
constexpr double FILTER_REACH = 0.5;
constexpr double GRID_STEP = 1.0;
/// The last map fades within this share of its side from each edge, and of its depths from both ends.
constexpr double FADE_SHARE = 0.1;
/// Two maps are mixed from this share of the split of the nearer one on.
constexpr float BLEND_FROM = 0.95f;

/// The tangents of a view are held between these.
constexpr double NARROWEST_TANGENT = 1.0 / 1024.0;
constexpr double WIDEST_TANGENT = 1024.0;
/// Above this, the sun is taken as straight above or below, and the squares are laid along another axis of the world.
constexpr double STEEP_SUN = 0.9;
constexpr double SHORTEST_SUN = 1.0e-6;
/// A split is at least this much past the one before.
constexpr float SPLIT_STEP = 1.0e-3f;
/// What a map may lack of a margin and still be said to cover, in the units of the map, -1 to 1: the rounding of floats.
constexpr double COVER_SLACK = 1.0e-4;

struct Vector {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

Vector Of(const Vector3& v) {
    return { v.x, v.y, v.z };
}

Vector3 Of(const Vector& v) {
    return { static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z) };
}

double Dot(const Vector& a, const Vector& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vector Cross(const Vector& a, const Vector& b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

Vector Scaled(const Vector& v, double by) {
    return { v.x * by, v.y * by, v.z * by };
}

Vector Sum(const Vector& a, const Vector& b) {
    return { a.x + b.x, a.y + b.y, a.z + b.z };
}

bool IsFinite(const Matrix& matrix) {
    return std::all_of(matrix.m.begin(), matrix.m.end(), [](float number) { return std::isfinite(number); });
}

bool IsFinite(const Vector3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

/// A view as the plan needs it: its three axes and the eye in ground space, the tangents.
struct Eye {
    std::array<Vector, 3> axes;
    Vector place;
    double tangentAcross = 1.0;
    double tangentUp = 1.0;
};

bool MakeEye(const Matrix& groundToView, const PassView& view, Eye& eye) {
    if (!IsFinite(groundToView) || !std::isfinite(view.tangentAcross) || !std::isfinite(view.tangentUp) || view.tangentAcross <= 0.0f || view.tangentUp <= 0.0f) {
        return false;
    }

    // The view turns and moves: its axes are its columns, and the eye is what its move takes back.
    for (uint32_t i = 0; i < 3; i++) {
        eye.axes[i] = { At(groundToView, 0, i), At(groundToView, 1, i), At(groundToView, 2, i) };
    }

    eye.place = {};

    for (uint32_t i = 0; i < 3; i++) {
        eye.place = Sum(eye.place, Scaled(eye.axes[i], -static_cast<double>(At(groundToView, MATRIX_MOVE_ROW, i))));
    }

    eye.tangentAcross = std::clamp(static_cast<double>(view.tangentAcross), NARROWEST_TANGENT, WIDEST_TANGENT);
    eye.tangentUp = std::clamp(static_cast<double>(view.tangentUp), NARROWEST_TANGENT, WIDEST_TANGENT);
    return true;
}

/// A place of view space in ground space.
Vector ToGround(const Eye& eye, const Vector& inView) {
    return Sum(eye.place, Sum(Scaled(eye.axes[0], inView.x), Sum(Scaled(eye.axes[1], inView.y), Scaled(eye.axes[2], inView.z))));
}

uint32_t MapCount(const PassSettings& settings) {
    return std::min(settings.shadowMaps, MAX_SHADOW_MAPS);
}

uint32_t MapSize(const PassSettings& settings) {
    return std::clamp(settings.shadowTextureSize, SMALLEST_SHADOW_MAP, LARGEST_SHADOW_MAP);
}

/// How far the readers of map @p index go from a place, in texels.
double PointsReach(const PassSettings& settings, uint32_t index) {
    const double points = settings.shadowSoft ? std::max(SOFT_POINTS_SPREAD / (index + 1.0), FIVE_POINTS_REACH) : FIVE_POINTS_REACH;
    return points + FILTER_REACH;
}

/// The slope bias of the draws into a map: the texels its readers go from a place, less those the move along the normal
/// clears for the readers that have it.
double SlopeBias(const PassSettings& settings, uint32_t index, double texel) {
    const double cleared = texel > 0.0 ? NORMAL_MOVE / texel : 0.0;
    return std::max(DIRECT_POINTS_REACH + FILTER_REACH, PointsReach(settings, index) - cleared);
}

/// The width of the edge the mask gives a shadow in map @p index, in texels.
double EdgeTexels(const PassSettings& settings, uint32_t index) {
    return settings.shadowSoft ? SOFT_POINTS_EDGE[index] : FIVE_POINTS_EDGE;
}

/// The least half side with which map @p index gives an edge as wide as asked. 0: any.
double EdgeHalfSide(const PassSettings& settings, const SunMapValues& values, uint32_t index, uint32_t size) {
    if (!settings.shadowSoft) {
        return 0.0;
    }

    return std::clamp(values.softEdge, 0.0f, LARGEST_SOFT_EDGE) / EdgeTexels(settings, index) * size * 0.5;
}

/// How far a place is moved along its normal, at most, up to this distance along the view.
double NormalReach(double farthest) {
    return NORMAL_MOVE + NORMAL_MOVE_BY_DEPTH * farthest;
}

/// The share of the side and of the depths in which the readers of a map give its whole shadow.
double WholeShare(uint32_t index, uint32_t count) {
    return index + 1 == count ? 1.0 - 2.0 * FADE_SHARE : 1.0;
}

/// The splits of @p count maps.
bool MakeSplits(const SunMapValues& values, uint32_t count, std::array<float, MAX_SHADOW_MAPS>& splits) {
    float before = 0.0f;

    for (const float split : values.splits) {
        if (!std::isfinite(split) || split < before + SPLIT_STEP) {
            return false;
        }

        before = split;
    }

    const float first = values.splits.front();
    const float last = values.splits.back();

    if (count == MAX_SHADOW_MAPS) {
        splits = values.splits;
    } else if (count == 1) {
        splits[0] = values.splits[1];
    } else {
        for (uint32_t i = 0; i < count; i++) {
            splits[i] = i + 1 == count ? last : first * std::pow(last / first, static_cast<float>(i) / static_cast<float>(count - 1));
        }
    }

    return true;
}

/// Sets what turns and scales of row @p to of a matrix, and what moves.
void SetRow(Matrix& matrix, uint32_t to, const Vector& turn, double move) {
    matrix.m[0 * MATRIX_SIDE + to] = static_cast<float>(turn.x);
    matrix.m[1 * MATRIX_SIDE + to] = static_cast<float>(turn.y);
    matrix.m[2 * MATRIX_SIDE + to] = static_cast<float>(turn.z);
    matrix.m[MATRIX_MOVE_ROW * MATRIX_SIDE + to] = static_cast<float>(move);
}

Vector TurnOf(const Matrix& matrix, uint32_t row) {
    return { At(matrix, 0, row), At(matrix, 1, row), At(matrix, 2, row) };
}

/// A matrix from ground space as one from view space.
Matrix FromView(const Eye& eye, const Matrix& fromGround) {
    Matrix fromView;

    for (uint32_t row = 0; row < 3; row++) {
        const Vector turn = TurnOf(fromGround, row);
        SetRow(fromView, row, { Dot(eye.axes[0], turn), Dot(eye.axes[1], turn), Dot(eye.axes[2], turn) }, Dot(eye.place, turn) + At(fromGround, MATRIX_MOVE_ROW, row));
    }

    return fromView;
}

bool Covers(const Eye& eye, const PassSettings& settings, const Matrix& groundToMap, uint32_t index, uint32_t count, float nearest, float farthest) {
    if (!IsFinite(groundToMap) || !std::isfinite(nearest) || !std::isfinite(farthest) || nearest < 0.0f || farthest < nearest) {
        return false;
    }

    const std::array<Vector, 3> turns = { TurnOf(groundToMap, 0), TurnOf(groundToMap, 1), TurnOf(groundToMap, 2) };
    const std::array<double, 3> scales = { std::sqrt(Dot(turns[0], turns[0])), std::sqrt(Dot(turns[1], turns[1])), std::sqrt(Dot(turns[2], turns[2])) };

    if (scales[0] <= 0.0 || scales[1] <= 0.0 || scales[2] <= 0.0) {
        return false;
    }

    const double normal = NormalReach(farthest);
    const double whole = WholeShare(index, count);
    const double points = 2.0 * (PointsReach(settings, index) + GRID_STEP) / MapSize(settings);
    // The depths go from 0 to 1, the sides from -1 to 1.
    const double lowDepth = (1.0 - whole) * 0.5 + normal * scales[2] - COVER_SLACK;
    const double highDepth = 1.0 - (1.0 - whole) * 0.5 - normal * scales[2] + COVER_SLACK;

    for (const float depth : { nearest, farthest }) {
        for (const double across : { -1.0, 1.0 }) {
            for (const double up : { -1.0, 1.0 }) {
                const Vector corner = ToGround(eye, { across * eye.tangentAcross * depth, up * eye.tangentUp * depth, depth });

                for (uint32_t side = 0; side < 2; side++) {
                    const double at = Dot(corner, turns[side]) + At(groundToMap, MATRIX_MOVE_ROW, side);

                    if (std::abs(at) > whole - points - normal * scales[side] + COVER_SLACK) {
                        return false;
                    }
                }

                const double held = Dot(corner, turns[2]) + At(groundToMap, MATRIX_MOVE_ROW, 2);

                if (held < lowDepth || held > highDepth) {
                    return false;
                }
            }
        }
    }

    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The programs and their blocks
// ---------------------------------------------------------------------------------------------------------------

constexpr std::string_view CASTER_VERTEX = "shadowmap";
constexpr std::string_view CASTER_PIXEL = "shadowmapsl";

/// What is added to the entry of the vertex program, and of the pixel program.
constexpr uint32_t ENTRY_NUMBERED = 1;
constexpr uint32_t ENTRY_COORDINATES = 4;
constexpr uint32_t ENTRY_COPIES = 8;
constexpr uint32_t ENTRY_ONE_BONE = 16;
constexpr uint32_t ENTRY_FOUR_BONES = 32;
constexpr uint32_t ENTRY_CUT = 1;
constexpr uint32_t ENTRY_FADE = 2;

constexpr uint32_t CASTER_PLACES_REGISTER = 0;
constexpr uint32_t CASTER_FADE_REGISTER = 1;
constexpr uint32_t CASTER_PICTURE = 0;
constexpr uint32_t CASTER_SAMPLER = 0;

/// Vertex stage, register 0: this, then the matrices of the copies, three rows each.
struct CasterStart {
    /// From the space of the vertices to ground space. The programs that take their placements from a buffer apply it after
    /// the placement.
    Row toGround[3];
    /// From ground space to the axes of the map, in the units of ground space.
    Row toSun[3];
    /// From there to the map.
    Row toMap[4];
    Row unread;
    /// x: how many matrices a copy has.
    Words matrices;
};

static_assert(sizeof(CasterStart) == SUN_CASTER_START_BYTES);
static_assert(sizeof(CasterStart) == SUN_CASTER_HEADER_ROWS * ROW_BYTES);
static_assert(offsetof(CasterStart, matrices) == SUN_CASTER_MATRICES_ROW * ROW_BYTES);
static_assert(SUN_CASTER_PLACES_REGISTER == CASTER_PLACES_REGISTER);
static_assert(sizeof(ModelBone) == SUN_CASTER_MATRIX_BYTES);
static_assert((4096 - SUN_CASTER_HEADER_ROWS) / 3 == SUN_CASTER_MAX_MATRICES);

bool HasBones(SunCasterPlaces places) {
    return places == SunCasterPlaces::CopiesOneBone || places == SunCasterPlaces::CopiesFourBones;
}

bool HasCopies(SunCasterPlaces places) {
    return places == SunCasterPlaces::Copies || HasBones(places);
}

/// The first three rows of a matrix as a block has them.
ModelBone RowsOf(const Matrix& matrix) {
    ModelBone rows;

    for (uint32_t row = 0; row < 3; row++) {
        for (uint32_t i = 0; i < MATRIX_SIDE; i++) {
            rows.rows[row * MATRIX_SIDE + i] = At(matrix, i, row);
        }
    }

    return rows;
}

bool MakeCasterStart(const SunMap& map, const Matrix& toGround, uint32_t matrices, CasterStart& start) {
    if (!IsFinite(map.groundToMap) || !IsFinite(toGround)) {
        return false;
    }

    std::memcpy(start.toGround, RowsOf(toGround).rows.data(), sizeof(start.toGround));

    // The map turns, then scales: the programs want the two apart, and hand the place between them to the pixels.
    for (uint32_t row = 0; row < 3; row++) {
        const Vector turn = TurnOf(map.groundToMap, row);
        const double scale = std::sqrt(Dot(turn, turn));

        if (scale <= 0.0) {
            return false;
        }

        const double move = At(map.groundToMap, MATRIX_MOVE_ROW, row);
        start.toSun[row] = { static_cast<float>(turn.x / scale), static_cast<float>(turn.y / scale), static_cast<float>(turn.z / scale), static_cast<float>(move / scale) };
        start.toMap[row] = {};
        (row == 0 ? start.toMap[row].x : row == 1 ? start.toMap[row].y : start.toMap[row].z) = static_cast<float>(scale);
    }

    start.toMap[3] = { 0.0f, 0.0f, 0.0f, 1.0f };
    start.matrices.x = matrices;
    return true;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// The picture
// ---------------------------------------------------------------------------------------------------------------

bool DescribeSunMaps(const PassSettings& settings, SunMapPicture& picture) {
    picture = {};

    if (MapCount(settings) == 0) {
        return false;
    }

    picture.size = MapSize(settings);
    picture.layers = MapCount(settings);
    picture.format = settings.shadowDepth16 ? SunMapFormat::Depth16 : SunMapFormat::Depth32;
    picture.bytes = static_cast<uint64_t>(picture.size) * picture.size * picture.layers * (settings.shadowDepth16 ? 2 : 4);
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The plan
// ---------------------------------------------------------------------------------------------------------------

float SunMapNearest(const PassSettings& settings, uint32_t index, float splitBefore) {
    if (index == 0) {
        return 0.0f;
    }

    return settings.shadowBlendCascades ? splitBefore * BLEND_FROM : splitBefore;
}

bool SunMapCovers(const SceneFrame& frame, const PassView& view, const PassSettings& settings, const Matrix& groundToMap, uint32_t index, uint32_t count,
    float nearest, float farthest) {
    Eye eye;
    return index < count && count <= MAX_SHADOW_MAPS && MakeEye(frame.frame.groundToView, view, eye) && Covers(eye, settings, groundToMap, index, count, nearest, farthest);
}

bool PlanSunMaps(const SceneFrame& frame, const PassView& view, const PassSettings& settings, const SunMapValues& values, std::span<const OwnSunMap> own,
    SunMaps& maps) {
    maps = {};

    const uint32_t count = MapCount(settings);
    const uint32_t size = MapSize(settings);
    const Vector sun = Of(frame.frame.light.sunDirection);
    const double sunLength = std::sqrt(Dot(sun, sun));
    Eye eye;
    std::array<float, MAX_SHADOW_MAPS> splits = {};

    if (count == 0 || !IsFinite(frame.frame.light.sunDirection) || !IsFinite(frame.frame.origin) || !(sunLength > SHORTEST_SUN) || !std::isfinite(values.casterReach) || !std::isfinite(values.softEdge)
        || !MakeEye(frame.frame.groundToView, view, eye) || !MakeSplits(values, count, splits)) {
        return false;
    }

    // The axes of the maps: along the sun, and two across that do not turn while the sun is far from straight above.
    const Vector along = Scaled(sun, 1.0 / sunLength);
    const Vector other = std::abs(along.z) > STEEP_SUN ? Vector{ 1.0, 0.0, 0.0 } : Vector{ 0.0, 0.0, 1.0 };
    const Vector crossed = Cross(other, along);
    const Vector across = Scaled(crossed, 1.0 / std::sqrt(Dot(crossed, crossed)));
    const Vector down = Cross(along, across);
    const Vector origin = Of(frame.frame.origin);
    const double reach = std::max(static_cast<double>(values.casterReach), 0.0);
    const double corner = eye.tangentAcross * eye.tangentAcross + eye.tangentUp * eye.tangentUp;
    float before = 0.0f;

    for (uint32_t i = 0; i < count; i++) {
        SunMap& map = maps.maps[i];
        const bool given = i < own.size() && own[i].given;

        map.nearest = SunMapNearest(settings, i, before);

        if (given) {
            if (!std::isfinite(own[i].farthest) || !IsFinite(own[i].groundToMap)) {
                maps = {};
                return false;
            }

            map.farthest = std::max(own[i].farthest, before + SPLIT_STEP);
            map.groundToMap = own[i].groundToMap;
            map.viewToMap = FromView(eye, map.groundToMap);
            map.given = true;
            map.covers = own[i].size == size && Covers(eye, settings, map.groundToMap, i, count, map.nearest, map.farthest);

            const double acrossScale = std::sqrt(Dot(TurnOf(map.groundToMap, 0), TurnOf(map.groundToMap, 0)));
            const double depthScale = std::sqrt(Dot(TurnOf(map.groundToMap, 2), TurnOf(map.groundToMap, 2)));
            map.halfSide = acrossScale > 0.0 ? static_cast<float>(1.0 / acrossScale) : 0.0f;
            map.texel = 2.0f * map.halfSide / static_cast<float>(size);
            map.depthRange = depthScale > 0.0 ? static_cast<float>(1.0 / depthScale) : 0.0f;
            map.slopeBias = static_cast<float>(SlopeBias(settings, i, map.texel));
        } else {
            map.farthest = std::max(splits[i], before + SPLIT_STEP);

            // The ball around the part of the view between the two distances: its middle is on the axis of the view, as far
            // from the far corners as from the near ones, or at the far end when the view is wide.
            const double nearest = map.nearest;
            const double farthest = map.farthest;
            const double middle = std::min(farthest, (nearest + farthest) * 0.5 * (1.0 + corner));
            const double ball = std::sqrt((farthest - middle) * (farthest - middle) + farthest * farthest * corner) + NormalReach(farthest);
            const double whole = WholeShare(i, count);
            const double half = std::max(ball / (whole - 2.0 * (PointsReach(settings, i) + GRID_STEP) / size), EdgeHalfSide(settings, values, i, size));
            const double texel = 2.0 * half / size;

            // Where the middle of the ball falls between two lines of the grid. The grid lies on the world, counted from a
            // point on wide steps near the ball, so that a sun that turns moves it little.
            const std::array<Vector, 2> sides = { across, down };
            const double step = texel * SUN_GRID_ANCHOR_TEXELS;
            const Vector inWorldMiddle = Sum(Sum(origin, eye.place), Scaled(eye.axes[2], middle));
            const Vector fromAnchor = { inWorldMiddle.x - std::round(inWorldMiddle.x / step) * step, inWorldMiddle.y - std::round(inWorldMiddle.y / step) * step,
                inWorldMiddle.z - std::round(inWorldMiddle.z / step) * step };
            std::array<double, 2> past = {};

            for (uint32_t side = 0; side < 2; side++) {
                const double inWorld = Dot(sides[side], fromAnchor);
                past[side] = values.snap ? inWorld - std::floor(inWorld / texel) * texel : 0.0;
            }

            // Along the sun: what casts before the ball, the ball, and for the last map the tenths where it fades.
            double range = 2.0 * ball + reach;
            double start = reach;

            if (whole < 1.0) {
                if (reach >= ball * 0.25) {
                    range = (2.0 * ball + reach) / (1.0 - FADE_SHARE);
                } else {
                    range = 2.0 * ball / whole;
                    start = range * FADE_SHARE;
                }
            }

            // From view space the middle of the ball is on the axis: no number here grows with the place of the eye.
            const double alongView = middle * Dot(along, eye.axes[2]);

            for (uint32_t side = 0; side < 2; side++) {
                const Vector inView = { Dot(sides[side], eye.axes[0]), Dot(sides[side], eye.axes[1]), Dot(sides[side], eye.axes[2]) };
                const double fromEye = past[side] - middle * inView.z;
                SetRow(map.viewToMap, side, Scaled(inView, 1.0 / half), fromEye / half);
                SetRow(map.groundToMap, side, Scaled(sides[side], 1.0 / half), (fromEye - Dot(sides[side], eye.place)) / half);
            }

            const Vector alongInView = { Dot(along, eye.axes[0]), Dot(along, eye.axes[1]), Dot(along, eye.axes[2]) };
            const double depthFromEye = ball + start - alongView;
            SetRow(map.viewToMap, 2, Scaled(alongInView, 1.0 / range), depthFromEye / range);
            SetRow(map.groundToMap, 2, Scaled(along, 1.0 / range), (depthFromEye - Dot(along, eye.place)) / range);

            const Vector centre = ToGround(eye, { 0.0, 0.0, middle });
            map.start = Of(Sum(centre, Sum(Scaled(across, -past[0]), Sum(Scaled(down, -past[1]), Scaled(along, -(ball + start))))));
            map.halfSide = static_cast<float>(half);
            map.texel = static_cast<float>(texel);
            map.depthRange = static_cast<float>(range);
            map.slopeBias = static_cast<float>(SlopeBias(settings, i, texel));
            map.covers = true;
        }

        map.edge = static_cast<float>(EdgeTexels(settings, i) * map.texel);
        before = map.farthest;

        SunShadows::Map& read = maps.shadows.maps[i];
        read.toMap = map.groundToMap;
        read.farthest = map.farthest;
        read.viewToMap = map.viewToMap;
        read.fromView = true;
    }

    maps.count = count;
    maps.size = size;
    maps.across = Of(across);
    maps.down = Of(down);
    maps.along = Of(along);
    maps.shadows.count = count;
    maps.shadows.size = static_cast<float>(size);
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// What casts
// ---------------------------------------------------------------------------------------------------------------

SunCasterChoice ChooseSunCasterPrograms(const SunCasterKind& kind, ProgramPair& programs) {
    programs = {};

    if (kind.cover == SunCasterCover::Blended) {
        return SunCasterChoice::Blended;
    }

    if (!kind.writesDepth) {
        return SunCasterChoice::NoDepth;
    }

    if (kind.inView) {
        return SunCasterChoice::InView;
    }

    const bool cut = kind.cover == SunCasterCover::CutOut;
    uint32_t vertex = cut ? ENTRY_COORDINATES : 0;

    switch (kind.places) {
        case SunCasterPlaces::One:
            break;
        case SunCasterPlaces::Numbered:
            vertex |= ENTRY_NUMBERED;
            break;
        case SunCasterPlaces::Copies:
            vertex |= ENTRY_COPIES;
            break;
        case SunCasterPlaces::CopiesOneBone:
            vertex |= ENTRY_COPIES | ENTRY_ONE_BONE;
            break;
        case SunCasterPlaces::CopiesFourBones:
            vertex |= ENTRY_COPIES | ENTRY_FOUR_BONES;
            break;
    }

    programs.vertex = { CASTER_VERTEX, vertex, Stage::Vertex };
    programs.pixel = { CASTER_PIXEL, (cut ? ENTRY_CUT : 0) | (kind.fading ? ENTRY_FADE : 0), Stage::Pixel };
    return SunCasterChoice::Chosen;
}

uint32_t ListSunCasterInputs(const SunCasterKind& kind, std::span<SunCasterInput> to) {
    ProgramPair programs;

    if (to.size() < MAX_SUN_CASTER_INPUTS || ChooseSunCasterPrograms(kind, programs) != SunCasterChoice::Chosen) {
        return 0;
    }

    uint32_t count = 0;
    to[count++] = SunCasterInput::Place;

    if (kind.places == SunCasterPlaces::Numbered) {
        to[count++] = SunCasterInput::PlacementNumber;
    }

    if (HasBones(kind.places)) {
        to[count++] = SunCasterInput::Weights;
        static_assert(SUN_CASTER_BONES_LOCATION == 2);
        to[count++] = SunCasterInput::Bones;
    }

    if (kind.cover == SunCasterCover::CutOut) {
        to[count++] = SunCasterInput::Coordinates;
    }

    return count;
}

bool FillSunCaster(const SunMap& map, const Matrix& toGround, std::span<std::byte> to) {
    CasterStart start = {};
    return MakeCasterStart(map, toGround, 1, start) && Give(start, to);
}

bool FillSunCasterCopies(const SunMap& map, SunCasterPlaces places, bool bonesApart, std::span<const Matrix> toGround, uint32_t bonesOfCopy,
    std::span<const ModelBone> bones, std::span<std::byte> to) {
    const bool inBlock = HasBones(places) && !bonesApart;
    const size_t matrices = SunCasterCopyMatrices(places, bonesApart, bonesOfCopy);
    const size_t bytes = SunCasterCopiesBytes(places, bonesApart, toGround.size(), bonesOfCopy);
    CasterStart start = {};

    if (!HasCopies(places) || toGround.empty() || toGround.size() * matrices > SUN_CASTER_MAX_MATRICES || bones.size() != (inBlock ? toGround.size() * bonesOfCopy : 0)
        || to.size() < bytes || !MakeCasterStart(map, Matrix(), static_cast<uint32_t>(matrices), start)) {
        return false;
    }

    for (const Matrix& placement : toGround) {
        if (!IsFinite(placement)) {
            return false;
        }
    }

    std::memcpy(to.data(), &start, sizeof(start));

    for (size_t copy = 0; copy < toGround.size(); copy++) {
        std::byte* at = to.data() + SUN_CASTER_START_BYTES + copy * matrices * SUN_CASTER_MATRIX_BYTES;
        const ModelBone placement = RowsOf(toGround[copy]);
        std::memcpy(at, &placement, sizeof(placement));

        if (inBlock && bonesOfCopy == 0) {
            const ModelBone still;
            std::memcpy(at + SUN_CASTER_MATRIX_BYTES, &still, sizeof(still));
        } else if (inBlock) {
            std::memcpy(at + SUN_CASTER_MATRIX_BYTES, bones.data() + copy * bonesOfCopy, bonesOfCopy * sizeof(ModelBone));
        }
    }

    return true;
}

bool FillSunCasterPlacement(const Matrix& toGround, std::span<std::byte> to) {
    struct Placement {
        ModelBone rows;
        Row last = { 0.0f, 0.0f, 0.0f, 1.0f };
    };

    static_assert(sizeof(Placement) == SUN_CASTER_PLACEMENT_BYTES);

    Placement placement;
    placement.rows = RowsOf(toGround);
    return IsFinite(toGround) && Give(placement, to);
}

bool FillSunCasterFade(float drawnShare, std::span<std::byte> to) {
    // A share that is no number draws all of it.
    const Row row = { std::isfinite(drawnShare) ? std::clamp(drawnShare, 0.0f, 1.0f) : 1.0f, 0.0f, 0.0f, 0.0f };
    static_assert(sizeof(row) == SUN_CASTER_FADE_BYTES);
    return Give(row, to);
}

bool FillSunCasterVertexRecord(const SunCasterBlocks& blocks, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, 0, 0);

    record.blocks[CASTER_PLACES_REGISTER] = blocks.places;

    // The addresses of the bones apart, in the part of the record no register has.
    const uint64_t apart[] = { blocks.bones, blocks.firstBones };
    static_assert(RECORD_BONES_BYTE == offsetof(Record, unused) && RECORD_FIRST_BONES_BYTE == RECORD_BONES_BYTE + 8);

    if ((blocks.bones == 0) != (blocks.firstBones == 0) || blocks.bones % ROW_BYTES != 0 || blocks.firstBones % MODEL_FIRST_BONE_BYTES != 0) {
        return false;
    }

    std::memcpy(record.unused, apart, sizeof(apart));
    return Give(record, to);
}

bool FillSunCasterPixelRecord(const SunCasterBlocks& blocks, uint32_t picture, uint32_t sampler, uint32_t unreadPicture, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, unreadPicture, sampler);

    record.blocks[CASTER_FADE_REGISTER] = blocks.fade ? blocks.fade : blocks.unread;
    record.images[CASTER_PICTURE] = picture;
    record.samplers[CASTER_SAMPLER] = sampler;
    return Give(record, to);
}

} // namespace ModernPrograms
