#pragma once

#include <vector>

#include "math.hpp"

// Where a book goes while it is shown: straight forward out of the row, across in front of
// the others while turning, and down onto the empty end of the shelf. Distances are in book heights.
struct Path {
    float home;     // x of the book's place in the row
    float row_end;  // x where the row stops. From there on the book may move back over the shelf
    float stage;    // x where it shows its cover
};

struct Pose {
    Vec3 base;          // middle of the book's bottom
    float turn = 0;     // radians
    float caption = 0;  // how far the text beside the book has faded in, 0 to 1
};

// t goes from 0, at home, to 1, showing the cover. Starts and stops gently.
Pose pose_at(const Path& path, float t);

// Going back plays the same pictures in reverse, so each is only traced once.
// Picture 0 is at home, and the last one, number `moves`, shows the cover.
struct Step {
    int book;
    int picture;
    int milliseconds;
};

// One loop: each book in turn. It starts with the first book's cover showing, so the first
// frame works on its own. One second each way.
std::vector<Step> timeline(int books, int frames_per_second);
