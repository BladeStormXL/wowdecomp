#include "tools/render-bench/Image.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>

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
