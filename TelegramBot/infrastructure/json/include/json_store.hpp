#pragma once
#include "core.hpp"
#include <filesystem>
#include <utility>
namespace infrastructure {
class JsonStore final : public app::StateStore {
public:
    explicit JsonStore(std::filesystem::path path) : path_(std::move(path)) {}
    app::State load() override;
    void save(const app::State&) override;
private:
    std::filesystem::path path_;
};
}
