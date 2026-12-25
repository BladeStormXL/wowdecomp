#pragma once

class CGNamePlateFrame;

/**
 * What a unit keeps for its name plate. A unit has no such box while it shows no plate. The frame is the interface's: it
 * goes from one unit to the next, holds its own place on the screen, and stays when the box goes.
 */
struct UnitNamePlate {
    CGNamePlateFrame* m_frame = nullptr;
};
