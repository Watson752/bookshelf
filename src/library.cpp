#include "library.hpp"

#include <algorithm>
#include <cmath>

#include "colour.hpp"

namespace {

// Height of a mountain's slope at x, measured down from the top of the cover.
float slope(float x, float peak_x, float peak_y, float steepness) {
    return peak_y + std::abs(x - peak_x) * steepness;
}

}  // namespace

Image draw_cover(const std::string& title, const std::string& author, const Font& font) {
    constexpr int width = 480, height = 700;
    constexpr float left = 52, right = width - 30, top = 34, bottom = height - 34;  // a thin cream frame
    constexpr float middle = (left + right) / 2, text_room = right - left - 40;
    const Vec3 green = hex(0x566547), cream = hex(0xf4f0e8);
    const Vec3 far = mix(green, cream, 0.22f), near = mix(green, hex(0x1d252b), 0.55f);

    // The biggest title that fits in four lines.
    float size = 78;
    std::vector<std::string> lines = wrap_text(font, title, size, text_room);
    const auto too_big = [&] {
        return lines.size() > 4 ||
               std::ranges::any_of(lines, [&](const auto& line) { return text_width(font, line, size) > text_room; });
    };
    while (size > 36 && too_big()) {
        size -= 2;
        lines = wrap_text(font, title, size, text_room);
    }
    lines.resize(std::min<std::size_t>(lines.size(), 4));
    const float title_bottom = top + 30 + size * 0.9f * static_cast<float>(lines.size());
    const bool room_for_moon = title_bottom < 175;

    Image image(width, height);
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            const float x = static_cast<float>(column) + 0.5f, y = static_cast<float>(row) + 0.5f;
            const auto below = [y](float edge) { return smoothstep(-1, 1, y - edge); };

            Vec3 colour = green;
            if (room_for_moon) {
                colour = mix(colour, cream, 0.9f * smoothstep(1, -1, std::hypot(x - 325, y - 258) - 50));
            }
            colour = mix(colour, far, below(std::min(slope(x, 335, 375, 1.0f), slope(x, 130, 415, 0.8f))));
            colour = mix(colour, near, below(std::min(slope(x, 215, 425, 1.15f), slope(x, 420, 510, 0.7f))));

            const float inside = std::min({x - left, right - x, y - top, bottom - y});
            colour = mix(green, colour, smoothstep(-1, 1, inside));
            colour = mix(colour, cream, 0.6f * smoothstep(2.5f, 1.0f, std::abs(inside)));
            image.set(column, row, colour);
        }
    }

    float baseline = top + 20 + size * 0.75f;
    for (const std::string& line : lines) {
        draw_text(image, font, shorten_text(font, line, size, text_room), middle, baseline, size, cream);
        baseline += size * 0.9f;
    }
    const float author_size = std::clamp(48 * text_room / std::max(text_width(font, author, 48), 1.0f), 30.0f, 48.0f);
    draw_text(image, font, shorten_text(font, author, author_size, text_room), middle, bottom - 28, author_size, cream);
    return image;
}
