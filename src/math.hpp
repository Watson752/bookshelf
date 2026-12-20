#pragma once

#include <cmath>

// Axes: x points right, y up, z towards the viewer. Angles are in radians.

struct Vec3 {
    float x = 0;
    float y = 0;
    float z = 0;

    // v[0], v[1], v[2] are x, y, z. Handy for looping over the axes.
    float& operator[](int axis) { return axis == 0 ? x : axis == 1 ? y : z; }
    float operator[](int axis) const { return axis == 0 ? x : axis == 1 ? y : z; }
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator-(Vec3 v) { return {-v.x, -v.y, -v.z}; }
inline Vec3 operator*(Vec3 v, float s) { return {v.x * s, v.y * s, v.z * s}; }
inline Vec3 operator*(float s, Vec3 v) { return v * s; }
inline Vec3 operator*(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }  // for colours

// |a| |b| cos(angle between them). For unit vectors, just the cosine.
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// A vector at right angles to both. Order matters: cross(x axis, y axis) is the z axis.
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(Vec3 v) { return v * (1 / length(v)); }

// A 3x3 matrix, stored as columns. Each column is where that axis ends up.
struct Mat3 {
    Vec3 x{1, 0, 0};
    Vec3 y{0, 1, 0};
    Vec3 z{0, 0, 1};
};

inline Vec3 operator*(const Mat3& m, Vec3 v) { return m.x * v.x + m.y * v.y + m.z * v.z; }

// Swaps rows and columns. For a rotation, this is the rotation that undoes it.
inline Mat3 transpose(const Mat3& m) {
    return {{m.x.x, m.y.x, m.z.x}, {m.x.y, m.y.y, m.z.y}, {m.x.z, m.y.z, m.z.z}};
}

// A turn around the vertical axis. A positive angle takes +z towards +x.
inline Mat3 rotation_y(float radians) {
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    return {{c, 0, -s}, {0, 1, 0}, {s, 0, c}};
}

// The points origin + t * direction, for t > 0. The direction has length 1.
struct Ray {
    Vec3 origin;
    Vec3 direction;
};
