#pragma once

#include <vector>
#include "engine/graphics/device/vulkan/Frames.h"

namespace GxVk {

/**
 * The window's images. The client draws into its own back buffer; presenting copies it to one of these.
 */
class Swapchain {
    public:
    bool Create(Context& context, Frames& frames, HWND window);
    void Destroy();

    /**
     * Presents an image: records the copy (a blit when the sizes differ), submits everything recorded so far, and queues
     * the window's image. The swapchain is made again when the window's size or one of the two choices changed.
     *
     * @param source  the single sampled image to show; left in the transfer source layout
     * @param shared  the driver may not take the whole screen for itself, past the desktop
     * @return false when nothing could be shown (a minimized window): the frame is submitted all the same
     */
    bool Present(Image& source, bool vsync, bool shared);

    private:
    bool CreateSurface();
    /// Destroys the swapchain and what belongs to its images; the GPU and the presentations must be done with them.
    void DestroyImages();
    /**
     * Makes the surface again when a call says that it is lost: the driver can lose it with the window alive.
     */
    void CheckSurface(VkResult result);
    bool Recreate(bool vsync, bool shared);

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    HWND m_window = nullptr;
    VkSurfaceKHR m_surface = VK_NULL_HANDLE;
    VkSwapchainKHR m_swapchain = VK_NULL_HANDLE;
    VkExtent2D m_extent = {};
    /// The window's size when the swapchain was made.
    SIZE m_client = {};
    bool m_vsync = false;
    bool m_shared = false;
    bool m_stale = true;
    /// It was presented once without VK_SUBOPTIMAL_KHR.
    bool m_optimal = false;
    std::vector<VkImage> m_images;
    /// Signalled by the submission that fills image i, waited for by its presentation.
    std::vector<VkSemaphore> m_rendered;
    /// Signalled when an image is acquired: one for each submission in flight, and one more.
    std::vector<VkSemaphore> m_acquired;
    uint32_t m_acquire = 0;
};

} // namespace GxVk
