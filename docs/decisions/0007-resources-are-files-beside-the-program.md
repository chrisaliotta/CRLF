# 0007: Languages, themes, icons, and fonts are files beside the program

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from the README
- **Modules:** `syntax/`, `explorer/FileIconTheme`, `io/ProgramPaths`, `CMakeLists.txt`, `packaging/`

## Context

A language definition, a theme, or an icon theme is data a user may want to add or change. Compiled into the executable as a Qt resource, changing one means rebuilding the application.

## Decision

Language definitions (`styles`), themes, file-icon themes, and fonts are read from folders next to the program: beside `CRLF.exe` in a development build, and one level above `bin` in an installed copy. CMake copies them from `resources/` after each build, and the installer ships the same copies. A file whose `name` matches one already loaded replaces it; any other is added to its menu.

## Rationale

- Dropping a JSON file in a folder and restarting is the whole procedure for adding a language or theme, which is the bodyless rule applied to appearance and syntax ([0001](0001-bodyless-front-end.md)).
- Bundling the Ubuntu fonts makes the window look the same on machines that do not have them.
- Keeping the folders outside `bin` lets an upgrade replace the program and leave them in place.

## Alternatives rejected

None recorded.

## Consequences

- `programDirectory()` in `io/ProgramPaths.h` is the one function that knows where those folders are. Nothing else builds the path.
- A shipped definition is changed under `resources/` and rebuilt; editing the copy beside the program is overwritten by the next build.
- An upgrade refreshes the files that share a shipped name, so a user's edit to a shipped file is lost on upgrade. A user's own file under a different name is kept.
- These files are read at startup on the UI thread. The findings (M2) record what that costs.
- The application icon and the `.qrc` images are still compiled in; they are not meant to be changed.

## Sources

README, "Adding a language or theme"; comments in `CMakeLists.txt`.
