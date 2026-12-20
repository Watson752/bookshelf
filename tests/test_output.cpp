#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <memory>

#include "doctest.h"
#include "output.hpp"
#include "stb_image.h"

TEST_CASE("a saved PNG loads back with the same pixels") {
    // Wider than tall and every byte different, so swapped axes or channels would show.
    Image image(3, 2);
    for (std::size_t i = 0; i < image.rgb.size(); ++i) {
        image.rgb[i] = static_cast<std::uint8_t>(i * 10);
    }
    const auto path = std::filesystem::temp_directory_path() / "bookshelf_test_output.png";
    save_png(image, path);

    int width = 0, height = 0, channels = 0;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> loaded(
        stbi_load(path.string().c_str(), &width, &height, &channels, 0), &stbi_image_free);
    std::filesystem::remove(path);

    REQUIRE(loaded != nullptr);
    CHECK(width == 3);
    CHECK(height == 2);
    REQUIRE(channels == 3);
    CHECK(std::equal(image.rgb.begin(), image.rgb.end(), loaded.get()));
}
