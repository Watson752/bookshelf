#include "edit.hpp"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>
#include <stdexcept>
#include <vector>

#include "library.hpp"

namespace {

[[noreturn]] void fail(const std::string& problem) { throw std::runtime_error(problem); }

// Small letters, for the alphabets whose letters take two bytes as well: accented Latin,
// Greek and Cyrillic.
std::string lower_case(const std::string& text) {
    std::string lower;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto first = static_cast<unsigned char>(text[i]);
        if (first < 0xc3 || first > 0xd0 || i + 1 == text.size()) {
            lower += static_cast<char>(first < 0x80 ? std::tolower(first) : first);
            continue;
        }
        unsigned letter = (first & 0x1fu) << 6 | (static_cast<unsigned char>(text[++i]) & 0x3fu);
        const auto between = [&](unsigned low, unsigned high) { return letter >= low && letter <= high; };
        if ((between(0xc0, 0xde) && letter != 0xd7) || between(0x391, 0x3a9) || between(0x410, 0x42f)) {
            letter += 32;
        } else if (between(0x400, 0x40f)) {
            letter += 80;
        } else if (between(0x100, 0x137) || between(0x14a, 0x177)) {
            letter |= 1;  // pairs: the capital is even
        } else if (between(0x139, 0x148) || between(0x179, 0x17e)) {
            letter += letter & 1;  // pairs: the capital is odd
        }
        lower += static_cast<char>(0xc0 | letter >> 6);
        lower += static_cast<char>(0x80 | (letter & 0x3f));
    }
    return lower;
}

// One space between words and none around them. Anything that isn't a single line of text is refused.
std::string tidy(const std::string& text, const char* name) {
    if (text.size() > 300) {
        fail(std::string("The ") + name + " is too long.");
    }
    std::string clean;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte == 0x7f) {
            fail(std::string("The ") + name + " has to be one line of plain text.");
        }
        if (c != ' ' || (!clean.empty() && clean.back() != ' ')) {
            clean += c;
        }
    }
    if (!clean.empty() && clean.back() == ' ') {
        clean.pop_back();
    }
    return clean;
}

// Text as it should stand in the file: as it is if that is safe, and otherwise in quotes, so it
// can never be read as anything but text.
std::string yaml_text(const std::string& text) {
    const auto harmless = [](char c) {
        const auto byte = static_cast<unsigned char>(c);
        return byte >= 0x80 || std::isalnum(byte) || std::string(" .,'()!?-").find(c) != std::string::npos;
    };
    const std::array<std::string, 9> words{"null", "true", "false", "yes", "no", "on", "off", "y", "n"};
    if (!text.empty() && std::isalpha(static_cast<unsigned char>(text[0])) && std::ranges::all_of(text, harmless) &&
        std::ranges::find(words, lower_case(text)) == words.end()) {
        return text;
    }
    std::string quoted = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            quoted += '\\';
        }
        quoted += c;
    }
    return quoted + "\"";
}

std::string status_word(const std::string& typed) {
    const std::string status = lower_case(tidy(typed, "status"));
    if (status == "read") {
        return "read";
    }
    if (status == "reading" || status == "reading now") {
        return "reading";
    }
    if (status == "want" || status == "want to read") {
        return "want";
    }
    fail("The status has to be Read, Reading now or Want to Read.");
}

std::string isbn_digits(const std::string& typed) {
    const std::optional<std::string> isbn = read_isbn(tidy(typed, "ISBN"));
    if (!isbn) {
        fail("That isn't a valid ISBN. It has 10 or 13 digits, usually above the barcode.");
    }
    return *isbn;
}

// The file as lines, so that everything that doesn't change stays exactly as it was.
struct File {
    explicit File(const std::string& text) {
        std::size_t start = 0;
        while (start < text.size()) {
            const std::size_t end = std::min(text.find('\n', start), text.size() - 1);
            lines.push_back(text.substr(start, end - start + 1));
            start = end + 1;
        }
    }
    std::string text() const {
        std::string all;
        for (const std::string& line : lines) {
            all += line;
        }
        return all;
    }
    std::vector<std::string> lines;
};

YAML::Node parse(const std::string& text) {
    YAML::Node books;
    try {
        books = YAML::Load(text);
    } catch (const YAML::Exception& error) {
        fail("The book list has a mistake in line " + std::to_string(error.mark.line + 1) + ". Please correct that first.");
    }
    if (!books.IsNull() && !books.IsSequence()) {
        fail("The book list has to be a list, with a - in front of every book.");
    }
    return books;
}

std::string field(const YAML::Node& book, const char* name) {
    const YAML::Node value = book.IsMap() ? book[name] : YAML::Node();
    return value && value.IsScalar() ? value.Scalar() : "";
}

// The line with the "-" of a book.
std::size_t first_line(const File& file, const YAML::Node& book) {
    for (std::size_t line = static_cast<std::size_t>(std::max(book.Mark().line, 0)) + 1; line-- > 0;) {
        const std::string& text = file.lines.at(line);
        const std::size_t start = text.find_first_not_of(' ');
        if (start != std::string::npos && text[start] == '-') {
            return line;
        }
    }
    fail("The book list isn't written in a way the form can change. Please edit the file by hand.");
}

// One past the last line of a book, without empty lines and comments that follow it.
std::size_t last_line(const File& file, const YAML::Node& books, std::size_t index) {
    const std::size_t from = first_line(file, books[index]);
    std::size_t end = index + 1 < books.size() ? first_line(file, books[index + 1]) : file.lines.size();
    while (end > from + 1) {
        const std::size_t start = file.lines[end - 1].find_first_not_of(" \t\r\n");
        if (start != std::string::npos && file.lines[end - 1][start] != '#') {
            break;
        }
        --end;
    }
    return end;
}

// Sets one field of a book, where it is or on a new line under the title.
void set_field(File& file, const YAML::Node& books, std::size_t index, const std::string& name, const std::string& value) {
    for (const auto& pair : books[index]) {
        if (pair.first.Scalar() != name) {
            continue;
        }
        const YAML::Mark mark = pair.second.Mark();
        std::string& line = file.lines.at(static_cast<std::size_t>(std::max(mark.line, 0)));
        const auto start = static_cast<std::size_t>(std::max(mark.column, 0));
        const std::string old = pair.second.IsScalar() ? pair.second.Scalar() : "";
        if (!old.empty() && start < line.size()) {
            const bool quoted = line[start] == '"' || line[start] == '\'';
            if (line.compare(start + (quoted ? 1 : 0), old.size(), old) == 0) {
                line.replace(start, old.size() + (quoted ? 2 : 0), value);
                return;
            }
        }
        fail("The book list isn't written in a way the form can change. Please edit the file by hand.");
    }
    const YAML::Mark mark = books[index].begin()->first.Mark();
    const std::size_t end = last_line(file, books, index);
    std::string& last = file.lines[end - 1];
    if (last.back() != '\n') {
        last += '\n';
    }
    file.lines.insert(file.lines.begin() + static_cast<std::ptrdiff_t>(end),
                      std::string(static_cast<std::size_t>(std::max(mark.column, 0)), ' ') + name + ": " + value + "\n");
}

std::string shown(const std::string& title) { return "\"" + title + "\""; }

}  // namespace

bool same_text(const std::string& a, const std::string& b) {
    const auto plain = [](const std::string& text) {
        std::string clean;
        for (const char c : lower_case(text)) {
            const char next = std::isspace(static_cast<unsigned char>(c)) ? ' ' : c;
            if (next != ' ' || (!clean.empty() && clean.back() != ' ')) {
                clean += next;
            }
        }
        return clean.empty() || clean.back() != ' ' ? clean : clean.substr(0, clean.size() - 1);
    };
    return plain(a) == plain(b);
}

Edited edit_books(const std::string& text, const Change& change) {
    const std::string what = lower_case(tidy(change.what, "action"));
    if (what.empty() || what == "redraw") {
        return {text, "Nothing to change in the list"};
    }
    const bool adding = what == "add", removing = what == "remove";
    if (!adding && !removing && what != "change status") {
        fail("Choose add, change status, remove or redraw.");
    }
    const std::string title = tidy(change.title, "title"), author = tidy(change.author, "author");
    if (title.empty()) {
        fail("Please fill in the title.");
    }
    const std::string status = removing ? "" : status_word(change.status);
    const std::string isbn = removing || tidy(change.isbn, "ISBN").empty() ? "" : isbn_digits(change.isbn);

    const YAML::Node books = parse(text);
    std::vector<std::size_t> matches;
    for (std::size_t i = 0; i < books.size(); ++i) {
        const std::string by = field(books[i], "author");
        // Two books can share a title, so the author counts if both are known.
        if (same_text(field(books[i], "title"), title) && (author.empty() || by.empty() || same_text(by, author))) {
            matches.push_back(i);
        }
    }
    if (adding && !matches.empty()) {
        fail(shown(field(books[matches[0]], "title")) + " is already on the shelf. To move it, choose \"change status\".");
    }
    if (!adding && matches.empty()) {
        fail(shown(title) + (author.empty() ? "" : " by " + author) + " isn't on the shelf. Check the spelling against the book list.");
    }
    if (matches.size() > 1) {
        fail("There is more than one " + shown(title) + " on the shelf. Please fill in the author too.");
    }

    File file(text);
    std::string message;
    std::size_t expected = books.size();
    if (adding) {
        if (!file.lines.empty() && file.lines.back().back() != '\n') {
            file.lines.back() += '\n';
        }
        // Line up with the books that are there.
        const std::string& neighbour = books.size() > 0 ? file.lines[first_line(file, books[books.size() - 1])] : "-";
        const std::string indent(neighbour.find('-'), ' ');
        if (!file.lines.empty() && file.lines.back() != "\n") {
            file.lines.push_back("\n");
        }
        file.lines.push_back(indent + "- title: " + yaml_text(title) + "\n");
        if (!author.empty()) {
            file.lines.push_back(indent + "  author: " + yaml_text(author) + "\n");
        }
        file.lines.push_back(indent + "  status: " + status + "\n");
        if (!isbn.empty()) {
            file.lines.push_back(indent + "  isbn: \"" + isbn + "\"\n");
        }
        message = "Add " + shown(title) + " to the bookshelf";
        ++expected;
    } else if (removing) {
        if (books.size() == 1) {
            fail("That is the only book on the shelf. Please add another one first.");
        }
        const std::size_t from = first_line(file, books[matches[0]]);
        std::size_t end = last_line(file, books, matches[0]);
        while (end < file.lines.size() && file.lines[end].find_first_not_of(" \t\r\n") == std::string::npos) {
            ++end;  // and the empty lines after it
        }
        file.lines.erase(file.lines.begin() + static_cast<std::ptrdiff_t>(from), file.lines.begin() + static_cast<std::ptrdiff_t>(end));
        message = "Remove " + shown(field(books[matches[0]], "title")) + " from the bookshelf";
        --expected;
    } else {
        const std::string name = field(books[matches[0]], "title");
        set_field(file, books, matches[0], "status", status);
        if (!isbn.empty()) {
            const std::string halfway = file.text();
            set_field(file, parse(halfway), matches[0], "isbn", "\"" + isbn + "\"");
        }
        const Status now = status == "read" ? Status::read : status == "reading" ? Status::reading : Status::want;
        message = "Mark " + shown(name) + " as " + label(now);
    }

    // Read the result back, to be sure that it says what it should and nothing else.
    Edited edited{file.text(), message};
    const YAML::Node after = parse(edited.text);
    bool good = after.size() == expected;
    if (good && !removing) {
        const YAML::Node book = after[adding ? after.size() - 1 : matches[0]];
        good = same_text(field(book, "title"), title) && field(book, "status") == status && (isbn.empty() || field(book, "isbn") == isbn) &&
               (!adding || (field(book, "title") == title && field(book, "author") == author));
    }
    for (std::size_t i = 0; good && i < books.size(); ++i) {
        if (i != (adding ? books.size() : matches[0])) {
            good = YAML::Dump(books[i]) == YAML::Dump(after[removing && i > matches[0] ? i - 1 : i]);
        }
    }
    if (!good) {
        fail("The book list isn't written in a way the form can change. Please edit the file by hand.");
    }
    return edited;
}
