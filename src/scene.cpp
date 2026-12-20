#include "scene.hpp"

#include <cmath>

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
