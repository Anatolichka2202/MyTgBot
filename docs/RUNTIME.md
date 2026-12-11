# OKO-F04 — Runtime

Scope: SPEC §8, TASKS F04, B04, NFR-05/10, ADR-24/25, AC-20/21/22.
The runtime is an in-memory application executor, not a durable job store.
The legacy TelegramBot is untouched. F06 owns durable leases and retries.

## API and admission

`oko::runtime::Runtime` owns a fixed number of worker jthreads and one
scheduler thread. `try_submit(Task, Options)` returns Accepted + local ID,
Full, Closed or Invalid. It never waits for space or a future result; it does
use a short mutex and may allocate. Do not retry in a busy loop on the HTTP
I/O thread. F07 must map admission failure to an explicit response and send
completion through its I/O callback/dispatch mechanism, not a blocking wait.

Defaults (engineering starting values, not production sizing): 4 workers,
256 pending entries, 16 reserved slots for Critical. Ready and scheduled
entries share the limit; active tasks occupy separate worker slots. Noncritical
admission stops when total pending reaches capacity minus reserve. Critical
can use remaining slots, but cannot evict other work. Bounds count tasks, not
captured bytes: upstream must limit payload sizes and concurrent requests.

## Dispatch and scheduling

Four FIFO lists and one sorted delayed list share a mutex. The selection cycle
is Critical x8, Interactive x4, Normal x2, Background x1; empty classes are
skipped. A continuously nonempty class gets a selection in at most 15
selections, not a wall-clock guarantee. There is no preemption. If every worker
is occupied, critical work waits; long CPU work must be split or moved to an
independent bounded pool when measurement warrants it. Delayed insertion and
cancellation are O(capacity); promotion uses list splice without allocation.
Scheduler uses steady_clock and wakes on new earlier deadlines/cancellation.
Equal delayed times preserve insertion order. Deadline is exclusive latest
permitted start; expired tasks are skipped by the worker. No timer is persisted.
Absolute UTC deadlines must be converted by the domain/durable scheduler,
rechecked after restart and again before business side effects.

## Cancellation and shutdown

`cancel(id)` removes pending work or marks an active item and requests its
stop_token outside the lock. A true result means request accepted, not rollback
or proof that the task observed stop. Repeated cancel of the same active task
returns false. Exceptions are contained and counted as failures even if a stop
was requested. No callback or stop callback executes under the queue mutex.

One external owner serializes shutdown/destruction. DrainReady rejects new
work, stops scheduling, cancels remaining delayed work and drains ready work.
CancelPending also discards ready entries and requests stop on active tasks.
Both join all threads. No forced thread termination or bounded join for a
noncooperative task; tasks must use bounded I/O and cooperate. A timed escalation
policy and returning durable leases belong to F06/F10. Do not call shutdown
from a task/stop callback or wait on work in the same pool. Destructor chooses
CancelPending. Task IDs are process-local, not durable identifiers.

## Metrics and tests

Consistent snapshot: ready/scheduled per class, peak pending, active workers,
admission outcomes, completed/failed/cancelled/expired, started/promoted,
aggregate/max eligible wait and execution durations, max scheduler lag.
Wait excludes intentional timer delay; execution time excludes queue wait.
No employee IDs or payloads. Counters are process-local; percentiles, export,
end-to-end latency and target workload remain F10/R01/O-10. Invariant:
accepted = pending + active + completed + failed + cancelled + expired.

Build: `cmake -S . -B build && cmake --build build --parallel 2`;
`ctest --test-dir build --output-on-failure`. Runtime tests live in
`tests/concurrency`. See evidence/OKO-F04.md for exact local verification.
