#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "colour.hpp"

View make_view(const Camera& camera, int width, int height) {
    const Vec3 forward = normalize(camera.target - camera.position);
    const Vec3 right = normalize(cross(forward, {0, 1, 0}));
    const float half_height = std::tan(camera.vertical_fov / 2);
    const float w = static_cast<float>(width), h = static_cast<float>(height);
    return {camera.position, forward, right, cross(right, forward), half_height * w / h, half_height, w, h};
}

Ray camera_ray(const View& view, float x, float y) {
    // The picture is a window one unit in front of the camera.
    const float across = 2 * x / view.width - 1;
    const float upwards = 1 - 2 * y / view.height;
    return {view.position, normalize(view.forward + view.right * (across * view.half_width) +
                                     view.up * (upwards * view.half_height))};
}

Vec3 project(const View& view, Vec3 point) {
    const Vec3 path = point - view.position;
    const float depth = dot(path, view.forward);
    const float across = dot(path, view.right) / (depth * view.half_width);
    const float upwards = dot(path, view.up) / (depth * view.half_height);
    return {(across + 1) / 2 * view.width, (1 - upwards) / 2 * view.height, 0};
}

namespace {

// A cover made small and then read smoothly, so only its broad shapes and colours are left.
class SoftArt {
public:
    explicit SoftArt(const Image& cover) : small_(std::max(rows * cover.width / cover.height, 1), rows) {
        // Leave out the very edges, which are often a dark line from scanning.
        const int margin = cover.width / 100;
        const int width = cover.width - 2 * margin, height = cover.height - 2 * margin;
        for (int y = 0; y < small_.height; ++y) {
            for (int x = 0; x < small_.width; ++x) {
                const int left = x * width / small_.width, right = std::max((x + 1) * width / small_.width, left + 1);
                const int top = y * height / small_.height, bottom = std::max((y + 1) * height / small_.height, top + 1);
                Vec3 sum;
                for (int row = top; row < bottom; ++row) {
                    for (int column = left; column < right; ++column) {
                        sum = sum + cover.get(margin + column, margin + row);
                    }
                }
                small_.set(x, y, sum * (1 / static_cast<float>((right - left) * (bottom - top))));
            }
        }
    }

    // u and v go from 0 to 1, from the top left.
    Vec3 at(float u, float v) const {
        const float x = u * static_cast<float>(small_.width) - 0.5f, y = v * static_cast<float>(small_.height) - 0.5f;
        const float left = std::floor(x), top = std::floor(y);
        const float fx = x - left, fy = y - top;
        const auto pixel = [&](float dx, float dy) {
            return small_.get(std::clamp(static_cast<int>(left + dx), 0, small_.width - 1),
                              std::clamp(static_cast<int>(top + dy), 0, small_.height - 1));
        };
        return mix(mix(pixel(0, 0), pixel(1, 0), fx), mix(pixel(0, 1), pixel(1, 1), fx), fy);
    }

private:
    static constexpr int rows = 36;
    Image small_;
};

// The whole name if it is short, as in "Sun Tzu", and otherwise the last part of it.
std::string spine_name(const std::string& author) {
    const std::size_t space = author.rfind(' ');
    return author.size() <= 8 || space == std::string::npos ? author : author.substr(space + 1);
}

Image draw_spine(const Image& cover, Vec3 cloth, const std::string& title, const std::string& author, const Font& font, float shape) {
    // Draw it lying on its side, then stand it up so the words read from bottom to top.
    constexpr int length = 1000;
    const int across = std::max(static_cast<int>(std::lround(length * shape)), 1);
    const float width = static_cast<float>(across), middle = width / 2;

    const bool dark_ink = brightness(cloth) > 0.4f;
    const Vec3 ink = dark_ink ? hex(0x1d252b) : hex(0xf4f0e8);

    struct Words {
        std::string text;
        float x, baseline, size;
    };
    std::vector<Words> words;

    constexpr float end = 95;  // left free at both ends
    float title_to = length - end;
    const std::string name = spine_name(author);
    if (!name.empty()) {
        const float size = std::min(0.36f * width, 0.36f * width * 230 / std::max(text_width(font, name, 0.36f * width), 1.0f));
        const float room = text_width(font, name, size);
        words.push_back({name, length - end - room / 2, middle + size * 0.23f, size});
        title_to -= room + 45;
    }

    // The title on one line, or two if that allows clearly bigger letters.
    const float room = title_to - end;
    const auto fitting = [&](const std::vector<std::string>& lines, float biggest) {
        float size = biggest;
        for (const std::string& line : lines) {
            size = std::min(size, 0.98f * biggest * room / std::max(text_width(font, line, biggest), 1.0f));
        }
        return size;
    };
    std::vector<std::string> lines{title};
    float size = fitting(lines, 0.52f * width);
    const float worth_it = 1.2f * size;
    for (std::size_t space = title.find(' '); space != std::string::npos; space = title.find(' ', space + 1)) {
        const std::vector<std::string> split{title.substr(0, space), title.substr(space + 1)};
        if (const float bigger = fitting(split, 0.4f * width); bigger > std::max(size, worth_it)) {
            size = bigger;
            lines = split;
        }
    }
    size = std::max(size, 0.2f * width);
    float baseline = middle + size * (lines.size() == 1 ? 0.23f : -0.16f);
    for (const std::string& line : lines) {
        words.push_back({shorten_text(font, line, size, room), end + room / 2, baseline, size});
        baseline += 0.8f * size;
    }

    // The artwork runs on round the spine as a mirror image, so it meets the cover without a
    // break. It is mixed with the book's main colour to keep it calm and the words readable.
    const SoftArt art(cover);
    const float reach = shape * static_cast<float>(cover.height) / static_cast<float>(cover.width);
    Image flat(length, across);
    float busy = 0;
    for (int y = 0; y < across; ++y) {
        for (int x = 0; x < length; ++x) {
            const float from_cover = 1 - (static_cast<float>(y) + 0.5f) / width;
            Vec3 colour = art.at(from_cover * reach, 1 - (static_cast<float>(x) + 0.5f) / length);
            busy = std::max(busy, ::length(colour - cloth));
            const float behind_words = smoothstep(0.5f, 0.2f, std::abs(from_cover - 0.5f));
            colour = mix(colour, cloth, 0.25f + 0.35f * behind_words);
            const float light = brightness(colour);
            if (dark_ink && light < 0.35f) {
                colour = mix(colour, cloth, 0.8f * smoothstep(0.35f, 0.1f, light));
            } else if (!dark_ink && light > 0.16f) {
                colour = colour * (std::lerp(light, 0.16f, 0.8f) / light);
            }
            flat.set(x, y, colour);
        }
    }
    if (busy < 0.05f) {  // one plain colour: two thin lines, like a cloth binding
        for (int y = 0; y < across; ++y) {
            for (int x = 0; x < length; ++x) {
                const float from_end = static_cast<float>(std::min(x, length - 1 - x));
                flat.set(x, y, mix(flat.get(x, y), ink, 0.5f * smoothstep(4, 2, std::abs(from_end - 60))));
            }
        }
    }
    for (const Words& w : words) {
        draw_text(flat, font, w.text, w.x, w.baseline, w.size, ink);
    }

    Image spine(across, length);
    for (int y = 0; y < length; ++y) {
        for (int x = 0; x < across; ++x) {
            std::copy_n(flat.pixel(length - 1 - y, x), 3, spine.pixel(x, y));
        }
    }
    return spine;
}

}  // namespace

Book make_book(Image cover, const std::string& title, const std::string& author, const Font& font, float height, float thickness) {
    // Average the cover's left edge, in linear colour.
    const int strip = std::max(cover.width / 16, 1);
    Vec3 sum;
    for (int y = 0; y < cover.height; ++y) {
        for (int x = 0; x < strip; ++x) {
            sum = sum + cover.get(x, y);
        }
    }
    const float depth = height * static_cast<float>(cover.width) / static_cast<float>(cover.height);
    const Vec3 cloth = sum * (1 / static_cast<float>(strip * cover.height));
    Image spine = draw_spine(cover, cloth, title, author, font, thickness / height);
    return {.base = {},
            .rotation = {},
            .size = {thickness, height, depth},
            .cloth = cloth,
            .cover = std::move(cover),
            .spine = std::move(spine)};
}
