# 0019: A tab change reloads the project only when no folder is scoped

- **Status:** accepted
- **Date:** 2026-11-19
- **Modules:** `app/MainWindow`, `project/ProjectController`

## Context

Every change of the current tab reloaded the project. The reload reads and merges every `.crlf` file on the pool, and then, on the UI thread, replaces the watcher's paths, regroups the explorer, rebuilds the project menus, and schedules a trust pin, which walks the pinned script folders and hashes them.

The reason was sound for one case. With no folder scoped, the project is found by walking up from the file in front, so a different tab can mean a different project. With a folder scoped, the search starts at that folder and the tab has no say in the answer.

## Decision

A tab change reloads the project only when the explorer has no folder scoped. With a folder scoped, the project is reloaded by what can change it: the scoped folder changing, a settings file or a watched script changing on disk, a file being added to or removed from the project root, a save, and an edit made from the UI.

## Rationale

- With a folder scoped, the reload computed the same project every time. It was work on every tab switch for no change ([principles](../principles.md) rules 1 and 2).
- The file watcher already catches the events that can change the answer.
- The trust pin is checked again immediately before a process starts ([0009](0009-workspace-trust-outside-the-project.md)), so a script changed on disk is still caught without the per-tab pin.

## Alternatives rejected

- **Reloading and comparing, to skip the apply when nothing changed.** Still reads every settings file on each switch.
- **Dropping the reload entirely.** Breaks the unscoped case, where opening a file from another project must pick up that project's commands.

## Consequences

- A change the watcher misses is no longer picked up by switching tabs. Saving any file still reloads; so does the window's next settings-file event.
- A changed pinned script shows the trust bar when the next reload or launch reads the pin, not on the next tab switch.
- [crlf.md](../crlf.md#which-files-are-in-use) lists when the files are read, and was changed with this.

## Sources

[review/2026-11-findings.md](../review/2026-11-findings.md), finding M1.
