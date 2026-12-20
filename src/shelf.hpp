#pragma once

#include <cstddef>
#include <functional>
#include <vector>

#include "animate.hpp"
#include "library.hpp"
#include "output.hpp"
#include "scene.hpp"
#include "text.hpp"
#include "trace.hpp"

// All books standing in a row on the left, with the right end of the shelf kept free.
struct Shelf {
    Scene scene;              // every book at home
    std::vector<Path> paths;  // one per book
};

Shelf arrange(const std::vector<Entry>& entries, const Font& font);

// Everything the animation needs, traced once and coloured for every theme.
struct Pictures {
    int moves = 0;  // from home to showing the cover
    std::vector<Image> home;                               // [theme]
    std::vector<std::vector<std::vector<Image>>> showing;  // [theme][book][picture - 1]
};

struct Quality {
    int resting_samples = 64;
    int moving_samples = 32;
};

Pictures render(const Shelf& shelf, const std::vector<Entry>& entries, const Font& font,
                const std::vector<Theme>& themes, int moves, Quality quality = {});

// The whole loop for one theme, ready to encode.
std::vector<Frame> frames_of(const Pictures& pictures, std::size_t theme, float resting_quality, float moving_quality);

// How to keep the files small enough.
struct Plan {
    int books;
    int frames_per_second;
    float moving_quality;
};

// The best plan whose size is within the limit. First lowers the quality of moving frames, but not
// so far that blocks show, then the frame rate, and only then takes books off the end of the shelf.
// size_of gives the size of the biggest file in bytes. Throws std::runtime_error if nothing fits.
Plan fit(int books, std::size_t limit, const std::function<std::size_t(const Plan&)>& size_of);
