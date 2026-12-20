#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "math.hpp"
#include "output.hpp"
#include "stb_truetype.h"

// A font file, ready to draw with. Can't be copied, because info points into data.
struct Font {
    explicit Font(const std::filesystem::path& path);  // throws std::runtime_error
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    std::vector<unsigned char> data;
    stbtt_fontinfo info;
};

// The width of a line of UTF-8 text in pixels. size is the height of a line.
float text_width(const Font& font, std::string_view text, float size);

// Draws one line centred on x, standing on baseline. The colour is linear.
void draw_text(Image& image, const Font& font, std::string_view text, float x, float baseline, float size, Vec3 colour);

// Splits text between words so that each line fits. A single long word may still be wider.
std::vector<std::string> wrap_text(const Font& font, std::string_view text, float size, float width);

// The text itself, or as much of it as fits, ending in "…".
std::string shorten_text(const Font& font, std::string_view text, float size, float width);
