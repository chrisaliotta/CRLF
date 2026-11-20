# 0023: Several independent windows in one process

- **Status:** accepted
- **Date:** 2026-11-19
- **Modules:** `app/WindowManager`, `app/MainWindow`, `io/SessionStore`

## Context

The editor had one window, so one scoped folder, one project, and one agent at a time. That was how it began, not a choice ([0015](0015-session-and-single-instance.md)). Work on two projects, or on one project across two monitors, needs more than one window.

## Decision

One process holds any number of windows. Each window is independent: its own scoped folder, tabs, panels, orchestrator thread, autocomplete session, and agent. The same folder may be open in more than one window.

- **Shared by every window:** the language definitions, the themes, the installed icon themes, and the application-wide choices kept in the settings: theme, icon theme, line numbers, hex columns, Remember Unsaved Edits, the active application file, and workspace trust.
- **Per window, kept in the session file:** the scoped folder, the folder Save As opens in, the window's geometry, which panels are showing, and the tabs.
- **The same file in two windows** has two buffers. A save in one reaches the other through the file watcher: an unmodified tab reloads, and a modified one asks.
- **A launch from Explorer or the command line** still reaches the running process, and its files open in the window that was last in front.
- **Closing one window of several** removes it from the session, so it asks about unsaved changes. Closing the last window, or File > Exit, saves every window to the session and, with Remember Unsaved Edits on, asks nothing.
- **A window opens** from File > New Window (Ctrl+Shift+N), File > Open Folder in New Window, and Open in New Window on a folder in the Explorer.
- **`WindowManager` owns the windows** and everything shared. A `MainWindow` is given it in its constructor and asks it for the languages, the themes, and the application-wide choices. A change to one of those choices goes to the manager, which keeps it and tells every window.

## Rationale

- One process keeps the single-instance behavior that "Open with" depends on, and loads the language, theme, and icon files once.
- Independent windows need no change inside the features: after [0016](0016-one-folder-per-module.md) a window builds its own orchestrator and controllers, and no feature holds global state.
- Per-window state cannot live in one settings key, so it moves to the session, which already holds what a window had open.
- A window that is closed while others stay open will not come back at the next start. Asking about its unsaved text is the only point at which that text can be kept.

## Alternatives rejected

- **One process per window.** Each would load its own copy of everything, each would write the session file, and "Open with" would have to pick a process.
- **Shared documents,** where an edit in one window appears live in the other. It needs one document with two views, which the tab strip, the symbol index, and the session do not have. Not ruled out for later.

## Consequences

- Each window has its own orchestrator thread and pool. Two windows on one folder run two autocomplete sessions, two symbol indexes, and two agents with separate conversations. That is memory spent for independence.
- Trusting a folder in one window reaches another window on the same folder at its next project reload, not at once.
- A theme chosen in one window applies to all of them.
- The session file's format changes to a list of windows. A file in the old format is read as one window. The scoped folder, the Save As folder, and the panels showing used to be settings; the first window of the first run takes them from there, once.
- The session file is written whether or not Remember Unsaved Edits is on, because it is where a window's folder and panels are kept. Off, the windows are written without their tabs.
- The session is not written until every window of the last run has its tabs back. A snapshot taken earlier would replace the file with a part of itself.
- Exit stops at a window that keeps a tab open: one whose unsaved text the user chose not to discard, or one still writing a file. The windows before it have closed and are in the session.

## Sources

The answers given on 2026-11-19 to the questions in [review/2026-11-findings.md](../review/2026-11-findings.md) and [0015](0015-session-and-single-instance.md).
