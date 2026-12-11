# OKO-F04 — Verification

Base F03: 6f77bbe6d7998050c01a2f866187b3b0f59751d3; dependent PR.
Local Linux GCC 14.2.0, CMake 3.31.6, libpq 17.11.

| Check | Result |
|---|---|
| Release root + legacy core + libpq probe | 12/12 CTest passed |
| Runtime saturation/reserve/shared delayed capacity, fairness/FIFO | PASS |
| Cancellation (ready/delayed/active and reentrant stop callback), scheduler/expiry | PASS |
| Exception containment, drain/cancel shutdown, four concurrent producers (1000 tasks), isolation with a free worker, validation | PASS |
| Runtime repeat until-fail:30 | 270/270 scenario executions passed |
| Standalone core Debug ASan+UBSan | 10/10 CTest passed |
| Standalone core Debug TSan | 10/10 CTest passed |

Reproduce (from root):

```sh
cmake -S . -B build-f04 -DCMAKE_BUILD_TYPE=Release -DOKO_CHECK_LIBPQ=ON -DOKO_BUILD_LEGACY=ON -DBUILD_SERVER=OFF -DCMAKE_CXX_FLAGS='-Wall -Wextra -Wpedantic'
cmake --build build-f04 --parallel 4
ctest --test-dir build-f04 --output-on-failure --timeout 30
ctest --test-dir build-f04 -R '^oko.runtime' --repeat until-fail:30 --output-on-failure
# Repeat with sanitizer=thread for TSan, separate build directory.
sanitizer=address,undefined
cmake -S core -B build-asan -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-fsanitize=$sanitizer -fno-omit-frame-pointer -fno-pie" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=$sanitizer -no-pie"
cmake --build build-asan --parallel 4
ctest --test-dir build-asan --output-on-failure --timeout 30
```

AC-20 covered at task-count level, not payload memory budget. AC-21 checked
when a worker is free and by weighted dispatch; latency targets TBD (O-10).
AC-22 checked for cooperative shutdown; durable lease recovery is F06.
No live HTTP/DB or Telegram calls. No production throughput or SLA claims.
CI results must be checked separately. No merge or deployment in this task.
