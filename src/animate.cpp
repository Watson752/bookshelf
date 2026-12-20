#include "animate.hpp"

#include <cmath>
#include <numbers>

#include "colour.hpp"

Pose pose_at(const Path& path, float t) {
    constexpr float open = -74 * std::numbers::pi_v<float> / 180;
    constexpr float clear = 0.92f;  // far enough forward to pass in front of the others
    constexpr float rest = 0.12f;   // a little in front of the row's middle, when showing

    const float forward = smoothstep(0, 0.4f, t), across = smoothstep(0.31f, 1, t);
    const float x = std::lerp(path.home, path.stage, across);
    // Once past the end of the row, come back over the shelf to stand on it.
    const float settle = smoothstep(std::lerp(path.row_end, path.stage, 0.35f), path.stage, x);
    const float z = std::lerp(clear * forward, rest, settle);
    const float lift = 0.26f * smoothstep(0, 0.4f, t) * (1 - settle);
    return {{x, lift, z}, open * smoothstep(0.35f, 1, t), smoothstep(0.75f, 1, t)};
}

std::vector<Step> timeline(int books, int frames_per_second) {
    constexpr int cover_shows = 3500, at_home = 300;
    const int moves = frames_per_second;
    // Round the times, not the length of a frame, so that a second stays a second.
    const auto frame = [&](int i) { return 1000 * (i + 1) / moves - 1000 * i / moves; };

    std::vector<Step> steps;
    for (int book = 0; book < books; ++book) {
        steps.push_back({book, moves, cover_shows});
        for (int i = moves - 1; i > 0; --i) {
            steps.push_back({book, i, frame(i)});
        }
        steps.push_back({book, 0, at_home});
        for (int i = 1; i < moves; ++i) {
            steps.push_back({(book + 1) % books, i, frame(i)});
        }
    }
    return steps;
}
