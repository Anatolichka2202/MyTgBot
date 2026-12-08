#pragma once
#include <ctime>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace app {
struct Identity {
    std::string channel, user;
    bool operator==(const Identity& other) const { return channel == other.channel && user == other.user; }
};
struct Key {
    std::string channel, conversation, thread;
    bool operator<(const Key& other) const {
        return std::tie(channel, conversation, thread) < std::tie(other.channel, other.conversation, other.thread);
    }
};
struct Topic { std::string name; std::string status; };
struct State { std::map<Key, Topic> topics; std::string lastSlot; };
struct ReportRow { Key source; std::string name, status; };
using Report = std::vector<ReportRow>;
enum class Result { ok, forbidden, invalid, notFound, ignored };
struct ScheduledReport { std::string slot; Report rows; };
class StateStore {
public:
    virtual ~StateStore() = default;
    virtual State load() = 0;
    virtual void save(const State&) = 0;
};
// Single owner, serialized calls. External actors must be authenticated by the adapter.
class Service {
public:
    Service(StateStore& store, Identity administrator, std::time_t now);
    bool isAdministrator(const Identity&) const;
    Result registerTopic(const Identity&, const Key&, const std::string& name);
    Result unregisterTopic(const Identity&, const Key&);
    Result ingestText(const Key&, const std::string& text);
    std::optional<Report> report(const Identity&) const;
    std::optional<ScheduledReport> due(std::time_t now) const;
    Result complete(const std::string& slot, std::time_t now);
private:
    Report snapshot() const;
    void commit(State next);
    StateStore& store_;
    Identity administrator_;
    State state_;
};
std::string lower(std::string text);
std::string detectStatus(const std::string& text);
std::string latestSlot(std::time_t now);
}
