#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

// A picture in memory: rows from top to bottom, three bytes (red, green, blue) per pixel.
struct Image {
    int width;
    int height;
    std::vector<std::uint8_t> rgb;

    Image(int w, int h)
        : width(w), height(h), rgb(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3) {}

    // The first of the three bytes of the pixel at column x, row y.
    std::uint8_t* pixel(int x, int y) {
        return &rgb[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 3];
    }
};

// Throws std::runtime_error if the file can't be written.
void save_png(const Image& image, const std::filesystem::path& path);
