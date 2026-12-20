#pragma once

#include <string>

// What someone typed into the form. All of it is plain text and none of it is trusted.
struct Change {
    std::string what;  // add, change status, remove or redraw
    std::string title;
    std::string author = {};
    std::string status = {};  // as in books.yml or as shown on the shelf, such as "Want to Read"
    std::string isbn = {};
};

struct Edited {
    std::string text;     // the whole file. Comments and the order of the books stay as they were
    std::string message;  // what happened, in one line
};

// Makes a change to the text of books.yml. Throws std::runtime_error with a message for the
// person who filled in the form, for example if the book isn't there.
Edited edit_books(const std::string& text, const Change& change);

// The same title or name, without caring about capitals or extra spaces.
bool same_text(const std::string& a, const std::string& b);
