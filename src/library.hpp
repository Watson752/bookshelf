#pragma once

#include <string>
#include <vector>

#include "output.hpp"
#include "text.hpp"

// In the order they stand on the shelf.
enum class Status { reading, read, want };

const char* label(Status status);

struct Entry {
    std::string title;
    std::string author;
    Status status;
    Image cover;
};

// The books from books.yml, written out by hand until the program can read that file.
std::vector<Entry> sample_books(const Font& font);

// What a drawn cover looks like, apart from its words.
struct Design {
    Vec3 colour;
    int picture;  // 0 mountains, 1 sun over the sea, 2 rings
};

// A simple cover made in code, with the title above a picture and the author below it.
Image draw_cover(const std::string& title, const std::string& author, const Font& font, const Design& design);
