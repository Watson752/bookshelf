#include "web.hpp"

#include <curl/curl.h>

#include <chrono>
#include <map>
#include <memory>
#include <thread>

namespace {

constexpr std::size_t biggest_reply = 20'000'000;  // bytes

std::size_t receive(char* data, std::size_t size, std::size_t count, void* body) {
    auto& text = *static_cast<std::string*>(body);
    if (text.size() + size * count > biggest_reply) {
        return 0;  // makes curl stop with an error
    }
    text.append(data, size * count);
    return size * count;
}

void wait_for_turn(const std::string& url) {
    using Clock = std::chrono::steady_clock;
    static std::map<std::string, Clock::time_point> next_turn;
    const std::string site = url.substr(0, url.find('/', 8));  // after "https://"
    const auto turn = next_turn.find(site);
    if (turn != next_turn.end()) {
        std::this_thread::sleep_until(turn->second);
    }
    next_turn[site] = Clock::now() + std::chrono::milliseconds(1100);
}

}  // namespace

Reply fetch(const Request& request) {
    static const bool ready = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), &curl_easy_cleanup);
    if (!ready || !curl) {
        return {};
    }
    wait_for_turn(request.url);

    Reply reply;
    curl_slist* list = nullptr;
    if (!request.json.empty()) {
        list = curl_slist_append(list, "Content-Type: application/json");
        curl_easy_setopt(curl.get(), CURLOPT_COPYPOSTFIELDS, request.json.c_str());
    }
    if (!request.token.empty()) {
        list = curl_slist_append(list, ("Authorization: Bearer " + request.token).c_str());
    }
    const std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(list, &curl_slist_free_all);

    curl_easy_setopt(curl.get(), CURLOPT_URL, request.url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, "bookshelf (draws a reading list)");
    curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS_STR, "https");
    // Open Library sends covers from elsewhere. A request with a key must never be passed on.
    curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, request.token.empty() ? 1L : 0L);
    curl_easy_setopt(curl.get(), CURLOPT_REDIR_PROTOCOLS_STR, "https");
    curl_easy_setopt(curl.get(), CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, &receive);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &reply.body);
    if (curl_easy_perform(curl.get()) != CURLE_OK) {
        return {};
    }
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &reply.status);
    return reply;
}
