#include "json_store.hpp"
#include <chrono>
#include <fstream>
#include <stdexcept>
void check(bool x) { if (!x) throw std::runtime_error("storage test failed"); }
int main() {
    auto path=std::filesystem::temp_directory_path()/("reporting-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".json");
    { std::ofstream out(path); out << R"({"version":1,"last_slot":"2026-01-02 09:00","topics":[{"chat":-1001234567890,"thread":5,"name":"A","status":"в пути"}]})"; }
    infrastructure::JsonStore store(path);
    auto state=store.load();
    check(state.topics.at({"telegram","-1001234567890","5"}).status=="в пути");
    state.topics[{"vk","-1001234567890","5"}]={"B",""};
    store.save(state);
    auto loaded=store.load();
    check(loaded.topics.size()==2 && loaded.lastSlot==state.lastSlot);
    std::filesystem::remove(path);
}
