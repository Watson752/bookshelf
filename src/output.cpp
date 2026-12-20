#include "output.hpp"

#include <stdexcept>

#include "stb_image_write.h"

void save_png(const Image& image, const std::filesystem::path& path) {
    const int bytes_per_row = image.width * 3;
    if (!stbi_write_png(path.string().c_str(), image.width, image.height, 3, image.rgb.data(), bytes_per_row)) {
        throw std::runtime_error("can't write " + path.string());
    }
}
