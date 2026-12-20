#include "trace.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <thread>

#include "colour.hpp"

namespace {

constexpr float infinity = std::numeric_limits<float>::infinity();
constexpr float tiny = 1e-4f;  // start new rays just off the surface, so they don't hit it again
constexpr float nearby = 0.4f;  // things further away than this don't dim the ambient light

// The stretch of a ray inside a solid, with the surface normals at both ends.
struct Span {
    float enter = -infinity;
    float leave = infinity;
    Vec3 enter_normal;
    Vec3 leave_normal;
};

// Inside both solids.
std::optional<Span> overlap(const Span& a, const Span& b) {
    Span both = a;
    if (b.enter > both.enter) {
        both.enter = b.enter;
        both.enter_normal = b.enter_normal;
    }
    if (b.leave < both.leave) {
        both.leave = b.leave;
        both.leave_normal = b.leave_normal;
    }
    if (both.enter > both.leave) {
        return std::nullopt;
    }
    return both;
}

// A box is where three slabs overlap: inside from the last entry to the first exit.
std::optional<Span> span_box(const Ray& ray, Vec3 low, Vec3 high) {
    Span span;
    for (int axis = 0; axis < 3; ++axis) {
        const float origin = ray.origin[axis];
        const float direction = ray.direction[axis];
        if (direction == 0) {  // runs alongside this slab: always inside it, or never
            if (origin < low[axis] || origin > high[axis]) {
                return std::nullopt;
            }
            continue;
        }
        const bool forwards = direction > 0;
        const float in = ((forwards ? low[axis] : high[axis]) - origin) / direction;
        const float out = ((forwards ? high[axis] : low[axis]) - origin) / direction;
        if (in > span.enter) {
            span.enter = in;
            span.enter_normal = {};
            span.enter_normal[axis] = forwards ? -1.0f : 1.0f;
        }
        if (out < span.leave) {
            span.leave = out;
            span.leave_normal = {};
            span.leave_normal[axis] = forwards ? 1.0f : -1.0f;
        }
    }
    if (span.enter > span.leave) {
        return std::nullopt;
    }
    return span;
}

// An endless upright cylinder around the line x = 0, z = centre_z.
std::optional<Span> span_cylinder(const Ray& ray, float centre_z, float radius) {
    const float ox = ray.origin.x, oz = ray.origin.z - centre_z;
    const float dx = ray.direction.x, dz = ray.direction.z;
    const float a = dx * dx + dz * dz;
    const float b = ox * dx + oz * dz;
    const float c = ox * ox + oz * oz - radius * radius;
    if (a == 0) {  // straight up or down
        return c <= 0 ? std::optional<Span>(Span{}) : std::nullopt;
    }
    const float root = b * b - a * c;
    if (root < 0) {
        return std::nullopt;
    }
    const float enter = (-b - std::sqrt(root)) / a, leave = (-b + std::sqrt(root)) / a;
    const auto normal = [&](float t) { return Vec3{(ox + t * dx) / radius, 0, (oz + t * dz) / radius}; };
    return Span{enter, leave, normal(enter), normal(leave)};
}

// The parts of a book, measured from its size. The spine is a thin curved shell.
struct Shape {
    explicit Shape(Vec3 size)
        : half(size.x / 2),
          height(size.y),
          back(-size.z / 2),
          bulge(size.x * 0.12f),
          joint(size.z / 2 - bulge),
          board(size.y * 0.016f),
          inset(size.y * 0.013f),
          radius((half * half + bulge * bulge) / (2 * bulge)),
          centre_z(joint + bulge - radius) {}

    Vec3 low() const { return {-half, 0, back}; }
    Vec3 high() const { return {half, height, joint + bulge}; }

    float half, height;
    float back;      // fore-edge of the covers
    float bulge;     // how far the spine curves out
    float joint;     // where the covers meet the spine
    float board;     // thickness of the covers
    float inset;     // how far the pages sit inside the covers
    float radius;    // of the spine's curve
    float centre_z;
};

Ray into_local(const Ray& ray, const Mat3& rotation, Vec3 origin) {
    // Undo the object's move and turn on the ray. Turning keeps lengths, so distances still hold.
    const Mat3 undo = transpose(rotation);
    return {undo * (ray.origin - origin), undo * ray.direction};
}

// A book with everything worked out that is the same for every ray.
struct Solid {
    explicit Solid(const Book& b) : book(&b), shape(b.size), undo(transpose(b.rotation)),
          centre(b.base + b.rotation * ((shape.low() + shape.high()) * 0.5f)),
          radius_squared(dot(shape.high() - shape.low(), shape.high() - shape.low()) * 0.2501f) {}

    // Quick check against a ball around the book, before the exact one.
    bool might_hit(const Ray& ray) const {
        const Vec3 path = centre - ray.origin;
        const float along = dot(path, ray.direction);
        const float away = dot(path, path) - along * along;
        return away <= radius_squared && (along > 0 || dot(path, path) <= radius_squared);
    }

    const Book* book;
    Shape shape;
    Mat3 undo;
    Vec3 centre;
    float radius_squared;
};

std::optional<BookHit> intersect(const Ray& ray, const Solid& solid) {
    if (!solid.might_hit(ray)) {
        return std::nullopt;
    }
    const Shape& s = solid.shape;
    const Ray local{solid.undo * (ray.origin - solid.book->base), solid.undo * ray.direction};
    const float front = s.joint + s.bulge;

    // Most rays miss the whole book, so check that first.
    const std::optional<Span> bounds = span_box(local, s.low(), s.high());
    if (!bounds || bounds->leave <= 0) {
        return std::nullopt;
    }

    std::optional<BookHit> nearest;
    const auto consider = [&](float distance, Vec3 normal, Surface surface) {
        if (distance > 0 && (!nearest || distance < nearest->distance)) {
            nearest = BookHit{distance, normal, surface, {}};
        }
    };

    if (const auto right = span_box(local, {s.half - s.board, 0, s.back}, {s.half, s.height, s.joint})) {
        consider(right->enter, right->enter_normal, right->enter_normal.x > 0 ? Surface::cover : Surface::cloth);
    }
    if (const auto left = span_box(local, {-s.half, 0, s.back}, {-s.half + s.board, s.height, s.joint})) {
        consider(left->enter, left->enter_normal, Surface::cloth);
    }

    const float page_half = s.half - s.board;
    if (const auto pages = span_box(local, {-page_half, s.inset, s.back + s.inset},
                                    {page_half, s.height - s.inset, s.joint})) {
        consider(pages->enter, pages->enter_normal, Surface::pages);
    }

    // The spine: the outer curve with the inner one hollowed out, and pages filling the hollow.
    const auto inner = span_cylinder(local, s.centre_z, s.radius - s.board);
    if (const auto outer = span_cylinder(local, s.centre_z, s.radius)) {
        if (const auto slab = span_box(local, {-s.half, 0, s.joint}, {s.half, s.height, front})) {
            if (const auto spine = overlap(*outer, *slab)) {
                if (!inner || spine->enter < inner->enter || spine->enter > inner->leave) {
                    consider(spine->enter, spine->enter_normal, Surface::spine);
                } else if (inner->leave < spine->leave) {
                    consider(inner->leave, -inner->leave_normal, Surface::cloth);
                }
            }
        }
    }
    if (inner) {
        if (const auto slab = span_box(local, {-page_half, s.inset, s.joint}, {page_half, s.height - s.inset, front})) {
            if (const auto pages = overlap(*inner, *slab)) {
                consider(pages->enter, pages->enter_normal, Surface::pages);
            }
        }
    }

    if (nearest) {
        nearest->local = local.origin + local.direction * nearest->distance;
        nearest->normal = solid.book->rotation * nearest->normal;
    }
    return nearest;
}

// How far along the cover from spine to fore-edge, 0 to 1.
float across_cover(const Shape& shape, Vec3 local) { return (shape.joint - local.z) / (shape.joint - shape.back); }

Vec3 read_pixel(const Image& image, int x, int y) {
    return image.get(std::clamp(x, 0, image.width - 1), std::clamp(y, 0, image.height - 1));
}

// The image at u, v (0 to 1 from the top left), blended between the four nearest pixels.
Vec3 read_image(const Image& image, float u, float v) {
    const float x = u * static_cast<float>(image.width) - 0.5f, y = v * static_cast<float>(image.height) - 0.5f;
    const int left = static_cast<int>(std::floor(x)), top = static_cast<int>(std::floor(y));
    const float fx = x - std::floor(x), fy = y - std::floor(y);
    return mix(mix(read_pixel(image, left, top), read_pixel(image, left + 1, top), fx),
               mix(read_pixel(image, left, top + 1), read_pixel(image, left + 1, top + 1), fx), fy);
}

std::uint32_t scramble(std::uint32_t x) {
    x = (x ^ (x >> 16)) * 0x7feb352du;
    x = (x ^ (x >> 15)) * 0x846ca68bu;
    return x ^ (x >> 16);
}

struct Material {
    Vec3 colour;
    float shine;
    float cloth = 0;  // how much of the theme's cloth and ink colours to add
    float ink = 0;
};

Material material_at(const Book& book, const Shape& shape, const BookHit& hit) {
    const Vec3 p = hit.local;
    switch (hit.surface) {
        case Surface::cover:
            return {read_image(book.cover, across_cover(shape, p), 1 - p.y / shape.height), 0.16f};
        case Surface::spine: {
            // Measure around the curve, so the title isn't stretched towards the edges.
            const float edge = std::asin(shape.half / shape.radius);
            const float around = std::asin(std::clamp(p.x / shape.radius, -1.0f, 1.0f)) / edge;
            const float ink = read_image(book.spine, (around + 1) / 2, 1 - p.y / shape.height).x;
            return {{}, 0.10f, book.tone * (1 - ink), ink};
        }
        case Surface::cloth:
            return {{}, 0.10f, book.tone};
        case Surface::pages: {
            // Sheets lie side by side along the thickness, each a slightly different shade.
            const float sheet = std::floor((p.x / shape.half + 1) * 14);
            const float shade = static_cast<float>(scramble(static_cast<std::uint32_t>(sheet) + 1) >> 16) / 65536;
            return {hex(0xe4dac6) * (0.65f + 0.35f * shade), 0};
        }
    }
    return {};
}

// Evenly spread "random" numbers: each pixel starts somewhere else, then takes the same
// well-spaced steps. Whole-number arithmetic, so it is the same on every machine.
class Random {
public:
    Random(int x, int y, int index) {
        std::uint32_t seed = scramble(static_cast<std::uint32_t>(y) * 65536u + static_cast<std::uint32_t>(x) + 1);
        for (std::size_t i = 0; i < values_.size(); ++i) {
            seed = scramble(seed + 0x9e3779b9u);
            values_[i] = seed + static_cast<std::uint32_t>(index) * steps[i];
        }
    }
    float operator[](std::size_t i) const { return static_cast<float>(values_[i] >> 8) / 16777216.0f; }

private:
    // Powers of 1/g, where g solves g^7 = g + 1, as fractions of 2^32.
    static constexpr std::array<std::uint32_t, 6> steps{3859688306u, 3468523226u, 3117001274u,
                                                        2801104767u, 2517223199u, 2262111973u};
    std::array<std::uint32_t, 6> values_{};
};

Vec3 on_sphere(float a, float b) {
    const float y = 1 - 2 * a, ring = std::sqrt(std::max(0.0f, 1 - y * y));
    const float angle = 2 * std::numbers::pi_v<float> * b;
    return {ring * std::cos(angle), y, ring * std::sin(angle)};
}

struct World {
    explicit World(const Scene& s) : scene(&s), books(s.books.begin(), s.books.end()) {}

    const Scene* scene;
    std::vector<Solid> books;
};

bool blocked(const Ray& ray, const World& world) {
    return std::ranges::any_of(world.books, [&](const Solid& book) { return intersect(ray, book).has_value(); }) ||
           intersect(ray, world.scene->shelf).has_value();
}

// How much something close by shuts out light along a ray: 1 when touching, 0 from `nearby` on.
float closed_in(const Ray& ray, const World& world) {
    float distance = nearby;
    for (const Solid& book : world.books) {
        if (const auto hit = intersect(ray, book)) {
            distance = std::min(distance, hit->distance);
        }
    }
    if (const auto hit = intersect(ray, world.scene->shelf)) {
        distance = std::min(distance, hit->distance);
    }
    return 1 - smoothstep(nearby / 2, nearby, distance);
}

struct Lighting {
    float matt;   // multiplies the surface's own colour
    float shine;  // white, added on top
};

// face is the true surface direction. normal may be tilted to fake a small dent.
Lighting light_at(const World& world, Vec3 point, Vec3 face, Vec3 normal, Vec3 to_eye, const Random& random) {
    const Light& light = world.scene->light;
    const Vec3 start = point + face * tiny;
    Lighting result{light.fill * diffuse(normal, light.to_fill), 0};

    // Aim at a random point on the light. Averaged over many samples, the shadow's edge goes soft.
    const Vec3 path = light.position + light.radius * on_sphere(random[2], random[3]) - start;
    const Vec3 to_light = normalize(path);
    const float strength = light.strength * light.reach * light.reach / dot(path, path);
    if (dot(face, to_light) > 0 && !blocked({start, to_light}, world)) {
        result.matt += strength * diffuse(normal, to_light);
        const Vec3 halfway = normalize(to_light + to_eye);
        result.shine = strength * std::pow(diffuse(normal, halfway), 6.0f);  // low power: a broad, faint sheen
    }

    // Ambient light comes mostly from above and gets darker in corners, where something blocks it.
    const float from_above = 0.75f + 0.25f * face.y;
    const Vec3 sky = normalize(face + 0.999f * on_sphere(random[4], random[5]));
    result.matt += light.ambient * from_above * (1 - 0.7f * closed_in({start, sky}, world));
    return result;
}

// Smooth noise from -1 to 1: random values on a grid, blended in between.
float noise(float x, float y) {
    const float left = std::floor(x), top = std::floor(y);
    const auto corner = [&](float dx, float dy) {
        const auto column = static_cast<std::uint32_t>(static_cast<std::int32_t>(left + dx));
        const auto row = static_cast<std::uint32_t>(static_cast<std::int32_t>(top + dy));
        return static_cast<float>(scramble(scramble(column) + row) >> 16) / 32768 - 1;
    };
    const float fx = smoothstep(0, 1, x - left), fy = smoothstep(0, 1, y - top);
    return std::lerp(std::lerp(corner(0, 0), corner(1, 0), fx), std::lerp(corner(0, 1), corner(1, 1), fx), fy);
}

// How bright the wood is: faint grain running along the shelf, and a darker front edge.
float wood(Vec3 p, Vec3 normal) {
    const bool top = normal.y > 0.5f;
    const float across = (top ? p.z : p.y) + 0.02f * noise(p.x * 2.5f, 7);  // the lines wander a little
    const float grain = 0.6f * noise(p.x * 1.5f, across * 45) + 0.4f * noise(p.x * 4, across * 130);
    return (top ? 1.0f : 0.62f) * (1 + 0.05f * grain);
}

// Darkens the shelf right around a book's foot. Fades as the book lifts off.
float contact_shadow(const Solid& book, Vec3 point) {
    const Shape& shape = book.shape;
    const Vec3 p = book.undo * (point - book.book->base);
    // Distance to the foot: a rectangle up to the joint, plus the curved spine in front of it.
    const float beside = std::max(std::abs(p.x) - shape.half, 0.0f);
    const float curve = std::hypot(std::min(std::abs(p.x), shape.half), p.z - shape.centre_z) - shape.radius;
    const float to_block = std::hypot(beside, std::max({shape.back - p.z, p.z - shape.joint, 0.0f}));
    const float to_spine = std::hypot(beside, std::max({curve, shape.joint - p.z, 0.0f}));
    const float away = std::min(to_block, to_spine) + 2 * std::abs(p.y);
    return away > nearby ? 1 : 1 - 0.45f * std::exp(-away / 0.07f) - 0.35f * std::exp(-away / 0.015f);
}

// Adds what one ray sees. Returns the book it hit, if any.
const Book* add_sample(Layer& layer, const World& world, const Ray& ray, const Random& random) {
    std::optional<BookHit> hit;
    const Solid* book = nullptr;
    for (const Solid& candidate : world.books) {
        const std::optional<BookHit> next = intersect(ray, candidate);
        if (next && (!hit || next->distance < hit->distance)) {
            hit = next;
            book = &candidate;
        }
    }
    const std::optional<Hit> shelf = intersect(ray, world.scene->shelf);
    const Vec3 to_eye = -ray.direction;
    const auto see = [&](float distance) {
        const Vec3 point = ray.origin + ray.direction * distance;
        const bool first = layer.low.x > layer.high.x;
        for (int axis = 0; axis < 3; ++axis) {
            layer.low[axis] = first ? point[axis] : std::min(layer.low[axis], point[axis]);
            layer.high[axis] = first ? point[axis] : std::max(layer.high[axis], point[axis]);
        }
        return point;
    };

    if (hit && (!shelf || hit->distance < shelf->distance)) {
        Vec3 normal = hit->normal;
        if (hit->surface == Surface::cover) {
            // The groove where a hardcover bends: tilt the normal down one side and up the other.
            const float x = (across_cover(book->shape, hit->local) - 0.055f) / 0.012f;
            normal = normalize(normal + book->book->rotation * Vec3{0, 0, 0.9f * x * std::exp(-x * x)});
        }
        const Lighting light = light_at(world, see(hit->distance), hit->normal, normal, to_eye, random);
        const Material material = material_at(*book->book, book->shape, *hit);
        const float shine = material.shine * light.shine;
        layer.book = layer.book + material.colour * light.matt + Vec3{shine, shine, shine};
        layer.cloth_light += material.cloth * light.matt;
        layer.ink_light += material.ink * light.matt;
        layer.book_cover += 1;
        return book->book;
    }
    if (shelf) {
        const Vec3 point = see(shelf->distance);
        float light = light_at(world, point, shelf->normal, shelf->normal, to_eye, random).matt *
                      wood(point - world.scene->shelf.centre, shelf->normal);
        if (shelf->normal.y > 0.5f) {
            for (const Solid& standing : world.books) {
                light *= contact_shadow(standing, point);
            }
        }
        layer.shelf_light += light;
        layer.shelf_cover += 1;
    }
    return nullptr;
}

// A rectangle of pixels that an object can't reach outside of.
struct Area {
    float left = infinity, top = infinity, right = -infinity, bottom = -infinity;

    bool contains(int x, int y) const {
        const float px = static_cast<float>(x), py = static_cast<float>(y);
        return px + 1 >= left && px <= right && py + 1 >= top && py <= bottom;
    }
};

// Project the eight corners of the box around an object. Everything inside lands between them.
Area area_on_picture(const View& view, const Mat3& rotation, Vec3 origin, Vec3 low, Vec3 high) {
    Area area;
    for (int corner = 0; corner < 8; ++corner) {
        const Vec3 local{corner & 1 ? high.x : low.x, corner & 2 ? high.y : low.y, corner & 4 ? high.z : low.z};
        const Vec3 p = project(view, origin + rotation * local);
        area.left = std::min(area.left, p.x - 1);  // a pixel to spare, for rounding
        area.right = std::max(area.right, p.x + 1);
        area.top = std::min(area.top, p.y - 1);
        area.bottom = std::max(area.bottom, p.y + 1);
    }
    return area;
}

Area area_on_picture(const View& view, const Solid& book) {
    return area_on_picture(view, book.book->rotation, book.book->base, book.shape.low(), book.shape.high());
}

// Whether a book could change what a pixel sees, apart from standing in front of it: by being
// near enough to dim the ambient light, or by coming between it and any part of the main light.
bool could_shade(const Solid& book, const Light& light, const Layer& seen) {
    if (seen.low.x > seen.high.x) {
        return false;  // only background
    }
    const Vec3 low = book.shape.low(), high = book.shape.high();
    const Vec3 centre = (seen.low + seen.high) * 0.5f;
    const float radius = length(seen.high - seen.low) / 2 + 2 * tiny;

    const Vec3 local = book.undo * (centre - book.book->base);
    Vec3 gap;
    for (int axis = 0; axis < 3; ++axis) {
        gap[axis] = std::max({low[axis] - local[axis], local[axis] - high[axis], 0.0f});
    }
    if (length(gap) < nearby + radius) {
        return true;
    }
    // Lines to all parts of the light make a cone, with its tip here. One line to the middle
    // stands for all of them, if the book is fattened by the cone's width at its far side.
    const Vec3 path = light.position - centre;
    const float far_side = length(book.centre - centre) + std::sqrt(book.radius_squared);
    const float spread = radius + light.radius * std::min(far_side / (length(path) - light.radius), 1.0f);
    const Vec3 fatten{spread, spread, spread};
    const auto between = span_box({local, book.undo * normalize(path)}, low - fatten, high + fatten);
    return between && between->leave > 0 && between->enter < length(path);
}

// Calls work(y) for every row. Each thread takes the next free row until none are left.
template <typename Work>
void for_each_row(int height, Work work) {
    std::atomic<int> next_row = 0;
    std::vector<std::jthread> threads;
    for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency()); ++i) {
        threads.emplace_back([&] {
            for (int y = next_row++; y < height; y = next_row++) {
                work(y);
            }
        });
    }
}  // jthreads wait for their work to finish here

// special is a book with its own number of samples, or null.
Layer trace_pixel(const World& world, const View& view, int x, int y, int samples, const Book* special, int special_samples) {
    Layer sum;
    int taken = 0, wanted = samples;
    while (taken < wanted) {
        const Random random(x, y, taken++);
        const Ray ray = camera_ray(view, static_cast<float>(x) + random[0], static_cast<float>(y) + random[1]);
        if (const Book* book = add_sample(sum, world, ray, random); book && book == special) {
            wanted = special_samples;
        }
    }
    const float share = 1 / static_cast<float>(taken);
    sum.book = sum.book * share;
    sum.cloth_light *= share;
    sum.ink_light *= share;
    sum.book_cover *= share;
    sum.shelf_light *= share;
    sum.shelf_cover *= share;
    return sum;
}

}  // namespace

std::optional<Hit> intersect_box(const Ray& ray, Vec3 half_size) {
    const std::optional<Span> span = span_box(ray, -half_size, half_size);
    if (!span || span->enter <= 0) {
        return std::nullopt;
    }
    return Hit{span->enter, span->enter_normal};
}

std::optional<Hit> intersect(const Ray& ray, const Box& box) {
    std::optional<Hit> hit = intersect_box(into_local(ray, box.rotation, box.centre), box.half_size);
    if (hit) {
        hit->normal = box.rotation * hit->normal;
    }
    return hit;
}

std::optional<BookHit> intersect(const Ray& ray, const Book& book) { return intersect(ray, Solid(book)); }

float diffuse(Vec3 normal, Vec3 to_light) { return std::max(0.0f, dot(normal, to_light)); }

Layers trace(const Scene& scene, int width, int height, int samples) {
    Layers layers{width, height, std::vector<Layer>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height))};
    const World world(scene);
    const View view = make_view(scene.camera, width, height);
    std::vector<Area> areas{area_on_picture(view, scene.shelf.rotation, scene.shelf.centre, -scene.shelf.half_size,
                                            scene.shelf.half_size)};
    for (const Solid& book : world.books) {
        areas.push_back(area_on_picture(view, book));
    }
    for_each_row(height, [&](int y) {
        Layer* row = &layers.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width)];
        for (int x = 0; x < width; ++x) {
            if (std::ranges::any_of(areas, [&](const Area& area) { return area.contains(x, y); })) {
                row[x] = trace_pixel(world, view, x, y, samples, nullptr, 0);
            }
        }
    });
    return layers;
}

Layers retrace(const Layers& before, const Scene& scene, const Book& changed, int samples, int book_samples) {
    Layers layers = before;
    const World world(scene);
    const Solid book(changed);
    const View view = make_view(scene.camera, before.width, before.height);
    const Area area = area_on_picture(view, book);
    for_each_row(before.height, [&](int y) {
        Layer* row = &layers.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(before.width)];
        for (int x = 0; x < before.width; ++x) {
            if (area.contains(x, y) || could_shade(book, scene.light, row[x])) {
                row[x] = trace_pixel(world, view, x, y, samples, &changed, book_samples);
            }
        }
    });
    return layers;
}

Image colour(const Layers& layers, const Theme& theme) {
    Image image(layers.width, layers.height);
    for (std::size_t i = 0; i < layers.pixels.size(); ++i) {
        const Layer& layer = layers.pixels[i];
        const float empty = std::max(0.0f, 1 - layer.book_cover - layer.shelf_cover);
        const Vec3 c = layer.book + theme.cloth * layer.cloth_light + theme.ink * layer.ink_light + theme.shelf * layer.shelf_light + theme.background * empty;
        image.rgb[i * 3] = to_byte(c.x);
        image.rgb[i * 3 + 1] = to_byte(c.y);
        image.rgb[i * 3 + 2] = to_byte(c.z);
    }
    return image;
}
