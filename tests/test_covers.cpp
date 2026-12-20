#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>

#include "covers.hpp"
#include "doctest.h"

namespace {

const std::string key = "not-a-real-key-123";

std::string read(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}
std::string sample(const std::string& name) { return read(std::filesystem::path(SAMPLES) / name); }

// A picture of one colour, as the bytes of a PNG file.
std::string picture(int width, int height, std::uint8_t shade) {
    Image image(width, height);
    std::ranges::fill(image.rgb, shade);
    const auto path = std::filesystem::temp_directory_path() / "bookshelf_test_cover.png";
    save_png(image, path);
    return read(path);
}

// Answers with saved replies, and remembers what was asked. Keys are parts of an address or a question.
struct FakeWeb {
    std::map<std::string, Reply> replies;
    std::vector<Request> asked;

    Reply operator()(const Request& request) {
        asked.push_back(request);
        // A key may only go to Hardcover itself.
        if (request.url != "https://api.hardcover.app/v1/graphql") {
            CHECK(request.token.empty());
            CHECK(request.url.find(key) == std::string::npos);
        }
        CHECK(request.json.find(key) == std::string::npos);
        for (const auto& [part, reply] : replies) {
            if ((request.url + request.json).find(part) != std::string::npos) {
                return reply;
            }
        }
        return {404, ""};
    }
    long count(const std::string& part) const {
        return std::ranges::count_if(asked, [&](const Request& r) { return (r.url + r.json).find(part) != std::string::npos; });
    }
};

struct Run {
    Run() { std::filesystem::remove_all(folder); }
    ~Run() { std::filesystem::remove_all(folder); }

    std::vector<Entry> operator()(std::vector<Entry> entries, const std::string& token = key) {
        std::ostringstream out;
        add_covers(entries, folder, token, std::ref(web), font, out);
        log = out.str();
        CHECK(log.find(key) == std::string::npos);
        if (std::filesystem::exists(folder)) {
            for (const auto& file : std::filesystem::directory_iterator(folder)) {
                CHECK(read(file.path()).find(key) == std::string::npos);
            }
        }
        return entries;
    }
    bool logged(const std::string& text) const { return log.find(text) != std::string::npos; }

    FakeWeb web;
    std::string log;
    Font font{FONT_FILE};
    std::filesystem::path folder = std::filesystem::temp_directory_path() / "bookshelf_test_covers";
};

Entry frankenstein() { return {"Frankenstein", "Mary Shelley", Status::reading}; }
Entry art_of_war() { return {"The Art of War", "Sun Tzu", Status::read}; }

}  // namespace

TEST_CASE("covers: Hardcover by title and author, with the right book and its pages") {
    Run run;
    run.web.replies = {{"search(", {200, sample("hardcover-search.json")}},
                       {"books(where", {200, sample("hardcover-books.json")}},
                       {"frankenstein.jpg", {200, picture(400, 600, 90)}},
                       {"comic.jpg", {200, picture(500, 700, 10)}}};
    const auto books = run({frankenstein()});
    CHECK(books[0].pages == 280);
    CHECK(books[0].cover.rgb[0] == 90);
    CHECK(run.web.count("comic.jpg") == 0);  // same title, but by someone else
    CHECK(run.logged("Frankenstein: Hardcover (280 pages from Hardcover)"));
    CHECK(run.web.asked[0].token == key);

    // Next time everything is there already.
    run.web.asked.clear();
    const auto again = run({frankenstein()});
    CHECK(run.web.asked.empty());
    CHECK(again[0].pages == 280);
    CHECK(again[0].cover.rgb == books[0].cover.rgb);
    CHECK(run.logged("Frankenstein: Hardcover, as before (280 pages"));
}

TEST_CASE("covers: Hardcover by ISBN first, skipping a picture that is too small") {
    Run run;
    run.web.replies = {{"editions(where", {200, sample("hardcover-editions.json")}},
                       {"small.jpg", {200, picture(120, 180, 1)}},
                       {"large.jpg", {200, picture(600, 900, 77)}}};
    Entry entry = frankenstein();
    entry.isbn = "9780141439471";
    const auto books = run({entry});
    CHECK(run.web.asked[0].json.find("isbn_13:{_eq:\\\"9780141439471\\\"}") != std::string::npos);
    CHECK(books[0].cover.rgb[0] == 77);
    CHECK(books[0].pages == 273);
    CHECK(run.web.count("small.jpg") == 0);
    CHECK(run.web.count("search") == 0);  // nothing more to ask
}

TEST_CASE("covers: an ISBN that Hardcover doesn't know goes on to title and author") {
    Run run;
    run.web.replies = {{"editions(where", {200, sample("hardcover-no-editions.json")}},
                       {"search(", {200, sample("hardcover-search.json")}},
                       {"books(where", {200, sample("hardcover-books.json")}},
                       {"frankenstein.jpg", {200, picture(400, 600, 90)}}};
    Entry entry = frankenstein();
    entry.isbn = "014143947X";
    CHECK(run({entry})[0].cover.rgb[0] == 90);
    CHECK(run.logged("Frankenstein: Hardcover"));
}

TEST_CASE("covers: pages in books.yml win") {
    Run run;
    run.web.replies = {{"search(", {200, sample("hardcover-search.json")}}, {"books(where", {200, sample("hardcover-books.json")}}};
    Entry entry = frankenstein();
    entry.pages = 100;
    CHECK(run({entry})[0].pages == 100);
    CHECK(run.logged("100 pages from books.yml"));
}

TEST_CASE("covers: without a key, only Open Library is asked") {
    Run run;
    run.web.replies = {{"search.json", {200, sample("openlibrary-search.json")}},
                       {"/b/id/4849549-", {200, picture(128, 192, 1)}},  // the best known edition, but tiny
                       {"/b/id/", {200, picture(330, 500, 60)}}};
    for (const std::string token : {"", "  \n", "Bearer "}) {
        std::filesystem::remove_all(run.folder);
        const auto books = run({art_of_war()}, token);
        CHECK(books[0].cover.rgb[0] == 60);
        CHECK(run.logged("no key"));
        CHECK(run.logged("The Art of War: Open Library"));
    }
    CHECK(run.web.count("hardcover") == 0);

    // Once there is a key, Hardcover gets its chance, and is only asked once.
    run.web.replies["search("] = {200, "{\"data\":{\"search\":{\"ids\":[]}}}"};
    run({art_of_war()});
    CHECK(run.web.count("hardcover") == 1);
    CHECK(run.logged("The Art of War: Open Library"));
    run({art_of_war()});
    CHECK(run.web.count("hardcover") == 1);
}

TEST_CASE("covers: when Hardcover fails, Open Library takes over and the run goes on") {
    struct Failure {
        Reply reply;
        std::string message;
        long asked;  // some are worth a second try
    };
    const std::vector<Failure> failures{
        {{401, sample("hardcover-401.json")}, "didn't accept the key", 1},
        {{403, "{\"error\":\"insufficient_scope\"}"}, "read:catalog", 1},
        {{429, sample("hardcover-429.json")}, "too many requests", 2},
        {{503, "<html>Sorry " + key + "</html>"}, "error 503", 2},
        {{0, ""}, "didn't answer", 2},
        {{200, sample("hardcover-errors.json")}, "didn't understand", 1},
        {{200, "<html>" + key}, "didn't understand", 1},
        {{200, ""}, "didn't understand", 1},
    };
    for (const Failure& failure : failures) {
        CAPTURE(failure.message);
        Run run;
        run.web.replies = {{"api.hardcover.app", failure.reply},
                           {"search.json", {200, sample("openlibrary-search.json")}},
                           {"/b/id/", {200, picture(330, 500, 60)}}};
        Entry second = art_of_war();
        second.author = "Sunzi";
        const auto books = run({art_of_war(), second});
        CHECK(run.logged(failure.message));
        CHECK(books[0].cover.rgb[0] == 60);
        CHECK(books[1].cover.rgb[0] == 60);
        CHECK(run.web.count("hardcover") == failure.asked);  // and not again for the second book

        // It wasn't really asked, so a working key is used next time.
        run.web.asked.clear();
        run({art_of_war()});
        CHECK(run.web.count("hardcover") > 0);
    }
}

TEST_CASE("covers: drawn when nothing is found, with a different colour each time") {
    Run run;
    run.web.replies = {{"search.json", {200, "broken"}}};
    const auto books = run({frankenstein(), art_of_war()}, "");
    CHECK(books[0].cover.width == 480);
    CHECK(run.logged("Frankenstein: drawn"));
    CHECK_FALSE(std::equal(books[0].cover.rgb.begin(), books[0].cover.rgb.begin() + 3, books[1].cover.rgb.begin()));
}

TEST_CASE("covers: odd shapes are cut to fit, and big ones made smaller") {
    Run run;
    run.web.replies = {{"search.json", {200, sample("openlibrary-search.json")}}, {"/b/id/", {200, picture(2400, 2400, 60)}}};
    const Image cover = run({art_of_war()}, "")[0].cover;
    CHECK(cover.height == 800);
    CHECK(cover.width == 656);
}

TEST_CASE("covers: a real cover wins over a title page, and an empty page never counts") {
    Run run;
    const std::string search = R"({"docs":[{"title":"Flatland","cover_i":1,"edition_count":9},{"title":"Flatland","cover_i":2,"edition_count":5},{"title":"Flatland","cover_i":3,"edition_count":2}]})";
    Image page(400, 600);  // white, with a tenth of it printed
    std::ranges::fill(page.rgb, std::uint8_t{255});
    std::fill_n(page.rgb.begin(), page.rgb.size() / 10, std::uint8_t{20});
    const auto path = std::filesystem::temp_directory_path() / "bookshelf_test_page.png";
    save_png(page, path);
    run.web.replies = {{"search.json", {200, search}},
                       {"/b/id/1-", {200, read(path)}},
                       {"/b/id/2-", {200, picture(400, 600, 255)}},
                       {"/b/id/3-", {200, picture(400, 600, 60)}}};
    const Entry flatland{"Flatland", "Edwin A. Abbott", Status::read};
    CHECK(run({flatland}, "")[0].cover.rgb[0] == 60);

    // With nothing better, the title page will do.
    std::filesystem::remove_all(run.folder);
    run.web.replies.erase("/b/id/3-");
    CHECK(run({flatland}, "")[0].cover.rgb[0] == 20);
    CHECK(run.logged("Flatland: Open Library"));
}

TEST_CASE("covers: the record names the source and edition, and brings the same cover back") {
    Run run;
    const std::string search = R"({"docs":[{"title":"Flatland","cover_i":7,"cover_edition_key":"OL7M","edition_count":9}]})";
    run.web.replies = {{"search.json", {200, search}}, {"/b/id/7-", {200, picture(400, 600, 60)}}};
    const Entry flatland{"Flatland", "Edwin A. Abbott", Status::read};
    run({flatland}, "");
    const std::string record = read(run.folder / "covers.yml");
    for (const char* line : {"complete: true", "source: Open Library", "edition: \"OL7M\"", "/b/id/7-L.jpg"}) {
        CHECK(record.find(line) != std::string::npos);
    }
    const auto forget_pictures = [&] {
        for (const auto& file : std::filesystem::directory_iterator(run.folder)) {
            if (file.path().extension() == ".image") {
                std::filesystem::remove(file.path());
            }
        }
    };

    // Only the record is left: the same address again, and no new search.
    forget_pictures();
    run.web.asked.clear();
    CHECK(run({flatland}, "")[0].cover.rgb[0] == 60);
    CHECK(run.web.count("search.json") == 0);

    // The cover is gone: stop, and leave the record as it was.
    forget_pictures();
    run.web.replies.erase("/b/id/7-");
    CHECK_THROWS(run({flatland}, ""));
    CHECK(read(run.folder / "covers.yml") == record);

    // A new ISBN while the site is down could lose the cover too.
    run.web.replies = {{"openlibrary", {503, ""}}};
    Entry other = flatland;
    other.isbn = "9780141439471";
    CHECK_THROWS(run({other}, ""));
    CHECK(read(run.folder / "covers.yml") == record);
}

TEST_CASE("covers: if a site was down for a new book, the record says to look again") {
    Run run;
    run.web.replies = {{"openlibrary", {503, ""}}};
    run({art_of_war()}, "");
    CHECK(run.logged("The Art of War: drawn"));
    CHECK(read(run.folder / "covers.yml").find("complete: false") != std::string::npos);
    run.web.replies = {{"search.json", {200, "{\"docs\":[]}"}}};
    run({art_of_war()}, "");
    CHECK(read(run.folder / "covers.yml").find("complete: true") != std::string::npos);
}

TEST_CASE("covers: a broken record is an error, and pictures of removed books go") {
    Run run;
    run.web.replies = {{"search.json", {200, sample("openlibrary-search.json")}}, {"/b/id/", {200, picture(330, 500, 60)}}};
    run({art_of_war()}, "");
    run({frankenstein()}, "");
    for (const auto& file : std::filesystem::directory_iterator(run.folder)) {
        CHECK(file.path().string().find("art-of-war") == std::string::npos);
    }
    save_file("not a record", run.folder / "covers.yml");
    CHECK_THROWS(run({frankenstein()}, ""));
}

TEST_CASE("covers: Open Library's number of pages is used if nobody else has one") {
    Run run;
    const std::string search = R"({"docs":[{"title":"Flatland","cover_i":8,"edition_count":2,"number_of_pages_median":352},
        {"title":"Flatland","cover_i":7,"edition_count":9},{"title":"Flatland","edition_count":5,"number_of_pages_median":95},
        {"title":"Something else","edition_count":99,"number_of_pages_median":1}]})";
    run.web.replies = {{"search.json", {200, search}}, {"/b/id/7-", {200, picture(400, 600, 60)}}};
    Entry flatland{"Flatland", "Edwin A. Abbott", Status::read};
    CHECK(run({flatland}, "")[0].pages == 95);  // the best known one that has a number
    CHECK(run.logged("95 pages from Open Library"));
    CHECK(run.web.count("search.json") == 1);
    CHECK(run({flatland}, "")[0].pages == 95);
    CHECK(run.web.count("search.json") == 1);  // remembered

    flatland.pages = 120;
    CHECK(run({flatland}, "")[0].pages == 120);
    flatland.pages = 0;

    // Hardcover wins once there is a key.
    run.web.replies["search("] = {200, R"({"data":{"search":{"ids":[1]}}})"};
    run.web.replies["books(where"] = {200, R"({"data":{"books":[{"id":1,"title":"Flatland","pages":103,"cached_contributors":[{"author":{"name":"Edwin Abbott"}}]}]}})"};
    CHECK(run({flatland})[0].pages == 103);
    CHECK(run.logged("103 pages from Hardcover"));
}

TEST_CASE("covers: a record without page counts gets them, and a failed search is tried again") {
    Run run;
    run.web.replies = {{"search.json", {503, ""}}, {"/b/isbn/", {200, picture(400, 600, 60)}}};
    Entry entry = art_of_war();
    entry.isbn = "9780141439471";
    CHECK(run({entry}, "")[0].pages == 0);
    CHECK(read(run.folder / "covers.yml").find("complete: false") != std::string::npos);
    run.web.replies["search.json"] = {200, R"({"docs":[{"title":"The Art of War","edition_count":3,"number_of_pages_median":92}]})"};
    const auto books = run({entry}, "");
    CHECK(books[0].pages == 92);
    CHECK(books[0].cover.rgb[0] == 60);
    CHECK(run.logged("Open Library, as before (92 pages"));

    // Nobody knows: asked once, then left at that.
    run.web.replies["search.json"] = {200, R"({"docs":[]})"};
    entry.title = "Unknown";
    run({entry}, "");
    run.web.asked.clear();
    CHECK(run({entry}, "")[0].pages == 0);
    CHECK(run.web.asked.empty());
}

TEST_CASE("covers: a small one is better than a drawn one, but only if no source has a wide one") {
    Run run;
    const Entry entry = frankenstein();
    const std::string found = R"({"docs":[{"title":"Frankenstein","cover_i":1,"edition_count":9},{"title":"Frankenstein","cover_i":2,"edition_count":5}]})";
    const auto shade = [&](const std::string& token = key) {
        std::filesystem::remove_all(run.folder);
        return static_cast<int>(run({entry}, token)[0].cover.rgb[0]);
    };
    run.web.replies = {{"search(", {200, sample("hardcover-search.json")}},
                       {"books(where", {200, sample("hardcover-books.json")}},
                       {"frankenstein.jpg", {200, picture(250, 380, 90)}},
                       {"search.json", {200, found}},
                       {"/b/id/1-", {200, picture(199, 300, 10)}},
                       {"/b/id/2-", {200, picture(300, 450, 60)}}};
    CHECK(shade() == 60);  // wide, though from the second source
    CHECK(run.logged("Frankenstein: Open Library"));

    run.web.replies["/b/id/2-"] = {200, picture(240, 360, 60)};
    CHECK(shade() == 90);  // both small, so the widest
    CHECK(run.logged("Frankenstein: Hardcover, small picture"));
    CHECK(shade("") == 60);

    // A key that comes later doesn't swap a wide cover for a small one.
    run.web.replies["/b/id/2-"] = {200, picture(300, 450, 60)};
    CHECK(shade("") == 60);
    CHECK(run({entry})[0].cover.rgb[0] == 60);
    CHECK(run.logged("Open Library, as before"));

    // A small cover is kept like any other, without looking again.
    run.web.replies["/b/id/2-"] = {200, picture(200, 300, 60)};
    CHECK(shade("") == 60);
    run.web.asked.clear();
    CHECK(run({entry}, "")[0].cover.rgb[0] == 60);
    CHECK(run.web.asked.empty());

    // Too small to use.
    run.web.replies["/b/id/2-"] = {200, picture(199, 300, 60)};
    shade("");
    CHECK(run.logged("Frankenstein: drawn"));
    // A drawn book gets another chance, at Hardcover too.
    CHECK(run({entry})[0].cover.rgb[0] == 90);
}

TEST_CASE("covers: a small one found while a site is down is only for now") {
    Run run;
    run.web.replies = {{"search(", {200, sample("hardcover-search.json")}},
                       {"books(where", {200, sample("hardcover-books.json")}},
                       {"frankenstein.jpg", {200, picture(250, 380, 90)}},
                       {"openlibrary", {503, ""}}};
    CHECK(run({frankenstein()})[0].cover.rgb[0] == 90);
    CHECK(read(run.folder / "covers.yml").find("complete: false") != std::string::npos);
    run.web.replies.erase("openlibrary");
    run.web.replies["search.json"] = {200, R"({"docs":[{"title":"Frankenstein","cover_i":2,"edition_count":5}]})"};
    run.web.replies["/b/id/2-"] = {200, picture(300, 450, 60)};
    CHECK(run({frankenstein()})[0].cover.rgb[0] == 60);
    CHECK(read(run.folder / "covers.yml").find("complete: true") != std::string::npos);
}

TEST_CASE("covers: a small cover is better than a title page") {
    Run run;
    Image page(400, 600);
    std::ranges::fill(page.rgb, std::uint8_t{255});
    std::fill_n(page.rgb.begin(), page.rgb.size() / 10, std::uint8_t{20});
    const auto path = std::filesystem::temp_directory_path() / "bookshelf_test_page.png";
    save_png(page, path);
    run.web.replies = {{"search.json", {200, R"({"docs":[{"title":"Flatland","cover_i":1,"edition_count":9},{"title":"Flatland","cover_i":2,"edition_count":5}]})"}},
                       {"/b/id/1-", {200, read(path)}},
                       {"/b/id/2-", {200, picture(220, 330, 60)}}};
    CHECK(run({{"Flatland", "Edwin A. Abbott", Status::read}}, "")[0].cover.rgb[0] == 60);
}
