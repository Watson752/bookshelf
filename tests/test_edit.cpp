#include "doctest.h"
#include "edit.hpp"
#include "library.hpp"

namespace {

const std::string list = R"(# My books
# status: reading, read or want

- title: Frankenstein
  author: Mary Shelley
  status: reading   # nearly done

# A classic
- title: "The Time Machine"
  author: H. G. Wells
  status: 'read'

- {title: Émile, status: want}
- title: Poems
  author: A
- title: Poems
  author: B
  status: read
)";

std::string replaced(std::string text, const std::string& from, const std::string& to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}

}  // namespace

TEST_CASE("edit: adding a book leaves the rest alone") {
    const Edited edited = edit_books(list, {"add", "  Dune ", "Frank Herbert", "Want to Read", "978-0-14-143947-1"});
    CHECK(edited.text == list + "\n- title: Dune\n  author: Frank Herbert\n  status: want\n  isbn: \"9780141439471\"\n");
    CHECK(edited.message == "Add \"Dune\" to the bookshelf");
    CHECK(edit_books("# Nothing yet", {"add", "Dune", "", "read"}).text == "# Nothing yet\n\n- title: Dune\n  status: read\n");
    CHECK(edit_books("", {"add", "Dune", "", "Reading now"}).text == "- title: Dune\n  status: reading\n");
}

TEST_CASE("edit: whatever is typed stays plain text") {
    for (const std::string title : {"1984", "true", "- x: [y", "$(rm -rf ~)", "`id`; \"quoted\" \\ 'it'", "a: b # c", "{{x}}", "&a *b !c",
                                    "::error::no", "Été", "~", "Null", "It's"}) {
        CAPTURE(title);
        const std::string text = edit_books(list, {"add", title, title, "read"}).text;
        // Found again, whatever the capitals, and its text survives a second change.
        CHECK(edit_books(text, {"change status", title, "", "reading"}).text.ends_with("status: reading\n"));
        CHECK(edit_books(text, {"remove", title}).text == list + "\n");
    }
    CHECK_THROWS(edit_books(list, {"add", "two\nlines", "", "read"}));
    CHECK_THROWS(edit_books(list, {"add", "Dune", "a\n  isbn: 1", "read"}));
    CHECK_THROWS(edit_books(list, {"add", std::string(301, 'a'), "", "read"}));
}

TEST_CASE("edit: changing the status") {
    CHECK(edit_books(list, {"change status", "frankenstein", "", "Read"}).text == replaced(list, "status: reading ", "status: read "));
    CHECK(edit_books(list, {"Change status", "THE  TIME MACHINE", "", "Want to Read"}).text == replaced(list, "'read'", "want"));
    CHECK(edit_books(list, {"change status", "éMILE", "", "reading"}).text == replaced(list, "want}", "reading}"));
    CHECK(edit_books(list, {"change status", "poems", "a", "read"}).text == replaced(list, "author: A\n", "author: A\n  status: read\n"));
    CHECK(edit_books(list, {"change status", "Frankenstein", "", "Reading now", "9780141439471"}).text ==
          replaced(list, "# nearly done\n", "# nearly done\n  isbn: \"9780141439471\"\n"));
    CHECK(edit_books(list, {"change status", "frankenstein", "", "Want to Read"}).message == "Mark \"Frankenstein\" as Want to Read");
}

TEST_CASE("edit: removing a book") {
    const std::string without = edit_books(list, {"remove", "FRANKENSTEIN"}).text;
    CHECK(without == replaced(list, "- title: Frankenstein\n  author: Mary Shelley\n  status: reading   # nearly done\n\n", ""));
    CHECK(edit_books(list, {"remove", "Poems", "B"}).text == replaced(list, "- title: Poems\n  author: B\n  status: read\n", ""));
    CHECK_THROWS_WITH(edit_books("- title: A\n", {"remove", "a"}), "That is the only book on the shelf. Please add another one first.");
}

TEST_CASE("edit: messages for the person at the form") {
    CHECK_THROWS_WITH(edit_books(list, {"add", "the time machine", "h. g. wells", "read"}),
                      "\"The Time Machine\" is already on the shelf. To move it, choose \"change status\".");
    CHECK_THROWS_WITH(edit_books(list, {"remove", "Dune"}), "\"Dune\" isn't on the shelf. Check the spelling against the book list.");
    CHECK_THROWS_WITH(edit_books(list, {"remove", "Poems"}), "There is more than one \"Poems\" on the shelf. Please fill in the author too.");
    CHECK_THROWS_WITH(edit_books(list, {"add", " ", "", "read"}), "Please fill in the title.");
    CHECK_THROWS(edit_books(list, {"add", "Dune", "", "finished"}));
    CHECK_THROWS(edit_books(list, {"add", "Dune", "", "read", "9780141439472"}));
    CHECK_THROWS(edit_books(list, {"burn", "Dune"}));
    CHECK_THROWS(edit_books("- title: [A", {"add", "Dune", "", "read"}));
    CHECK(edit_books(list, {"redraw", ""}).text == list);
    CHECK(edit_books(list, {"", ""}).text == list);
}

TEST_CASE("edit: the digits of an ISBN") {
    CHECK(read_isbn("978-0-14-143947-1") == "9780141439471");
    CHECK(read_isbn("0 14 143947 5") == "0141439475");
    CHECK(read_isbn("080442957x") == "080442957X");
    for (const char* wrong : {"", "978", "9780141439472", "X804429570", "978014143947X", "0141439475; ls"}) {
        CHECK_FALSE(read_isbn(wrong));
    }
}
