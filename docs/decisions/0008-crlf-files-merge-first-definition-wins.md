# 0008: A project is every `.crlf` file in its root, and the first definition wins

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from [crlf.md](../crlf.md) and `tests/ProjectTests.cpp`
- **Modules:** `project/`

## Context

A project's settings used to be one file named `.crlf`. A team needs a shared file in git and a personal one that is not. The agent also needed a folder in the project for its index, rules, and keys, and `.crlf` was the natural name for it; a folder cannot be created while a file holds the name.

## Decision

Every `<name>.crlf` file in the project root is a settings file. They are merged in file-name order, ignoring case, and the earlier file wins: lists of named entries are joined with the first definition of a name kept, `hide` is a union, `indent` and `icons` are blended field by field, and any other key is taken whole from the first file that has it. The application file applies alone where a folder has no settings, and is merged last when a workspace file sets `inherit`. The folder named `.crlf` holds data, not settings.

## Rationale

- File-name order does not depend on the file system, so the same file wins on every machine. `local.crlf` sorts before `workspace.crlf`, which is what makes a personal override work without a setting for it.
- A command's name is its menu label and its process name, so two of them cannot exist; one has to win, and "first" is the rule that needs no further explanation.
- A service or a switch is one decision. Blending `syntax` from two files would run a command neither file wrote.
- A workspace does not inherit the user's application file unless it asks, so a project behaves the same for everyone who opens it.

## Alternatives rejected

- **Later file wins.** Not recorded as considered. The tests state the chosen rule and the reason a personal file must sort first.
- **Always merging the application file.** Rejected: a project would change with what each user keeps there.

## Consequences

- A legacy file named exactly `.crlf` is renamed to `workspace.crlf` (or `legacy.crlf` when that is taken) the first time its project loads.
- Saving from the UI has to pick an owner: the first workspace file that has the key takes the new value and the later files lose the key.
- A workspace's own `application.crlf` is read after its other files even though the name sorts first, because it is the base they adjust.
- Every relative path in the merged result resolves against the project root, whichever file the entry came from.
- A file that is not JSON applies nothing, is named in the status bar, and stays watched so that fixing it reloads the project.

## Sources

[crlf.md](../crlf.md), "Which files are in use" and "Merging the files"; the case comments in `tests/ProjectTests.cpp`.
