# 0011: Completion is one long-lived script speaking JSON lines; the script speaks LSP

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from [autocomplete.md](../autocomplete.md)
- **Modules:** `services/CompletionSession`, `services/CompletionController`, `process/JsonLineProcess`, `scripts/autocomplete.py`

## Context

Language servers such as `clangd` spend their time building an index. Starting one per keystroke, the way a syntax check starts, would never answer in time.

## Decision

The `autocomplete` key names a command that stays running for the project. The editor writes one JSON object per line (`open`, `completion`, `signature`, `resolve`) and reads one per line. `scripts/autocomplete.py` is the only place that speaks the Language Server Protocol.

## Rationale

- The editor's side stays small and the same for every language: a popup, a request, a reply.
- Adding a language is one entry in the script's provider list. The popup, the document, and the orchestrator do not change.
- A user who wants completion to behave differently, including AI completion, replaces the script ([0001](0001-bodyless-front-end.md)).
- Each request carries the buffer, so unsaved edits are completed.

## Alternatives rejected

- **An LSP client in the editor.** The editor would hold the protocol and each server's differences, which is the logic rule 3 keeps out.
- **One process per request, like `syntax`.** Too slow for a server that indexes.

## Consequences

- A reply is matched by id and document revision and dropped when either is older. Lists, signatures, and documentation count their own ids.
- A file inside a WSL distro is sent as its Linux path, and the session maps the reply back to the editor's path.
- The session reports a state per file, which is what the status bar shows; a file the script calls unsupported is not asked about again.
- `JsonLineProcess` is shared with the agent: standard output is the protocol and standard error is the Processes log.
- Go-to-definition is not part of this protocol today. The findings (B1) ask whether it should be.

## Sources

[autocomplete.md](../autocomplete.md).
