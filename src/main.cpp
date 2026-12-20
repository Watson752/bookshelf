#include <exception>
#include <filesystem>
#include <iostream>
#include <numbers>

#include "output.hpp"
#include "scene.hpp"
#include "trace.hpp"

namespace {

constexpr float radians(float degrees) { return degrees * std::numbers::pi_v<float> / 180; }

Scene one_box() {
    return {
        .camera = {.position = {0, 1.6f, 6}, .target = {0, 0, 0}, .vertical_fov = radians(30)},
        .box = {.centre = {0, 0, 0},
                .half_size = {0.7f, 1, 0.5f},
                .rotation = rotation_y(radians(-35)),
                .colour = {0.76f, 0.25f, 0.18f}},                                       // #c2402e
        .light = {.to_light = normalize({-1, 1.5f, 1.5f}), .strength = 0.8f, .ambient = 0.25f},
        .background = {0xf4 / 255.0f, 0xf0 / 255.0f, 0xe8 / 255.0f},
    };
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const std::filesystem::path path = argc > 1 ? argv[1] : "out/box.png";
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path());
        }
        save_png(render(one_box(), 900, 450), path);
        std::cout << "Saved " << path.string() << '\n';
    } catch (const std::exception& error) {
        std::cerr << "bookshelf: " << error.what() << '\n';
        return 1;
    }
}
