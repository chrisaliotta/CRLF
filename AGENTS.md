# Working on CRLF

CRLF is a native Windows text editor and IDE front end in C++17 and Qt 6 Widgets. Read this file first, then the three documents under "Read before changing code". Everything here points at `docs/`; nothing is restated.

## Read before changing code

1. [docs/principles.md](docs/principles.md): the five rules and the definition of "bodyless". Every change keeps them.
2. [docs/architecture.md](docs/architecture.md): which folder owns what, which module may include which, and the shape of a feature.
3. [docs/decisions/README.md](docs/decisions/README.md): the index of decisions. Open the records for the modules you are about to touch.

Then the document for the feature, from [docs/README.md](docs/README.md).

## The rules in one line each

1. Nothing blocks the UI thread. Work goes through `ProcessOrchestrator::submit`. See [docs/processes.md](docs/processes.md).
2. Start fast, use little memory. Do not add work to startup or to a tab switch.
3. The editor is the front end. Logic that decides how a feature behaves belongs in a script behind a protocol, not in C++.
4. Ship a starting script; let the user replace it.
5. One folder per module, includes point downward, `MainWindow` holds no feature state.

## How code is written here

- SOLID and DRY where they pay. Do not add an interface for one implementation; a hard dependency on a concrete class is fine.
- Happy path only. Validate input once, where it enters (a file, a script's output, a protocol message, a write), and nowhere below. No null checks on objects that always exist, no fallback branches for cases that cannot happen. See [decision 0017](docs/decisions/0017-validate-at-the-boundary.md).
- Search before writing a helper: `io/PathCompare.h`, `io/NamePattern.h`, `process/UiPost.h`, and the key function on each process runner already exist.
- Comments say why, in plain sentences. Do not comment what the code plainly does.
- Do not add a member to `MainWindow` that is not a widget, an action, or a controller.
- There can be several windows. What every window shares belongs to `WindowManager`; a window does not reach into another window, and per-window state goes in the session file, not the settings.

## Tests

A test confirms one behavior the application is meant to have. The file opens with what the suite confirms and why it exists, and each case says what would go wrong without it; `tests/ProjectTests.cpp` is the model. Do not write tests to raise coverage or to pin an implementation detail.

## Build and test

Qt 6.11.1 MinGW 64-bit, CMake, and Ninja, as installed by the Qt installer:

```powershell
$env:PATH = 'C:\Qt\Tools\CMake_64\bin;C:\Qt\Tools\Ninja;C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.11.1\mingw_64\bin;' + $env:PATH
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.11.1/mingw_64
cmake --build build
ctest --test-dir build --output-on-failure
```

`GitClientTests` needs `git` on `PATH`. `AgentSessionTests` and `ReferenceAgentTests` need `python`. A change is not done until the build succeeds and every suite passes.

`CodeEditor`, `MainWindow`, and `WindowManager` have no automated tests, and `TabWorkspaceTests` covers only open, save, and close. A change to them is checked by running the application, and the summary of the change says what was and was not exercised.

## Keeping the documents true

In the same commit as the code:

- Behavior changed: update the feature document that describes it.
- A file moved or a class was renamed: fix every document that names it. `rg` the old name under `docs/`, `README.md`, and `.crlf/rules/`.
- A module was added, an include crossed a boundary in the architecture diagram, a protocol changed, or a recorded decision was reversed: add a record under `docs/decisions/` from [the template](docs/decisions/template.md) and add it to the index. An accepted record is superseded, not rewritten.
- You do not know why something is the way it is and no record says: ask. Do not write a reason into a record that nobody gave.

## Backlog

[docs/review/2026-11-findings.md](docs/review/2026-11-findings.md) lists what the last review left open, with sizes. [todo.md](todo.md) lists planned features.
