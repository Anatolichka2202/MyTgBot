#include "core.hpp"
#include "json_store.hpp"
#include "telegram_adapter.hpp"
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <thread>
namespace {
volatile std::sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }
std::string env(const char* name, const char* fallback = "") {
    const char* value = std::getenv(name);
    return value && *value ? value : fallback;
}
}
int main() {
    try {
        const auto token = env("BOT_TOKEN"), adminText = env("ADMIN_CHAT_ID");
        if (token.empty() || adminText.empty()) throw std::runtime_error("Set BOT_TOKEN and ADMIN_CHAT_ID");
        std::size_t consumed = 0;
        const auto admin = std::stoll(adminText,&consumed);
        if (admin <= 0 || consumed != adminText.size()) throw std::runtime_error("Invalid admin ID");
        infrastructure::JsonStore store(env("BOT_STATE_FILE","bot-state.json"));
        app::Service service(store,{"telegram",std::to_string(admin)},std::time(nullptr));
        telegram::Bot bot(token);
        telegram::Adapter adapter(bot,service,admin);
        adapter.initialize();
        std::signal(SIGINT,stop); std::signal(SIGTERM,stop);
        std::cout << "Reporting server started\n";
        while (!stopping) {
            try {
                const auto now = std::time(nullptr);
                if (auto due = service.due(now)) {
                    try {
                        if (!due->rows.empty()) adapter.sendReport(due->rows);
                        service.complete(due->slot,now);
                    } catch (const std::exception&) { std::cerr << "Scheduled report failed; state retained\n"; }
                }
                adapter.poll(stopping);
            } catch (const std::exception&) {
                std::cerr << "Polling/processing failed; retrying in 5 seconds\n";
                for (int i=0;i<5 && !stopping;++i) std::this_thread::sleep_for(std::chrono::seconds(1));
            }
        }
        return 0;
    } catch (const std::exception&) {
        std::cerr << "Startup failed. Check configuration, state, network and webhook.\n";
        return 1;
    }
}
