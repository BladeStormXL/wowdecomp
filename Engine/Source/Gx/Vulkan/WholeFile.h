#ifndef ENGINE_SOURCE_GX_VULKAN_WHOLEFILE_H
#define ENGINE_SOURCE_GX_VULKAN_WHOLEFILE_H

#include <cstddef>
#include <string>

namespace GxVk {

/**
 * Writes a file beside its place, then puts it there: a run cut short leaves the old one whole. Of two clients that write
 * the same file at the same time, one gives up.
 *
 * It is not flushed to the disk: the file needs a hash of its own, for what a power cut leaves half written.
 *
 * @return false when the old file is still there
 */
bool WriteWholeFile(const std::string& file, const void* data, size_t bytes);

} // namespace GxVk

#endif
