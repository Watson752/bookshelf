#include "covers.hpp"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <ostream>
#include <sstream>
#include <stdexcept>

#include "colour.hpp"

namespace {

constexpr int wide_enough = 300;     // pixels
constexpr int narrowest = 200;       // if there is nothing better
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

// Worst first. Some "covers" are really a title page from inside the book.
enum class Rank { small_page, page, small_cover, cover };

struct Picture {
    std::string bytes;  // as downloaded
    Image image;
    Rank rank;
    std::string source = {};  // Hardcover or Open Library
    std::string url = {};
    std::string edition = {};  // which edition of the book it belongs to
};

// A picture that might be the cover.
struct Candidate {
    std::string url;
    std::string edition;
};

// No answer, or an answer that only says something is wrong at the other end for now.
bool is_outage(const Reply& reply) {
    return reply.status == 0 || reply.status == 408 || reply.status == 429 || reply.status >= 500;
}

// How much of a picture is white paper, 0 to 1.
float paper(const Image& image) {
    std::size_t white = 0;
    for (std::size_t i = 0; i < image.rgb.size(); i += 3) {
        const auto [low, high] = std::minmax({image.rgb[i], image.rgb[i + 1], image.rgb[i + 2]});
        white += low > 225 && high - low < 16;
    }
    return static_cast<float>(white) / static_cast<float>(image.rgb.size() / 3);
}

// Empty if it can't be read, is too narrow, or is a page that is almost empty.
std::optional<Picture> read_picture(std::string bytes) {
    constexpr float page = 0.8f, empty_page = 0.96f;
    std::optional<Image> image = decode_image(bytes);
    if (!image || image->width < narrowest) {
        return std::nullopt;
    }
    const float white = paper(*image);
    if (white >= empty_page) {
        return std::nullopt;
    }
    const bool wide = image->width >= wide_enough;
    const Rank rank = white >= page ? (wide ? Rank::page : Rank::small_page) : wide ? Rank::cover : Rank::small_cover;
    return Picture{.bytes = std::move(bytes), .image = std::move(*image), .rank = rank};
}

bool good(const std::optional<Picture>& picture) { return picture && picture->rank == Rank::cover; }

// Keeps the better one in best. If they are equally good, that is the one found first, or the
// widest of small covers.
void keep_better(std::optional<Picture>& best, std::optional<Picture> other) {
    if (other && (!best || other->rank > best->rank ||
                  (other->rank == Rank::small_cover && best->rank == Rank::small_cover && other->image.width > best->image.width))) {
        best = std::move(other);
    }
}

// Tries pictures until best is a good cover. outage is set if one couldn't be downloaded for now.
void try_pictures(const std::vector<Candidate>& candidates, const std::string& source, const Web& web, std::optional<Picture>& best, bool& outage) {
    for (std::size_t i = 0; i < std::min(candidates.size(), attempts) && !good(best); ++i) {
        const auto& [url, edition] = candidates[i];
        if (!url.starts_with("https://")) {
            continue;
        }
        Reply reply = web({url});
        outage = outage || is_outage(reply);
        if (reply.status == 200) {
            if (auto picture = read_picture(std::move(reply.body))) {
                picture->url = url;
                picture->edition = edition;
                picture->source = source;
                keep_better(best, std::move(picture));
            }
        }
    }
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
    bool interrupted() const { return interrupted_; }  // failed in a way that may be over soon

    Found look_up(const Entry& entry) {
        Found found;
        if (!entry.isbn.empty()) {
            const std::string same = "{_eq:\"" + entry.isbn + "\"}";
            const YAML::Node data = ask("query{editions(where:{" + std::string(entry.isbn.size() == 13 ? "isbn_13:" : "isbn_10:") + same +
                                        "},order_by:{users_count:desc},limit:5){id pages cached_image book{id pages cached_image}}}", "");
            if (const auto editions = find(data, {"editions"})) {
                // The editions themselves first, then the book they belong to.
                std::vector<YAML::Node> books;
                for (const YAML::Node& edition : *editions) {
                    if (const auto book = find(edition, {"book"})) {
                        books.push_back(*book);
                    }
                }
                collect({editions->begin(), editions->end()}, "edition", found);
                collect(books, "book", found);
            }
        }
        if (working() && (!good(found.picture) || found.pages == 0)) {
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
        collect(matches, "book", found);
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
    void collect(const std::vector<YAML::Node>& items, const std::string& kind, Found& found) {
        std::vector<Candidate> candidates;
        for (const YAML::Node& item : items) {
            if (found.pages == 0) {
                found.pages = std::max(value(item, {"pages"}, 0), 0);
            }
            // Skip pictures that say they are too small, without downloading them.
            const std::string url = value<std::string>(item, {"cached_image", "url"}, "");
            if (!url.empty() && value(item, {"cached_image", "width"}, narrowest) >= narrowest) {
                candidates.push_back({url, kind + " " + std::to_string(value(item, {"id"}, 0))});
            }
        }
        bool outage = false;  // Open Library is next in any case
        try_pictures(candidates, "Hardcover", web_, found.picture, outage);
    }

    // The "data" part of the answer. After a failure, gives up on Hardcover for this run.
    YAML::Node ask(const std::string& query, const std::string& variables) {
        if (!working()) {
            return {};
        }
        const Request request{"https://api.hardcover.app/v1/graphql",
                              "{\"query\":" + json_text(query) + (variables.empty() ? "" : ",\"variables\":" + variables) + "}", token_};
        Reply reply = web_(request);
        if (is_outage(reply)) {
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
        interrupted_ = is_outage(reply);
        // Only our own words: the answer could repeat the key.
        log_ << "Hardcover " << problem << ", so using Open Library\n";
        token_.clear();
        return {};
    }

    std::string token_;
    bool interrupted_ = false;
    const Web& web_;
    std::ostream& log_;
};

// ---- Open Library ----

struct Work {
    int cover, editions, pages;  // 0 if there is no cover or no number of pages
    std::string edition;         // the one the cover belongs to
};

// What Open Library knows under a title and author.
struct Search {
    bool answered = false, outage = false;
    std::vector<Work> works;  // the best known first
};

Search search_open_library(const Entry& entry, const Web& web) {
    std::string url = "https://openlibrary.org/search.json?limit=20&fields=title,author_name,cover_i,cover_edition_key,edition_count,"
                      "number_of_pages_median&title=" + url_text(entry.title);
    if (!entry.author.empty()) {
        url += "&author=" + url_text(entry.author);
    }
    const Reply reply = web({url});
    Search search{.answered = false, .outage = is_outage(reply), .works = {}};
    const auto docs = reply.status == 200 ? find(read_json(reply.body), {"docs"}) : std::nullopt;
    if (!docs || !docs->IsSequence()) {
        return search;
    }
    search.answered = true;
    for (const YAML::Node& doc : *docs) {
        // No need to check the author: the search already did, and knows other spellings.
        if (same_title(entry.title, value<std::string>(doc, {"title"}, ""))) {
            const int cover = value(doc, {"cover_i"}, 0);
            search.works.push_back({cover, value(doc, {"edition_count"}, 0), value(doc, {"number_of_pages_median"}, 0),
                                    value<std::string>(doc, {"cover_edition_key"}, "cover " + std::to_string(cover))});
        }
    }
    std::ranges::stable_sort(search.works, std::greater{}, &Work::editions);
    return search;
}

// By ISBN, and then among what the search finds, until best is a good cover.
void look_in_open_library(const Entry& entry, const Web& web, const std::function<const Search&()>& search, std::optional<Picture>& best, bool& outage) {
    if (!entry.isbn.empty()) {
        try_pictures({{"https://covers.openlibrary.org/b/isbn/" + entry.isbn + "-L.jpg?default=false", "ISBN " + entry.isbn}},
                     "Open Library", web, best, outage);
        if (good(best)) {
            return;
        }
    }
    outage = outage || search().outage;
    std::vector<Candidate> candidates;
    for (const Work& work : search().works) {
        if (work.cover > 0) {
            candidates.push_back({"https://covers.openlibrary.org/b/id/" + std::to_string(work.cover) + "-L.jpg?default=false", work.edition});
        }
    }
    try_pictures(candidates, "Open Library", web, best, outage);
}

// ---- Keeping what was found ----

// What the record says about one book.
struct Note {
    std::string title = {};
    std::string source = {};  // Hardcover, Open Library or drawn
    std::string edition = {};
    std::string url = {};  // empty if drawn
    int pages = 0;
    std::string pages_from = {};  // Hardcover or Open Library
    bool asked_hardcover = false;
    bool asked_open_library = false;  // for the number of pages
    bool look_again = false;          // a site was down, so there may be a better cover
};

using Notes = std::map<std::string, Note>;

// The name a book goes by in the record and in the folder.
std::string name_of(const Entry& entry) {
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
    return name + hexadecimal(hash_text(entry.title + "|" + entry.author + "|" + entry.isbn), 8);
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

Notes load_notes(const std::filesystem::path& path) {
    Notes notes;
    if (!std::filesystem::exists(path)) {
        return notes;
    }
    // Starting without the record could replace good covers, so a broken one is an error.
    const YAML::Node file = read_json(read_file(path));
    const auto covers = find(file, {"covers"});
    if (!covers || !covers->IsMap()) {
        throw std::runtime_error("can't read the record of covers, " + path.filename().string());
    }
    for (const auto& item : *covers) {
        const YAML::Node& node = item.second;
        const int pages = std::max(value(node, {"pages"}, 0), 0);
        notes[item.first.as<std::string>("")] = {.title = value<std::string>(node, {"title"}, ""),
                                                 .source = value<std::string>(node, {"source"}, ""),
                                                 .edition = value<std::string>(node, {"edition"}, ""),
                                                 .url = value<std::string>(node, {"url"}, ""),
                                                 .pages = pages,
                                                 .pages_from = value<std::string>(node, {"pages_from"}, pages > 0 ? "Hardcover" : ""),
                                                 .asked_hardcover = value(node, {"asked_hardcover"}, false),
                                                 .asked_open_library = value(node, {"asked_open_library"}, false),
                                                 .look_again = value(node, {"look_again"}, false)};
    }
    return notes;
}

void save_notes(const Notes& notes, bool complete, const std::filesystem::path& path) {
    std::string text = "# Where each cover came from. Written by the program, so there is no need to edit it.\n"
                       "# complete is false if a site was down, and then the next run looks again.\n";
    text += std::string("complete: ") + (complete ? "true" : "false") + "\ncovers:\n";
    for (const auto& [name, note] : notes) {
        text += "  " + json_text(name) + ":\n    title: " + json_text(note.title) + "\n    source: " + note.source +
                "\n    edition: " + json_text(note.edition) + "\n    url: " + json_text(note.url) +
                "\n    pages: " + std::to_string(note.pages) +
                "\n    pages_from: " + json_text(note.pages_from) +
                "\n    asked_hardcover: " + (note.asked_hardcover ? "true" : "false") +
                "\n    asked_open_library: " + (note.asked_open_library ? "true" : "false") +
                "\n    look_again: " + (note.look_again ? "true" : "false") + "\n";
    }
    save_file(text, path);
}

// The cover the record names: from the folder, or else downloaded again from the same address.
std::optional<Picture> picture_from_before(const Note& note, const std::filesystem::path& file, const Web& web) {
    if (auto picture = read_picture(read_file(file))) {
        return picture;
    }
    for (int attempt = 0; attempt < 3 && note.url.starts_with("https://"); ++attempt) {
        Reply reply = web({note.url});
        if (reply.status == 200) {
            if (auto picture = read_picture(std::move(reply.body))) {
                return picture;
            }
        }
    }
    return std::nullopt;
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
    const std::filesystem::path record = folder / "covers.yml";
    const Notes before = load_notes(record);
    Notes after;
    std::filesystem::create_directories(folder);
    Hardcover hardcover(token, web, log);
    std::size_t drawn = 0;
    bool complete = true;

    for (Entry& entry : entries) {
        const std::string name = name_of(entry);
        const std::filesystem::path file = folder / (name + ".image");
        const auto known = before.find(name);
        Note note = known != before.end() ? known->second : Note{};
        note.title = entry.title;
        std::optional<Picture> picture;
        bool from_before = false;
        std::optional<Search> found_there;  // asked once at most, and only if needed
        const auto search = [&]() -> const Search& {
            return found_there ? *found_there : found_there.emplace(search_open_library(entry, web));
        };

        // A book without a cover gets another chance every time.
        if (hardcover.working() && (!note.asked_hardcover || note.url.empty())) {
            Found found = hardcover.look_up(entry);
            note.asked_hardcover = hardcover.working();  // not if it failed halfway
            if (found.pages > 0) {
                note.pages = found.pages;
                note.pages_from = "Hardcover";
            }
            picture = std::move(found.picture);
        }
        const bool had_cover = !note.url.empty();
        if (!good(picture) && had_cover) {
            auto old = picture_from_before(note, file, web);
            if (!old) {
                throw std::runtime_error("the cover of \"" + entry.title + "\" worked before, but can't be downloaded now. " +
                                         "Try again later. If it never comes back, give the book another ISBN");
            }
            old->url = note.url;
            old->edition = note.edition;
            old->source = note.source;
            keep_better(picture, std::move(old));
        }
        if (!good(picture) && (!had_cover || note.look_again)) {
            bool outage = false;
            look_in_open_library(entry, web, search, picture, outage);
            note.look_again = outage && !good(picture);
            if (note.look_again) {
                // The book may have had a cover under another ISBN or author. Don't lose that for a bad moment.
                if (!had_cover && std::ranges::any_of(before, [&](const auto& item) { return item.second.title == entry.title && !item.second.url.empty(); })) {
                    throw std::runtime_error("Open Library isn't working properly now, and \"" + entry.title + "\" had a cover before. Try again later");
                }
                complete = false;
            }
        } else if (good(picture)) {
            note.look_again = false;
        }

        if (picture) {
            from_before = had_cover && picture->url == note.url;
            note.url = picture->url;
            note.edition = picture->edition;
            note.source = picture->source;
            save_file(picture->bytes, file);
        } else {
            note.source = "drawn";
        }
        if (entry.pages == 0 && note.pages == 0 && !note.asked_open_library) {
            note.asked_open_library = search().answered;
            complete = complete && !search().outage;
            const auto counted_work = std::ranges::find_if(search().works, [](const Work& work) { return work.pages > 0; });
            if (counted_work != search().works.end()) {
                note.pages = counted_work->pages;
                note.pages_from = "Open Library";
            }
        }
        const bool counted = entry.pages == 0 && note.pages > 0;
        if (counted) {
            entry.pages = note.pages;
        }
        if (picture) {
            entry.cover = shape_cover(picture->image);
        } else {
            // Going round the colours in order keeps neighbours different.
            entry.cover = draw_cover(entry.title, entry.author, font,
                                     {hex(colours[drawn % colours.size()]), static_cast<int>(hash_text(entry.title) % 3)});
            ++drawn;
        }
        log << "- " << entry.title << ": " << note.source << (from_before ? ", as before" : "");
        if (picture && picture->image.width < wide_enough) {
            log << ", small picture";
        }
        if (entry.pages > 0) {
            log << " (" << entry.pages << " pages from " << (counted ? note.pages_from : "books.yml") << ")";
        }
        log << "\n";
        after[name] = note;
    }

    save_notes(after, complete && !hardcover.interrupted(), record);
    // Pictures of books that have left the shelf aren't needed any more.
    for (const auto& item : std::filesystem::directory_iterator(folder)) {
        if (item.path().extension() == ".image" && !after.contains(item.path().stem().string())) {
            std::filesystem::remove(item.path());
        }
    }
}
