#pragma once

#include "engine/math/C3Vector.h"

/** The ambient light of the view that is drawn now, on what faces the horizon and on what faces the ground. */
struct ViewAmbient {
    C3Vector horizon;
    C3Vector ground;
};

/**
 * What the ground and the newer buildings are both given, so that a wall and the hill behind it have the same light. The light of the place
 * has the two colours. What the camera does to the ambient colour of the client, water and lightning among them, is done to them as well.
 *
 * @param[in] ambient  the ambient colour the client draws the view with
 * @return             that colour twice where the light of the place has one colour for all sides
 */
ViewAmbient MakeViewAmbient(const C3Vector& ambient);
