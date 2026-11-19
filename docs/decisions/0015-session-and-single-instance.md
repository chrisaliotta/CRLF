# 0015: One instance per user, and unsaved edits survive exit

- **Status:** accepted; part of the rationale is not recorded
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

Not recorded, to be confirmed:

- **Why one instance per user, and not one per folder or several windows?** No document or comment says.
- **Why 30 seconds?**

## Alternatives rejected

None recorded.

## Consequences

- There is one window, so there is one scoped folder, one project, and one agent at a time. [todo.md](../../todo.md) items such as multiple agent chats are constrained by this.
- The application folder is not watched for changes, because the session file is rewritten there every 30 seconds ([crlf.md](../crlf.md)).
- The snapshot is built and written on the UI thread. Finding T4.
- Turning persistence off restores the save prompts on close and deletes the session file.

## Sources

README, Editing; comments in `app/MainWindow.cpp` and `io/SessionStore.cpp`.
