#include <filesystem>
#include <fstream>

#include "doctest.h"
#include "library.hpp"

namespace {

std::vector<Entry> load(const std::string& text, std::size_t most = 10) {
    const auto path = std::filesystem::temp_directory_path() / "bookshelf_test_books.yml";
    std::ofstream(path) << text;
    return load_books(path, most);
}

}  // namespace

TEST_CASE("books: reading first, then read, then wanted, in the order of the file") {
    const std::string text = R"(
- {title: A, status: want}
- {title: B, author: Someone, status: read, isbn: 978-0-14-143947-1}
- {title: C, status: reading, pages: 321, note: Good}
- {title: 1984, status: read}
- {title: E}
)";
    const auto books = load(text);
    REQUIRE(books.size() == 5);
    CHECK(books[0].title == "C");
    CHECK(books[0].pages == 321);
    CHECK(books[0].note == "Good");
    CHECK(books[1].title == "B");
    CHECK(books[1].author == "Someone");
    CHECK(books[1].isbn == "9780141439471");
    CHECK(books[2].title == "1984");
    CHECK(books[3].title == "A");
    CHECK(books[4].status == Status::want);
    CHECK(load(text, 2).back().title == "B");  // the ones being read are kept
}

TEST_CASE("books: a mistake in the file says where it is") {
    CHECK_THROWS_WITH(load("- {author: X}"), "bookshelf_test_books.yml: book 1 needs a title");
    CHECK_THROWS(load("- {title: A, status: finished}"));
    CHECK_THROWS(load("- {title: A, isbn: 123}"));
    CHECK_THROWS(load("- {title: A, pages: many}"));
    CHECK_THROWS(load("- title: [A"));
    CHECK_THROWS(load(""));
    CHECK_THROWS(load_books("no-such-file.yml", 10));
}
