#pragma once

#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

#include "library.hpp"
#include "text.hpp"
#include "web.hpp"

// Gives every book its cover, and its number of pages if books.yml doesn't say. Looks in
// Hardcover by ISBN, then by title and author, then the same way in Open Library, and
// otherwise draws one. Pictures under 300 pixels wide don't count.
//
// folder keeps the pictures, and covers.yml, the record of where each one came from. Next time
// the same covers are used again. If a picture is missing, it is downloaded from the address in
// the record, and if that doesn't work, this throws std::runtime_error and leaves the record alone:
// better an old shelf than one that lost its covers. A cover that isn't from Hardcover is looked
// up once more when there is a key.
//
// token is the key for Hardcover, or empty. If Hardcover doesn't accept it or doesn't answer,
// the rest of the books go straight to Open Library. log gets one line per book, never the key.
void add_covers(std::vector<Entry>& entries, const std::filesystem::path& folder, const std::string& token,
                const Web& web, const Font& font, std::ostream& log);
