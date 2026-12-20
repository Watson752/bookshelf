#pragma once

#include <vector>

// A book's movement is a row of poses: 0 is at home on the shelf with its spine out, and
// last_pose is fully out, showing its cover. Going back plays the same poses in reverse,
// so each pose is only traced once.
constexpr int frames_per_second = 15;
constexpr int last_pose = 15;  // one second each way

// How far the book has turned at a pose, in radians. Starts and stops gently.
float turn_at(int pose);

struct Step {
    int pose;
    int milliseconds;
};

// One loop for one book. It starts with the cover showing, so the first frame works on its own.
std::vector<Step> timeline();
