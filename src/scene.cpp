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

Book make_book(Image cover, float height, float thickness) {
    // Average the cover's left edge, in linear colour.
    const int strip = std::max(cover.width / 16, 1);
    Vec3 sum;
    for (int y = 0; y < cover.height; ++y) {
        for (int x = 0; x < strip; ++x) {
            const std::uint8_t* p = cover.pixel(x, y);
            sum = sum + Vec3{to_linear(p[0] / 255.0f), to_linear(p[1] / 255.0f), to_linear(p[2] / 255.0f)};
        }
    }
    const float depth = height * static_cast<float>(cover.width) / static_cast<float>(cover.height);
    const Vec3 cloth = sum * (1 / static_cast<float>(strip * cover.height));
    return {.base = {}, .rotation = {}, .size = {thickness, height, depth}, .cloth = cloth, .cover = std::move(cover)};
}
