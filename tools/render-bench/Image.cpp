#include "tools/render-bench/Image.h"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"

// See Image.h.

bool ImageWriteBmp(const char* path, const Image& image) {
    const uint32_t stride = (image.width * 3 + 3) & ~3u;
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + stride * image.height;
    info.biSize = sizeof(info);
    info.biWidth = static_cast<LONG>(image.width);
    info.biHeight = static_cast<LONG>(image.height);
    info.biPlanes = 1;
    info.biBitCount = 24;
    info.biSizeImage = stride * image.height;

    std::vector<uint8_t> rows(info.biSizeImage);

    for (uint32_t y = 0; y < image.height; y++) {
        const uint8_t* source = &image.pixels[static_cast<size_t>(image.height - 1 - y) * image.width * 4];
        uint8_t* dest = &rows[static_cast<size_t>(y) * stride];

        for (uint32_t x = 0; x < image.width; x++, source += 4, dest += 3) {
            dest[0] = source[0];
            dest[1] = source[1];
            dest[2] = source[2];
        }
    }

    FILE* out = fopen(path, "wb");

    if (!out) {
        return false;
    }

    bool written = fwrite(&file, sizeof(file), 1, out) == 1 && fwrite(&info, sizeof(info), 1, out) == 1 && fwrite(rows.data(), rows.size(), 1, out) == 1;
    written = fclose(out) == 0 && written;
    return written;
}

bool ImageReadBmp(const char* path, Image& image) {
    FILE* in = fopen(path, "rb");

    if (!in) {
        return false;
    }

    BITMAPFILEHEADER file;
    BITMAPINFOHEADER info;
    bool read = fread(&file, sizeof(file), 1, in) == 1 && fread(&info, sizeof(info), 1, in) == 1 && file.bfType == 0x4D42;
    read = read && (info.biBitCount == 24 || info.biBitCount == 32) && (info.biCompression == BI_RGB || info.biCompression == BI_BITFIELDS);
    read = read && info.biWidth > 0 && info.biWidth <= 16384 && info.biHeight && abs(info.biHeight) <= 16384;

    if (read) {
        const uint32_t bytes = info.biBitCount / 8;
        const bool topDown = info.biHeight < 0;
        image.width = static_cast<uint32_t>(info.biWidth);
        image.height = static_cast<uint32_t>(abs(info.biHeight));
        image.pixels.resize(static_cast<size_t>(image.width) * image.height * 4);
        std::vector<uint8_t> row((image.width * bytes + 3) & ~3u);
        fseek(in, static_cast<long>(file.bfOffBits), SEEK_SET);

        for (uint32_t y = 0; read && y < image.height; y++) {
            read = fread(row.data(), row.size(), 1, in) == 1;
            uint8_t* dest = &image.pixels[static_cast<size_t>(topDown ? y : image.height - 1 - y) * image.width * 4];

            for (uint32_t x = 0; x < image.width; x++, dest += 4) {
                dest[0] = row[x * bytes];
                dest[1] = row[x * bytes + 1];
                dest[2] = row[x * bytes + 2];
                dest[3] = 0xFF;
            }
        }
    }

    fclose(in);
    return read;
}

bool ImageCompare(const Image& a, const Image& b, uint32_t threshold, uint32_t amplify, ImageDifference& result, Image& difference) {
    if (a.width != b.width || a.height != b.height || a.pixels.empty()) {
        return false;
    }

    difference.width = a.width;
    difference.height = a.height;
    difference.pixels.resize(a.pixels.size());

    const size_t count = static_cast<size_t>(a.width) * a.height;
    uint64_t total = 0;
    size_t over = 0;
    result.largest = 0;

    for (size_t i = 0; i < count; i++) {
        uint32_t pixelLargest = 0;

        for (size_t c = 0; c < 3; c++) {
            const uint32_t apart = static_cast<uint32_t>(abs(a.pixels[i * 4 + c] - b.pixels[i * 4 + c]));
            const uint32_t drawn = apart * amplify;
            total += apart;
            pixelLargest = apart > pixelLargest ? apart : pixelLargest;
            difference.pixels[i * 4 + c] = static_cast<uint8_t>(drawn < 255 ? drawn : 255);
        }

        difference.pixels[i * 4 + 3] = 0xFF;
        over += pixelLargest > threshold;
        result.largest = pixelLargest > result.largest ? pixelLargest : result.largest;
    }

    result.mean = static_cast<double>(total) / (static_cast<double>(count) * 3.0);
    result.share = static_cast<double>(over) / static_cast<double>(count);
    return true;
}

uint32_t ImageStrays(const Image& a, const Image& b, uint32_t apart) {
    const int32_t width = static_cast<int32_t>(a.width);
    const int32_t height = static_cast<int32_t>(a.height);
    const int32_t most = static_cast<int32_t>(apart);
    const auto color = [&](const Image& image, int32_t x, int32_t y, int32_t channel) { return static_cast<int32_t>(image.pixels[static_cast<size_t>(y * width + x) * 4 + static_cast<size_t>(channel)]); };
    uint32_t strays = 0;

    for (int32_t y = 0; y < height; y++) {
        for (int32_t x = 0; x < width; x++) {
            bool differs = false;
            bool found = true;

            for (int32_t channel = 0; channel < 3; channel++) {
                differs |= abs(color(a, x, y, channel) - color(b, x, y, channel)) > most;
            }

            for (int32_t channel = 0; differs && channel < 3; channel++) {
                int32_t darkest = 255;
                int32_t brightest = 0;

                for (int32_t row = std::max(y - 1, 0); row <= std::min(y + 1, height - 1); row++) {
                    for (int32_t column = std::max(x - 1, 0); column <= std::min(x + 1, width - 1); column++) {
                        darkest = std::min(darkest, color(a, column, row, channel));
                        brightest = std::max(brightest, color(a, column, row, channel));
                    }
                }

                const int32_t value = color(b, x, y, channel);
                found &= value >= darkest - most && value <= brightest + most;
            }

            strays += differs && !found;
        }
    }

    return strays;
}

Image ImageReadScreen() {
    CRect window = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_theGxDevicePtr->CapsWindowSize(window);
    CiRect rect;
    rect.minX = 0;
    rect.minY = 0;
    rect.maxX = static_cast<int32_t>(window.maxX - window.minX);
    rect.maxY = static_cast<int32_t>(window.maxY - window.minY);
    TSGrowableArray<CImVector> pixels;
    GxReadPixels(rect, pixels);

    Image image;
    image.width = static_cast<uint32_t>(rect.maxX);
    image.height = static_cast<uint32_t>(rect.maxY);
    image.pixels.reserve(static_cast<size_t>(image.width) * image.height * 4);

    for (uint32_t i = 0; i < pixels.Count(); i++) {
        const CImVector& pixel = pixels[i];
        image.pixels.insert(image.pixels.end(), { pixel.b, pixel.g, pixel.r, pixel.a });
    }

    return image;
}
