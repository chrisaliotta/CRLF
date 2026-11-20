# 0003: C++ and Qt Widgets, not a browser shell

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from [about.md](../../about.md)
- **Modules:** all

## Context

The project began as a replacement for Notepad and Notepad++ that could be opened for quick work. The editors built on VS Code were too slow to start and used too much memory for that. Most of them are built on Electron, which wraps a browser.

## Decision

CRLF is a native C++ application on Qt 6 Widgets. The editor is a `QPlainTextEdit` subclass; panels are widgets; there is no web view and no embedded script engine for the UI.

## Rationale

- A browser runtime is an abstraction the editor does not need, and it sets a floor on memory and startup time that a native widget application does not have.
- Qt is mature and runs on the other desktop platforms, so the choice does not close off a port.
- [about.md](../../about.md) states the aim: an IDE with the footprint of a lean text editor.

## Alternatives rejected

- **Electron or another browser-based shell.** Rejected for memory use and startup time.

## Consequences

- Rule 2 in [principles.md](../principles.md) (load quickly, use little memory) is a design constraint on every feature, not an optimization pass. The places where code was shaped by it are listed in [architecture.md](../architecture.md#readability-and-performance).
- UI extension cannot be "a web page". The planned route is libraries; see [0018](0018-plugins-as-libraries.md).
- The code uses Win32 directly in a few places (the custom title bar, job objects, ConPTY, the folder watch). Each is behind `#ifdef Q_OS_WIN` with a stub, but only Windows is built and tested today.
- There is no startup or memory figure to stay under, by choice (decided 2026-11-19). Rule 2 is a principle each change is judged against, not a number a test checks. A change that adds work to startup, to a tab switch, or to a cursor move is expected to say so.

## Sources

[about.md](../../about.md); [principles.md](../principles.md) rule 2.
