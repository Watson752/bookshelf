#pragma once

#include <functional>
#include <string>

struct Request {
    std::string url;
    std::string json = {};   // sent as a POST if there is any, otherwise it is a plain GET
    std::string token = {};  // secret, and only ever sent to this url. Never print or save it
};

struct Reply {
    long status = 0;  // the HTTP status, or 0 if there was no answer at all
    std::string body = {};
};

// How to reach the internet. The tests pass in saved replies instead.
using Web = std::function<Reply(const Request&)>;

// The real one. Only https, and at most one request a second to each site, to stay within
// Hardcover's limits and go easy on Open Library.
Reply fetch(const Request& request);
