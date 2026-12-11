#include "oko/build_info.hpp"
#include <atomic>
#include <iostream>
#include <thread>

int main() {
    std::atomic<bool> observed{false};
    std::jthread worker([&](std::stop_token stop) {
        while (!stop.stop_requested()) {
            std::this_thread::yield();
        }
        observed.store(true);
    });
    worker.request_stop();
    worker.join();
    std::cout << "OKO core " << oko::core_version() << '\n';
    return observed.load() && !oko::core_version().empty() ? 0 : 1;
}
