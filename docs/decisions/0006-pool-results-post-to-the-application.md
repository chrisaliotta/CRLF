# 0006: A pool task posts its result to the application object

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from [navigation.md](../navigation.md)
- **Modules:** `process/UiPost.h`, and every caller of the pool

## Context

A worker that finished a scan checked a `QPointer` to the object that asked for it and then posted the result to that object. The UI thread could destroy the object between the check and the post. Closing the application under the debugger crashed with a segmentation fault.

## Decision

A pool task posts with `postToUi(owner, fn)`. That queues a call on `QCoreApplication::instance()` and checks `owner`, a `QPointer`, inside the call, on the UI thread.

## Rationale

- The application object outlives every window, so posting to it is always safe.
- The liveness check runs on the thread that also does the destroying, so there is no moment between the two.

## Alternatives rejected

- **`QMetaObject::invokeMethod(owner, ...)` after checking the pointer on the worker.** This is the race that crashed.
- **`QThreadPool::waitForDone()` on the UI thread at shutdown.** A task that posts back to the UI thread deadlocks when that thread is blocked waiting for the pool. The orchestrator waits for its own pool from its own thread.

## Consequences

- No pool task captures a raw `this` of a UI object to call later. It captures a `QPointer` and goes through `postToUi`.
- The pattern used to be written out at each call site, 17 times. It is one function now, so a new caller cannot get the order wrong.
- A walk that can run long also polls a generation counter so it stops when its owner goes; otherwise the orchestrator's wait keeps the process alive after the window has closed.

## Sources

[navigation.md](../navigation.md#posting-back-qcoreapplicationinstance-not-this).
