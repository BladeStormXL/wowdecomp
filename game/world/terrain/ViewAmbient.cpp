#include "game/world/terrain/ViewAmbient.h"
#include "game/world/lighting/DayNight.h"

namespace {

/** What was made darker is multiplied, what was made lighter is added to: a flash over a black night has nothing to multiply. */
float AsChanged(float side, float before, float now) {
    return now < before ? side * (now / before) : side + (now - before);
}

C3Vector AsChanged(const C3Vector& side, const C3Vector& before, const C3Vector& now) {
    return C3Vector(AsChanged(side.x, before.x, now.x), AsChanged(side.y, before.y, now.y), AsChanged(side.z, before.z, now.z));
}

} // namespace

ViewAmbient MakeViewAmbient(const C3Vector& ambient) {
    const DayNight::LightState& place = DayNight::State();
    return { AsChanged(place.horizonAmbient, place.ambient, ambient), AsChanged(place.groundAmbient, place.ambient, ambient) };
}
