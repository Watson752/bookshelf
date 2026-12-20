#include "near.hpp"
#include "trace.hpp"

const Vec3 half_size{1, 2, 3};

TEST_CASE("box: hit from the front") {
    const auto hit = intersect_box({{0.5f, 0.5f, 10}, {0, 0, -1}}, half_size);
    REQUIRE(hit);
    CHECK(hit->distance == doctest::Approx(7));
    CHECK(hit->normal == near(0, 0, 1));
}

TEST_CASE("box: hit from the left") {
    const auto hit = intersect_box({{-5, 0, 0}, {1, 0, 0}}, half_size);
    REQUIRE(hit);
    CHECK(hit->distance == doctest::Approx(4));
    CHECK(hit->normal == near(-1, 0, 0));
}

TEST_CASE("box: a slanted ray hits the top") {
    // Goes down and right at 45 degrees, reaching y = 2 at x = 0.
    const auto hit = intersect_box({{-3, 5, 0}, normalize({1, -1, 0})}, half_size);
    REQUIRE(hit);
    CHECK(hit->distance == doctest::Approx(3 * std::sqrt(2.0f)));
    CHECK(hit->normal == near(0, 1, 0));
}

TEST_CASE("box: a slanted ray passes the corner") {
    // Crosses the x slab and the y slab, but never both at once.
    CHECK_FALSE(intersect_box({{-5, 0, 0}, normalize({1, 1, 0})}, half_size));
}

TEST_CASE("box: behind the ray doesn't count") {
    CHECK_FALSE(intersect_box({{0, 0, 10}, {0, 0, 1}}, half_size));
}

TEST_CASE("box: a ray running alongside a face misses") {
    CHECK_FALSE(intersect_box({{1.5f, 0, 10}, {0, 0, -1}}, half_size));
}

TEST_CASE("box: moved and turned") {
    // After a quarter turn the long z side lies along x, so the front face is 1 from the centre.
    const Box box{{0, 0, -4}, half_size, rotation_y(pi / 2), {1, 1, 1}};
    const auto hit = intersect({{2.5f, 0, 10}, {0, 0, -1}}, box);
    REQUIRE(hit);
    CHECK(hit->distance == doctest::Approx(13));
    CHECK(hit->normal == near(0, 0, 1));
}

TEST_CASE("diffuse: brightest facing the light") {
    CHECK(diffuse({0, 1, 0}, {0, 1, 0}) == doctest::Approx(1));
}

TEST_CASE("diffuse: half at 60 degrees") {
    CHECK(diffuse({0, 1, 0}, {std::sin(pi / 3), std::cos(pi / 3), 0}) == doctest::Approx(0.5f));
}

TEST_CASE("diffuse: never negative facing away") {
    CHECK(diffuse({0, 1, 0}, {0, -1, 0}) == 0);
}
