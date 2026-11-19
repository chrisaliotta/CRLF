# 0013: Source control runs the `git` program, one job per repository at a time

- **Status:** accepted, with an open question
- **Date:** backfilled 2026-11-19 from [git.md](../git.md)
- **Modules:** `git/`

## Context

The editor shows what changed in the scoped folder's repositories and runs the everyday operations.

## Decision

Everything runs the `git` executable with arguments and no shell; nothing git does is reimplemented. `GitClient` lives on the orchestrator thread. Jobs for one repository run one at a time in the order they were queued; different repositories run side by side. Status is read on window activation, after a save, after an explorer move, after each operation, and on Refresh. Nothing watches `.git`.

## Rationale

- The user's own git, config, and credentials are used, including the distro's git for a repository on a WSL share.
- Two git processes writing one index fail on `index.lock`, so jobs are serialized per repository.
- A watcher on `.git` is unreliable on a WSL share, and one operation would fire it dozens of times.
- `GIT_TERMINAL_PROMPT=0` makes a missing credential fail with git's message instead of waiting forever on a pipe. `GIT_OPTIONAL_LOCKS=0` keeps a status read from taking the index lock from a git the user is running. `GIT_LITERAL_PATHSPECS=1` keeps a file named with `*` from matching others.
- Pull is fast-forward only: a diverged branch reports git's message and is left as it was.

## Alternatives rejected

- **A git library, or reading `.git` directly.** [git.md](../git.md) states the stance ("nothing is reimplemented") without recording a comparison.
- **Watching `.git`.** Rejected for the reasons above.

## Consequences

- The arguments the editor passes and the output formats it parses (`git/GitParse.cpp`) are compiled in. The parsers are the validation boundary for git's output and have tests.
- A change made by a git run outside the editor shows when the window is next activated, not at once.
- Line endings are not differences: text is compared after CRLF and LF are made the same.

## Open question

The panel, the operations it offers, and the parsers are C++, about 1,700 lines. Under [0001](0001-bodyless-front-end.md) that logic could sit in a script behind a protocol, as completion does. Whether source control is a deliberate built-in, like the terminal, has not been stated. Finding B2, question 2.

## Sources

[git.md](../git.md).
