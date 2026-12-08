#include "telegram_adapter.hpp"
#include <iostream>
#include <stdexcept>
namespace telegram {
namespace {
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

std::pair<std::string,std::string> parseCommand(const std::string& text, const std::string& username) {
    if (text.empty() || text.front() != '/') return {};
    auto end = text.find_first_of(" \t\r\n");
    auto cmd = app::lower(text.substr(0, end));
    auto at = cmd.find('@');
    if (at != std::string::npos) {
        if (cmd.substr(at + 1) != app::lower(username)) return {};
        cmd.resize(at);
    }
    auto start = end == std::string::npos ? end : text.find_first_not_of(" \t\r\n", end);
    return {cmd, start == std::string::npos ? "" : text.substr(start)};
}

}
Adapter::Adapter(Bot& bot, app::Service& service, std::int64_t admin)
    : bot_(bot), service_(service), admin_(admin) {}
void Adapter::initialize() {
    username_ = str(bot_.request("getMe").as_object(), "username");
    if (username_.empty()) throw std::runtime_error("Bot username unavailable");
    if (!str(bot_.request("getWebhookInfo").as_object(), "url").empty())
        throw std::runtime_error("Webhook is configured; remove it before polling");
}
void Adapter::sendReport(const app::Report& rows) {
    const std::string header = "Отчёт по зарегистрированным темам\n";
    std::string part = header;
    if (rows.empty()) part += "Нет зарегистрированных тем.";
    for (const auto& row : rows) {
        const auto line = row.name + " [" + row.source.channel + "/" + row.source.conversation + "/" + row.source.thread + "] — " +
            (row.status.empty() ? "НЕТ ОТЧЁТА" : row.status) + "\n";
        if (part.size() + line.size() > 3500) { bot_.sendMessage(admin_, part); part = header; }
        part += line;
    }
    bot_.sendMessage(admin_, part);
}
void Adapter::handle(const json::object& update) {
    const auto* message = object(update, "message");
    if (!message) return;
    const auto* chat = object(*message, "chat");
    const auto* from = object(*message, "from");
    if (!chat || !from || object(*message, "sender_chat")) return;
    auto text = str(*message, "text");
    if (text.empty()) return;
    const auto chatId = id(*chat, "id"), thread = id(*message, "message_thread_id");
    const auto type = str(*chat, "type");
    const bool group = type == "group" || type == "supergroup";
    const app::Identity actor{"telegram", std::to_string(id(*from,"id"))};
    const app::Key key{"telegram",std::to_string(chatId),std::to_string(thread)};
    if (text.front() != '/') {
        if (group) service_.ingestText(key,text);
        return;
    }
    auto [command,arg] = parseCommand(text,username_);
    if (command.empty() || !service_.isAdministrator(actor)) return;
    std::string reply;
    if (command == "/start" || command == "/help") {
        reply = "Бот отчётности. /register Название — зарегистрировать текущую тему. /unregister — удалить тему. /report — отчёт в личном чате.";
    } else if (command == "/report" && type == "private" && chatId == admin_) {
        if (auto rows = service_.report(actor)) {
            try { sendReport(*rows); } catch (const std::exception&) { std::cerr << "Manual report delivery failed\n"; }
        }
    } else if (group && command == "/register") {
        auto result = service_.registerTopic(actor,key,arg);
        if (result == app::Result::ok) reply = "Тема зарегистрирована: " + arg;
        else if (result == app::Result::invalid) reply = "Укажите название (не более 160 байт, одна строка).";
    } else if (group && command == "/unregister") {
        auto result = service_.unregisterTopic(actor,key);
        reply = result == app::Result::ok ? "Тема удалена." : "Тема не зарегистрирована.";
    }
    if (!reply.empty()) {
        try { bot_.sendMessage(chatId,reply,thread); } catch (const std::exception&) { std::cerr << "Command reply failed\n"; }
    }
}
void Adapter::poll(volatile std::sig_atomic_t& stopping) {
    for (const auto& value : bot_.getUpdates(offset_)) {
        if (stopping) break;
        const auto& update = value.as_object();
        const auto updateId = id(update,"update_id");
        if (updateId <= 0) throw std::runtime_error("Invalid update ID");
        handle(update);
        offset_ = updateId + 1;
    }
}
}
