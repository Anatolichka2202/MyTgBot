#include "telegram_api.hpp"
#include <boost/json/src.hpp>
#include <curl/curl.h>
#include <memory>
#include <stdexcept>
#include <utility>

namespace telegram {
namespace {
struct CurlGlobal {
    CurlGlobal() { if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) throw std::runtime_error("curl init failed"); }
    ~CurlGlobal() { curl_global_cleanup(); }
};
size_t receive(char* data, size_t size, size_t count, void* userdata) noexcept {
    auto& out = *static_cast<std::string*>(userdata);
    const auto bytes = size * count;
    try {
        if (bytes > 8 * 1024 * 1024 || out.size() > 8 * 1024 * 1024 - bytes) return 0;
        out.append(data, bytes);
        return bytes;
    } catch (...) { return 0; }
}
}
Bot::Bot(std::string token) : token_(std::move(token)) {
    static CurlGlobal global;
    if (token_.empty() || token_.find_first_not_of("0123456789:" "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_-") != std::string::npos)
        throw std::runtime_error("Invalid BOT_TOKEN format");
}
json::value Bot::request(const std::string& method, const json::object& params, long timeout) {
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    if (!curl) throw std::runtime_error("curl handle init failed");
    auto* raw = curl_slist_append(nullptr, "Content-Type: application/json");
    if (!raw) throw std::runtime_error("curl header allocation failed");
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(raw, curl_slist_free_all);
    const std::string url = "https://api.telegram.org/bot" + token_ + "/" + method;
    const auto body = json::serialize(params);
    std::string response;
    auto* c = curl.get();
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(c, CURLOPT_POST, 1L);
    curl_easy_setopt(c, CURLOPT_POSTFIELDS, body.data());
    curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, timeout);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    const auto rc = curl_easy_perform(c);
    if (rc != CURLE_OK) throw std::runtime_error("Telegram transport error: " + std::to_string(static_cast<int>(rc)));
    long status = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    boost::system::error_code ec;
    auto parsed = json::parse(response, ec);
    if (ec || !parsed.is_object()) throw std::runtime_error("Telegram returned invalid JSON");
    const auto& obj = parsed.as_object();
    auto ok = obj.if_contains("ok");
    auto result = obj.if_contains("result");
    if (status != 200 || !ok || !ok->is_bool() || !ok->as_bool() || !result)
        throw std::runtime_error("Telegram API rejected " + method + " (HTTP " + std::to_string(status) + ")");
    return *result;
}
json::array Bot::getUpdates(std::int64_t offset) {
    return request("getUpdates", {{"offset", offset}, {"timeout", 15}, {"allowed_updates", json::array{"message"}}}, 30).as_array();
}
void Bot::sendMessage(std::int64_t chat, const std::string& text, std::int64_t thread) {
    json::object params{{"chat_id", chat}, {"text", text}};
    if (thread > 0) params["message_thread_id"] = thread;
    request("sendMessage", params);
}
}
