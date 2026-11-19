# 0004: One class starts every child process, inside a kill-on-close job

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from [processes.md](../processes.md)
- **Modules:** `process/`; its callers in `services/`, `agent/`, `git/`

## Context

A menu command such as a dev server starts a shell, which starts a package manager, which starts the program. Killing the shell leaves the rest running. A command whose working directory is on a WSL share has to run inside that distro, where the Windows job does not reach.

## Decision

`ProcessLaunch` is the one place a child process the editor owns is started: through `cmd.exe`, through `bash -lc` inside a distro, or as a program with plain arguments. Each start is placed in a Win32 job with kill-on-close, assigned at process creation. Stopping closes the job, sends a kill to the Linux process group when there is one, and calls `QProcess::kill()`. It does not wait for the process to exit.

## Rationale

- The job is assigned in `CreateProcess`, so every program the child launches is in it from its first instruction. Assigning it afterwards leaves a window in which a grandchild escapes.
- The distro shell prints its process group id first (`CRLF_PGID:`), which is the only way to end the Linux side; the line is removed before the output is read.
- Not waiting keeps the orchestrator thread free. A replacement starts from the `finished` handler.
- One class means the WSL rule, the job, and the retry are written once.

## Alternatives rejected

- **`QProcess::kill()` alone.** Ends the shell and leaves its children.
- **Waiting for exit after a kill.** This is the stall recorded in [0002](0002-nothing-blocks-the-ui-thread.md).

## Consequences

- A new process client holds a `ProcessLaunch` beside its `QProcess` and calls `startShell` or `startProgram`. It does not call `QProcess::start` itself.
- A parent job that refuses a nested job gets one more start without it, so an `errorOccurred` handler must ignore `FailedToStart` while `retrying()` is true.
- Output from a distro is UTF-8; output from `cmd.exe` is the local code page. The caller chooses by `distro()`.
- Two starts are outside this class on purpose: `explorer.exe` for Reveal in File Explorer, which is detached and not the editor's to stop, and the interactive shell, which needs a pseudoconsole (`terminal/ConPtySession`).

## Sources

[processes.md](../processes.md); comments in `process/ProcessLaunch.h` and `.cpp`.
