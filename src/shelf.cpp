#include "shelf.hpp"

#include <algorithm>
#include <numbers>
#include <stdexcept>
#include <utility>

#include "colour.hpp"

namespace {

constexpr int width = 900, height = 450;
constexpr float radians(float degrees) { return degrees * std::numbers::pi_v<float> / 180; }

// A value that looks random but is always the same for the same text.
float vary(const std::string& text, float low, float high) {
    std::uint32_t hash = 2166136261u;  // FNV-1a
    for (const char c : text) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    }
    hash ^= hash >> 15;
    return low + (high - low) * static_cast<float>(hash % 1000) / 999;
}

// Distances are in heights of the tallest book. The shelf's top is at y = 0.
Scene empty_shelf() {
    return {
        .camera = {.position = {0, 3.57f, 9.08f}, .target = {0, 0.79f, 0}, .vertical_fov = radians(12.6f)},
        .books = {},
        .shelf = {.centre = {0, -0.02f, 0}, .half_size = {1.87f, 0.02f, 0.44f}, .rotation = {}},
        .light = {.position = {-3.4f, 5.6f, 6.0f},
                  .radius = 0.8f,
                  .strength = 1.1f,
                  .reach = 8.2f,
                  .to_fill = normalize({1, 0.3f, 1}),
                  .fill = 0.15f,
                  .ambient = 0.42f},
    };
}

void draw_caption(Image& image, const Entry& entry, const Font& font, const Theme& theme, float shown) {
    constexpr float left = 50, room = width - 2 * left;
    const auto line = [&](const std::string& text, float baseline, float size, Vec3 colour) {
        const std::string fits = shorten_text(font, text, size, room);
        draw_text(image, font, fits, left + text_width(font, fits, size) / 2, baseline, size,
                  mix(theme.background, colour, shown));
    };
    line(label(entry.status), 58, 22, theme.accent);
    line(entry.title, 98, 46, theme.ink);
    line(entry.author, 128, 25, mix(theme.background, theme.ink, 0.75f));
}

}  // namespace

Shelf arrange(const std::vector<Entry>& entries, const Font& font) {
    constexpr float left = -1.76f, right = 0.85f, gap = 0.012f, stage = 1.38f;
    const float room = (right - left) / static_cast<float>(std::max<std::size_t>(entries.size(), 1)) - gap;

    Shelf shelf{empty_shelf(), {}};
    float x = left;
    for (const Entry& entry : entries) {
        const float thickness = std::min(vary(entry.title, 0.2f, 0.28f), room);
        Book book = make_book(entry.cover, entry.title, font, vary(entry.title + " height", 0.86f, 1.0f), thickness);
        book.base.x = x + thickness / 2;
        x += thickness + gap;
        shelf.scene.books.push_back(std::move(book));
    }
    for (const Book& book : shelf.scene.books) {
        shelf.paths.push_back({.home = book.base.x, .row_end = x, .stage = stage});
    }
    return shelf;
}

Pictures render(const Shelf& shelf, const std::vector<Entry>& entries, const Font& font,
                const std::vector<Theme>& themes, int moves, Quality quality) {
    Pictures pictures{moves, {}, {}};
    const Layers home = trace(shelf.scene, width, height, quality.resting_samples);
    for (const Theme& theme : themes) {
        pictures.home.push_back(colour(home, theme));
    }
    pictures.showing.resize(themes.size(), std::vector<std::vector<Image>>(entries.size()));

    for (std::size_t i = 0; i < entries.size(); ++i) {
        // First the shelf with a gap where the book was, then the book in front of that.
        Scene scene = shelf.scene;
        scene.books.erase(scene.books.begin() + static_cast<std::ptrdiff_t>(i));
        const Layers without = retrace(home, scene, shelf.scene.books[i], quality.resting_samples, quality.resting_samples);

        scene.books.push_back(shelf.scene.books[i]);
        Book& book = scene.books.back();
        for (int move = 1; move <= moves; ++move) {
            const Pose pose = pose_at(shelf.paths[i], static_cast<float>(move) / static_cast<float>(moves));
            book.base = pose.base;
            book.rotation = rotation_y(pose.turn);
            const Layers layers = retrace(without, scene, book, quality.resting_samples,
                                          move == moves ? quality.resting_samples : quality.moving_samples);
            for (std::size_t theme = 0; theme < themes.size(); ++theme) {
                Image image = colour(layers, themes[theme]);
                if (pose.caption > 0) {
                    draw_caption(image, entries[i], font, themes[theme], pose.caption);
                }
                pictures.showing[theme][i].push_back(std::move(image));
            }
        }
    }
    return pictures;
}

std::vector<Frame> frames_of(const Pictures& pictures, std::size_t theme, float resting_quality, float moving_quality) {
    const auto& books = pictures.showing[theme];
    std::vector<Frame> frames;
    for (const Step& step : timeline(static_cast<int>(books.size()), pictures.moves)) {
        const bool rests = step.picture == 0 || step.picture == pictures.moves;
        const Image& image = step.picture == 0 ? pictures.home[theme]
                                               : books[static_cast<std::size_t>(step.book)][static_cast<std::size_t>(step.picture - 1)];
        frames.push_back({&image, step.milliseconds, rests ? resting_quality : moving_quality, rests});
    }
    return frames;
}

Plan fit(int books, std::size_t limit, const std::function<std::size_t(const Plan&)>& size_of) {
    Plan plan{};
    std::size_t size = 0;
    for (const int frames_per_second : {15, 12}) {
        for (const float quality : {85.0f, 80.0f, 75.0f}) {
            plan = {books, frames_per_second, quality};
            size = size_of(plan);
            if (size <= limit) {
                return plan;
            }
        }
    }
    while (plan.books > 1) {
        // Each book takes about the same room, so jump straight to the number that should fit.
        const auto should_fit = static_cast<int>(static_cast<std::size_t>(plan.books) * limit / size);
        plan.books = std::clamp(should_fit, 1, plan.books - 1);
        size = size_of(plan);
        if (size <= limit) {
            return plan;
        }
    }
    throw std::runtime_error("even one book is bigger than the limit");
}
