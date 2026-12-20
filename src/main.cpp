#include <chrono>
#include <exception>
#include <filesystem>
#include <functional>
#include <future>
#include <iostream>
#include <numbers>
#include <vector>

#include "animate.hpp"
#include "colour.hpp"
#include "library.hpp"
#include "output.hpp"
#include "scene.hpp"
#include "trace.hpp"

namespace {

constexpr float radians(float degrees) { return degrees * std::numbers::pi_v<float> / 180; }

// Distances are in book heights. The shelf's top is at y = 0.
Scene one_book(float turn) {
    const Font font(FONT_FILE);
    Book book = make_book(draw_cover("Frankenstein", "Mary Shelley", font), "Frankenstein", font, 1, 0.2f);
    book.rotation = rotation_y(turn);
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
        const Samples resting{64, 64}, moving{32, 64};
        constexpr float resting_quality = 95, moving_quality = 85;

        using Clock = std::chrono::steady_clock;
        const auto start = Clock::now();
        std::vector<Image> light, dark;
        for (int pose = 0; pose <= last_pose; ++pose) {
            const bool rests = pose == 0 || pose == last_pose;
            const Layers layers = trace(one_book(turn_at(pose)), 900, 450, rests ? resting : moving);
            light.push_back(colour(layers, light_theme));
            dark.push_back(colour(layers, dark_theme));
        }
        const auto traced = Clock::now();

        const auto save = [&](const std::vector<Image>& images, const char* name) {
            std::vector<Frame> frames;
            for (const Step& step : timeline()) {
                const bool rests = step.pose == 0 || step.pose == last_pose;
                frames.push_back({&images[static_cast<std::size_t>(step.pose)], step.milliseconds,
                                  rests ? resting_quality : moving_quality});
            }
            save_webp(frames, folder / name);
        };
        auto other = std::async(std::launch::async, save, std::cref(dark), "book-dark.webp");
        save(light, "book-light.webp");
        other.get();  // passes on any error
        const auto saved = Clock::now();

        const auto seconds = [](auto time) { return std::chrono::duration<double>(time).count(); };
        std::cout << "Traced " << light.size() << " pictures in " << seconds(traced - start) << " s, encoded in "
                  << seconds(saved - traced) << " s\n";
        for (const char* name : {"book-light.webp", "book-dark.webp"}) {
            std::cout << (folder / name).string() << ": " << std::filesystem::file_size(folder / name) / 1024 << " KB\n";
        }
    } catch (const std::exception& error) {
        std::cerr << "bookshelf: " << error.what() << '\n';
        return 1;
    }
}
