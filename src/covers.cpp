#include "covers.hpp"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <iterator>
#include <optional>
#include <ostream>
#include <sstream>
#include <stdexcept>

#include "colour.hpp"

namespace {

constexpr int narrowest = 300;       // pixels
constexpr std::size_t attempts = 5;  // pictures to try per book and place

// ---- Text ----

// Lower case words, without punctuation. Letters outside English stay as they are.
std::vector<std::string> words_of(const std::string& text) {
    std::vector<std::string> words(1);
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte >= 0x80 || std::isalnum(byte)) {
            words.back() += static_cast<char>(byte < 0x80 ? std::tolower(byte) : byte);
        } else if (c != '\'' && !words.back().empty()) {
            words.emplace_back();
        }
    }
    if (words.back().empty()) {
        words.pop_back();
    }
    return words;
}

// "Frankenstein; or, The Modern Prometheus" and "Frankenstein" are the same book.
bool same_title(const std::string& a, const std::string& b) {
    const auto main_words = [](const std::string& title) {
        auto words = words_of(title.substr(0, title.find_first_of(":;")));
        if (words.size() > 1 && (words[0] == "the" || words[0] == "a" || words[0] == "an")) {
            words.erase(words.begin());
        }
        return words;
    };
    return !main_words(a).empty() && main_words(a) == main_words(b);
}

// One name in common is enough: "H. G. Wells" is also "Herbert George Wells".
bool same_author(const std::string& wanted, const std::vector<std::string>& found) {
    const auto wanted_words = words_of(wanted);
    if (wanted_words.empty()) {
        return true;
    }
    return std::ranges::any_of(found, [&](const std::string& name) {
        const auto words = words_of(name);
        return std::ranges::any_of(wanted_words, [&](const std::string& word) {
            return (word.size() > 2 || wanted_words.size() == 1) && std::ranges::find(words, word) != words.end();
        });
    });
}

std::string hexadecimal(std::uint32_t value, int digits) {
    std::string text;
    for (int shift = 4 * (digits - 1); shift >= 0; shift -= 4) {
        text += "0123456789abcdef"[(value >> shift) & 0xf];
    }
    return text;
}

std::string json_text(const std::string& text) {
    std::string json = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            json += '\\';
            json += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            json += "\\u" + hexadecimal(static_cast<unsigned char>(c), 4);
        } else {
            json += c;
        }
    }
    return json + "\"";
}

std::string url_text(const std::string& text) {
    std::string url;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x80 && std::isalnum(byte)) {
            url += c;
        } else {
            url += '%' + hexadecimal(byte, 2);
        }
    }
    return url;
}

// JSON is nearly YAML, so the YAML reader can take it. The exception is characters written as
// two halves, such as \ud83d\ude00, mostly emoji. Those become "?". Empty if it isn't JSON.
YAML::Node read_json(const std::string& json) {
    std::string text;
    for (std::size_t i = 0; i < json.size(); ++i) {
        if (json[i] != '\\' || i + 1 >= json.size()) {
            text += json[i];
        } else if (json[i + 1] == 'u' && i + 5 < json.size() && (json[i + 2] == 'd' || json[i + 2] == 'D') &&
                   std::string("89abcdefABCDEF").find(json[i + 3]) != std::string::npos) {
            text += '?';
            i += 5;
        } else {
            text += json[i];
            text += json[++i];
        }
    }
    try {
        return YAML::Load(text);
    } catch (const YAML::Exception&) {
        return {};
    }
}

// The value at a path of names, or nothing if any step of it is missing.
std::optional<YAML::Node> find(YAML::Node node, const std::vector<std::string>& path) {
    for (const std::string& name : path) {
        if (!node.IsMap() || !node[name] || node[name].IsNull()) {
            return std::nullopt;
        }
        node.reset(node[name]);
    }
    return node;
}

template <typename T>
T value(const YAML::Node& node, const std::vector<std::string>& path, T otherwise) {
    const auto found = find(node, path);
    return found && found->IsScalar() ? found->as<T>(otherwise) : otherwise;
}

// ---- Pictures ----

struct Picture {
    std::string bytes;  // as downloaded
    Image image;
};

// How much of a picture is white paper, 0 to 1. Some "covers" are really a title page from
// inside the book, or a page that is almost empty.
float paper(const Image& image) {
    std::size_t white = 0;
    for (std::size_t i = 0; i < image.rgb.size(); i += 3) {
        const auto [low, high] = std::minmax({image.rgb[i], image.rgb[i + 1], image.rgb[i + 2]});
        white += low > 225 && high - low < 16;
    }
    return static_cast<float>(white) / static_cast<float>(image.rgb.size() / 3);
}

std::optional<Picture> read_picture(std::string bytes) {
    std::optional<Image> image = decode_image(bytes);
    if (!image || image->width < narrowest) {
        return std::nullopt;
    }
    return Picture{std::move(bytes), std::move(*image)};
}

// The first picture that looks like a cover. A page comes second best, an empty page not at all.
std::optional<Picture> first_good_picture(const std::vector<std::string>& urls, const Web& web) {
    constexpr float page = 0.8f, empty_page = 0.96f;
    std::optional<Picture> second_best;
    for (std::size_t i = 0; i < std::min(urls.size(), attempts); ++i) {
        if (!urls[i].starts_with("https://")) {
            continue;
        }
        Reply reply = web({urls[i]});
        if (reply.status == 200) {
            if (auto picture = read_picture(std::move(reply.body))) {
                const float white = paper(picture->image);
                if (white < page) {
                    return picture;
                }
                if (white < empty_page && !second_best) {
                    second_best = std::move(picture);
                }
            }
        }
    }
    return second_best;
}

// ---- Hardcover ----

struct Found {
    std::optional<Picture> picture = {};
    int pages = 0;
};

// Asks Hardcover until something goes wrong, and from then on nothing.
class Hardcover {
public:
    Hardcover(std::string token, const Web& web, std::ostream& log) : token_(tidy(std::move(token))), web_(web), log_(log) {
        if (token_.empty()) {
            log_ << "Hardcover: no key in HARDCOVER_TOKEN, so using Open Library\n";
        }
    }

    bool working() const { return !token_.empty(); }

    Found look_up(const Entry& entry) {
        Found found;
        if (!entry.isbn.empty()) {
            const std::string same = "{_eq:\"" + entry.isbn + "\"}";
            const YAML::Node data = ask("query{editions(where:{" + std::string(entry.isbn.size() == 13 ? "isbn_13:" : "isbn_10:") + same +
                                        "},order_by:{users_count:desc},limit:5){pages cached_image book{pages cached_image}}}", "");
            if (const auto editions = find(data, {"editions"})) {
                // The editions themselves first, then the book they belong to.
                std::vector<YAML::Node> items(editions->begin(), editions->end());
                for (const YAML::Node& edition : *editions) {
                    if (const auto book = find(edition, {"book"})) {
                        items.push_back(*book);
                    }
                }
                collect(items, found);
            }
        }
        if (working() && (!found.picture || found.pages == 0)) {
            by_title(entry, found);
        }
        return found;
    }

private:
    // Keys get copied with spaces, line ends or the word "Bearer" around them.
    static std::string tidy(std::string token) {
        std::istringstream parts(token);
        std::string word, last;
        while (parts >> word) {
            last = word;
        }
        return last == "Bearer" ? "" : last;
    }

    void by_title(const Entry& entry, Found& found) {
        const YAML::Node search = ask("query($text:String!){search(query:$text,query_type:\"Book\",per_page:10){ids}}",
                                      "{\"text\":" + json_text(entry.title + " " + entry.author) + "}");
        std::vector<int> ids;  // best match first
        if (const auto list = find(search, {"search", "ids"})) {
            for (const YAML::Node& id : *list) {
                if (id.IsScalar() && id.as<int>(0) > 0) {
                    ids.push_back(id.as<int>());
                }
            }
        }
        if (ids.empty()) {
            return;
        }
        std::string list;
        for (const int id : ids) {
            list += (list.empty() ? "" : ",") + std::to_string(id);
        }
        const YAML::Node data = ask("query{books(where:{id:{_in:[" + list + "]}}){id title pages cached_image cached_contributors}}", "");
        const auto books = find(data, {"books"});
        if (!books) {
            return;
        }
        std::vector<YAML::Node> matches;
        for (const int id : ids) {  // the answer comes in any order
            for (const YAML::Node& book : *books) {
                if (value(book, {"id"}, 0) == id && same_title(entry.title, value<std::string>(book, {"title"}, "")) &&
                    same_author(entry.author, authors_of(book))) {
                    matches.push_back(book);
                }
            }
        }
        collect(matches, found);
    }

    static std::vector<std::string> authors_of(const YAML::Node& book) {
        std::vector<std::string> names;
        if (const auto people = find(book, {"cached_contributors"}); people && people->IsSequence()) {
            for (const YAML::Node& person : *people) {
                names.push_back(value<std::string>(person, {"author", "name"}, ""));
            }
        }
        return names;
    }

    // Fills in what is still missing from a list of books or editions.
    void collect(const std::vector<YAML::Node>& items, Found& found) {
        std::vector<std::string> urls;
        for (const YAML::Node& item : items) {
            if (found.pages == 0) {
                found.pages = std::max(value(item, {"pages"}, 0), 0);
            }
            // Skip pictures that say they are too small, without downloading them.
            const std::string url = value<std::string>(item, {"cached_image", "url"}, "");
            if (!url.empty() && value(item, {"cached_image", "width"}, narrowest) >= narrowest) {
                urls.push_back(url);
            }
        }
        if (!found.picture) {
            found.picture = first_good_picture(urls, web_);
        }
    }

    // The "data" part of the answer. After a failure, gives up on Hardcover for this run.
    YAML::Node ask(const std::string& query, const std::string& variables) {
        if (!working()) {
            return {};
        }
        const Request request{"https://api.hardcover.app/v1/graphql",
                              "{\"query\":" + json_text(query) + (variables.empty() ? "" : ",\"variables\":" + variables) + "}", token_};
        Reply reply = web_(request);
        if (reply.status == 0 || reply.status == 408 || reply.status == 429 || reply.status >= 500) {
            reply = web_(request);  // may be a hiccup, so try once more
        }
        std::string problem;
        if (reply.status == 200) {
            const YAML::Node answer = read_json(reply.body);
            const auto data = find(answer, {"data"});
            if (data && !find(answer, {"errors"})) {
                return *data;
            }
            problem = "didn't understand the question";
        } else if (reply.status == 401) {
            problem = "didn't accept the key. It may have expired";
        } else if (reply.status == 403) {
            problem = "says the key isn't allowed to do this. It needs read:catalog";
        } else if (reply.status == 429) {
            problem = "has had too many requests for now";
        } else if (reply.status == 0) {
            problem = "didn't answer";
        } else {
            problem = "failed with error " + std::to_string(reply.status);
        }
        // Only our own words: the answer could repeat the key.
        log_ << "Hardcover " << problem << ", so using Open Library\n";
        token_.clear();
        return {};
    }

    std::string token_;
    const Web& web_;
    std::ostream& log_;
};

// ---- Open Library ----

std::optional<Picture> look_in_open_library(const Entry& entry, const Web& web) {
    if (!entry.isbn.empty()) {
        if (auto picture = first_good_picture({"https://covers.openlibrary.org/b/isbn/" + entry.isbn + "-L.jpg?default=false"}, web)) {
            return picture;
        }
    }
    std::string url = "https://openlibrary.org/search.json?limit=20&fields=title,author_name,cover_i,edition_count&title=" + url_text(entry.title);
    if (!entry.author.empty()) {
        url += "&author=" + url_text(entry.author);
    }
    const Reply reply = web({url});
    const auto docs = reply.status == 200 ? find(read_json(reply.body), {"docs"}) : std::nullopt;
    if (!docs || !docs->IsSequence()) {
        return std::nullopt;
    }

    struct Match {
        int cover, editions;
    };
    std::vector<Match> matches;
    for (const YAML::Node& doc : *docs) {
        // No need to check the author: the search already did, and knows other spellings.
        const int cover = value(doc, {"cover_i"}, 0);
        if (cover > 0 && same_title(entry.title, value<std::string>(doc, {"title"}, ""))) {
            matches.push_back({cover, value(doc, {"edition_count"}, 0)});
        }
    }
    std::ranges::stable_sort(matches, std::greater{}, &Match::editions);  // the best known first
    std::vector<std::string> urls;
    for (const Match& match : matches) {
        urls.push_back("https://covers.openlibrary.org/b/id/" + std::to_string(match.cover) + "-L.jpg?default=false");
    }
    return first_good_picture(urls, web);
}

// ---- Keeping what was found ----

struct Saved {
    std::string source = {};  // empty if nothing was found
    int pages = 0;
    bool asked_hardcover = false;
    std::optional<Picture> picture = {};
};

std::filesystem::path path_for(const Entry& entry, const std::filesystem::path& folder) {
    std::string name;
    for (const std::string& word : words_of(entry.title)) {
        for (const char c : word) {
            if (static_cast<unsigned char>(c) < 0x80 && name.size() < 40) {
                name += c;
            }
        }
        name += '-';
    }
    // The rest makes sure that changing the ISBN, for example, finds a new cover.
    return folder / (name + hexadecimal(hash_text(entry.title + "|" + entry.author + "|" + entry.isbn), 8));
}

std::filesystem::path with_ending(std::filesystem::path path, const char* ending) { return path += ending; }

std::string read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

Saved load(const std::filesystem::path& path) {
    Saved saved;
    const YAML::Node notes = read_json(read_file(with_ending(path, ".yml")));
    saved.source = value<std::string>(notes, {"source"}, "");
    saved.pages = std::max(value(notes, {"pages"}, 0), 0);
    saved.asked_hardcover = value(notes, {"asked_hardcover"}, false);
    if (!saved.source.empty()) {
        saved.picture = read_picture(read_file(with_ending(path, ".image")));
    }
    return saved;
}

void save(const Saved& saved, const std::filesystem::path& path) {
    std::filesystem::create_directories(path.parent_path());
    if (saved.picture) {
        save_file(saved.picture->bytes, with_ending(path, ".image"));
    }
    save_file("source: " + (saved.picture ? saved.source : "") + "\npages: " + std::to_string(saved.pages) +
                  "\nasked_hardcover: " + (saved.asked_hardcover ? "true" : "false") + "\n",
              with_ending(path, ".yml"));
}

// Covers are taller than wide. Cuts off what is too much, such as the sides of a square
// audiobook cover, and makes big pictures smaller.
Image shape_cover(const Image& image) {
    constexpr float slimmest = 0.58f, widest = 0.82f;
    const float w = static_cast<float>(image.width), h = static_cast<float>(image.height);
    const float shape = std::clamp(w / h, slimmest, widest);
    const int width = std::max(static_cast<int>(std::min(w, h * shape)), 1);
    const int height = std::max(static_cast<int>(std::min(h, w / shape)), 1);
    const int left = (image.width - width) / 2, top = (image.height - height) / 2;

    const int shrink = std::max((height + 400) / 800, 1);
    Image cover(std::max(width / shrink, 1), std::max(height / shrink, 1));
    for (int y = 0; y < cover.height; ++y) {
        for (int x = 0; x < cover.width; ++x) {
            Vec3 sum;
            for (int dy = 0; dy < shrink; ++dy) {
                for (int dx = 0; dx < shrink; ++dx) {
                    sum = sum + image.get(std::min(left + x * shrink + dx, image.width - 1), std::min(top + y * shrink + dy, image.height - 1));
                }
            }
            cover.set(x, y, sum * (1 / static_cast<float>(shrink * shrink)));
        }
    }
    return cover;
}

}  // namespace

void add_covers(std::vector<Entry>& entries, const std::filesystem::path& folder, const std::string& token,
                const Web& web, const Font& font, std::ostream& log) {
    constexpr std::array<std::uint32_t, 7> colours{0x566547, 0x6b3f4f, 0x9a6d24, 0x4a5a63, 0x7c4a2d, 0xa93a2a, 0x2f4858};
    Hardcover hardcover(token, web, log);
    std::size_t drawn = 0;

    for (Entry& entry : entries) {
        const std::filesystem::path path = path_for(entry, folder);
        Saved saved = load(path);
        const bool ask_hardcover = hardcover.working() && !saved.asked_hardcover;
        const bool from_before = saved.picture && !ask_hardcover;

        if (ask_hardcover) {
            Found found = hardcover.look_up(entry);
            saved.asked_hardcover = hardcover.working();  // not if it failed halfway
            if (found.pages > 0) {
                saved.pages = found.pages;
            }
            if (found.picture) {
                saved.picture = std::move(found.picture);
                saved.source = "Hardcover";
            }
        }
        if (!saved.picture) {
            saved.picture = look_in_open_library(entry, web);
            saved.source = "Open Library";
        }
        if (!from_before) {
            save(saved, path);
        }

        const bool counted = entry.pages == 0 && saved.pages > 0;
        if (counted) {
            entry.pages = saved.pages;
        }
        if (saved.picture) {
            entry.cover = shape_cover(saved.picture->image);
        } else {
            // Going round the colours in order keeps neighbours different.
            entry.cover = draw_cover(entry.title, entry.author, font,
                                     {hex(colours[drawn % colours.size()]), static_cast<int>(hash_text(entry.title) % 3)});
            ++drawn;
        }
        log << "  " << entry.title << ": " << (saved.picture ? saved.source : "drawn") << (from_before ? ", saved earlier" : "");
        if (entry.pages > 0) {
            log << " (" << entry.pages << " pages from " << (counted ? "Hardcover" : "books.yml") << ")";
        }
        log << "\n";
    }
}
