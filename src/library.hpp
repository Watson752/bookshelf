#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "output.hpp"
#include "text.hpp"

// In the order they stand on the shelf.
enum class Status { read, reading, want };

const char* label(Status status);

struct Entry {
    std::string title;
    std::string author;
    Status status;
    Image cover{1, 1};
    std::string isbn = {};  // digits only, 10 or 13 of them, or empty
    std::string note = {};
    int pages = 0;  // 0 if not known
};

// Leaves at most `most` books, in the same order. The ones being read are kept first, then the
// ones already read, then the wanted ones.
void keep_books(std::vector<Entry>& entries, std::size_t most);

// Reads books.yml: books already read first, then the ones being read, then the wanted ones, and
// at most `most` of them, chosen as above. Covers are still empty. Throws std::runtime_error saying what is wrong with the file.
std::vector<Entry> load_books(const std::filesystem::path& path, std::size_t most);

// The digits of an ISBN, without spaces and dashes. Empty if it isn't one: wrong length, or the
// last digit, which checks the others, doesn't fit.
std::optional<std::string> read_isbn(const std::string& text);

// A number that looks random but is always the same for the same text.
std::uint32_t hash_text(const std::string& text);

// What a drawn cover looks like, apart from its words.
struct Design {
    Vec3 colour;
    int picture;  // 0 mountains, 1 sun over the sea, 2 rings
};

// A simple cover made in code, with the title above a picture and the author below it.
Image draw_cover(const std::string& title, const std::string& author, const Font& font, const Design& design);
