#pragma once

#include <cstdint>
#include <string>

/**
 * What the client computes of its models without drawing them: each stock model of the archives plays its sequences, and
 * everything that moves, that is measured or that is hit goes into a file, as one line of hashes for a model. Two
 * builds that compute the same write the same file.
 */

/**
 * Does it all in one paint of the screen layer.
 *
 * @param every    of the models of the archives, each so-many-th
 * @param out      the file to write
 * @return         false when the file cannot be written
 */
bool ModelPosesPaint(uint32_t every, const std::string& out);
