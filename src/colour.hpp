#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "math.hpp"

// Light adds up in linear colour, but image files store sRGB, which spends more steps on
// dark tones. So: convert to linear when reading, and back to sRGB only when saving.

inline float to_linear(float srgb) {
    return srgb <= 0.04045f ? srgb / 12.92f : std::pow((srgb + 0.055f) / 1.055f, 2.4f);
}

inline float to_srgb(float linear) {
    return linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1 / 2.4f) - 0.055f;
}

inline std::uint8_t to_byte(float linear) {
    return static_cast<std::uint8_t>(std::lround(to_srgb(std::clamp(linear, 0.0f, 1.0f)) * 255));
}

// Looked up in a table, because reading covers does this many millions of times.
inline float byte_to_linear(std::uint8_t byte) {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> t{};
        for (std::size_t i = 0; i < t.size(); ++i) {
            t[i] = to_linear(static_cast<float>(i) / 255);
        }
        return t;
    }();
    return table[byte];
}

// hex(0xf4f0e8) is #f4f0e8, in linear colour.
inline Vec3 hex(std::uint32_t rgb) {
    const auto channel = [rgb](int shift) { return to_linear(static_cast<float>((rgb >> shift) & 0xff) / 255); };
    return {channel(16), channel(8), channel(0)};
}

inline Vec3 mix(Vec3 a, Vec3 b, float t) { return a * (1 - t) + b * t; }

inline float brightness(Vec3 colour) { return dot(colour, {0.2126f, 0.7152f, 0.0722f}); }

// 0 below low, 1 above high, and a smooth ramp in between.
inline float smoothstep(float low, float high, float x) {
    const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
