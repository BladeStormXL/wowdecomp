#ifndef ENGINE_SOURCE_GX_CGXDEVICEVULKAN_VIEWPORTRECT_H
#define ENGINE_SOURCE_GX_CGXDEVICEVULKAN_VIEWPORTRECT_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <volk.h>
#include "Engine/Source/Tempest/CBoundingBox.h"

/**
 * The client's viewport in whole pixels of a target, before the half pixel a draw adds.
 */
struct ViewportRect {
    float x;
    float y;
    float width;
    float height;

    /**
     * @param viewport    the client's viewport, 0 to 1 on each axis
     * @param width       the target's width
     * @param height      the target's height
     * @param backBuffer  the target is the back buffer: y counts from the bottom
     */
    ViewportRect(const CBoundingBox& viewport, uint32_t width, uint32_t height, bool backBuffer) {
        float w = static_cast<float>(width);
        float h = static_cast<float>(height);
        this->x = std::floor(viewport.x.l * w + 0.5f);
        this->y = std::floor((1.0f - viewport.y.h) * h + 0.5f);
        this->width = std::max(1.0f, std::floor(viewport.x.h * w - this->x + 0.5f));
        // The height is taken before the origin is turned.
        this->height = std::max(1.0f, std::floor((1.0f - viewport.y.l) * h - this->y + 0.5f));

        if (!backBuffer) {
            this->y = std::floor(viewport.y.l * h);
        }
    }

    /**
     * The part of it inside a target.
     */
    VkRect2D Clip(uint32_t targetWidth, uint32_t targetHeight) const {
        int32_t left = std::clamp(static_cast<int32_t>(this->x), 0, static_cast<int32_t>(targetWidth));
        int32_t top = std::clamp(static_cast<int32_t>(this->y), 0, static_cast<int32_t>(targetHeight));
        int32_t right = std::clamp(static_cast<int32_t>(this->x + this->width), left, static_cast<int32_t>(targetWidth));
        int32_t bottom = std::clamp(static_cast<int32_t>(this->y + this->height), top, static_cast<int32_t>(targetHeight));
        return { { left, top }, { static_cast<uint32_t>(right - left), static_cast<uint32_t>(bottom - top) } };
    }
};

#endif
