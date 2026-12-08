#include "core.hpp"
#include <iostream>
#include <stdexcept>
#include <chrono>
#include <cstdlib>

void check(bool condition) { if (!condition) throw std::runtime_error("test failed"); }
int main() {
    using namespace app;
    check(detectStatus("В ПУТИ") == "в пути");
    check(detectStatus("НА МЕСТЕ") == "на месте");
    check(detectStatus("ЗАВТРА @user") == "завтра");
    check(detectStatus("привет").empty());
    check(lower("ЁЖ ABC") == "ёж abc");
    check(parseCommand("/register@MyBot Склад", "mybot").second == "Склад");
    check(parseCommand("/report@OtherBot", "mybot").first.empty());
    check(parseCommand("/report", "mybot").first == "/report");
    State s;
    s.topics[{-1001234567890LL, 5}] = {"Склад", "в пути"};
    s.topics[{-1001234567890LL, 7}] = {"Склад", ""};
    s.lastSlot = "2026-01-01 09:00";
    auto parts = report(s);
    check(parts.size() == 1 && parts[0].find("НЕТ ОТЧЁТА") != std::string::npos);
    check(parts[0].find("в пути") != std::string::npos);
    auto path = std::filesystem::temp_directory_path() / ("mytgbot-test-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    save(path, s);
    auto loaded = load(path);
    check(loaded.topics.size() == 2 && loaded.lastSlot == s.lastSlot);
    check(loaded.topics.at({-1001234567890LL,5}).status == "в пути");
    s.topics.at({-1001234567890LL,5}).status.clear();
    save(path, s);
    check(load(path).topics.at({-1001234567890LL,5}).status.empty());
    std::filesystem::remove(path);
    std::tm t{}; t.tm_year=126; t.tm_mon=0; t.tm_mday=2; t.tm_hour=8; t.tm_isdst=-1;
    check(latestSlot(std::mktime(&t)) == "2026-01-02 07:55");
    t.tm_hour=7; t.tm_min=54;
    check(latestSlot(std::mktime(&t)) == "2026-01-01 23:30");
    t.tm_hour=9; t.tm_min=0;
    check(latestSlot(std::mktime(&t)) == "2026-01-02 09:00");
    t.tm_hour=23; t.tm_min=30;
    check(latestSlot(std::mktime(&t)) == "2026-01-02 23:30");
    for(int i=0;i<100;++i) s.topics[{1,i}] = {std::string(160,'x'),""};
    for(const auto& p:report(s)) check(p.size()<=3500);
    std::cout << "All core tests passed\n";
}
