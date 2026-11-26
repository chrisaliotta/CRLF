# 0024: A window's shells belong to the window, and one can be shown in a tab

- **Status:** accepted
- **Date:** 2026-11-20
- **Modules:** `terminal/`, `workspace/TabWorkspace`, `app/MainWindow`, `agent/AgentHost`, `services/CommandController`

## Context

`TerminalPanel` owned every shell: the pseudoconsole, the view, and the name. A shell could therefore only be shown in the strip under the editor, and the agent and `${terminal}` reached "the terminal" by asking the panel which session was on screen. The request was to load a terminal in the main tab area ([todo.md](../../todo.md), UI item 11), and for the agent to work in the terminal the user is using, wherever that terminal is shown.

## Decision

`terminal/TerminalSessions` owns the shells of one window. It starts, restarts, renames, and ends them, gives each an id, and knows which one is current: the shell whose view last had the keyboard, or the newest when none has had it.

- **A shell is shown by a `TerminalView`,** and the view is what moves. The Terminal panel docks views; the tab strip shows a view as a tool page, beside Processes and Diff. Move to Tab and Move to Panel hand the same view from one to the other, so the shell keeps running and keeps its scrollback and name.
- **View > New Terminal Tab** (Ctrl+Shift+`) opens a shell in a tab. View > Terminal still shows the panel, and opens a shell there when none is docked.
- **Closing a terminal tab ends its shell.** Moving the last docked shell to a tab hides the panel.
- **Terminal tabs are not in the session file.** They do not come back at the next start.
- **`AgentHost` and `CommandController` are given `TerminalSessions`,** not the panel. `${terminal}` is the current shell's text.
- **`MainWindow` carries a view between the panel and the tabs,** so `TabWorkspace` does not know `TerminalSessions` and neither widget knows the other.

## Rationale

- The user chose this shape on 2026-11-20: each shell is its own tab, and a shell can move between the panel and a tab while it keeps running.
- A shell that outlives the widget showing it cannot be owned by that widget. One owner also gives the agent one place to ask, whichever widget shows the shell.
- "On screen" stopped being a usable meaning of "the terminal" once two shells can be on screen at once, one docked and one in a tab. The shell that last had the keyboard is the one the user is working in.
- A shell cannot be started again where it left off, so a restored terminal tab would be a different shell under the old name.

## Alternatives rejected

- **One Terminal tab holding the whole panel,** with its session list, moved up from the strip like the Processes tab. Offered and not chosen.
- **Tabs for new shells only,** with docked shells staying docked. Offered and not chosen.

## Consequences

- `TabWorkspace` has a third kind of tool page. Code that walks the documents (`captureSession`, `closeAllDocuments`, the pin order) is unaffected because tool pages sit after the documents; code that takes "the current page" must still allow for a page that is not a document.
- `TerminalSessions` holds each view by pointer but does not own the widget. A view is deleted by `close`, or with the panel or the tab strip that holds it when the window goes. `MainWindow` disconnects from `TerminalSessions` before it deletes the tabs, because a view gives up the keyboard as it is destroyed.
- `MainWindow` has a member that is not a widget, an action, or a feature controller: the shells are per-window state with no controller of their own, and this class is that owner.
- A window that closes with terminal tabs open ends those shells without asking.

## Sources

The plan agreed on 2026-11-20 and the answers given to its two questions that day.
