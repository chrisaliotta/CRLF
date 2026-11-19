# 0009: Workspace trust is stored outside the project and pins the scripts it allows

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from [crlf.md](../crlf.md#workspace-trust)
- **Modules:** `project/ProjectTrust`, `project/ProjectTrustGate`, `project/TrustBar`, and every process client

## Context

A `.crlf` file names shell commands that start by themselves: the syntax check, autocomplete, and an agent. Opening a cloned repository would run whatever its files say. That is the cost of [0001](0001-bodyless-front-end.md).

## Decision

An entry that came from a workspace file does not start until the folder is trusted. The decision is kept in the editor's own settings, keyed by the project root; a `.crlf` file cannot set it. Trusting stores a pin: each held entry's unexpanded command line and the fields that change what it does, plus a SHA-256 of every script under each directory a command names. Trust holds while the pin still matches, and the same check runs again immediately before a process starts.

## Rationale

- A record inside the project could be committed, so a repository could trust itself.
- Pinning the script bytes, not only the command line, means a pull that changes a script brings the question back and the new bytes do not run first.
- Checking again at launch closes the gap between the review and a watched script restarting.
- The pin is read on the pool, and until it arrives the answer is "held". The window never waits on a directory walk.

## Alternatives rejected

- **A trust flag in the workspace file.** Rejected for the reason above.
- **Hashing the whole project.** A script in the project root pins only the scripts beside it, and `node_modules`, `.pnpm-store`, `.git`, and build folders are never walked. Walking them is what stalled startup on a WSL project.

## Consequences

- `allows(id)` reads memory under a mutex and touches no disk, so a process client can ask from the orchestrator thread.
- An entry inherited from the application file runs without trust unless its command names a script inside the project.
- Display settings (`indent`, `hide`, `icons`, `groups`, `navigation`, `git`) apply whether or not the folder is trusted.
- A script the command calls from outside the pinned directory is not in the pin. That limit is accepted and documented.
- [todo.md](../../todo.md), Security, plans to narrow auto-run to pinned and hashed scripts under `.crlf/scripts`.

## Sources

[crlf.md](../crlf.md#workspace-trust); `project/ProjectTrust.h`; the trust cases in `tests/ProjectTests.cpp`.
