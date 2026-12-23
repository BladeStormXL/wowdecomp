#pragma once

#include <cstdint>
#include <vector>

/** A picture, top row first, 4 bytes a pixel in BGRA order. */
struct Image {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> pixels;
};

/** Writes a 24 bit BMP file, without the alpha. */
bool ImageWriteBmp(const char* path, const Image& image);
/** Reads an uncompressed 24 or 32 bit BMP file. */
bool ImageReadBmp(const char* path, Image& image);

struct ImageDifference {
    double mean; // of the absolute difference, 0 to 255, over the pixels and the 3 colors
    double share; // of the pixels with a color further apart than the threshold, 0 to 1
    uint32_t largest;
};

/**
 * Compares two pictures of the same size.
 *
 * @param threshold  difference of one color, 0 to 255, over which a pixel counts as different
 * @param amplify    factor on the differences drawn in the difference picture
 */
bool ImageCompare(const Image& a, const Image& b, uint32_t threshold, uint32_t amplify, ImageDifference& result, Image& difference);
/**
 * Counts the pixels that are not on an edge that moved: further apart than they may be, and of a color the first picture has
 * nowhere among the 9 pixels around. Both have the same size.
 *
 * @param apart  how far a color may be from the one of the other picture, 0 to 255
 */
uint32_t ImageStrays(const Image& a, const Image& b, uint32_t apart);

/** What has been drawn, read back from the window. On the main thread, before the present. */
Image ImageReadScreen();
