#include "near.hpp"

TEST_CASE("vectors: cross follows the right-hand rule") {
    CHECK(cross({1, 0, 0}, {0, 1, 0}) == near(0, 0, 1));
}

TEST_CASE("vectors: normalize gives length 1") {
    CHECK(normalize({3, 0, 4}) == near(0.6f, 0, 0.8f));
}

TEST_CASE("matrices: columns are where the axes end up") {
    const Mat3 m{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}};
    CHECK(m * Vec3{0, 1, 0} == near(4, 5, 6));
    CHECK(transpose(m) * Vec3{0, 1, 0} == near(2, 5, 8));
}

TEST_CASE("rotation: no turn changes nothing") {
    CHECK(rotation_y(0) * Vec3{1, 2, 3} == near(1, 2, 3));
}

TEST_CASE("rotation: a quarter turn takes z to x, x to -z, and leaves y") {
    const Mat3 quarter = rotation_y(pi / 2);
    CHECK(quarter * Vec3{0, 0, 1} == near(1, 0, 0));
    CHECK(quarter * Vec3{1, 0, 0} == near(0, 0, -1));
    CHECK(quarter * Vec3{0, 1, 0} == near(0, 1, 0));
}

TEST_CASE("rotation: lengths stay the same") {
    CHECK(length(rotation_y(0.7f) * Vec3{1, 2, 3}) == doctest::Approx(length({1, 2, 3})));
}

TEST_CASE("rotation: the transpose undoes it") {
    const Mat3 turn = rotation_y(0.7f);
    CHECK(transpose(turn) * (turn * Vec3{1, 2, 3}) == near(1, 2, 3));
}
