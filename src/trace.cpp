#include "trace.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

std::optional<Hit> intersect_box(const Ray& ray, Vec3 half_size) {
    // The box is where three slabs overlap: the ray is inside from the last entry to the first exit.
    float enter = -std::numeric_limits<float>::infinity();
    float leave = std::numeric_limits<float>::infinity();
    Vec3 normal;
    for (int axis = 0; axis < 3; ++axis) {
        const float origin = ray.origin[axis];
        const float direction = ray.direction[axis];
        if (direction == 0) {  // runs alongside this slab: always inside it, or never
            if (std::abs(origin) > half_size[axis]) {
                return std::nullopt;
            }
            continue;
        }
        const float side = direction > 0 ? -1.0f : 1.0f;  // the face it enters through
        const float in = (side * half_size[axis] - origin) / direction;
        const float out = (-side * half_size[axis] - origin) / direction;
        if (in > enter) {
            enter = in;
            normal = {};
            normal[axis] = side;
        }
        leave = std::min(leave, out);
    }
    if (enter <= 0 || enter > leave) {
        return std::nullopt;
    }
    return Hit{enter, normal};
}

float diffuse(Vec3 normal, Vec3 to_light) { return std::max(0.0f, dot(normal, to_light)); }

std::optional<Hit> intersect(const Ray& ray, const Box& box) {
    // Undo the box's move and turn on the ray, so the box itself is plain again.
    // Turning keeps lengths, so the distance we get back is already right.
    const Mat3 undo = transpose(box.rotation);
    const Ray local{undo * (ray.origin - box.centre), undo * ray.direction};

    std::optional<Hit> hit = intersect_box(local, box.half_size);
    if (hit) {
        hit->normal = box.rotation * hit->normal;
    }
    return hit;
}

namespace {

Vec3 colour_along(const Ray& ray, const Scene& scene) {
    const std::optional<Hit> hit = intersect(ray, scene.box);
    if (!hit) {
        return scene.background;
    }
    const Light& light = scene.light;
    return scene.box.colour * (light.ambient + light.strength * diffuse(hit->normal, light.to_light));
}

std::uint8_t to_byte(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255));
}

}  // namespace

Image render(const Scene& scene, int width, int height) {
    Image image(width, height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const Ray ray =
                camera_ray(scene.camera, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, width, height);
            const Vec3 colour = colour_along(ray, scene);
            std::uint8_t* pixel = image.pixel(x, y);
            pixel[0] = to_byte(colour.x);
            pixel[1] = to_byte(colour.y);
            pixel[2] = to_byte(colour.z);
        }
    }
    return image;
}
