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

Image draw_cover() {
    constexpr int width = 480, height = 700;
    const Vec3 green = hex(0x566547), cream = hex(0xf4f0e8);
    const Vec3 far = mix(green, cream, 0.22f), near = mix(green, hex(0x1d252b), 0.55f);

    Image image(width, height);
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            const float x = static_cast<float>(column) + 0.5f, y = static_cast<float>(row) + 0.5f;
            const auto below = [y](float edge) { return smoothstep(-1, 1, y - edge); };

            Vec3 colour = green;
            const float moon = std::hypot(x - 318, y - 235) - 62;
            colour = mix(colour, cream, 0.9f * smoothstep(1, -1, moon));
            colour = mix(colour, far, below(std::min(slope(x, 335, 350, 1.0f), slope(x, 130, 400, 0.8f))));
            colour = mix(colour, near, below(std::min(slope(x, 215, 410, 1.15f), slope(x, 420, 500, 0.7f))));

            // Everything sits inside a thin cream frame.
            const float inside = std::min({x - 52, static_cast<float>(width) - 30 - x, y - 34,
                                           static_cast<float>(height) - 34 - y});
            colour = mix(green, colour, smoothstep(-1, 1, inside));
            colour = mix(colour, cream, 0.6f * smoothstep(2.5f, 1.0f, std::abs(inside)));

            std::uint8_t* pixel = image.pixel(column, row);
            pixel[0] = to_byte(colour.x);
            pixel[1] = to_byte(colour.y);
            pixel[2] = to_byte(colour.z);
        }
    }
    return image;
}
