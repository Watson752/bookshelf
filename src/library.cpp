#include "library.hpp"

#include <algorithm>
#include <cmath>

#include "colour.hpp"

namespace {

// Height of a mountain's slope at x, measured down from the top of the cover.
float slope(float x, float peak_x, float peak_y, float steepness) {
    return peak_y + std::abs(x - peak_x) * steepness;
}

// The colour of a cover's picture at a point. top is where the title ends.
Vec3 picture_at(const Design& design, float x, float y, float top) {
    const Vec3 cream = hex(0xf4f0e8);
    const Vec3 far = mix(design.colour, cream, 0.22f), near = mix(design.colour, hex(0x1d252b), 0.55f);
    const auto below = [y](float edge) { return smoothstep(-1, 1, y - edge); };
    const auto disc = [&](float cx, float cy, float radius) { return smoothstep(1, -1, std::hypot(x - cx, y - cy) - radius); };
    const bool room_above = top < 175;

    Vec3 colour = design.colour;
    if (design.picture == 0) {
        if (room_above) {
            colour = mix(colour, cream, 0.9f * disc(325, 258, 50));
        }
        colour = mix(colour, far, below(std::min(slope(x, 335, 375, 1.0f), slope(x, 130, 415, 0.8f))));
        return mix(colour, near, below(std::min(slope(x, 215, 425, 1.15f), slope(x, 420, 510, 0.7f))));
    }
    if (design.picture == 1) {
        colour = mix(colour, cream, 0.9f * disc(251, 415, 78));
        for (int wave = 0; wave < 4; ++wave) {
            const float n = static_cast<float>(wave);
            colour = mix(colour, mix(far, near, n / 3), below(430 + 42 * n + 9 * std::sin(x / 24 + 1.9f * n)));
        }
        return colour;
    }
    const float from_middle = std::hypot(x - 251, y - 420);
    for (const float radius : {42.0f, 74.0f, 106.0f, 138.0f}) {
        colour = mix(colour, cream, 0.75f * smoothstep(3.2f, 1.6f, std::abs(from_middle - radius)));
    }
    colour = mix(colour, cream, 0.9f * disc(251, 420, 17));
    return mix(colour, cream, 0.9f * disc(251 + 92, 420 - 53, 11));
}

}  // namespace

Image draw_cover(const std::string& title, const std::string& author, const Font& font, const Design& design) {
    constexpr int width = 480, height = 700;
    constexpr float left = 52, right = width - 30, top = 34, bottom = height - 34;  // a thin cream frame
    constexpr float middle = (left + right) / 2, text_room = right - left - 40;
    const Vec3 cream = hex(0xf4f0e8);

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

    Image image(width, height);
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            const float x = static_cast<float>(column) + 0.5f, y = static_cast<float>(row) + 0.5f;
            const float inside = std::min({x - left, right - x, y - top, bottom - y});
            Vec3 colour = mix(design.colour, picture_at(design, x, y, title_bottom), smoothstep(-1, 1, inside));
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

const char* label(Status status) {
    switch (status) {
        case Status::reading: return "Reading now";
        case Status::read: return "Read";
        case Status::want: return "Want to read";
    }
    return "";
}

std::vector<Entry> sample_books(const Font& font) {
    const auto book = [&](const char* title, const char* author, Status status, std::uint32_t colour, int picture) {
        return Entry{title, author, status, draw_cover(title, author, font, {hex(colour), picture})};
    };
    return {
        book("Frankenstein", "Mary Shelley", Status::reading, 0x566547, 0),
        book("The Time Machine", "H. G. Wells", Status::read, 0x6b3f4f, 2),
        book("Flatland", "Edwin A. Abbott", Status::read, 0x9a6d24, 0),
        book("The Art of War", "Sun Tzu", Status::read, 0x4a5a63, 1),
        book("Twenty Thousand Leagues Under the Sea", "Jules Verne", Status::want, 0x7c4a2d, 1),
        book("Meditations", "Marcus Aurelius", Status::want, 0xa93a2a, 0),
        book("The War of the Worlds", "H. G. Wells", Status::want, 0x2f4858, 2),
    };
}
