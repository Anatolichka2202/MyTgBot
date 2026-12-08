#pragma once
#include <boost/json.hpp>
#include <cstdint>
#include <string>

namespace telegram {
namespace json = boost::json;
class Bot {
public:
    explicit Bot(std::string token);
    json::value request(const std::string& method, const json::object& params = {}, long timeout = 20);
    json::array getUpdates(std::int64_t offset);
    void sendMessage(std::int64_t chat, const std::string& text, std::int64_t thread = 0);
private:
    std::string token_;
};
}
