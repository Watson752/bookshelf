#include <algorithm>

#include "doctest.h"
#include "library.hpp"
#include "text.hpp"

TEST_CASE("text: a missing font is an error") { CHECK_THROWS(Font("no-such-font.ttf")); }

TEST_CASE("text: drawn centred, in the given colour") {
    const Font font(FONT_FILE);
    Image image(200, 60);
    draw_text(image, font, "HOH", 100, 45, 40, {1, 1, 1});

    int left = image.width, right = -1;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            if (image.pixel(x, y)[0] > 128) {
                left = std::min(left, x);
                right = std::max(right, x);
            }
        }
    }
    REQUIRE(right > left);
    CHECK(std::abs((left + right) / 2 - 100) <= 1);
    CHECK(*std::ranges::max_element(image.rgb) == 255);
}

TEST_CASE("text: wrapping keeps every word and fits the width") {
    const Font font(FONT_FILE);
    const auto lines = wrap_text(font, "Twenty Thousand Leagues Under the Sea", 40, 250);
    REQUIRE(lines.size() > 1);
    std::string joined;
    for (const auto& line : lines) {
        CHECK(text_width(font, line, 40) <= 250);
        joined += (joined.empty() ? "" : " ") + line;
    }
    CHECK(joined == "Twenty Thousand Leagues Under the Sea");
}

TEST_CASE("text: shortening fits, and never cuts a character in half") {
    const Font font(FONT_FILE);
    CHECK(shorten_text(font, "Émile", 40, 500) == "Émile");
    CHECK(shorten_text(font, "éééééé", 40, text_width(font, "ééé…", 40) + 1) == "ééé…");
}

TEST_CASE("text: accents count as one letter, and broken bytes are safe") {
    const Font font(FONT_FILE);
    CHECK(text_width(font, "é", 40) < 1.5f * text_width(font, "e", 40));
    CHECK(text_width(font, "\xc3", 40) >= 0);
}

TEST_CASE("cover: long, short and empty names all draw") {
    const Font font(FONT_FILE);
    const Design design{{0.1f, 0.2f, 0.1f}, 0};
    CHECK(draw_cover("Twenty Thousand Leagues Under the Sea", "Jules Verne", font, design).width == 480);
    CHECK(draw_cover("Donaudampfschifffahrtsgesellschaft", "", font, design).width == 480);
}
