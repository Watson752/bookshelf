#pragma once

#include "math.hpp"

// Colours are red, green, blue from 0 to 1.

struct Camera {
    Vec3 position;
    Vec3 target;
    float vertical_fov;  // the angle between the top and bottom edges of the picture
};

struct Box {
    Vec3 centre;
    Vec3 half_size;
    Mat3 rotation;
    Vec3 colour;
};

struct Light {
    Vec3 to_light;   // unit vector pointing at the light, the same everywhere
    float strength;  // main light
    float ambient;   // light that reaches every surface, even facing away
};

struct Scene {
    Camera camera;
    Box box;
    Light light;
    Vec3 background;
};

// The ray from the camera through a point on the picture. x and y are in pixels from
// the top left corner, so the middle of the first pixel is (0.5, 0.5).
Ray camera_ray(const Camera& camera, float x, float y, int width, int height);
