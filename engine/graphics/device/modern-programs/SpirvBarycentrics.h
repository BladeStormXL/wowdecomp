#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ModernPrograms {

/**
 * Takes the barycentric coordinates out of a pixel program: the built-in inputs become private variables that hold
 * zero, and the capability and the extension they need are removed. A program then asks nothing of a device for
 * them; what it computed from them it computes from zero.
 *
 * @return false with the reason in @p reason, for a module that cannot be read; a module without them is left as it is
 */
bool RemoveBarycentrics(std::vector<uint32_t>& module, std::string* reason);

} // namespace ModernPrograms
