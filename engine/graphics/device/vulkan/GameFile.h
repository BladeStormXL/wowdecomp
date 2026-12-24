#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace GxVk {

/**
 * Reads a file of the game, loose in its folder or from the archives, whatever the case of its name. For any thread.
 *
 * It is for files the client can do without: one that cannot be read, on a damaged disk or in a damaged archive, is as one that is
 * not there. The client's own way ends the client then.
 *
 * @param most  a larger file is not read, and no memory is taken for it
 * @return false when there is none, with nothing in `bytes`
 */
bool ReadGameFile(const std::string& name, size_t most, std::vector<std::byte>& bytes);

} // namespace GxVk
