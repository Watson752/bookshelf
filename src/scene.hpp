#pragma once

#include <string>
#include <vector>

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
    std::vector<Book> books;
    Box shelf;
    Light light;
};

// A camera with everything worked out that is the same for every ray of a picture.
struct View {
    Vec3 position;
    Vec3 forward, right, up;
    float half_width, half_height;  // of the picture, one unit in front of the camera
    float width, height;            // in pixels
};

View make_view(const Camera& camera, int width, int height);

// The ray from the camera through a point on the picture. x and y are in pixels from
// the top left corner, so the middle of the first pixel is (0.5, 0.5).
Ray camera_ray(const View& view, float x, float y);

// The other way round: where a point in the scene appears on the picture, in pixels. z is 0.
Vec3 project(const View& view, Vec3 point);

// A book standing at the origin. Its depth follows the cover's shape, and its spine
// takes the average colour of the cover's left edge, with the title and author running up it.
Book make_book(Image cover, const std::string& title, const std::string& author, const Font& font, float height, float thickness);
