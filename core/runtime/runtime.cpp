#include "oko/runtime.hpp"
#include <algorithm>
#include <condition_variable>
#include <limits>
#include <list>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace oko::runtime {
namespace {
constexpr std::array<std::size_t, 15> cycle{0,0,0,0,0,0,0,0,1,1,1,1,2,2,3};
struct Item {
    TaskId id;
    Task task;
    Options options;
    Clock::time_point ready_at;
    std::stop_source stop;
    bool cancel_requested = false; // guarded by runtime mutex
};
using Ptr = std::shared_ptr<Item>;
using Queue = std::list<Ptr>;
std::size_t index(Priority p) { return static_cast<std::size_t>(p); }
void record(Clock::duration d, Clock::duration& total, Clock::duration& max) {
    // Saturation avoids signed duration overflow in long-lived processes.
    total += std::min(d, Clock::duration::max() - total);
    max = std::max(max, d);
}
}
struct Runtime::Impl {
    const Config config;
    mutable std::mutex mutex;
    std::condition_variable work, timer;
    std::array<Queue,4> ready;
    Queue delayed; // sorted by not_before, FIFO on ties
    std::vector<Ptr> active;
    Metrics stats;
    std::size_t pending = 0, ready_count = 0, cursor = 0;
    TaskId next = 1;
    bool closed = false;
    std::vector<std::jthread> workers;
    std::jthread scheduler;

    explicit Impl(Config c) : config(c) {
        if (!c.workers || !c.capacity || c.critical_reserve >= c.capacity)
            throw std::invalid_argument("invalid runtime capacity/workers/reserve");
        active.resize(c.workers);
        workers.reserve(c.workers);
        try {
            for (std::size_t i = 0; i < c.workers; ++i)
                workers.emplace_back([this,i] { run(i); });
            scheduler = std::jthread([this] { schedule(); });
        } catch (...) {
            { std::lock_guard lock(mutex); closed = true; }
            work.notify_all(); timer.notify_all();
            throw; // jthreads join before queues/mutex are destroyed
        }
    }
    Submission submit(Task task, Options o) {
        const auto p = index(o.priority);
        std::unique_lock lock(mutex);
        if (closed) { ++stats.closed; return {SubmitStatus::Closed}; }
        if (!task || p >= ready.size() || (o.deadline && *o.deadline <= o.not_before)
            || next == std::numeric_limits<TaskId>::max()) {
            ++stats.invalid; return {SubmitStatus::Invalid};
        }
        if (pending >= config.capacity || (p != 0 && pending >= config.capacity-config.critical_reserve)) {
            ++stats.full; return {SubmitStatus::Full};
        }
        const auto now = Clock::now();
        // Allocate before moving the user callable; allocation failure propagates.
        auto item = std::make_shared<Item>(Item{next, {}, o, std::max(now,o.not_before), {}, false});
        if (o.not_before > now) {
            auto pos = std::find_if(delayed.begin(), delayed.end(), [&](const Ptr& v) { return v->options.not_before > o.not_before; });
            delayed.insert(pos,item);
            ++stats.scheduled[p];
        } else {
            ready[p].push_back(item);
            ++stats.ready[p]; ++ready_count;
        }
        item->task = std::move(task);
        ++pending; ++stats.accepted;
        stats.peak_pending = std::max(stats.peak_pending,pending);
        const auto id = next++;
        lock.unlock();
        timer.notify_one(); work.notify_one();
        return {SubmitStatus::Accepted,id};
    }
    void schedule() {
        std::unique_lock lock(mutex);
        while (!closed) {
            if (delayed.empty()) { timer.wait(lock); continue; }
            const auto due = delayed.front()->options.not_before;
            const auto now = Clock::now();
            if (now < due) { timer.wait_until(lock,due); continue; }
            const auto p = index(delayed.front()->options.priority);
            stats.scheduler_lag_max = std::max(stats.scheduler_lag_max,now-due);
            ready[p].splice(ready[p].end(),delayed,delayed.begin());
            --stats.scheduled[p]; ++stats.ready[p]; ++ready_count; ++stats.promoted;
            work.notify_one();
        }
    }
    void run(std::size_t slot) {
        for (;;) {
            Ptr item;
            Clock::time_point start;
            {
                std::unique_lock lock(mutex);
                work.wait(lock,[&] { return closed || ready_count != 0; });
                if (!ready_count) return;
                std::size_t p;
                do { p = cycle[cursor]; cursor = (cursor+1)%cycle.size(); } while (ready[p].empty());
                item = std::move(ready[p].front()); ready[p].pop_front();
                --pending; --ready_count; --stats.ready[p];
                start = Clock::now();
                if (item->options.deadline && start >= *item->options.deadline) {
                    ++stats.expired;
                    lock.unlock(); continue;
                }
                active[slot] = item; ++stats.active; ++stats.started;
                record(start-item->ready_at,stats.wait_total,stats.wait_max);
            }
            bool failed = false;
            try { item->task(item->stop.get_token()); } catch (...) { failed = true; }
            const auto elapsed = Clock::now()-start;
            {
                std::lock_guard lock(mutex);
                record(elapsed,stats.execution_total,stats.execution_max);
                if (failed) ++stats.failed;
                else if (item->cancel_requested) ++stats.cancelled;
                else ++stats.completed;
                --stats.active; active[slot].reset();
            } // user callable destroyed outside lock
        }
    }
    bool cancel(TaskId id) {
        Ptr item;
        {
            std::lock_guard lock(mutex);
            for (auto& queue : ready) {
                auto it = std::find_if(queue.begin(),queue.end(),[&](const Ptr& v){ return v->id == id; });
                if (it != queue.end()) {
                    item = std::move(*it); queue.erase(it);
                    --pending; --ready_count; --stats.ready[index(item->options.priority)]; ++stats.cancelled;
                    break;
                }
            }
            if (!item) {
                auto it = std::find_if(delayed.begin(),delayed.end(),[&](const Ptr& v){ return v->id == id; });
                if (it != delayed.end()) {
                    item = std::move(*it); delayed.erase(it);
                    --pending; --stats.scheduled[index(item->options.priority)]; ++stats.cancelled;
                }
            }
            if (!item) {
                for (auto& v : active) if (v && v->id == id && !v->cancel_requested) {
                    item = v; v->cancel_requested = true; break;
                }
            }
        }
        if (!item) return false;
        timer.notify_one();
        item->stop.request_stop(); // callbacks may run synchronously, outside lock
        return true;
    }
    void shutdown(ShutdownMode mode) {
        Queue discarded;
        {
            std::lock_guard lock(mutex);
            if (closed) return;
            closed = true;
            discarded.splice(discarded.end(),delayed);
            for (std::size_t p=0; p<ready.size(); ++p) {
                stats.cancelled += stats.scheduled[p]; pending -= stats.scheduled[p]; stats.scheduled[p]=0;
                if (mode == ShutdownMode::CancelPending) {
                    discarded.splice(discarded.end(),ready[p]);
                    stats.cancelled += stats.ready[p]; pending -= stats.ready[p]; stats.ready[p]=0;
                }
            }
            if (mode == ShutdownMode::CancelPending) {
                ready_count = 0;
                for (auto& v : active) if (v) v->cancel_requested = true;
            }
        }
        timer.notify_all(); work.notify_all();
        if (mode == ShutdownMode::CancelPending) {
            for (std::size_t i=0; i<active.size(); ++i) {
                Ptr v;
                { std::lock_guard lock(mutex); v=active[i]; }
                if (v) v->stop.request_stop();
            }
        }
        discarded.clear();
        scheduler.join();
        for (auto& worker : workers) worker.join();
    }
};
Runtime::Runtime(Config config) : impl_(std::make_unique<Impl>(config)) {}
Runtime::~Runtime() { impl_->shutdown(ShutdownMode::CancelPending); }
Submission Runtime::try_submit(Task task, Options options) { return impl_->submit(std::move(task),options); }
bool Runtime::cancel(TaskId id) { return impl_->cancel(id); }
Metrics Runtime::metrics() const { std::lock_guard lock(impl_->mutex); return impl_->stats; }
void Runtime::shutdown(ShutdownMode mode) { impl_->shutdown(mode); }
}
