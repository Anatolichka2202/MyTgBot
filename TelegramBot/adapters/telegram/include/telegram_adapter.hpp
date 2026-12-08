#pragma once
#include <csignal>
#include "core.hpp"
#include "telegram_api.hpp"
namespace telegram {
class Adapter {
public:
    Adapter(Bot& bot, app::Service& service, std::int64_t admin);
    void initialize();
    void poll(volatile std::sig_atomic_t& stopping);
    void sendReport(const app::Report& rows);
private:
    void handle(const json::object& update);
    Bot& bot_;
    app::Service& service_;
    std::int64_t admin_, offset_ = 0;
    std::string username_;
};
}
