#pragma once
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace app {
using Key = std::pair<std::int64_t, std::int64_t>;
struct Topic { std::string name; std::string status; };
struct State {
    std::map<Key, Topic> topics;
    std::string lastSlot;
};
std::string lower(std::string text);
std::string detectStatus(const std::string& text);
std::pair<std::string,std::string> parseCommand(const std::string& text, const std::string& username);
std::string latestSlot(std::time_t now);
std::vector<std::string> report(const State& state);
State load(const std::filesystem::path& path);
void save(const std::filesystem::path& path, const State& state);
}
