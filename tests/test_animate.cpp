#include <webp/demux.h>

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>

#include "animate.hpp"
#include "near.hpp"
#include "output.hpp"

TEST_CASE("animate: turns from spine to cover, the same way back") {
    CHECK(turn_at(0) == 0);
    CHECK(turn_at(last_pose) == doctest::Approx(-pi / 3));

    const auto steps = timeline();
    CHECK(steps.front().pose == last_pose);  // the first frame shows the cover
    for (std::size_t i = 1; i < steps.size(); ++i) {
        CHECK(std::abs(steps[i].pose - steps[i - 1].pose) == 1);
        CHECK(steps[i].pose == steps[steps.size() - i].pose);  // mirrored
    }
    CHECK(steps.back().pose == last_pose - 1);  // and the loop closes smoothly
}

TEST_CASE("webp: plays back, and stores only the part that changed") {
    Image first(64, 48);
    std::fill(first.rgb.begin(), first.rgb.end(), std::uint8_t{200});
    Image second = first;
    for (int y = 10; y < 20; ++y) {
        for (int x = 30; x < 42; ++x) {
            second.set(x, y, {0, 0, 0});
        }
    }
    second.pixel(2, 40)[0] += 2;  // too small to see, so it shouldn't count as a change

    const auto path = std::filesystem::temp_directory_path() / "bookshelf_test_animation.webp";
    save_webp({{&first, 500, 90}, {&second, 70, 90}}, path);
    std::ifstream file(path, std::ios::binary);
    const std::string bytes(std::istreambuf_iterator<char>(file), {});
    file.close();
    std::filesystem::remove(path);
    const WebPData data{reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()};

    const std::unique_ptr<WebPDemuxer, decltype(&WebPDemuxDelete)> demuxer(WebPDemux(&data), &WebPDemuxDelete);
    REQUIRE(demuxer);
    CHECK(WebPDemuxGetI(demuxer.get(), WEBP_FF_LOOP_COUNT) == 0);
    REQUIRE(WebPDemuxGetI(demuxer.get(), WEBP_FF_FRAME_COUNT) == 2);
    WebPIterator frame;
    REQUIRE(WebPDemuxGetFrame(demuxer.get(), 2, &frame));
    CHECK(frame.duration == 70);
    CHECK(frame.width <= 14);
    CHECK(frame.height <= 12);
    WebPDemuxReleaseIterator(&frame);

    const std::unique_ptr<WebPAnimDecoder, decltype(&WebPAnimDecoderDelete)> decoder(
        WebPAnimDecoderNew(&data, nullptr), &WebPAnimDecoderDelete);
    REQUIRE(decoder);
    std::uint8_t* rgba = nullptr;
    int time = 0;
    REQUIRE(WebPAnimDecoderGetNext(decoder.get(), &rgba, &time));
    CHECK(time == 500);
    REQUIRE(WebPAnimDecoderGetNext(decoder.get(), &rgba, &time));
    CHECK(rgba[(15 * 64 + 36) * 4] < 10);                  // inside the dark patch
    CHECK(std::abs(int{rgba[(40 * 64 + 10) * 4]} - 200) < 4);  // outside it
}
