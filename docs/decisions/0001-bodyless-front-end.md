# 0001: The editor is a front end; the logic lives in scripts

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from [principles.md](../principles.md) and [about.md](../../about.md)
- **Modules:** all; most directly `services/`, `agent/`, `project/`

## Context

Most IDEs carry their own language support, formatters, AI integration, and settings for each, and every user has different preferences about all of them. Building each preference in makes the application larger for everyone and still leaves most people wanting something else.

## Decision

CRLF is "bodyless": it provides the front end for IDE functions and a way to connect each one to a program outside the application, through a command line or a line-based protocol. The business logic (how completion behaves, which LLM is used, how code is formatted or checked) is a script the user can read, change, or replace. Starting scripts ship with the application.

## Rationale

- The user decides how each function behaves without the application growing a setting for it.
- The application stays small, because a feature's logic is not compiled in.
- A script can be changed and reloaded without rebuilding the editor.

## Alternatives rejected

- **Building each function in, with options.** This is what the IDEs CRLF replaces do. [about.md](../../about.md) names the result: platform bloat over time.

## Consequences

- A new IDE function is first a protocol and a panel, then a shipped script. If the logic is being written in C++, that is the signal to stop and ask whether it belongs in a script.
- Each protocol is a contract that has to be documented and kept stable: [diagnostics.md](../diagnostics.md), [autocomplete.md](../autocomplete.md), [agent.md](../agent.md), [commands.md](../commands.md).
- Running user-supplied programs needs a trust rule. See [0009](0009-workspace-trust-outside-the-project.md).
- Two features are built in on purpose: the terminal and source control ([0013](0013-source-control-runs-git.md)). Each drives a program that is already outside the editor, a shell and `git`.
- The JavaScript-specific part of definition navigation is compiled in today and is being replaced by a request to the completion script ([0021](0021-definitions-come-from-the-completion-script.md)).

## Sources

[principles.md](../principles.md) rules 3 and 4 and the definition of bodyless; [about.md](../../about.md).
