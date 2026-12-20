#include "near.hpp"
#include "scene.hpp"

// Five units back, looking at the origin. A 90 degree view reaches 1 up for every 1 forward.
const Camera straight{{0, 0, 5}, {0, 0, 0}, pi / 2};

TEST_CASE("camera: the middle of the picture looks at the target") {
    const Camera camera{{3, 2, 5}, {0, 1, 0}, pi / 4};
    const Ray ray = camera_ray(camera, 100, 50, 200, 100);
    CHECK(ray.origin == near(camera.position));
    CHECK(ray.direction == near(normalize(camera.target - camera.position)));
}

TEST_CASE("camera: the top edge is up, at half the field of view") {
    CHECK(camera_ray(straight, 100, 0, 200, 100).direction == near(normalize({0, 1, -1})));
}

TEST_CASE("camera: the right edge is right, and wider because the picture is wider") {
    CHECK(camera_ray(straight, 200, 50, 200, 100).direction == near(normalize({2, 0, -1})));
}

TEST_CASE("camera: directions have length 1, even in a corner") {
    const Camera camera{{3, 2, 5}, {0, 1, 0}, pi / 4};
    CHECK(length(camera_ray(camera, 0, 0, 200, 100).direction) == doctest::Approx(1));
}
