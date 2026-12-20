#include <webp/demux.h>

#include <cstdlib>
#include <memory>

#include "animate.hpp"
#include "near.hpp"
#include "output.hpp"
#include "shelf.hpp"

TEST_CASE("animate: from home to showing the cover") {
    const Path path{.home = -1.5f, .row_end = 0, .stage = 1.4f};
    const Pose home = pose_at(path, 0), showing = pose_at(path, 1);
    CHECK(home.base == near(-1.5f, 0, 0));
    CHECK(home.turn == 0);
    CHECK(home.caption == 0);
    CHECK(showing.base.x == doctest::Approx(1.4f));
    CHECK(showing.base.y == doctest::Approx(0));  // standing on the shelf again
    CHECK(showing.turn < -pi / 3);
    CHECK(showing.caption == 1);
}

TEST_CASE("timeline: one book at a time, the same way back, and a smooth loop") {
    const auto steps = timeline(3, 12);
    CHECK(steps.front().book == 0);
    CHECK(steps.front().picture == 12);  // the first frame shows the first cover
    int total = 0;
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const Step& step = steps[i];
        const Step& next = steps[(i + 1) % steps.size()];
        CHECK(std::abs(next.picture - step.picture) == 1);
        if (next.book != step.book) {
            CHECK(step.picture == 0);  // only changes over when everything is at home
        }
        total += step.milliseconds;
    }
    CHECK(total > 3 * 5500);
    CHECK(total < 3 * 6000);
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

    const std::string bytes = encode_webp({{&first, 500, 90, true}, {&second, 70, 90, false}});
        const WebPData data{reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()};

    const std::unique_ptr<WebPDemuxer, decltype(&WebPDemuxDelete)> demuxer(WebPDemux(&data), &WebPDemuxDelete);
    REQUIRE(demuxer);
    CHECK(WebPDemuxGetI(demuxer.get(), WEBP_FF_LOOP_COUNT) == 0);
    REQUIRE(WebPDemuxGetI(demuxer.get(), WEBP_FF_FRAME_COUNT) == 2);
    WebPIterator frame;
    REQUIRE(WebPDemuxGetFrame(demuxer.get(), 2, &frame));
    CHECK(frame.duration == 70);
    CHECK(frame.width == 32);  // whole blocks of 16 from x = 16 to 48
    CHECK(frame.height == 32);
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

TEST_CASE("webp: a refresh clears the traces of what moved past") {
    Image empty(64, 64);
    std::fill(empty.rgb.begin(), empty.rgb.end(), std::uint8_t{200});
    Image busy = empty;
    for (int y = 4; y < 44; ++y) {
        for (int x = 4; x < 44; ++x) {
            busy.set(x, y, {static_cast<float>((x * 7 + y * 3) % 10) / 10, 0.1f, static_cast<float>(y % 5) / 5});
        }
    }
    // At quality 0 something is left behind. Nothing changes after that, yet the last frame repaints it.
    const std::string bytes = encode_webp({{&empty, 100, 95, true}, {&busy, 100, 0, false}, {&empty, 100, 0, false}, {&empty, 100, 95, true}});
    const WebPData data{reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()};
    const std::unique_ptr<WebPAnimDecoder, decltype(&WebPAnimDecoderDelete)> decoder(
        WebPAnimDecoderNew(&data, nullptr), &WebPAnimDecoderDelete);
    REQUIRE(decoder);
    std::uint8_t* rgba = nullptr;
    int time = 0, frames = 0;
    while (WebPAnimDecoderHasMoreFrames(decoder.get())) {
        REQUIRE(WebPAnimDecoderGetNext(decoder.get(), &rgba, &time));
        ++frames;
    }
    CHECK(frames == 4);
    CHECK(time == 400);
    int worst = 0;
    for (std::size_t i = 0; i < 64 * 64 * 4; i += 4) {
        worst = std::max(worst, std::abs(int{rgba[i]} - 200));
    }
    CHECK(worst <= 2);
}
