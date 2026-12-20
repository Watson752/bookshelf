#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "colour.hpp"
#include "covers.hpp"
#include "library.hpp"
#include "output.hpp"
#include "shelf.hpp"
#include "web.hpp"

int main(int argc, char** argv) {
    try {
        constexpr std::size_t limit = 3'000'000;  // bytes per file
        constexpr float resting_quality = 95;
        const std::vector<Theme> themes{
            {.background = hex(0xf4f0e8), .shelf = hex(0xcfc8ba), .cloth = hex(0xddd5c6), .ink = hex(0x1d252b), .accent = hex(0xc2402e)},
            {.background = hex(0x1d252b), .shelf = hex(0x4b5962), .cloth = hex(0x43515b), .ink = hex(0xf4f0e8), .accent = hex(0xd65a43)}};
        const std::vector<std::string> names{"books-light.webp", "books-dark.webp"};
        constexpr std::size_t most_books = 10;
        const std::filesystem::path list = argc > 1 ? argv[1] : "books.yml";
        const std::filesystem::path folder = argc > 2 ? argv[2] : "out";

        const Font font(FONT_FILE);
        std::vector<Entry> entries = load_books(list, most_books);
        const char* token = std::getenv("HARDCOVER_TOKEN");
        std::cout << "Looking for covers\n";
        add_covers(entries, list.parent_path() / "covers", token ? token : "", fetch, font, std::cout);

        using Clock = std::chrono::steady_clock;
        const auto seconds_since = [](auto start) { return std::chrono::duration<double>(Clock::now() - start).count(); };
        Pictures pictures;
        std::vector<std::string> files(themes.size());
        int traced_books = 0;

        const Plan plan = fit(static_cast<int>(entries.size()), limit, [&](const Plan& attempt) {
            if (attempt.books != traced_books || attempt.frames_per_second != pictures.moves) {
                const auto start = Clock::now();
                entries.erase(entries.begin() + attempt.books, entries.end());
                pictures = render(arrange(entries, font), entries, font, themes, attempt.frames_per_second);
                traced_books = attempt.books;
                std::cout << "Traced " << attempt.books << " books at " << attempt.frames_per_second
                          << " frames a second in " << seconds_since(start) << " s\n";
            }
            const auto start = Clock::now();
            std::size_t biggest = 0;
            for (std::size_t i = 0; i < themes.size(); ++i) {
                files[i] = encode_webp(frames_of(pictures, i, resting_quality, attempt.moving_quality));
                biggest = std::max(biggest, files[i].size());
            }
            std::cout << "Encoded at quality " << attempt.moving_quality << " in " << seconds_since(start)
                      << " s, biggest file " << biggest / 1000 << " KB\n";
            return biggest;
        });

        std::filesystem::create_directories(folder);
        for (std::size_t i = 0; i < themes.size(); ++i) {
            save_file(files[i], folder / names[i]);
            std::cout << (folder / names[i]).string() << ": " << files[i].size() / 1000 << " KB, " << plan.books << " books\n";
        }
    } catch (const std::exception& error) {
        std::cerr << "bookshelf: " << error.what() << '\n';
        return 1;
    }
}
