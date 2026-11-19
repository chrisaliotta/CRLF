# 0010: A syntax check is a script that reads the buffer and writes JSON

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from [diagnostics.md](../diagnostics.md)
- **Modules:** `services/SyntaxRunner`, `services/SyntaxController`, `editor/Diagnostic`

## Context

Marking errors in the editor needs a compiler or a linter for each language. The project already ran external tools from `.crlf` files as menu commands.

## Decision

The `syntax` key names a command. The editor runs it once per editor after the buffer has been still for 500 ms, writes the buffer to its standard input, and reads a JSON array of `{line, column, endLine, endColumn, severity, message}` from its standard output. Exit 0 with an array is the result; anything else leaves the current marks alone and reports on the status bar.

## Rationale

- The editor does not grow a parser or a language server. The script owns clang, eslint, or anything else.
- Standard input is the buffer, so unsaved edits are what get checked. A tool that opened `${file}` would check the saved copy.
- Messages contain colons, so a `file:line:col: message` format breaks. JSON is already parsed for the `.crlf` files.
- A stale column is worse than a brief gap: an edit clears the marks at once, and a result is applied only if the document revision still matches.

## Alternatives rejected

- **A menu command with `"output": "editor"`.** That replaces the buffer. `CommandRunner` is one long-lived process per command name with a log; a check is one short process per editor whose output is data. Folding them together would mix a side channel with command logs.
- **A parser or a language server inside the editor.** The first goal in [diagnostics.md](../diagnostics.md) rules it out: the script owns the tool, the editor owns the contract and the drawing.

## Consequences

- `diagnosticsFromJson` is the one place a check's output is validated.
- Tools that exit nonzero to mean "found problems" are the script's concern; `scripts/syntax.sh` exits 0 after writing the array.
- The check is gated by workspace trust ([0009](0009-workspace-trust-outside-the-project.md)).
- A check costs one process start per pause in typing. That is acceptable for a compiler front end and too slow for completion, which is why completion is a session.

## Sources

[diagnostics.md](../diagnostics.md).
