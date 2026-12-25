#include "engine/graphics/device/LampCells.h"
#include <algorithm>
#include <cmath>

namespace {

/// Of a lamp, for a place that is nearly in the eye.
constexpr float LEAST_DISTANCE = 1.0e-3f;
/// The cosine of the widest cone that is taken for less than a ball without an end.
constexpr float LEAST_COSINE = 0.05f;

/** Cells from the first to the last, none when the last is before it. */
struct CellRange {
    int32_t first = 0;
    int32_t last = -1;
};

/**
 * The cells along one axis of the screen that a length across the view covers.
 *
 * @param from, to  the length, in view space
 * @param nearest, farthest  the distances it is seen at
 * @param scale, shift  from view space to the screen, which goes from -1 to 1
 */
CellRange FindCells(float from, float to, float nearest, float farthest, float scale, float shift, uint32_t count) {
    const float least = std::min({ from * scale / nearest, from * scale / farthest, to * scale / nearest, to * scale / farthest }) + shift;
    const float most = std::max({ from * scale / nearest, from * scale / farthest, to * scale / nearest, to * scale / farthest }) + shift;
    const float cells = static_cast<float>(count);

    if (least > 1.0f || most < -1.0f) {
        return {};
    }

    // Held before they are whole numbers: near the eye they are as large as one likes.
    const float first = std::clamp((least * 0.5f + 0.5f) * cells, 0.0f, cells - 1.0f);
    const float last = std::clamp((most * 0.5f + 0.5f) * cells, 0.0f, cells - 1.0f);
    return { static_cast<int32_t>(first), static_cast<int32_t>(last) };
}

/// The radius of the ball a lamp lights, which for a cone is around its point as well.
float ReachOf(const ModernPrograms::BuildingLamp& lamp) {
    return lamp.cone ? lamp.end / std::max(std::cos(lamp.outerAngle), LEAST_COSINE) : lamp.end;
}

/// Along an axis of the view.
float Along(const ModernPrograms::Frame& frame, const ModernPrograms::BuildingLamp& lamp, uint32_t axis) {
    const std::array<float, 16>& view = frame.groundToView.m;
    return lamp.place.x * view[axis] + lamp.place.y * view[4 + axis] + lamp.place.z * view[8 + axis] + view[12 + axis];
}

} // namespace

bool ReachesView(const ModernPrograms::Frame& frame, const ModernPrograms::BuildingLamp& lamp) {
    const std::array<float, 16>& clip = frame.viewToClip.m;
    const float z = Along(frame, lamp, 2);
    const float reach = ReachOf(lamp);

    if (!(reach > 0.0f) || !(z + reach > 0.0f)) {
        return false;
    }

    // The two sides of the view along an axis go through the eye.
    const auto isWithin = [&](uint32_t axis) {
        const float place = Along(frame, lamp, axis);
        const float scale = clip[axis * 5] / clip[11];
        const float shift = clip[8 + axis] / clip[11];
        return z * (1.0f - shift) - place * scale >= -reach * std::hypot(1.0f - shift, scale) && z * (1.0f + shift) + place * scale >= -reach * std::hypot(1.0f + shift, scale);
    };
    return isWithin(0) && isWithin(1);
}

LampSlices FillLampCells(const ModernPrograms::Frame& frame, const ModernPrograms::BuildingCells& cells, std::span<const ModernPrograms::BuildingLamp> lamps, std::span<uint32_t> to) {
    LampSlices touched = { cells.slices, 0 };

    if (to.size() < LampCellWords(cells) || !to.size()) {
        return {};
    }

    for (size_t i = 0; i < LampCellWords(cells); i += ModernPrograms::BUILDING_CELL_WORDS) {
        to[i] = 0;
    }

    const std::array<float, 16>& clip = frame.viewToClip.m;
    const float slicesOfLog = static_cast<float>(cells.slices) / std::log(cells.farthest / cells.nearest);
    const auto sliceOf = [&](float distance) { return distance <= cells.nearest ? 0.0f : std::log(distance / cells.nearest) * slicesOfLog; };
    const auto startOf = [&](uint32_t slice) { return slice ? cells.nearest * std::exp(static_cast<float>(slice) / slicesOfLog) : 0.0f; };

    for (uint32_t number = 0; number < lamps.size(); number++) {
        const ModernPrograms::BuildingLamp& lamp = lamps[number];
        const float x = Along(frame, lamp, 0);
        const float y = Along(frame, lamp, 1);
        const float z = Along(frame, lamp, 2);
        const float reach = ReachOf(lamp);

        if (!(reach > 0.0f) || !(z + reach > 0.0f) || !(z - reach < cells.farthest)) {
            continue;
        }

        const uint32_t firstSlice = std::min(static_cast<uint32_t>(sliceOf(z - reach)), cells.slices - 1);
        const uint32_t lastSlice = std::min(static_cast<uint32_t>(sliceOf(std::min(z + reach, cells.farthest))), cells.slices - 1);

        for (uint32_t slice = firstSlice; slice <= lastSlice; slice++) {
            const float nearest = std::max({ startOf(slice), z - reach, LEAST_DISTANCE });
            const float farthest = std::max(std::min(startOf(slice + 1), z + reach), nearest);
            const float away = z - std::clamp(z, nearest, farthest);
            const float side = std::sqrt(std::max(reach * reach - away * away, 0.0f));
            const CellRange columns = FindCells(x - side, x + side, nearest, farthest, clip[0] / clip[11], clip[8] / clip[11], cells.across);
            const CellRange rows = FindCells(y - side, y + side, nearest, farthest, clip[5] / clip[11], clip[9] / clip[11], cells.down);

            for (int32_t row = rows.first; row <= rows.last; row++) {
                for (int32_t column = columns.first; column <= columns.last; column++) {
                    const size_t cell = (static_cast<size_t>(column) + cells.across * (static_cast<size_t>(row) + static_cast<size_t>(cells.down) * slice)) * ModernPrograms::BUILDING_CELL_WORDS;
                    uint32_t& count = to[cell];

                    if (count < ModernPrograms::BUILDING_LAMPS_IN_A_CELL) {
                        to[cell + 1 + count++] = number;
                        touched.first = std::min(touched.first, slice);
                        touched.last = std::max(touched.last, slice + 1);
                    }
                }
            }
        }
    }

    return touched.last ? touched : LampSlices();
}
