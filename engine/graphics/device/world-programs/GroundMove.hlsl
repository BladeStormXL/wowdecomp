// Gives the vertices of the ground another origin, where they are. The places are made again from the lines of the map, as the
// processor made them (Ground.cpp), and not moved from the last ones: however often the origin moves, two chunks beside each other
// have the same numbers on their border.
#include "engine/graphics/device/world-programs/GroundRecords.h"

[[vk::push_constant]] GroundMovePush g_push;

/// @param line  from the first, 0, to the last, 16: the corners have the even ones
float FindLine(float2 lines, uint number) {
    // Two operations, each rounded, as on the processor.
    precise const float away = float(number) * GXVK_GROUND_HALF_CELL;
    precise const float place = lines.x - away;
    return number == 16 ? lines.y : place;
}

/// The lines a vertex of a chunk is on, in x and in y.
uint2 FindLines(uint number, uint sides) {
    if (number < GXVK_GROUND_VERTICES) {
        const uint row = number / GXVK_GROUND_VERTEX_STRIDE;
        const uint place = number % GXVK_GROUND_VERTEX_STRIDE;
        return place < 9 ? uint2(row, place) * 2 : uint2(row, place - 9) * 2 + 1;
    }

    // The foot of a wall: under the corners of the first side that has one, then of the second.
    const uint along = (number - GXVK_GROUND_VERTICES) % GXVK_GROUND_SIDE_VERTICES * 2;
    const uint side = number < GXVK_GROUND_VERTICES + GXVK_GROUND_SIDE_VERTICES ? sides & (~sides + 1) : sides & (sides - 1);
    return side == GXVK_GROUND_NORTH ? uint2(0, along) : side == GXVK_GROUND_SOUTH ? uint2(16, along) : side == GXVK_GROUND_WEST ? uint2(along, 0) : uint2(along, 16);
}

/// A row of groups for each chunk.
[numthreads(64, 1, 1)]
void GroundMove(uint3 group : SV_GroupID, uint thread : SV_GroupIndex) {
    const uint number = group.x * 64 + thread;
    const GroundMoveGpu move = g_push.moves.Get().at[group.y];
    const uint sides = move.flags & GXVK_GROUND_SIDES;
    const bool twoSides = (sides & (sides - 1)) != 0;
    const uint count = GXVK_GROUND_VERTICES + (twoSides ? 2 : sides ? 1 : 0) * GXVK_GROUND_SIDE_VERTICES;

    if (number == 0 && (move.flags & GXVK_GROUND_MOVE_PLACEMENT)) {
        move.placement.Get().row = move.corner;
    }

    if (number < count) {
        const uint2 lines = FindLines(number, sides);
        g_push.vertices.Get().at[move.firstVertex + number].x = FindLine(move.linesX, lines.x);
        g_push.vertices.Get().at[move.firstVertex + number].y = FindLine(move.linesY, lines.y);
    }
}
