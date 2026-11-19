# 0002: Nothing blocks the UI thread; one orchestrator thread owns the work

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from [processes.md](../processes.md)
- **Modules:** `process/`, and every module that starts work

## Context

A syntax check being cancelled called `waitForFinished` on `wsl.exe` from the editor, and the window stalled. The same stall is easy to reintroduce one feature at a time, because a blocking call looks harmless where it is written.

## Decision

Widgets, the text document, and painting stay on the UI thread. A child process, a wait, a directory walk, a file read, and a scan do not. The UI thread calls `ProcessOrchestrator::submit`, which queues onto the orchestrator's own thread and returns. `QProcess` objects live on that thread; scans and reads run on its pool. Results come back as queued calls.

## Rationale

- One submit path means one place that knows what is running, which is what the Processes page shows and what Cancel acts on.
- Keeping every `QProcess` on one thread removes locking around process state.
- A record per task (key, name, owner, token) lets a newer submit replace an older one and lets a stale result be recognized and dropped.

## Alternatives rejected

- **`QThreadPool::globalInstance()` or a `QProcess` created where it is needed.** Nothing would list the work or be able to cancel it, and each feature would rediscover the shutdown order.
- **Waiting for a stopped process.** Stop closes the kill-on-close job and calls `kill()`; it does not wait. See [0004](0004-one-place-starts-a-child-process.md).

## Consequences

- A new feature that does work gets a record and a `submit`. It does not create a thread.
- UI state is touched only on the UI thread, so there are no locks around it. A result carries a revision, generation, or token and is dropped when stale.
- Shutdown order matters: the tabs are destroyed before the orchestrator, and the orchestrator waits for its own pool. [navigation.md](../navigation.md#order-at-exit) has the detail.
- Plain file work is where the rule is still broken. The findings (T2 to T9) list each place.

## Sources

[principles.md](../principles.md) rule 1; [processes.md](../processes.md).
