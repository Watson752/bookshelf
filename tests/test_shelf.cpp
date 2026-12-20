#include <algorithm>
#include <array>
#include <cmath>

#include "near.hpp"
#include "shelf.hpp"

namespace {

// count books with deep covers, the worst case for bumping into each other.
std::vector<Entry> deep_books(int count) {
    std::vector<Entry> entries;
    for (int i = 0; i < count; ++i) {
        entries.push_back({"Book " + std::to_string(i), "Someone", Status::read, Image(82, 100)});
        entries.back().pages = 900;
    }
    return entries;
}

// The four corners of a book seen from above.
std::array<Vec3, 4> footprint(const Book& book) {
    const float x = book.size.x / 2, z = book.size.z / 2;
    return {book.base + book.rotation * Vec3{-x, 0, -z}, book.base + book.rotation * Vec3{x, 0, -z},
            book.base + book.rotation * Vec3{x, 0, z}, book.base + book.rotation * Vec3{-x, 0, z}};
}

// Two rectangles are apart if, looking along one of their sides, there is a gap between them.
bool apart(const Book& a, const Book& b) {
    const auto corners_a = footprint(a), corners_b = footprint(b);
    for (const Vec3 axis : {a.rotation.x, a.rotation.z, b.rotation.x, b.rotation.z}) {
        const auto closer = [axis](Vec3 p, Vec3 q) { return dot(p, axis) < dot(q, axis); };
        const auto [low_a, high_a] = std::ranges::minmax(corners_a, closer);
        const auto [low_b, high_b] = std::ranges::minmax(corners_b, closer);
        if (dot(high_a, axis) < dot(low_b, axis) || dot(high_b, axis) < dot(low_a, axis)) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("shelf: books never pass through each other, and stay in the picture") {
    const Font font(FONT_FILE);
    for (const int count : {1, 7, 12}) {
        const auto entries = deep_books(count);
        const Shelf shelf = arrange(entries, font);
        const View view = make_view(shelf.scene.camera, 900, 450);
        int bumps = 0, outside = 0;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            Book book = shelf.scene.books[i];
            for (int step = 0; step <= 60; ++step) {
                const Pose pose = pose_at(shelf.paths[i], static_cast<float>(step) / 60);
                book.base = pose.base;
                book.rotation = rotation_y(pose.turn);
                for (std::size_t other = 0; other < entries.size(); ++other) {
                    bumps += other != i && !apart(book, shelf.scene.books[other]);
                }
                for (const Vec3 corner : footprint(book)) {
                    for (const float up : {0.0f, book.size.y}) {
                        const Vec3 p = project(view, corner + Vec3{0, up, 0});
                        outside += p.x < 5 || p.x > 895 || p.y < 5 || p.y > 445;
                    }
                }
            }
        }
        // In the picture too, the shown book is clear of every book on the shelf, and 1.5 times as big.
        float row_right = 0, shown_left = 900;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            Book book = shelf.scene.books[i];
            const auto height = [&] { return project(view, book.base).y - project(view, book.base + Vec3{0, book.size.y, 0}).y; };
            const float at_home = height();
            for (const Vec3 corner : footprint(book)) {
                for (const float up : {0.0f, book.size.y}) {
                    row_right = std::max(row_right, project(view, corner + Vec3{0, up, 0}).x);
                }
            }
            book.base = shelf.paths[i].stage;
            book.rotation = rotation_y(pose_at(shelf.paths[i], 1).turn);
            CHECK(height() / at_home == doctest::Approx(1.5f).epsilon(0.04));
            for (const Vec3 corner : footprint(book)) {
                for (const float up : {0.0f, book.size.y}) {
                    shown_left = std::min(shown_left, project(view, corner + Vec3{0, up, 0}).x);
                }
            }
        }
        CAPTURE(count);
        CAPTURE(row_right);
        CAPTURE(shown_left);
        CHECK(row_right < shown_left);
        CHECK(bumps == 0);
        CHECK(outside == 0);
    }
}

TEST_CASE("fit: quality first, then frame rate, then fewer books") {
    // A made-up size that grows with everything.
    const auto size_of = [](const Plan& plan) {
        return static_cast<std::size_t>(static_cast<float>(plan.books * plan.frames_per_second) * plan.moving_quality);
    };
    const Plan easy = fit(10, 20000, size_of);
    CHECK(easy.books == 10);
    CHECK(easy.frames_per_second == 15);
    CHECK(easy.moving_quality == 85);

    const Plan lower = fit(10, 12000, size_of);
    CHECK(lower.books == 10);
    CHECK(lower.frames_per_second == 15);
    CHECK(lower.moving_quality == 80);

    const Plan slower = fit(10, 9100, size_of);
    CHECK(slower.books == 10);
    CHECK(slower.frames_per_second == 12);
    CHECK(slower.moving_quality == 75);

    const Plan fewer = fit(10, 5000, size_of);
    CHECK(fewer.books == 5);
    CHECK(fewer.frames_per_second == 12);
    CHECK(fewer.moving_quality == 75);

    CHECK_THROWS(fit(10, 100, size_of));
}

TEST_CASE("shelf: longer books are thicker, and no spine gets too thin for its title") {
    const Font font(FONT_FILE);
    const auto widths = [&](std::vector<int> pages) {
        std::vector<Entry> entries;
        for (const int count : pages) {
            entries.push_back({"Book", "Someone", Status::read, Image(82, 100)});
            entries.back().pages = count;
        }
        std::vector<float> all;
        for (const Book& book : arrange(entries, font).scene.books) {
            all.push_back(book.size.x);
        }
        return all;
    };
    const auto few = widths({50, 100, 300, 600, 1500});
    const std::vector<float> expected{0.13f, 0.13f, 0.19f, 0.28f, 0.4f};
    for (std::size_t i = 0; i < few.size(); ++i) {
        CHECK(few[i] == doctest::Approx(expected[i]));
    }
    // Too many to fit: the thick ones give way.
    const auto many = widths({50, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 1100, 1200});
    CHECK(many[0] == doctest::Approx(0.13f));
    CHECK(std::ranges::is_sorted(many));
    CHECK(many[11] > 1.6f * many[0]);
    CHECK(many[11] < 0.39f);
}
