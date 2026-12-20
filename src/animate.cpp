#include "animate.hpp"

#include <numbers>

#include "colour.hpp"

float turn_at(int pose) {
    constexpr float open = -60 * std::numbers::pi_v<float> / 180;
    return open * smoothstep(0, 1, static_cast<float>(pose) / last_pose);
}

std::vector<Step> timeline() {
    constexpr int cover_shows = 3500, at_home = 500;
    constexpr int frame = (1000 + frames_per_second / 2) / frames_per_second;

    std::vector<Step> steps{{last_pose, cover_shows}};
    for (int pose = last_pose - 1; pose > 0; --pose) {
        steps.push_back({pose, frame});
    }
    steps.push_back({0, at_home});
    for (int pose = 1; pose < last_pose; ++pose) {
        steps.push_back({pose, frame});
    }
    return steps;
}
