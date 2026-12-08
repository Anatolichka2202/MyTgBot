#include "json_store.hpp"
#include <boost/json.hpp>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace infrastructure {
namespace json = boost::json;
namespace {
std::string str(const json::value& v) { const auto& s = v.as_string(); return {s.data(), s.size()}; }
}
app::State JsonStore::load() {
    if (!std::filesystem::exists(path_)) return {};
    std::ifstream in(path_, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot read state");
    std::string data((std::istreambuf_iterator<char>(in)), {});
    const auto parsed = json::parse(data);
    const auto& root = parsed.as_object();
    const auto version = root.at("version").as_int64();
    if (version != 1 && version != 2) throw std::runtime_error("Unsupported state version");
    app::State result;
    result.lastSlot = str(root.at("last_slot"));
    for (const auto& v : root.at("topics").as_array()) {
        const auto& o = v.as_object();
        app::Topic topic{str(o.at("name")), str(o.at("status"))};
        if (topic.name.empty() || topic.name.size() > 160) throw std::runtime_error("Invalid topic name");
        if (!topic.status.empty() && topic.status != "в пути" && topic.status != "на месте" && topic.status != "завтра")
            throw std::runtime_error("Invalid topic status");
        app::Key key = version == 1 ?
            app::Key{"telegram",std::to_string(o.at("chat").as_int64()),std::to_string(o.at("thread").as_int64())} :
            app::Key{str(o.at("channel")),str(o.at("conversation")),str(o.at("thread"))};
        if (key.channel.empty() || key.conversation.empty() || key.thread.empty() ||
            !result.topics.emplace(key, std::move(topic)).second) throw std::runtime_error("Invalid or duplicate topic key");
    }
    return result;
}
void JsonStore::save(const app::State& state) {
    json::array topics;
    for (const auto& [key, topic] : state.topics)
        topics.emplace_back(json::object{{"channel",key.channel},{"conversation",key.conversation},{"thread",key.thread},{"name",topic.name},{"status",topic.status}});
    auto tmp = path_; tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("Cannot write state");
        out << json::serialize(json::object{{"version",2},{"last_slot",state.lastSlot},{"topics",std::move(topics)}});
        out.close();
        if (!out) throw std::runtime_error("Cannot flush state");
    }
    std::filesystem::rename(tmp, path_);
}
}
