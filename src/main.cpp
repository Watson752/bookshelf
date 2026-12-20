#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "colour.hpp"
#include "covers.hpp"
#include "edit.hpp"
#include "library.hpp"
#include "output.hpp"
#include "shelf.hpp"
#include "web.hpp"

namespace {

constexpr std::size_t most_allowed = 12;  // books. More would make the spines too thin to read

std::string from_environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

// Changes the book list as asked in BOOK_CHANGE, BOOK_TITLE, BOOK_AUTHOR, BOOK_STATUS and
// BOOK_ISBN, and prints what happened.
void edit(const std::filesystem::path& list) {
    std::ifstream file(list, std::ios::binary);
    if (!file) {
        throw std::runtime_error("can't open " + list.string());
    }
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    const Edited edited = edit_books(text, {.what = from_environment("BOOK_CHANGE"),
                                            .title = from_environment("BOOK_TITLE"),
                                            .author = from_environment("BOOK_AUTHOR"),
                                            .status = from_environment("BOOK_STATUS"),
                                            .isbn = from_environment("BOOK_ISBN")});
    if (edited.text != text) {
        save_file(edited.text, list);
    }
    std::cout << edited.message << '\n';
}

std::size_t read_count(const std::string& text) {
    for (std::size_t count = 1; count <= most_allowed; ++count) {
        if (text == std::to_string(count)) {
            return count;
        }
    }
    throw std::runtime_error("the most books to show has to be a number from 1 to " + std::to_string(most_allowed));
}

}  // namespace

// bookshelf [books.yml [out folder [most books [covers folder]]]]
// bookshelf edit books.yml
int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "edit") {
            edit(argv[2]);
            return 0;
        }
        constexpr std::size_t limit = 4'000'000;  // bytes per file
        constexpr float resting_quality = 95;
        const std::vector<Theme> themes{
            {.background = hex(0xf4f0e8), .shelf = hex(0xcfc8ba), .ink = hex(0x1d252b), .accent = hex(0xc2402e)},
            {.background = hex(0x1d252b), .shelf = hex(0x4b5962), .ink = hex(0xf4f0e8), .accent = hex(0xd65a43)}};
        const std::vector<std::string> names{"books-light.webp", "books-dark.webp"};
        const std::filesystem::path list = argc > 1 ? argv[1] : "books.yml";
        const std::filesystem::path folder = argc > 2 ? argv[2] : "out";
        const std::size_t most_books = argc > 3 ? read_count(argv[3]) : most_allowed;
        const std::filesystem::path covers = argc > 4 ? std::filesystem::path(argv[4]) : list.parent_path() / "covers";

        const Font font(FONT_FILE);
        std::vector<Entry> entries = load_books(list, std::string::npos);
        if (entries.size() > most_books) {
            std::cout << "Showing " << most_books << " of the " << entries.size() << " books in the list\n";
            keep_books(entries, most_books);
        }
        const std::size_t wanted_books = entries.size();
        std::cout << "Looking for covers\n";
        add_covers(entries, covers, from_environment("HARDCOVER_TOKEN"), fetch, font, std::cout);

        using Clock = std::chrono::steady_clock;
        const auto seconds_since = [](auto start) { return std::chrono::duration<double>(Clock::now() - start).count(); };
        Pictures pictures;
        std::vector<std::string> files(themes.size());
        int traced_books = 0;

        const Plan plan = fit(static_cast<int>(entries.size()), limit, [&](const Plan& attempt) {
            if (attempt.books != traced_books || attempt.frames_per_second != pictures.moves) {
                const auto start = Clock::now();
                keep_books(entries, static_cast<std::size_t>(attempt.books));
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
        if (entries.size() < wanted_books) {
            std::cerr << "bookshelf: " << wanted_books - entries.size() << " of the " << wanted_books
                      << " books didn't fit in " << limit / 1'000'000 << " MB, so they were left out\n";
        }
    } catch (const std::exception& error) {
        std::cerr << "bookshelf: " << error.what() << '\n';
        return 1;
    }
}
