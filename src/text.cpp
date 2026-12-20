#include "text.hpp"

#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>

#include "colour.hpp"

namespace {

// Takes the next character off the front of UTF-8 text. Broken bytes become U+FFFD.
int next_character(std::string_view& text) {
    const auto byte = [&](std::size_t i) { return static_cast<unsigned char>(text[i]); };
    const unsigned char first = byte(0);
    const std::size_t size = first < 0x80 ? 1 : first >> 5 == 0x6 ? 2 : first >> 4 == 0xe ? 3 : first >> 3 == 0x1e ? 4 : 0;
    if (size == 0 || size > text.size()) {
        text.remove_prefix(1);
        return 0xfffd;
    }
    int character = size == 1 ? first : first & (0x7f >> size);
    for (std::size_t i = 1; i < size; ++i) {
        if (byte(i) >> 6 != 0x2) {
            text.remove_prefix(1);
            return 0xfffd;
        }
        character = character << 6 | (byte(i) & 0x3f);
    }
    text.remove_prefix(size);
    return character;
}

// Calls place(glyph, x) for each letter, starting at x = 0, and returns the total width.
template <typename Place>
float lay_out(const Font& font, std::string_view text, float scale, Place place) {
    float x = 0;
    int previous = 0;
    while (!text.empty()) {
        const int glyph = stbtt_FindGlyphIndex(&font.info, next_character(text));
        if (previous != 0) {
            x += scale * static_cast<float>(stbtt_GetGlyphKernAdvance(&font.info, previous, glyph));
        }
        place(glyph, x);
        int advance = 0, left = 0;
        stbtt_GetGlyphHMetrics(&font.info, glyph, &advance, &left);
        x += scale * static_cast<float>(advance);
        previous = glyph;
    }
    return x;
}

}  // namespace

Font::Font(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    data.assign(std::istreambuf_iterator<char>(file), {});
    if (data.empty() || !stbtt_InitFont(&info, data.data(), 0)) {
        throw std::runtime_error("can't read the font " + path.string());
    }
}

float text_width(const Font& font, std::string_view text, float size) {
    return lay_out(font, text, stbtt_ScaleForPixelHeight(&font.info, size), [](int, float) {});
}

void draw_text(Image& image, const Font& font, std::string_view text, float x, float baseline, float size, Vec3 colour) {
    const float scale = stbtt_ScaleForPixelHeight(&font.info, size);
    const float start = x - text_width(font, text, size) / 2;
    const int base = static_cast<int>(std::lround(baseline));
    std::vector<unsigned char> ink;

    lay_out(font, text, scale, [&](int glyph, float offset) {
        const float whole = std::floor(start + offset);
        const float part = start + offset - whole;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetGlyphBitmapBoxSubpixel(&font.info, glyph, scale, scale, part, 0, &x0, &y0, &x1, &y1);
        const int w = x1 - x0, h = y1 - y0;
        if (w <= 0 || h <= 0) {
            return;  // a space
        }
        ink.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
        stbtt_MakeGlyphBitmapSubpixel(&font.info, ink.data(), w, h, w, scale, scale, part, 0, glyph);

        for (int row = 0; row < h; ++row) {
            for (int column = 0; column < w; ++column) {
                const int px = static_cast<int>(whole) + x0 + column, py = base + y0 + row;
                if (px < 0 || py < 0 || px >= image.width || py >= image.height) {
                    continue;
                }
                const float amount = static_cast<float>(ink[static_cast<std::size_t>(row * w + column)]) / 255;
                image.set(px, py, mix(image.get(px, py), colour, amount));
            }
        }
    });
}

std::vector<std::string> wrap_text(const Font& font, std::string_view text, float size, float width) {
    std::vector<std::string> lines;
    std::istringstream words{std::string(text)};
    for (std::string word; words >> word;) {
        if (!lines.empty() && text_width(font, lines.back() + " " + word, size) <= width) {
            lines.back() += " " + word;
        } else {
            lines.push_back(word);
        }
    }
    return lines;
}

std::string shorten_text(const Font& font, std::string_view text, float size, float width) {
    if (text_width(font, text, size) <= width) {
        return std::string(text);
    }
    std::string shorter(text);
    while (!shorter.empty() && text_width(font, shorter + "…", size) > width) {
        // Take off one whole character, which may be several bytes.
        while (shorter.size() > 1 && (static_cast<unsigned char>(shorter.back()) & 0xc0) == 0x80) {
            shorter.pop_back();
        }
        shorter.pop_back();
        while (!shorter.empty() && shorter.back() == ' ') {
            shorter.pop_back();
        }
    }
    return shorter + "…";
}
