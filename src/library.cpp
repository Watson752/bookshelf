#include "library.hpp"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

#include "colour.hpp"

namespace {

// Height of a mountain's slope at x, measured down from the top of the cover.
float slope(float x, float peak_x, float peak_y, float steepness) {
    return peak_y + std::abs(x - peak_x) * steepness;
}

// The colour of a cover's picture at a point. top is where the title ends.
Vec3 picture_at(const Design& design, float x, float y, float top) {
    const Vec3 cream = hex(0xf4f0e8);
    const Vec3 far = mix(design.colour, cream, 0.22f), near = mix(design.colour, hex(0x1d252b), 0.55f);
    const auto below = [y](float edge) { return smoothstep(-1, 1, y - edge); };
    const auto disc = [&](float cx, float cy, float radius) { return smoothstep(1, -1, std::hypot(x - cx, y - cy) - radius); };
    const bool room_above = top < 175;

    Vec3 colour = design.colour;
    if (design.picture == 0) {
        if (room_above) {
            colour = mix(colour, cream, 0.9f * disc(325, 258, 50));
        }
        colour = mix(colour, far, below(std::min(slope(x, 335, 375, 1.0f), slope(x, 130, 415, 0.8f))));
        return mix(colour, near, below(std::min(slope(x, 215, 425, 1.15f), slope(x, 420, 510, 0.7f))));
    }
    if (design.picture == 1) {
        colour = mix(colour, cream, 0.9f * disc(251, 415, 78));
        for (int wave = 0; wave < 4; ++wave) {
            const float n = static_cast<float>(wave);
            colour = mix(colour, mix(far, near, n / 3), below(430 + 42 * n + 9 * std::sin(x / 24 + 1.9f * n)));
        }
        return colour;
    }
    const float from_middle = std::hypot(x - 251, y - 420);
    for (const float radius : {42.0f, 74.0f, 106.0f, 138.0f}) {
        colour = mix(colour, cream, 0.75f * smoothstep(3.2f, 1.6f, std::abs(from_middle - radius)));
    }
    colour = mix(colour, cream, 0.9f * disc(251, 420, 17));
    return mix(colour, cream, 0.9f * disc(251 + 92, 420 - 53, 11));
}

}  // namespace

Image draw_cover(const std::string& title, const std::string& author, const Font& font, const Design& design) {
    constexpr int width = 480, height = 700;
    constexpr float left = 52, right = width - 30, top = 34, bottom = height - 34;  // a thin cream frame
    constexpr float middle = (left + right) / 2, text_room = right - left - 40;
    const Vec3 cream = hex(0xf4f0e8);

    // The biggest title that fits in four lines.
    float size = 78;
    std::vector<std::string> lines = wrap_text(font, title, size, text_room);
    const auto too_big = [&] {
        return lines.size() > 4 ||
               std::ranges::any_of(lines, [&](const auto& line) { return text_width(font, line, size) > text_room; });
    };
    while (size > 36 && too_big()) {
        size -= 2;
        lines = wrap_text(font, title, size, text_room);
    }
    lines.resize(std::min<std::size_t>(lines.size(), 4));
    const float title_bottom = top + 30 + size * 0.9f * static_cast<float>(lines.size());

    Image image(width, height);
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            const float x = static_cast<float>(column) + 0.5f, y = static_cast<float>(row) + 0.5f;
            const float inside = std::min({x - left, right - x, y - top, bottom - y});
            Vec3 colour = mix(design.colour, picture_at(design, x, y, title_bottom), smoothstep(-1, 1, inside));
            colour = mix(colour, cream, 0.6f * smoothstep(2.5f, 1.0f, std::abs(inside)));
            image.set(column, row, colour);
        }
    }

    float baseline = top + 20 + size * 0.75f;
    for (const std::string& line : lines) {
        draw_text(image, font, shorten_text(font, line, size, text_room), middle, baseline, size, cream);
        baseline += size * 0.9f;
    }
    const float author_size = std::clamp(48 * text_room / std::max(text_width(font, author, 48), 1.0f), 30.0f, 48.0f);
    draw_text(image, font, shorten_text(font, author, author_size, text_room), middle, bottom - 28, author_size, cream);
    return image;
}

const char* label(Status status) {
    switch (status) {
        case Status::reading: return "Reading now";
        case Status::read: return "Read";
        case Status::want: return "Want to Read";
    }
    return "";
}

std::optional<std::string> read_isbn(const std::string& text) {
    std::string digits;
    for (const char c : text) {
        if ((c >= '0' && c <= '9') || c == 'X' || c == 'x') {
            digits += c == 'x' ? 'X' : c;
        } else if (c != ' ' && c != '-') {
            return std::nullopt;
        }
    }
    const std::size_t count = digits.size();
    const std::size_t x = digits.find('X');
    if ((count != 10 && count != 13) || (x != std::string::npos && (count == 13 || x != 9))) {
        return std::nullopt;
    }
    int sum = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const int digit = digits[i] == 'X' ? 10 : digits[i] - '0';
        sum += digit * (count == 10 ? 10 - static_cast<int>(i) : i % 2 == 0 ? 1 : 3);
    }
    return sum % (count == 10 ? 11 : 10) == 0 ? std::optional(digits) : std::nullopt;
}

std::uint32_t hash_text(const std::string& text) {
    std::uint32_t hash = 2166136261u;  // FNV-1a
    for (const char c : text) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    }
    return hash ^ (hash >> 15);
}

void keep_books(std::vector<Entry>& entries, std::size_t most) {
    for (const Status least : {Status::want, Status::read, Status::reading}) {
        for (std::size_t i = entries.size(); i-- > 0 && entries.size() > most;) {
            if (entries[i].status == least) {
                entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
    }
}

std::vector<Entry> load_books(const std::filesystem::path& path, std::size_t most) {
    const auto fail = [&](const std::string& problem) -> void {
        throw std::runtime_error(path.filename().string() + ": " + problem);
    };
    YAML::Node file;
    try {
        file = YAML::LoadFile(path.string());
    } catch (const YAML::BadFile&) {
        fail("can't open the file");
    } catch (const YAML::Exception& error) {
        fail("line " + std::to_string(error.mark.line + 1) + ": " + error.msg);
    }
    if (!file.IsSequence() || file.size() == 0) {
        fail("has no books yet");
    }

    std::vector<Entry> entries;
    for (const YAML::Node& book : file) {
        const std::string where = "book " + std::to_string(entries.size() + 1);
        if (!book.IsMap()) {
            fail(where + " needs a title");
        }
        const auto text = [&](const char* name) {
            const YAML::Node value = book[name];
            return value && value.IsScalar() ? value.Scalar() : std::string();
        };
        Entry entry{.title = text("title"), .author = text("author"), .status = Status::want, .note = text("note")};
        if (entry.title.empty()) {
            fail(where + " needs a title");
        }
        const std::string status = text("status");
        if (status == "reading") {
            entry.status = Status::reading;
        } else if (status == "read") {
            entry.status = Status::read;
        } else if (!status.empty() && status != "want") {
            fail("'" + entry.title + "' has status '" + status + "'. Use reading, read or want.");
        }
        if (!text("isbn").empty()) {
            const std::optional<std::string> isbn = read_isbn(text("isbn"));
            if (!isbn) {
                fail("'" + entry.title + "' has an ISBN that isn't valid");
            }
            entry.isbn = *isbn;
        }
        if (book["pages"] && !book["pages"].IsNull()) {
            entry.pages = book["pages"].as<int>(0);
            if (entry.pages <= 0) {
                fail("'" + entry.title + "' needs a whole number of pages");
            }
        }
        entries.push_back(std::move(entry));
    }
    keep_books(entries, most);
    std::ranges::stable_sort(entries, {}, &Entry::status);
    return entries;
}
