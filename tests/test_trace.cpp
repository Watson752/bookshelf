#include "colour.hpp"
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
    const Box box{{0, 0, -4}, half_size, rotation_y(pi / 2)};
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

// A plain red book, 0.2 thick, 1 tall and 0.5 deep, standing at the origin.
Book red_book() {
    Image cover(4, 8);
    for (std::size_t i = 0; i < cover.rgb.size(); i += 3) {
        cover.rgb[i] = 255;
    }
    return make_book(std::move(cover), "Red", "Someone Else", Font(FONT_FILE), 1, 0.2f, 1);
}

TEST_CASE("book: takes its depth from the cover") {
    const Book book = red_book();
    CHECK(book.size == near(0.2f, 1, 0.5f));
}

TEST_CASE("book: each side shows the right surface") {
    const Book book = red_book();
    const auto cover = intersect(Ray{{5, 0.5f, 0}, {-1, 0, 0}}, book);
    REQUIRE(cover);
    CHECK(cover->surface == Surface::cover);
    CHECK(cover->distance == doctest::Approx(4.9f));
    CHECK(cover->normal == near(1, 0, 0));

    const auto spine = intersect(Ray{{0, 0.5f, 5}, {0, 0, -1}}, book);
    REQUIRE(spine);
    CHECK(spine->surface == Surface::spine);
    CHECK(spine->distance == doctest::Approx(4.75f));

    const auto back = intersect(Ray{{-5, 0.5f, 0}, {1, 0, 0}}, book);
    REQUIRE(back);
    CHECK(back->surface == Surface::cloth);

    const auto top = intersect(Ray{{0, 5, 0}, {0, -1, 0}}, book);
    REQUIRE(top);
    CHECK(top->surface == Surface::pages);
    CHECK(top->distance > 4);  // the pages sit a little below the covers
}

TEST_CASE("book: the spine curves away towards its edges") {
    const Book book = red_book();
    const auto right = intersect(Ray{{0.08f, 0.5f, 5}, {0, 0, -1}}, book);
    REQUIRE(right);
    CHECK(right->distance > 4.75f);
    CHECK(right->normal.x > 0.1f);
}

TEST_CASE("colour: sRGB survives a round trip") {
    for (int i = 0; i < 256; ++i) {
        CHECK(to_byte(to_linear(static_cast<float>(i) / 255)) == i);
    }
}

TEST_CASE("shelf: darkest where the book touches it, and lighter once the book lifts") {
    Scene scene{
        .camera = {.position = {0, 5, 0.01f}, .target = {0, 0, 0}, .vertical_fov = pi / 8},
        .books = {red_book()},
        .shelf = {.centre = {0, -0.1f, 0}, .half_size = {2, 0.1f, 1}, .rotation = {}},
        // Only ambient light, so there is no cast shadow to confuse things.
        .light = {.position = {0, 5, 0}, .radius = 0.1f, .strength = 0, .reach = 1, .to_fill = {0, 1, 0}, .fill = 0, .ambient = 1},
    };
    // Straight down on the shelf. Pixels count out from the book, whose side is at x = 0.1.
    const auto brightness_at = [&](float x) {
        const Layers layers = trace(scene, 100, 100, 64);
        const float half_view = 5 * std::tan(pi / 16);
        const auto column = static_cast<std::size_t>((x / half_view + 1) * 50);
        return layers.pixels[50 * 100 + column].shelf_light;
    };
    const float touching = brightness_at(0.14f), away = brightness_at(0.8f);
    CHECK(touching < 0.6f * away);
    scene.books[0].base.y = 0.3f;
    CHECK(brightness_at(0.14f) > 1.2f * touching);
}

TEST_CASE("render: exact background, a shadow on the shelf, and the same picture twice") {
    const Scene scene{
        .camera = {.position = {0, 1, 5}, .target = {0, 0.4f, 0}, .vertical_fov = pi / 8},
        .books = {red_book()},
        .shelf = {.centre = {0, -0.1f, 0}, .half_size = {2, 0.1f, 1}, .rotation = {}},
        .light = {.position = {-5, 5, 0}, .radius = 0.1f, .strength = 1, .reach = 7, .to_fill = {0, 0, 1}, .fill = 0, .ambient = 0.1f},
    };
    const Layers layers = trace(scene, 60, 30, 16);

    const Image image = colour(layers, {.background = hex(0xf4f0e8), .shelf = hex(0xffffff), .cloth = hex(0x808080), .ink = hex(0x202020), .accent = {}});
    CHECK(image.rgb[0] == 0xf4);
    CHECK(image.rgb[1] == 0xf0);
    CHECK(image.rgb[2] == 0xe8);

    // The light is on the left, so the shelf just right of the book is darker than on the left.
    const auto shelf_at = [&](Vec3 p) {
        Layer best{};
        float closest = 1;
        for (int y = 0; y < 30; ++y) {
            for (int x = 0; x < 60; ++x) {
                const Ray ray = camera_ray(make_view(scene.camera, 60, 30), static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
                const float miss = length(normalize(p - ray.origin) - ray.direction);
                if (miss < closest) {
                    closest = miss;
                    best = layers.pixels[static_cast<std::size_t>(y * 60 + x)];
                }
            }
        }
        return best.shelf_light;
    };
    CHECK(shelf_at({0.35f, 0, 0}) < 0.5f * shelf_at({-0.35f, 0, 0}));

    const Image again = colour(trace(scene, 60, 30, 16), {.background = hex(0xf4f0e8), .shelf = hex(0xffffff), .cloth = hex(0x808080), .ink = hex(0x202020), .accent = {}});
    CHECK(image.rgb == again.rgb);
}

TEST_CASE("retrace: the same picture as tracing everything again") {
    // Three books close together. The last one moves from the row to the front right.
    Scene scene{
        .camera = {.position = {0, 1.5f, 5}, .target = {0, 0.4f, 0}, .vertical_fov = pi / 8},
        .books = {red_book(), red_book(), red_book()},
        .shelf = {.centre = {0, -0.1f, 0}, .half_size = {2, 0.1f, 0.6f}, .rotation = {}},
        .light = {.position = {-2, 4, 3}, .radius = 0.5f, .strength = 1, .reach = 5, .to_fill = {0, 0, 1}, .fill = 0.1f, .ambient = 0.4f},
    };
    scene.books[0].base.x = -0.8f;
    scene.books[1].base.x = -0.55f;
    scene.books[2].base.x = -0.3f;
    const auto same = [](const Layers& a, const Layers& b) {
        const Theme theme{.background = hex(0xf4f0e8), .shelf = hex(0xffffff), .cloth = hex(0x808080), .ink = hex(0x202020), .accent = {}};
        return colour(a, theme).rgb == colour(b, theme).rgb;
    };

    const Layers all = trace(scene, 120, 60, 16);
    Book moving = scene.books[2];
    scene.books.pop_back();
    const Layers gap = retrace(all, scene, moving, 16, 16);
    CHECK(same(gap, trace(scene, 120, 60, 16)));
    CHECK_FALSE(same(gap, all));

    scene.books.push_back(moving);
    for (const float way : {0.2f, 0.6f, 1.0f}) {
        scene.books[2].base = {-0.3f + way, 0.1f * way, 0.5f};
        scene.books[2].rotation = rotation_y(-way);
        CHECK(same(retrace(gap, scene, scene.books[2], 16, 16), trace(scene, 120, 60, 16)));
    }
}

TEST_CASE("spine: takes its colour from the theme, not from the cover") {
    const Scene scene{
        .camera = {.position = {0, 0.5f, 5}, .target = {0, 0.5f, 0}, .vertical_fov = pi / 60},
        .books = {red_book()},
        .shelf = {.centre = {0, -0.1f, 0}, .half_size = {2, 0.1f, 1}, .rotation = {}},
        .light = {.position = {0, 2, 5}, .radius = 0.1f, .strength = 0.5f, .reach = 5, .to_fill = {0, 0, 1}, .fill = 0, .ambient = 0.2f},
    };
    const Layers layers = trace(scene, 40, 40, 16);
    const auto brightest = [&](Vec3 cloth, Vec3 ink) {
        const Image image = colour(layers, {.background = {}, .shelf = {}, .cloth = cloth, .ink = ink, .accent = {}});
        Vec3 most;
        for (int y = 0; y < 40; ++y) {
            for (int x = 15; x < 25; ++x) {  // the spine fills this part
                for (int c = 0; c < 3; ++c) {
                    most[c] = std::max(most[c], image.get(x, y)[c]);
                }
            }
        }
        return most;
    };
    const Vec3 grey = brightest({0.5f, 0.5f, 0.5f}, {});
    CHECK(grey.x > 0.1f);
    CHECK(grey.x == doctest::Approx(grey.y));
    CHECK(grey.x == doctest::Approx(grey.z));
    const Vec3 letters = brightest({}, {0, 1, 0});
    CHECK(letters.y > letters.x + 0.1f);
}
