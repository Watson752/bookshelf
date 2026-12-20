#include "output.hpp"

#include <stdexcept>

#include "colour.hpp"
#include "stb_image_write.h"

Vec3 Image::get(int x, int y) const {
    const std::uint8_t* p = pixel(x, y);
    return {byte_to_linear(p[0]), byte_to_linear(p[1]), byte_to_linear(p[2])};
}

void Image::set(int x, int y, Vec3 colour) {
    std::uint8_t* p = pixel(x, y);
    p[0] = to_byte(colour.x);
    p[1] = to_byte(colour.y);
    p[2] = to_byte(colour.z);
}

void save_png(const Image& image, const std::filesystem::path& path) {
    const int bytes_per_row = image.width * 3;
    if (!stbi_write_png(path.string().c_str(), image.width, image.height, 3, image.rgb.data(), bytes_per_row)) {
        throw std::runtime_error("can't write " + path.string());
    }
}
