#ifndef ENGINE_SOURCE_GX_VULKAN_NOTICE_H
#define ENGINE_SOURCE_GX_VULKAN_NOTICE_H

namespace GxVk {

/**
 * Whether the machine has a GPU and a driver the client can use; when not, a message box tells the player. To be called
 * once, before the device.
 *
 * @param locale  the client's, "frFR" for the French texts, those of ReportDeviceLost too
 */
bool CheckGpu(const char* locale);

/**
 * Tells the player that the graphics device was lost and could not be made again.
 */
void ReportDeviceLost();

} // namespace GxVk

#endif
