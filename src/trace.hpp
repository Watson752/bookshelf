#pragma once

#include <optional>
#include <vector>

#include "math.hpp"
#include "output.hpp"
#include "scene.hpp"

struct Hit {
    float distance;  // along the ray
    Vec3 normal;     // unit vector pointing straight out of the surface
};

// Where a ray first meets an unturned box centred on the origin, reaching half_size
// each way along every axis. Empty if it misses or the box is behind the ray.
// The ray must start outside the box.
std::optional<Hit> intersect_box(const Ray& ray, Vec3 half_size);

// The same for a box that has been moved and turned.
std::optional<Hit> intersect(const Ray& ray, const Box& box);

enum class Surface { cover, cloth, spine, pages };

struct BookHit {
    float distance;
    Vec3 normal;
    Surface surface;
    Vec3 local;  // the point in the book's own space: base at the origin, not turned
};

std::optional<BookHit> intersect(const Ray& ray, const Book& book);

// How much light a surface catches, from 0 to 1. Both vectors have length 1.
float diffuse(Vec3 normal, Vec3 to_light);

// What one pixel sees, without the colours that depend on the theme.
struct Layer {
    Vec3 book;              // the books' finished colour, times how much of the pixel they fill
    float cloth_light = 0;  // light on spines and backs, whose colour comes from the theme
    float ink_light = 0;    // light on the letters on spines
    float book_cover = 0;   // how much of the pixel books fill, 0 to 1
    float shelf_light = 0;  // light on the shelf, times how much of the pixel it fills
    float shelf_cover = 0;
    Vec3 low{1, 1, 1};      // a box around every point this pixel sees. Empty if low is above high.
    Vec3 high{-1, -1, -1};
};

struct Layers {
    int width;
    int height;
    std::vector<Layer> pixels;
};

struct Theme {
    Vec3 background;
    Vec3 shelf;
    Vec3 cloth;  // spines and backs of books
    Vec3 ink;
    Vec3 accent;
};

// The slow part. Uses every core, and gives the same result however many there are.
Layers trace(const Scene& scene, int width, int height, int samples);

// The same picture as trace(scene), but much quicker when only one book differs from the scene
// of `before`: pixels that book can't reach, not even with its shadow, are copied. Pass the book
// where it is now if it was added, or where it was if it was taken away.
// Pixels that see the changed book take book_samples, and all others take samples, so that
// still things look exactly the same in every frame.
Layers retrace(const Layers& before, const Scene& scene, const Book& changed, int samples, int book_samples);

// The quick part, once per theme.
Image colour(const Layers& layers, const Theme& theme);
