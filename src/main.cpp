#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>

#include "output.hpp"

namespace {

// Placeholder picture until there is something to render: the light background
// in the top left corner, blending to the accent red in the bottom right.
Image gradient(int width, int height) {
    constexpr std::array<float, 3> from{0xf4, 0xf0, 0xe8};
    constexpr std::array<float, 3> to{0xc2, 0x40, 0x2e};

    Image image(width, height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const float across = static_cast<float>(x) / static_cast<float>(width - 1);
            const float down = static_cast<float>(y) / static_cast<float>(height - 1);
            const float t = (across + down) / 2;
            std::uint8_t* pixel = image.pixel(x, y);
            for (std::size_t c = 0; c < 3; ++c) {
                pixel[c] = static_cast<std::uint8_t>(std::lround(std::lerp(from[c], to[c], t)));
            }
        }
    }
    return image;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const std::filesystem::path path = argc > 1 ? argv[1] : "out/gradient.png";
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path());
        }
        save_png(gradient(900, 450), path);
        std::cout << "Saved " << path.string() << '\n';
    } catch (const std::exception& error) {
        std::cerr << "bookshelf: " << error.what() << '\n';
        return 1;
    }
}
