#pragma once
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>

namespace oko::runtime {
using Clock = std::chrono::steady_clock;
using Task = std::function<void(std::stop_token)>;
using TaskId = std::uint64_t;
enum class Priority : std::size_t { Critical, Interactive, Normal, Background };
enum class SubmitStatus { Accepted, Full, Closed, Invalid };
enum class ShutdownMode { DrainReady, CancelPending };
struct Config {
    std::size_t workers = 4;
    std::size_t capacity = 256; // ready + scheduled; active workers are separate
    std::size_t critical_reserve = 16;
};
struct Options {
    Priority priority = Priority::Normal;
    Clock::time_point not_before = Clock::time_point::min();
    std::optional<Clock::time_point> deadline; // latest permitted start, exclusive
};
struct Submission {
    SubmitStatus status;
    TaskId id = 0;
};
struct Metrics {
    std::array<std::size_t, 4> ready{}, scheduled{};
    std::size_t active = 0, peak_pending = 0;
    std::uint64_t accepted = 0, full = 0, closed = 0, invalid = 0;
    std::uint64_t completed = 0, failed = 0, cancelled = 0, expired = 0;
    std::uint64_t started = 0, promoted = 0;
    Clock::duration wait_total{}, wait_max{}, execution_total{}, execution_max{};
    Clock::duration scheduler_lag_max{};
};
// Submit/cancel/metrics are thread-safe. One external owner serializes shutdown
// and destruction; tasks and stop callbacks must not call shutdown or wait on
// tasks in the same pool. Callbacks should cooperate with stop requests.
class Runtime final {
public:
    explicit Runtime(Config config = {});
    ~Runtime();
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    [[nodiscard]] Submission try_submit(Task task, Options options = {});
    // True means cancellation was accepted, not that running side effects were undone.
    bool cancel(TaskId id);
    [[nodiscard]] Metrics metrics() const;
    // DrainReady runs already-ready work; both modes cancel future scheduled work.
    // CancelPending also requests stop on active tasks. No forced thread termination.
    void shutdown(ShutdownMode mode = ShutdownMode::DrainReady);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
