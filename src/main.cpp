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
    const Font font(FONT_FILE);
    Book book = make_book(draw_cover("Frankenstein", "Mary Shelley", font), "Frankenstein", font, 1, 0.2f);
    book.rotation = rotation_y(radians(-60));
    return {
        .camera = {.position = {0, 2.5f, 4.8f}, .target = {0, 0.43f, 0}, .vertical_fov = radians(15.5f)},
        .book = std::move(book),
        .shelf = {.centre = {0, -0.0175f, 0}, .half_size = {1.28f, 0.0175f, 0.36f}, .rotation = {}},
        .light = {.position = {-1.9f, 3.3f, 3.3f},
                  .radius = 0.5f,
                  .strength = 1.25f,
                  .reach = 4.7f,
                  .to_fill = normalize({1, 0.3f, 1}),
                  .fill = 0.15f,
                  .ambient = 0.42f},
    };
}

const Theme light_theme{.background = hex(0xf4f0e8), .shelf = hex(0xcfc8ba)};
const Theme dark_theme{.background = hex(0x1d252b), .shelf = hex(0x4b5962)};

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
