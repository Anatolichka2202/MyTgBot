#include "core.hpp"
#include <stdexcept>
#include <utility>

namespace app {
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

bool valid(const Key& k) {
    return !k.channel.empty() && !k.conversation.empty() && !k.thread.empty();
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

Service::Service(StateStore& store, Identity administrator, std::time_t now)
    : store_(store), administrator_(std::move(administrator)), state_(store_.load()) {
    if (administrator_.channel.empty() || administrator_.user.empty())
        throw std::invalid_argument("Invalid administrator identity");
    if (state_.lastSlot.empty()) {
        auto next = state_;
        next.lastSlot = latestSlot(now);
        commit(std::move(next));
    }
}
bool Service::isAdministrator(const Identity& actor) const { return actor == administrator_; }
void Service::commit(State next) { store_.save(next); state_ = std::move(next); }
Result Service::registerTopic(const Identity& actor, const Key& key, const std::string& name) {
    if (!isAdministrator(actor)) return Result::forbidden;
    if (!valid(key) || name.empty() || name.size() > 160 || name.find_first_of("\r\n") != std::string::npos)
        return Result::invalid;
    auto next = state_;
    next.topics[key].name = name;
    commit(std::move(next));
    return Result::ok;
}
Result Service::unregisterTopic(const Identity& actor, const Key& key) {
    if (!isAdministrator(actor)) return Result::forbidden;
    if (!state_.topics.count(key)) return Result::notFound;
    auto next = state_;
    next.topics.erase(key);
    commit(std::move(next));
    return Result::ok;
}
Result Service::ingestText(const Key& key, const std::string& text) {
    const auto it = state_.topics.find(key);
    if (it == state_.topics.end()) return Result::notFound;
    const auto status = detectStatus(text);
    if (status.empty() || status == it->second.status) return Result::ignored;
    auto next = state_;
    next.topics.at(key).status = status;
    commit(std::move(next));
    return Result::ok;
}
Report Service::snapshot() const {
    Report rows;
    for (const auto& [key, topic] : state_.topics) rows.push_back({key, topic.name, topic.status});
    return rows;
}
std::optional<Report> Service::report(const Identity& actor) const {
    if (!isAdministrator(actor)) return std::nullopt;
    return snapshot();
}
std::optional<ScheduledReport> Service::due(std::time_t now) const {
    const auto slot = latestSlot(now);
    if (slot <= state_.lastSlot) return std::nullopt;
    return ScheduledReport{slot, snapshot()};
}
Result Service::complete(const std::string& slot, std::time_t now) {
    if (slot <= state_.lastSlot || slot > latestSlot(now)) return Result::invalid;
    auto next = state_;
    next.lastSlot = slot;
    for (auto& [key, topic] : next.topics) topic.status.clear();
    commit(std::move(next));
    return Result::ok;
}
}
