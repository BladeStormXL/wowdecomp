#pragma once

#include <cstdint>
#include <string>

/**
 * The particles whose quads a program makes, beside the vertices the game writes for them and the pictures of its programs.
 */

enum PARTICLES_STATE {
    PARTICLES_RUNNING,
    PARTICLES_ALIKE,
    /// A corner or a picture is further from the game's than it may be, or could not be made.
    PARTICLES_DIFFERENT,
};

/**
 * Compares emitters made for the test, of every kind, in a paint of the screen layer: their corners, then pictures.
 *
 * @param folder  where the two pictures of a case go when they are too different
 * @return PARTICLES_RUNNING until the last frame
 */
PARTICLES_STATE ParticlesPaint(const std::string& folder);

/**
 * Compares the corners of all the emitters that have particles in the world now, between two frames.
 *
 * @return whether they are alike
 */
bool ParticlesCheckScene(const char* scene);
