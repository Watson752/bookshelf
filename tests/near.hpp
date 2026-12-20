#pragma once

#include <numbers>
#include <ostream>

#include "doctest.h"
#include "math.hpp"

constexpr float pi = std::numbers::pi_v<float>;

// Lets a test say CHECK(v == near(1, 0, 0)), allowing for float rounding.
struct Near {
    Vec3 v;
};
inline Near near(float x, float y, float z) { return {{x, y, z}}; }
inline Near near(Vec3 v) { return {v}; }

inline bool operator==(Vec3 a, Near b) {
    return a.x == doctest::Approx(b.v.x) && a.y == doctest::Approx(b.v.y) && a.z == doctest::Approx(b.v.z);
}
inline std::ostream& operator<<(std::ostream& out, Vec3 v) {
    return out << '(' << v.x << ", " << v.y << ", " << v.z << ')';
}
inline std::ostream& operator<<(std::ostream& out, Near n) { return out << n.v; }
