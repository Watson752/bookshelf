#pragma once

#include <optional>

#include "math.hpp"
#include "output.hpp"
#include "scene.hpp"

struct Hit {
    float distance;  // along the ray
    Vec3 normal;     // unit vector pointing straight out of the surface
};

// Where a ray first meets an unturned box centred on the origin, reaching half_size
// each way along every axis. Empty if it misses or the box is behind the ray.
// The ray must start outside the box.
std::optional<Hit> intersect_box(const Ray& ray, Vec3 half_size);

// The same for a box that has been moved and turned.
std::optional<Hit> intersect(const Ray& ray, const Box& box);

// How much light a surface catches, from 0 to 1. Both vectors have length 1.
float diffuse(Vec3 normal, Vec3 to_light);

Image render(const Scene& scene, int width, int height);
