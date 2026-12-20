#pragma once

#include <string>

#include "output.hpp"
#include "text.hpp"

// A simple cover made in code, with the title above a picture and the author below it.
Image draw_cover(const std::string& title, const std::string& author, const Font& font);
