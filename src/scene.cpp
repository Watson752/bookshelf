#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "colour.hpp"

Ray camera_ray(const Camera& camera, float x, float y, int width, int height) {
    const Vec3 forward = normalize(camera.target - camera.position);
    const Vec3 right = normalize(cross(forward, {0, 1, 0}));
    const Vec3 up = cross(right, forward);

    // The picture is a window one unit in front of the camera.
    const float half_height = std::tan(camera.vertical_fov / 2);
    const float half_width = half_height * static_cast<float>(width) / static_cast<float>(height);
    const float across = 2 * x / static_cast<float>(width) - 1;
    const float upwards = 1 - 2 * y / static_cast<float>(height);
    return {camera.position, normalize(forward + right * (across * half_width) + up * (upwards * half_height))};
}

namespace {

Image draw_spine(Vec3 cloth, const std::string& title, const Font& font, float shape) {
    // Draw it lying on its side, then stand it up so the title reads from bottom to top.
    constexpr int length = 1000;
    const int across = std::max(static_cast<int>(std::lround(length * shape)), 1);
    const float middle = static_cast<float>(across) / 2;
    const Vec3 ink = brightness(cloth) > 0.4f ? hex(0x1d252b) : hex(0xf4f0e8);

    Image flat(length, across);
    for (int y = 0; y < across; ++y) {
        for (int x = 0; x < length; ++x) {
            const float from_end = static_cast<float>(std::min(x, length - 1 - x));
            flat.set(x, y, mix(cloth, ink, 0.5f * smoothstep(4, 2, std::abs(from_end - 60))));
        }
    }
    constexpr float room = length - 190;
    const float widest = static_cast<float>(across) * 0.52f;
    const float size = std::clamp(widest * room / std::max(text_width(font, title, widest), 1.0f), widest * 0.6f, widest);
    draw_text(flat, font, shorten_text(font, title, size, room), length / 2.0f, middle + size * 0.23f, size, ink);

    Image spine(across, length);
    for (int y = 0; y < length; ++y) {
        for (int x = 0; x < across; ++x) {
            std::copy_n(flat.pixel(length - 1 - y, x), 3, spine.pixel(x, y));
        }
    }
    return spine;
}

}  // namespace

Book make_book(Image cover, const std::string& title, const Font& font, float height, float thickness) {
    // Average the cover's left edge, in linear colour.
    const int strip = std::max(cover.width / 16, 1);
    Vec3 sum;
    for (int y = 0; y < cover.height; ++y) {
        for (int x = 0; x < strip; ++x) {
            sum = sum + cover.get(x, y);
        }
    }
    const float depth = height * static_cast<float>(cover.width) / static_cast<float>(cover.height);
    const Vec3 cloth = sum * (1 / static_cast<float>(strip * cover.height));
    return {.base = {},
            .rotation = {},
            .size = {thickness, height, depth},
            .cloth = cloth,
            .cover = std::move(cover),
            .spine = draw_spine(cloth, title, font, thickness / height)};
}
