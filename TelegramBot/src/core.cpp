#include "core.hpp"
#include <boost/json.hpp>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace app {
namespace json = boost::json;
namespace {
std::tm local(std::time_t t) {
    std::tm result{};
#ifdef _WIN32
    if (localtime_s(&result, &t)) throw std::runtime_error("localtime failed");
#else
    if (!localtime_r(&t, &result)) throw std::runtime_error("localtime failed");
#endif
    return result;
}
std::string string(const json::value& v) {
    const auto& s = v.as_string();
    return {s.data(), s.size()};
}
}
std::string lower(std::string text) {
    for (std::size_t i = 0; i < text.size(); ++i) {
        auto c = static_cast<unsigned char>(text[i]);
        if (c >= 'A' && c <= 'Z') text[i] = static_cast<char>(c + 32);
        else if (c == 0xd0 && i + 1 < text.size()) {
            auto n = static_cast<unsigned char>(text[i+1]);
            if (n == 0x81) { text[i] = char(0xd1); text[++i] = char(0x91); }
            else if (n >= 0x90 && n <= 0x9f) text[++i] = char(n + 0x20);
            else if (n >= 0xa0 && n <= 0xaf) { text[i] = char(0xd1); text[++i] = char(n - 0x20); }
        }
    }
    return text;
}
std::string detectStatus(const std::string& text) {
    auto s = lower(text);
    for (const auto* word : {"на месте", "в пути", "завтра"})
        if (s.find(word) != std::string::npos) return word;
    return {};
}
std::pair<std::string,std::string> parseCommand(const std::string& text, const std::string& username) {
    if (text.empty() || text.front() != '/') return {};
    auto end = text.find_first_of(" \t\r\n");
    auto cmd = lower(text.substr(0, end));
    auto at = cmd.find('@');
    if (at != std::string::npos) {
        if (cmd.substr(at + 1) != lower(username)) return {};
        cmd.resize(at);
    }
    auto start = end == std::string::npos ? end : text.find_first_not_of(" \t\r\n", end);
    return {cmd, start == std::string::npos ? "" : text.substr(start)};
}
std::string latestSlot(std::time_t now) {
    auto tm = local(now);
    const int minutes = tm.tm_hour * 60 + tm.tm_min;
    const char* slot = minutes >= 1410 ? "23:30" : minutes >= 540 ? "09:00" : "07:55";
    if (minutes < 475) {
        tm.tm_mday--;
        tm.tm_hour = 12;
        tm.tm_isdst = -1;
        auto previous = std::mktime(&tm);
        if (previous == std::time_t(-1)) throw std::runtime_error("mktime failed");
        tm = local(previous);
        slot = "23:30";
    }
    char date[16]{};
    if (!std::strftime(date, sizeof(date), "%Y-%m-%d", &tm)) throw std::runtime_error("strftime failed");
    return std::string(date) + " " + slot;
}
std::vector<std::string> report(const State& state) {
    const std::string header = "Отчёт по зарегистрированным темам\n";
    std::vector<std::string> parts{header};
    if (state.topics.empty()) parts.back() += "Нет зарегистрированных тем.";
    for (const auto& [key, topic] : state.topics) {
        const auto line = topic.name + " [" + std::to_string(key.first) + "/" + std::to_string(key.second) + "] — " +
            (topic.status.empty() ? "НЕТ ОТЧЁТА" : topic.status) + "\n";
        if (parts.back().size() + line.size() > 3500) parts.push_back(header);
        parts.back() += line;
    }
    return parts;
}
State load(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) return {};
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot read state");
    std::string data((std::istreambuf_iterator<char>(in)), {});
    auto parsed = json::parse(data);
    const auto& root = parsed.as_object();
    if (root.at("version").as_int64() != 1) throw std::runtime_error("Unsupported state version");
    State result;
    result.lastSlot = string(root.at("last_slot"));
    for (const auto& v : root.at("topics").as_array()) {
        const auto& o = v.as_object();
        Topic topic{string(o.at("name")), string(o.at("status"))};
        if (topic.name.empty() || topic.name.size() > 160) throw std::runtime_error("Invalid topic name in state");
        if (!topic.status.empty() && topic.status != "в пути" && topic.status != "на месте" && topic.status != "завтра")
            throw std::runtime_error("Invalid topic status in state");
        auto key = Key{o.at("chat").as_int64(), o.at("thread").as_int64()};
        if (!result.topics.emplace(key, std::move(topic)).second) throw std::runtime_error("Duplicate topic in state");
    }
    return result;
}
void save(const std::filesystem::path& path, const State& state) {
    json::array topics;
    for (const auto& [key, topic] : state.topics)
        topics.emplace_back(json::object{{"chat",key.first},{"thread",key.second},{"name",topic.name},{"status",topic.status}});
    auto tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("Cannot write state");
        out << json::serialize(json::object{{"version",1},{"last_slot",state.lastSlot},{"topics",std::move(topics)}});
        out.close();
        if (!out) throw std::runtime_error("Cannot flush state");
    }
    std::filesystem::rename(tmp, path);
}
}
