#include "output.hpp"

#include <webp/decode.h>
#include <webp/encode.h>
#include <webp/mux.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <fstream>
#include <future>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

#include "colour.hpp"
#include "stb_image.h"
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

std::optional<Image> decode_image(const std::string& bytes) {
    constexpr int biggest = 8000;  // pixels each way
    const auto* data = reinterpret_cast<const std::uint8_t*>(bytes.data());
    const auto copy = [](const std::uint8_t* pixels, int width, int height) {
        Image image(width, height);
        std::copy_n(pixels, image.rgb.size(), image.rgb.begin());
        return image;
    };
    int width = 0, height = 0, channels = 0;
    if (WebPGetInfo(data, bytes.size(), &width, &height)) {
        if (width > biggest || height > biggest) {
            return std::nullopt;
        }
        const std::unique_ptr<std::uint8_t, decltype(&WebPFree)> pixels(
            WebPDecodeRGB(data, bytes.size(), &width, &height), &WebPFree);
        return pixels ? std::optional(copy(pixels.get(), width, height)) : std::nullopt;
    }
    const int size = static_cast<int>(std::min<std::size_t>(bytes.size(), std::numeric_limits<int>::max()));
    if (!stbi_info_from_memory(data, size, &width, &height, &channels) || width > biggest || height > biggest) {
        return std::nullopt;
    }
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(data, size, &width, &height, &channels, 3), &stbi_image_free);
    return pixels ? std::optional(copy(pixels.get(), width, height)) : std::nullopt;
}

namespace {

void check(bool ok, const char* step) {
    if (!ok) {
        throw std::runtime_error(std::string("WebP: can't ") + step);
    }
}

// WebP compresses in blocks of this size, so a whole block changes or none of it does.
constexpr int block = 16;

// The part of one frame that gets stored.
struct Patch {
    int x = 0, y = 0, width = 0, height = 0;
    std::vector<std::uint8_t> rgba;  // blocks that didn't change are see-through
    int milliseconds = 0;
    float quality = 0;
    std::string bytes;
};

// Decides what each frame has to store, by keeping track of what is on screen.
class Screen {
public:
    Screen(int width, int height)
        : shown_(width, height), columns_((width + block - 1) / block), rows_((height + block - 1) / block),
          touched_(static_cast<std::size_t>(columns_ * rows_), true) {}

    // Empty if nothing changed.
    std::optional<Patch> next(const Frame& frame, bool first) {
        std::vector<bool> changed(touched_.size());
        int left = columns_, top = rows_, right = 0, bottom = 0;
        for (int row = 0; row < rows_; ++row) {
            for (int column = 0; column < columns_; ++column) {
                const auto i = static_cast<std::size_t>(row * columns_ + column);
                const bool differs = update(*frame.image, column * block, row * block);
                changed[i] = first || differs || (frame.refresh && touched_[i]);
                touched_[i] = !frame.refresh && (touched_[i] || differs);
                if (changed[i]) {
                    left = std::min(left, column);
                    right = std::max(right, column + 1);
                    top = std::min(top, row);
                    bottom = std::max(bottom, row + 1);
                }
            }
        }
        if (left >= right) {
            return std::nullopt;
        }

        Patch patch{.x = left * block, .y = top * block, .width = 0, .height = 0, .rgba = {},
                    .milliseconds = frame.milliseconds, .quality = frame.quality, .bytes = {}};
        patch.width = std::min(right * block, shown_.width) - patch.x;
        patch.height = std::min(bottom * block, shown_.height) - patch.y;
        for (int y = patch.y; y < patch.y + patch.height; ++y) {
            for (int x = patch.x; x < patch.x + patch.width; ++x) {
                const std::uint8_t* p = shown_.pixel(x, y);
                const bool visible = changed[static_cast<std::size_t>(y / block * columns_ + x / block)];
                patch.rgba.insert(patch.rgba.end(), {p[0], p[1], p[2], static_cast<std::uint8_t>(visible ? 255 : 0)});
            }
        }
        return patch;
    }

private:
    // Takes over one block of the new image, except pixels that differ too little to see. Leftover
    // grain then neither flickers nor takes up room. Always compared with what is on screen, so
    // small differences can't add up. Returns whether anything changed.
    bool update(const Image& image, int left, int top) {
        constexpr int invisible = 2;
        bool differs = false;
        for (int y = top; y < std::min(top + block, shown_.height); ++y) {
            for (int x = left; x < std::min(left + block, shown_.width); ++x) {
                std::uint8_t* now = shown_.pixel(x, y);
                const std::uint8_t* wanted = image.pixel(x, y);
                const auto change = [&](int c) { return std::abs(int{now[c]} - int{wanted[c]}); };
                if (change(0) > invisible || change(1) > invisible || change(2) > invisible) {
                    std::copy_n(wanted, 3, now);
                    differs = true;
                }
            }
        }
        return differs;
    }

    Image shown_;
    int columns_, rows_;
    std::vector<bool> touched_;
};

void compress(Patch& patch) {
    WebPConfig config;
    check(WebPConfigPreset(&config, WEBP_PRESET_DRAWING, patch.quality), "set the quality");
    config.method = 4;         // 6 saves 4% but takes ten times as long
    config.use_sharp_yuv = 1;  // keeps coloured edges and small text crisp

    WebPPicture picture;
    check(WebPPictureInit(&picture), "set up a frame");
    const std::unique_ptr<WebPPicture, decltype(&WebPPictureFree)> cleanup(&picture, &WebPPictureFree);
    WebPMemoryWriter writer;
    WebPMemoryWriterInit(&writer);
    const std::unique_ptr<WebPMemoryWriter, decltype(&WebPMemoryWriterClear)> cleanup_writer(&writer, &WebPMemoryWriterClear);
    picture.width = patch.width;
    picture.height = patch.height;
    picture.use_argb = 1;
    picture.writer = WebPMemoryWrite;
    picture.custom_ptr = &writer;
    check(WebPPictureImportRGBA(&picture, patch.rgba.data(), patch.width * 4), "read a frame");
    check(WebPEncode(&config, &picture), "compress a frame");
    patch.bytes.assign(reinterpret_cast<const char*>(writer.mem), writer.size);
}

// Each patch stands on its own, so every core can work on a different one.
void compress_all(std::vector<Patch>& patches) {
    std::atomic<std::size_t> next = 0;
    std::vector<std::future<void>> workers;
    for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency()); ++i) {
        workers.push_back(std::async(std::launch::async, [&] {
            for (std::size_t n = next++; n < patches.size(); n = next++) {
                compress(patches[n]);
            }
        }));
    }
    for (auto& worker : workers) {
        worker.get();  // passes on any error
    }
}

}  // namespace

std::string encode_webp(const std::vector<Frame>& frames) {
    check(!frames.empty(), "save an animation without frames");
    const int width = frames.front().image->width, height = frames.front().image->height;
    Screen screen(width, height);
    std::vector<Patch> patches;
    for (const Frame& frame : frames) {
        check(frame.image->width == width && frame.image->height == height, "mix frame sizes");
        if (auto patch = screen.next(frame, patches.empty())) {
            patches.push_back(std::move(*patch));
        } else {
            patches.back().milliseconds += frame.milliseconds;
        }
    }
    compress_all(patches);

    const std::unique_ptr<WebPMux, decltype(&WebPMuxDelete)> mux(WebPMuxNew(), &WebPMuxDelete);
    check(mux != nullptr, "start the file");
    for (const Patch& patch : patches) {
        WebPMuxFrameInfo info{};
        info.bitstream = {reinterpret_cast<const std::uint8_t*>(patch.bytes.data()), patch.bytes.size()};
        info.x_offset = patch.x;
        info.y_offset = patch.y;
        info.duration = patch.milliseconds;
        info.id = WEBP_CHUNK_ANMF;
        info.dispose_method = WEBP_MUX_DISPOSE_NONE;
        info.blend_method = WEBP_MUX_BLEND;
        check(WebPMuxPushFrame(mux.get(), &info, 0) == WEBP_MUX_OK, "add a frame");
    }
    const WebPMuxAnimParams forever{.bgcolor = 0, .loop_count = 0};
    check(WebPMuxSetAnimationParams(mux.get(), &forever) == WEBP_MUX_OK, "set the loop");
    check(WebPMuxSetCanvasSize(mux.get(), width, height) == WEBP_MUX_OK, "set the size");

    WebPData data;
    WebPDataInit(&data);
    const std::unique_ptr<WebPData, decltype(&WebPDataClear)> cleanup(&data, &WebPDataClear);
    check(WebPMuxAssemble(mux.get(), &data) == WEBP_MUX_OK, "put the file together");
    return {reinterpret_cast<const char*>(data.bytes), data.size};
}

void save_file(const std::string& bytes, const std::filesystem::path& path) {
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    file.close();
    if (!file) {
        throw std::runtime_error("can't write " + path.string());
    }
}
