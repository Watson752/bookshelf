#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "colour.hpp"

View make_view(const Camera& camera, int width, int height) {
    const Vec3 forward = normalize(camera.target - camera.position);
    const Vec3 right = normalize(cross(forward, {0, 1, 0}));
    const float half_height = std::tan(camera.vertical_fov / 2);
    const float w = static_cast<float>(width), h = static_cast<float>(height);
    return {camera.position, forward, right, cross(right, forward), half_height * w / h, half_height, w, h};
}

Ray camera_ray(const View& view, float x, float y) {
    // The picture is a window one unit in front of the camera.
    const float across = 2 * x / view.width - 1;
    const float upwards = 1 - 2 * y / view.height;
    return {view.position, normalize(view.forward + view.right * (across * view.half_width) +
                                     view.up * (upwards * view.half_height))};
}

Vec3 project(const View& view, Vec3 point) {
    const Vec3 path = point - view.position;
    const float depth = dot(path, view.forward);
    const float across = dot(path, view.right) / (depth * view.half_width);
    const float upwards = dot(path, view.up) / (depth * view.half_height);
    return {(across + 1) / 2 * view.width, (1 - upwards) / 2 * view.height, 0};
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
    // One line, or two if that allows clearly bigger letters.
    constexpr float room = length - 190;
    const float width = static_cast<float>(across);
    const auto fitting = [&](const std::vector<std::string>& lines, float biggest) {
        float size = biggest;
        for (const std::string& line : lines) {
            size = std::min(size, 0.98f * biggest * room / std::max(text_width(font, line, biggest), 1.0f));
        }
        return size;
    };
    std::vector<std::string> lines{title};
    float size = fitting(lines, 0.52f * width);
    const float worth_it = 1.2f * size;
    for (std::size_t space = title.find(' '); space != std::string::npos; space = title.find(' ', space + 1)) {
        const std::vector<std::string> split{title.substr(0, space), title.substr(space + 1)};
        if (const float bigger = fitting(split, 0.4f * width); bigger > std::max(size, worth_it)) {
            size = bigger;
            lines = split;
        }
    }
    size = std::max(size, 0.2f * width);
    float baseline = middle + size * (lines.size() == 1 ? 0.23f : -0.16f);
    for (const std::string& line : lines) {
        draw_text(flat, font, shorten_text(font, line, size, room), length / 2.0f, baseline, size, ink);
        baseline += 0.8f * size;
    }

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
