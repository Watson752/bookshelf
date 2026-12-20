#include "output.hpp"

#include <webp/encode.h>
#include <webp/mux.h>

#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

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

namespace {

// Copies pixels from next to shown, except those that differ too little to see. Leftover
// grain then neither flickers nor makes the changed area bigger. Always compared with what
// is on screen, so small differences can't add up.
void update(Image& shown, const Image& next) {
    constexpr int invisible = 2;
    for (std::size_t i = 0; i < shown.rgb.size(); i += 3) {
        const auto change = [&](std::size_t c) { return std::abs(int{shown.rgb[i + c]} - int{next.rgb[i + c]}); };
        if (change(0) > invisible || change(1) > invisible || change(2) > invisible) {
            for (std::size_t c = 0; c < 3; ++c) {
                shown.rgb[i + c] = next.rgb[i + c];
            }
        }
    }
}

void check(bool ok, const char* step) {
    if (!ok) {
        throw std::runtime_error(std::string("WebP: can't ") + step);
    }
}

}  // namespace

void save_webp(const std::vector<Frame>& frames, const std::filesystem::path& path) {
    check(!frames.empty(), "save an animation without frames");
    Image shown = *frames.front().image;

    WebPAnimEncoderOptions options;
    check(WebPAnimEncoderOptionsInit(&options), "set up the encoder");
    options.anim_params.loop_count = 0;  // for ever
    options.kmin = std::numeric_limits<int>::max() - 1;  // after the first, no full frames
    options.kmax = std::numeric_limits<int>::max();

    WebPConfig config;
    check(WebPConfigPreset(&config, WEBP_PRESET_DRAWING, frames.front().quality), "set the quality");
    config.method = 4;         // 6 saves 4% but takes ten times as long
    config.use_sharp_yuv = 1;  // keeps coloured edges and small text crisp

    const std::unique_ptr<WebPAnimEncoder, decltype(&WebPAnimEncoderDelete)> encoder(
        WebPAnimEncoderNew(shown.width, shown.height, &options), &WebPAnimEncoderDelete);
    check(encoder != nullptr, "start the encoder");

    int time = 0;
    for (const Frame& frame : frames) {
        check(frame.image->width == shown.width && frame.image->height == shown.height, "mix frame sizes");
        update(shown, *frame.image);

        config.quality = frame.quality;
        WebPPicture picture;
        check(WebPPictureInit(&picture), "set up a frame");
        const std::unique_ptr<WebPPicture, decltype(&WebPPictureFree)> cleanup(&picture, &WebPPictureFree);
        picture.width = shown.width;
        picture.height = shown.height;
        picture.use_argb = 1;
        check(WebPPictureImportRGB(&picture, shown.rgb.data(), shown.width * 3), "read a frame");
        check(WebPAnimEncoderAdd(encoder.get(), &picture, time, &config), "add a frame");
        time += frame.milliseconds;
    }
    check(WebPAnimEncoderAdd(encoder.get(), nullptr, time, nullptr), "finish the animation");

    WebPData data;
    WebPDataInit(&data);
    const std::unique_ptr<WebPData, decltype(&WebPDataClear)> cleanup(&data, &WebPDataClear);
    check(WebPAnimEncoderAssemble(encoder.get(), &data), "put the file together");

    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.bytes), static_cast<std::streamsize>(data.size));
    file.close();
    if (!file) {
        throw std::runtime_error("can't write " + path.string());
    }
}
