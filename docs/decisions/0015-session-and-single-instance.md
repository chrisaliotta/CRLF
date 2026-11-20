# 0015: One instance per user, and unsaved edits survive exit

- **Status:** accepted; "one window" is superseded by [0023](0023-several-windows.md)
- **Date:** backfilled 2026-11-19 from the README and code comments
- **Modules:** `app/SingleInstance`, `io/SessionStore`, `workspace/TabWorkspace`, `app/MainWindow`

## Context

The editor is meant as a replacement for Notepad and Notepad++, so it is opened from Explorer on single files as well as on folders.

## Decision

- One instance runs per user. Opening a file from Explorer, or passing paths on the command line, forwards them to the window that is already running.
- Session persistence is on by default. Open tabs, pins, cursor positions, and the text of unsaved buffers are written to `session.json` in the application folder every 30 seconds and on exit, and restored on the next start. With it on, closing the window asks nothing.

## Rationale

Recorded:

- The 30-second snapshot exists so unsaved edits survive crashes and power loss, not only a clean exit (comment in `MainWindow`).
- With persistence on, exit loses nothing, so no save prompts are needed (comment in `MainWindow::closeEvent`).
- The file is written with `QSaveFile`, which writes a temporary file and renames it, so a crash during a save cannot corrupt the previous snapshot (comment in `SessionStore::save`).
- Only modified tabs carry their text; clean tabs reload from disk on restore.

Answered 2026-11-19:

- **One window was not a deliberate choice.** It is how the editor began. Several windows, on different folders and on the same one, are wanted; [0023](0023-several-windows.md) is that decision. One process per user stays, so that a file opened from Explorer reaches the running editor.
- **30 seconds was a default,** not a measured trade. It can be changed without a new record.

## Alternatives rejected

None recorded.

## Consequences

- There was one window, so one scoped folder, one project, and one agent at a time. Since [0023](0023-several-windows.md) each window has its own.
- The application folder is not watched for changes, because the session file is rewritten there every 30 seconds ([crlf.md](../crlf.md)).
- The snapshot is built and written on the UI thread. Finding T4.
- Turning persistence off restores the save prompts on close. The session file stays and holds each window without its tabs ([0023](0023-several-windows.md)).

## Sources

README, Editing; comments in `app/MainWindow.cpp` and `io/SessionStore.cpp`.
