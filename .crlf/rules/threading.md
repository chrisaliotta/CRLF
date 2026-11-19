# Threading: what may run on the UI thread and how work leaves it

Read `docs/processes.md` before writing code that starts a process, reads or writes a file, walks a directory, or waits for anything.

- Widgets, the text document, and painting stay on the UI thread. Nothing else does.
- Work leaves through `ProcessOrchestrator::submit`. Do not create a thread, use `QThreadPool::globalInstance()`, or call `waitForFinished`.
- A child process is started through `ProcessLaunch` by a class that lives on the orchestrator thread.
- A pool task returns its result with `postToUi(owner, fn)` from `process/UiPost.h`. Do not post to the owner directly; `docs/decisions/0006-pool-results-post-to-the-application.md` is the crash that rule prevents.
- A result carries a revision, generation, or token and is dropped when it is stale.
- Add a row to the table in `docs/processes.md` for new work, and register its key prefix with `ProcessRouter` if it appears on the Processes page.
