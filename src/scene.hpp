#pragma once

#include <string>

#include "math.hpp"
#include "output.hpp"
#include "text.hpp"

// Colours in a scene are linear red, green, blue from 0 to 1 (see colour.hpp).

struct Camera {
    Vec3 position;
    Vec3 target;
    float vertical_fov;  // the angle between the top and bottom edges of the picture
};

struct Box {
    Vec3 centre;
    Vec3 half_size;
    Mat3 rotation;
};

// Before turning, the spine faces the viewer (+z) and the front cover faces right (+x).
struct Book {
    Vec3 base;  // middle of the bottom
    Mat3 rotation;
    Vec3 size;   // thickness, height, depth
    Vec3 cloth;  // spine and back
    Image cover;
    Image spine;  // flattened out, seen from the front
};

struct Light {
    Vec3 position;
    float radius;    // a bigger light gives softer shadows
    float strength;  // main light, at a distance of reach
    float reach;     // nearer is brighter and further is dimmer, by the square of the distance
    Vec3 to_fill;    // unit vector towards a weak second light, without shadows
    float fill;
    float ambient;   // from all around, less where something is in the way
};

struct Scene {
    Camera camera;
    Book book;
    Box shelf;
    Light light;
};

// The ray from the camera through a point on the picture. x and y are in pixels from
// the top left corner, so the middle of the first pixel is (0.5, 0.5).
Ray camera_ray(const Camera& camera, float x, float y, int width, int height);

// A book standing at the origin. Its depth follows the cover's shape, and its spine
// takes the colour of the cover's left edge, with the title running up it.
Book make_book(Image cover, const std::string& title, const Font& font, float height, float thickness);
