#include "near.hpp"
#include "scene.hpp"

// Five units back, looking at the origin. A 90 degree view reaches 1 up for every 1 forward.
const Camera straight{{0, 0, 5}, {0, 0, 0}, pi / 2};

TEST_CASE("camera: the middle of the picture looks at the target") {
    const Camera camera{{3, 2, 5}, {0, 1, 0}, pi / 4};
    const Ray ray = camera_ray(make_view(camera, 200, 100), 100, 50);
    CHECK(ray.origin == near(camera.position));
    CHECK(ray.direction == near(normalize(camera.target - camera.position)));
}

TEST_CASE("camera: the top edge is up, at half the field of view") {
    CHECK(camera_ray(make_view(straight, 200, 100), 100, 0).direction == near(normalize({0, 1, -1})));
}

TEST_CASE("camera: the right edge is right, and wider because the picture is wider") {
    CHECK(camera_ray(make_view(straight, 200, 100), 200, 50).direction == near(normalize({2, 0, -1})));
}

TEST_CASE("camera: directions have length 1, even in a corner") {
    const Camera camera{{3, 2, 5}, {0, 1, 0}, pi / 4};
    CHECK(length(camera_ray(make_view(camera, 200, 100), 0, 0).direction) == doctest::Approx(1));
}

TEST_CASE("camera: project undoes camera_ray") {
    const View view = make_view({{3, 2, 5}, {0, 1, 0}, pi / 4}, 200, 100);
    const Ray ray = camera_ray(view, 30, 80);
    CHECK(project(view, ray.origin + ray.direction * 4) == near(30, 80, 0));
}
