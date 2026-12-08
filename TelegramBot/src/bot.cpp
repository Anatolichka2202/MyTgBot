#include "telegram_api.hpp"
#include "core.hpp"
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <thread>

namespace {
namespace json = boost::json;
volatile std::sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }
std::string env(const char* name, const char* fallback = "") {
    const char* value = std::getenv(name);
    return value && *value ? value : fallback;
}
std::string str(const json::object& obj, const char* key) {
    auto v = obj.if_contains(key);
    if (!v || !v->is_string()) return {};
    const auto& s = v->as_string();
    return {s.data(), s.size()};
}
std::int64_t id(const json::object& obj, const char* key) {
    auto v = obj.if_contains(key);
    return v && v->is_int64() ? v->as_int64() : 0;
}
const json::object* object(const json::object& obj, const char* key) {
    auto v = obj.if_contains(key);
    return v && v->is_object() ? &v->as_object() : nullptr;
}
void sendReport(telegram::Bot& bot, std::int64_t admin, const app::State& state) {
    for (const auto& part : app::report(state)) bot.sendMessage(admin, part);
}
void handle(telegram::Bot& bot, app::State& state, const std::filesystem::path& path,
            const json::object& update, std::int64_t admin, const std::string& username) {
    const auto* message = object(update, "message");
    if (!message) return;
    const auto* chat = object(*message, "chat");
    const auto* from = object(*message, "from");
    if (!chat || !from || object(*message, "sender_chat")) return;
    auto text = str(*message, "text");
    if (text.empty()) return;
    const auto chatId = id(*chat, "id");
    const auto thread = id(*message, "message_thread_id");
    const auto type = str(*chat, "type");
    const bool group = type == "group" || type == "supergroup";
    const bool authorized = id(*from, "id") == admin;
    const app::Key key{chatId, thread};
    auto [cmd, arg] = app::parseCommand(text, username);
    if (text.front() == '/') {
        if (cmd.empty() || !authorized) return;
        std::string reply;
        if (cmd == "/start" || cmd == "/help") {
            reply = "Бот отчётности. /register Название — зарегистрировать текущую тему (в группе). "
                    "/unregister — удалить текущую тему. /report — отчёт без сброса (в личном чате). "
                    "Статусы: в пути, на месте, завтра.";
        } else if (cmd == "/report" && type == "private" && chatId == admin) {
            try { sendReport(bot, admin, state); }
            catch (const std::exception&) { std::cerr << "Manual report failed; request it again\n"; }
        } else if (group && (cmd == "/register" || cmd == "/unregister")) {
            auto next = state;
            if (cmd == "/register") {
                if (arg.empty() || arg.size() > 160 || arg.find_first_of("\r\n") != std::string::npos)
                    reply = "Укажите название темы (не более 160 байт, одна строка): /register Название";
                else {
                    next.topics[key].name = arg;
                    reply = "Тема зарегистрирована: " + arg;
                    app::save(path, next);
                    state = std::move(next);
                }
            } else {
                next.topics.erase(key);
                app::save(path, next);
                state = std::move(next);
                reply = "Тема удалена.";
            }
        }
        if (!reply.empty()) {
            try { bot.sendMessage(chatId, reply, thread); }
            catch (const std::exception&) { std::cerr << "Command reply failed\n"; }
        }
        return;
    }
    if (!group || !state.topics.count(key)) return;
    auto status = app::detectStatus(text);
    if (status.empty() || state.topics.at(key).status == status) return;
    auto next = state;
    next.topics.at(key).status = std::move(status);
    app::save(path, next);
    state = std::move(next);
}
}
int main() {
    try {
        const auto token = env("BOT_TOKEN");
        const auto adminText = env("ADMIN_CHAT_ID");
        if (token.empty() || adminText.empty()) throw std::runtime_error("Set BOT_TOKEN and ADMIN_CHAT_ID");
        std::size_t consumed = 0;
        const auto admin = std::stoll(adminText, &consumed);
        if (admin <= 0 || consumed != adminText.size()) throw std::runtime_error("ADMIN_CHAT_ID must be a positive Telegram user ID");
        const std::filesystem::path path = env("BOT_STATE_FILE", "bot-state.json");
        telegram::Bot bot(token);
        auto state = app::load(path);
        const auto me = bot.request("getMe").as_object();
        const auto username = str(me, "username");
        if (username.empty()) throw std::runtime_error("Bot username unavailable");
        if (!str(bot.request("getWebhookInfo").as_object(), "url").empty())
            throw std::runtime_error("Webhook is configured; remove it before polling");
        if (state.lastSlot.empty()) {
            state.lastSlot = app::latestSlot(std::time(nullptr));
            app::save(path, state);
        }
        std::signal(SIGINT, stop);
        std::signal(SIGTERM, stop);
        std::int64_t offset = 0;
        std::cout << "Bot started\n";
        while (!stopping) {
            try {
                const auto slot = app::latestSlot(std::time(nullptr));
                if (slot > state.lastSlot) {
                    try {
                        if (!state.topics.empty()) sendReport(bot, admin, state);
                        auto next = state;
                        next.lastSlot = slot;
                        for (auto& [key, topic] : next.topics) topic.status.clear();
                        app::save(path, next);
                        state = std::move(next);
                    } catch (const std::exception&) {
                        std::cerr << "Scheduled report failed; state retained\n";
                    }
                }
                for (const auto& value : bot.getUpdates(offset)) {
                    if (stopping) break;
                    const auto& update = value.as_object();
                    const auto updateId = id(update, "update_id");
                    if (updateId <= 0) throw std::runtime_error("Invalid update ID");
                    try { handle(bot, state, path, update, admin, username); }
                    catch (const std::exception&) {
                        std::cerr << "Update processing failed; retrying\n";
                        throw;
                    }
                    offset = updateId + 1;
                }
            } catch (const std::exception&) {
                std::cerr << "Polling/processing failed; retrying in 5 seconds\n";
                for (int i = 0; i < 5 && !stopping; ++i) std::this_thread::sleep_for(std::chrono::seconds(1));
            }
        }
        return 0;
    } catch (const std::exception&) {
        // Only fixed diagnostics are exposed; never print configuration, HTTP body or URL.
        std::cerr << "Startup failed. Check configuration, state, network and webhook.\n";
        return 1;
    }
}
