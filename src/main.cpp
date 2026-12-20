#include <chrono>
#include <exception>
#include <filesystem>
#include <iostream>
#include <numbers>

#include "colour.hpp"
#include "library.hpp"
#include "output.hpp"
#include "scene.hpp"
#include "trace.hpp"

namespace {

constexpr float radians(float degrees) { return degrees * std::numbers::pi_v<float> / 180; }

// Distances are in book heights. The shelf's top is at y = 0.
Scene one_book() {
    Book book = make_book(draw_cover(), 1, 0.2f);
    book.rotation = rotation_y(radians(-60));
    return {
        .camera = {.position = {0, 2.0f, 5}, .target = {0, 0.44f, 0}, .vertical_fov = radians(15.5f)},
        .book = std::move(book),
        .shelf = {.centre = {0, -0.0175f, 0}, .half_size = {1.28f, 0.0175f, 0.36f}, .rotation = {}},
        .light = {.position = {-3, 5, 5},
                  .radius = 0.8f,
                  .strength = 1.25f,
                  .to_fill = normalize({1, 0.3f, 1}),
                  .fill = 0.15f,
                  .ambient = 0.42f},
    };
}

const Theme light_theme{.background = hex(0xf4f0e8), .shelf = hex(0xc9c1b2)};
const Theme dark_theme{.background = hex(0x1d252b), .shelf = hex(0x3d4951)};

}  // namespace

int main(int argc, char** argv) {
    try {
        const std::filesystem::path folder = argc > 1 ? argv[1] : "out";
        std::filesystem::create_directories(folder);

        const auto start = std::chrono::steady_clock::now();
        const Layers layers = trace(one_book(), 900, 450, 64);
        const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - start;

        save_png(colour(layers, light_theme), folder / "book-light.png");
        save_png(colour(layers, dark_theme), folder / "book-dark.png");
        std::cout << "Traced in " << seconds.count() << " s, saved book-light.png and book-dark.png in "
                  << folder.string() << '\n';
    } catch (const std::exception& error) {
        std::cerr << "bookshelf: " << error.what() << '\n';
        return 1;
    }
}
