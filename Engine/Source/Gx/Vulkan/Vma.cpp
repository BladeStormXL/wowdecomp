// The one translation unit that compiles VulkanMemoryAllocator. It fetches its entry points through volk's loaders
// (VMA_DYNAMIC_VULKAN_FUNCTIONS, set by the vulkan-memory-allocator target).
#include <windows.h>
#include <volk.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#endif

#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>

#if defined(__clang__)
#pragma clang diagnostic pop
#endif
