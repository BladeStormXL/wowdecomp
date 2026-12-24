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
 * A program that reads an input at each vertex of its triangle keeps the need for the same device feature, and one
 * that hands the coordinates to an interpolation function cannot read them from a variable: both are refused.
 *
 * @return false with the reason in @p reason, for a module that cannot be read or that is refused; the module is then
 *         as it was. A module without the coordinates is left as it is
 */
bool RemoveBarycentrics(std::vector<uint32_t>& module, std::string* reason);

} // namespace ModernPrograms
