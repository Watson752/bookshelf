#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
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

// Reads a JPEG, PNG or WebP picture. Empty if it is broken, too big or something else.
std::optional<Image> decode_image(const std::string& bytes);

struct Frame {
    const Image* image;
    int milliseconds;
    float quality;  // 0 to 100
    bool refresh;   // also redraw everything that frames have touched since the last refresh
};

// An endlessly looping animated WebP, as the bytes of the file. Each frame stores only the
// blocks of 16 by 16 pixels that changed. Moving things leave faint traces behind, because
// compression isn't exact: refresh clears them. Throws std::runtime_error.
std::string encode_webp(const std::vector<Frame>& frames);

void save_file(const std::string& bytes, const std::filesystem::path& path);
