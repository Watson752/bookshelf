#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "math.hpp"

// A picture in memory: rows from top to bottom, three bytes (red, green, blue) per pixel.
struct Image {
    int width;
    int height;
    std::vector<std::uint8_t> rgb;

    Image(int w, int h)
        : width(w), height(h), rgb(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3) {}

    // The first of the three bytes of the pixel at column x, row y.
    std::uint8_t* pixel(int x, int y) { return &rgb[offset(x, y)]; }
    const std::uint8_t* pixel(int x, int y) const { return &rgb[offset(x, y)]; }

    // The same pixel as a linear colour.
    Vec3 get(int x, int y) const;
    void set(int x, int y, Vec3 colour);

private:
    std::size_t offset(int x, int y) const {
        return (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 3;
    }
};

// Throws std::runtime_error if the file can't be written.
void save_png(const Image& image, const std::filesystem::path& path);
