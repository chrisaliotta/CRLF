# Code review findings, November 2026

A review of the C++ sources against the five rules in [principles.md](../principles.md), the SOLID and DRY practices the project asks for, and the happy-path rule (validate at the boundary, no guards below it). It was written before the refactor that followed it, so file paths are the ones in use at commit `fcbc8e5`. [architecture.md](../architecture.md) has the layout that came out of it.

## Scope

Read in full: `main.cpp`, `MainWindow`, `TabWorkspace`, `ExplorerPanel`, `ExplorerModel`, `FolderWatch`, `FileIconTheme`, `ProcessOrchestrator`, `ProcessLaunch`, `JsonLineProcess`, `CommandRunner`, `SyntaxRunner`, `CompletionSession`, `AgentSession`, `AgentTerminals`, `AgentHost`, `AgentController`, `GitClient`, `SourceControl`, `ProjectTrustGate`, `ConPtySession`, `TerminalPanel`, `CodeEditor`, `SymbolIndex`, `Highlighter`, `LanguageRegistry`, `ProjectCommands`, `DocumentFile`, `SessionStore`, `WslPath`, `FileOperations`, `NamePattern`, `GitDiscovery`, and `ExplorerModelTests`.

Searched, not read line by line (includes, declarations, and every file, process, thread, and settings call): `AgentPanel`, `SourceControlPanel`, `DiffView`, `TerminalView`, `ProcessesPanel`, `OutputPanel`, `ProblemsPanel`, `BottomPanel`, `TemplateDialog`, `FindBar`, `TitleBar`, `DocumentTabBar`, `SingleInstance`, `OpenWith`, `TrustBar`, `HexView`, `CompletionPopup`, `Gutter`, `FoldController`, `ExternalLookup`, `ImportAliases` (its entry point was read), `TailwindNames`, `SymbolScanner`, `LanguageDefinition`, `Theme`, `GitParse`, `LineDiff`, `AcpTypes`, `JsonRpc`, `AgentPolicy`, `ProjectTrust`, `ProjectMerge`, `WorkspaceSeed`, `CommandVariables`, and the other test files. A finding inside one of these that only a full read would show is not in this document.

The Python and shell scripts under `scripts/` were not reviewed.

Baseline before any change: the Debug build succeeds and all seven `ctest` suites pass.

After the refactor: the Debug build succeeds, the eight suites pass (the seven, and `IoTests`), and the application starts and stays up with the session restored. The refactored `MainWindow`, `TabWorkspace`, `CodeEditor`, and the new controllers were not exercised by hand: no menu was opened, no file saved, no command run, no agent started. They have no automated tests, so that check is still to be done before this is released.

## How to read a finding

Each finding has an id, the rule it breaks, and a size: **S** is under an hour, **M** is up to half a day, **L** is a day or more. The last column says what the refactor did with it: **Fixed**, **Open** (left for a later change, with the reason), or **Question** (a product decision that is yours).

## Summary

The lower modules are in good shape. `agent/`, `git/`, `syntax/`, `hex/`, and most of `io/` are small, have one job each, and the tests that exist say what they confirm and why. The threading design in [processes.md](../processes.md) is sound and is followed by every feature that starts a child process.

The drift is in three places:

1. `app/` is one flat folder of 37 classes for six unrelated features, and `MainWindow` (2,190 lines) holds the state of most of them.
2. The UI thread rule is followed for processes and broken for plain file work. Saving a document, every explorer file operation, the session snapshot, and one path inside Ctrl+hover all touch the disk on the UI thread.
3. The same ten or so lines are written out again in each place that needs them: posting a result back to the UI thread, comparing two paths, building a process key, owning a `QProcess`.

## Rule 1: nothing blocks the UI thread

| Id | Finding | Size | Outcome |
| --- | --- | --- | --- |
| T1 | `MainWindow::applyProject` hands the command list to `CommandRunner` with `Qt::BlockingQueuedConnection` (`app/MainWindow.cpp:2046`). The UI thread waits for the orchestrator thread, which also runs `ProcessLane::Thread` work: `WslPath::home` waits up to 20 seconds on `wsl.exe` and `WslPath::distros` up to 8. A project reload during either freezes the window for that long. A queued call keeps the order, because the launch that needs the list is queued behind it on the same thread | S | Fixed |
| T2 | Saving runs on the UI thread. `TabWorkspace::writePage` calls `DocumentFile::save`, and `setCurrentHexMode` calls `loadBytes`. On a WSL share or a network drive the window stalls for the length of the write | M | Fixed ([decision 0022](../decisions/0022-save-runs-off-the-ui-thread.md)). The text is taken on the UI thread and written on the pool; the tab stays modified until the write lands. `TabWorkspaceTests` covers it |
| T3 | Every explorer file operation runs on the UI thread: `FileOperations::copy` (a recursive folder copy), `move`, and `remove` from `ExplorerPanel::paste`, `confirmAndMove`, and `deletePath`; `QDir::mkdir` and `QFile::open` in `insertNewEntry`; `QDir::removeRecursively` in `ExplorerModel::remove`; `QFile::rename` in `ExplorerModel::setData`; and `QFileInfo::isDir` in `ExplorerModel::index(path)`, `ExplorerTree::dropEvent`, and `confirmAndMove` | L | Open. Each operation becomes a submit with a result, and the inline rename row depends on the file existing before the editor opens. This is the largest remaining break of rule 1 |
| T4 | The session snapshot runs on the UI thread every 30 seconds: `MainWindow::persistSession` builds the JSON for every modified buffer and writes it (`io/SessionStore.cpp:18`). Reading the buffers has to stay there; building and writing the file does not | M | Open. It is now `WindowManager::saveSession`, for every window, and it also runs when a window opens or closes. A snapshot still on the pool when the window closes can finish after the closing one and replace it with older text. It needs an ordering rule before it moves |
| T5 | Ctrl+hover can read the disk. `SymbolIndex::find` reaches `aliasesFor`, which calls `importAliasesFor` on the UI thread (`editor/SymbolIndex.cpp:451`). That lists directories and parses every `tsconfig*.json` and `vite.config.*` from the file's folder to the project root. It is cached per directory, so it happens on the first hover in each folder. [navigation.md](../navigation.md) states that hover may only read memory | M | Open. The aliases can be read by the same pool task that scans the buffer; decided together with B1 |
| T6 | `WslPath::toWindows` expands `~` by calling `home()`, which starts `wsl.exe` and waits up to 20 seconds, so a function that looks like string handling can block. No caller passes `~` today: `MainWindow::offerWslPath` expands it first, and the other two callers pass absolute paths | S | Fixed. `toWindows` takes an absolute Linux path and no longer starts a process |
| T7 | `MainWindow::writePayload` writes the `${buffer}` and `${terminal}` files on the UI thread, because `CommandRunner::requestLaunch` asks its providers there | S | Open. The provider has to read the editor on the UI thread; the write can follow on the orchestrator thread |
| T8 | `ConPtySession::release` joins the reader thread and waits up to 200 ms for the shell on the UI thread, and `writeInput` is a blocking `WriteFile` to a pipe. `FolderWatch::stop` waits in `GetOverlappedResult` for a cancelled read | M | Open. Short in practice; a shell that does not read its input would stall typing |
| T9 | `TabWorkspace` stats files on the UI thread: `QFileInfo::exists` twice in the file watcher's handler and `lastModified` twice in `acceptExternalReload` | S | Fixed with T2. The file's time is read on the pool with its text. `QFileSystemWatcher::addPath` still runs on the UI thread |

Confirmed as following the rule: every `WslPath::run` caller is on the orchestrator thread; `ProjectTrustGate::allows` only reads under its mutex; `FileOperations::revealInFileExplorer` uses `startDetached` and does not wait. It is the one child process not started through `ProcessLaunch`, which is correct for a program the editor does not own, and [processes.md](../processes.md) now says so.

## Rule 2: load quickly, use little memory

| Id | Finding | Size | Outcome |
| --- | --- | --- | --- |
| M1 | A tab change reloads the whole project. `currentChanged` calls `reloadCommands` (`app/MainWindow.cpp:1117`), which reads and merges every `.crlf` file on the pool, then on the UI thread replaces the watcher paths, regroups the explorer, rebuilds the project menus, and schedules a trust pin (a directory walk and file hashes). The project is found from the active file only when no folder is scoped, so with a folder open every tab switch does this for the same answer | S | Fixed. A tab change reloads only when no folder is scoped ([decision 0019](../decisions/0019-a-tab-change-reloads-the-project-only-without-a-folder.md)) |
| M2 | `FileIconTheme::loadInstalled` parses every installed icon theme in `MainWindow`'s member initializers, before the window exists. `material.json` is 571 KB; only one theme is shown. `loadThemes`, the `LanguageRegistry` constructor, and `loadBundledFonts` read the program folder the same way | M | Open. There is no startup budget, by choice ([decision 0003](../decisions/0003-qt-widgets-not-a-browser.md)), so this is done when startup is felt to be slow. The chosen theme could load first and the rest when the menu or the Templates dialog opens |
| M3 | `MainWindow` constructs every feature at startup whether or not the project uses it: the agent panel, host, and controller; source control and its panel; the terminal, Output, and Problems panels; and five process clients | M | Open, on the same terms as M2. The controllers extracted in this refactor are what makes building one on first use possible |
| M4 | `ExplorerModel::find` walks the whole tree and calls `QDir::cleanPath` on both sides of every comparison (`app/ExplorerModel.cpp:822`). It runs for each changed folder, each finished listing, and each listed folder in `refreshListed`, so a burst of changes costs listed folders times nodes. This is the structural cause of the laggy explorer refresh in [todo.md](../../todo.md) | M | Fixed. The path is cleaned once and looked up by walking one name per folder level ([decision 0020](../decisions/0020-explorer-finds-a-path-by-walking-it.md)). Not measured on a large folder; M5 is the next place to look if the explorer still lags |
| M5 | Every `submit`, start, log line, and finish publishes the full live and recent record lists, with their logs, to the UI thread, where `MainWindow` copies both and refreshes the autocomplete status. A folder refresh of 50 directories is over 100 of these | M | Open. Publishing can be coalesced to one per event-loop pass; left until M4 is measured in use |
| M6 | `SymbolIndex::rebuild` regenerates the whole name map after every scan result. Already recorded in [navigation.md](../navigation.md) as a known limit | M | Open, as documented |
| M7 | `fileSaved` also calls `reloadCommands`. A saved `.crlf` file is already caught by the project watcher | S | Open. Saving a first file into an unscoped folder is the one case that needs it; narrow it with a test |

## Rules 3 and 4: bodyless, bring your own batteries

Autocomplete, syntax checks, the agent, and menu commands follow the rule: the editor draws, a script decides, and they talk over a documented protocol. These do not:

| Id | Finding | Size | Outcome |
| --- | --- | --- | --- |
| B1 | Definition navigation for the JavaScript ecosystem is compiled in: `editor/ExternalLookup.cpp` (605 lines: `package.json` `exports` conditions, `@types`, pnpm layouts), `editor/ImportAliases.cpp` (296 lines: `tsconfig` `paths`, Vite aliases), `editor/TailwindNames.cpp` (89 lines), and about 150 lines of `CodeEditor.cpp` (`attributeAt`, `linkKeyFor`, `looksLikeTypeName`) that know `clsx`, `cn`, `cva`, `twMerge`, `@apply`, `@extend`, and Sass variables. `SymbolIndex::indexedModule` hard-codes eight TypeScript extensions. A language server already answers go-to-definition, and the autocomplete script already runs one | L | Staged ([decision 0021](../decisions/0021-definitions-come-from-the-completion-script.md)). Ctrl+click asks the completion script; the built-in code is the fallback and is removed once the script covers it. The request is in place and tested. The shipped script has no TypeScript or stylesheet provider yet, so those files still use the built-in code |
| B2 | Source control is compiled in: `GitClient`, `GitParse`, `GitDiscovery`, `SourceControl`, and `SourceControlPanel` are about 1,700 lines that know git's arguments and output formats. [git.md](../git.md) states that everything runs the `git` program and nothing is reimplemented, so the logic of git itself is outside the editor; which operations are offered and how git's output is read are inside it | L | Not a fault. Source control is built in on purpose, like the terminal ([decision 0013](../decisions/0013-source-control-runs-git.md)) |
| B3 | `syntax/LanguageRegistry.cpp` hard-codes fence aliases (`c++`, `csharp`, `python3`), and `SymbolIndex` and `GitDiscovery` each hard-code skipping `node_modules`. Both belong in the language JSON and the `hide` list | S | Open, after B1 |

## Rule 5: modular, with an orchestrator

| Id | Finding | Size | Outcome |
| --- | --- | --- | --- |
| S1 | `app/` holds 37 classes for the window, the explorer, process infrastructure, the agent, source control, and the terminal | M | Fixed. See [architecture.md](../architecture.md) |
| S2 | `editor/CodeEditor.cpp` and `editor/SymbolIndex.cpp` include `app/ProcessOrchestrator.h`: a lower module reaching into the top one | S | Fixed. The orchestrator is in `process/`, below `editor/` |
| S3 | `syntax/Highlighter.cpp` includes `editor/BlockData.h` while `editor/` includes `syntax/`: a cycle. The highlighter is the only writer of that data | S | Fixed. `BlockData.h` is in `syntax/` |
| S4 | `io/ProjectCommands.h` includes `agent/AgentPolicy.h` for `AgentPermissions`, so the settings reader depends on the agent module, and `ProjectTests` has to compile `AgentPolicy.cpp` | S | Fixed. The permission types are in `agent/AgentPermissions.h`, a header with no code behind it, and `agent/` is below `project/` |
| S5 | `editor/CodeEditor.cpp` includes `git/LineDiff.h`. The line diff knows nothing about git; the Diff tab, the change bars, and the agent's write review all use it | S | Fixed. `LineDiff` is in `io/` |
| S6 | `git/GitDiscovery.cpp` includes `io/NamePattern.h` and `io/WslPath.h` | S | Not a fault: `io/` is the bottom layer and `git/` is above it. The include direction is now written down |
| S7 | `MainWindow` owns the state of six features: autocomplete (three request ids, `m_resolveData`, `m_fileStates`, command, directory), syntax (command, directory, `m_diagnosticKeys`), menu commands (running set, editor commands, command texts, and the project menu items), project loading and trust (watcher, two timers, generation, `m_trustProject`), icon themes (installed list, the project's composition), and git wiring. The agent already has the right shape in `AgentController` | L | Fixed. `CompletionController`, `SyntaxController`, `CommandController`, `ProjectController`, `IconThemes`, and `GitController` hold them. `MainWindow.cpp` went from 2,190 lines to about 1,200, of which the menus and the window frame are half; the style sheet is `app/ChromeStyle.cpp` |
| S8 | `MainWindow::cancelProcess` and `reloadProcess` route by parsing key strings (`key.mid(7)`, `key.mid(8)`), and `canReload` repeats the list. A new process kind has to be added in three places in a class that does not own it | M | Fixed. Each feature registers its key prefix with `ProcessRouter` |
| S9 | `TabWorkspace` forwards `processCancelRequested`, `processReloadRequested`, and `processServicesRestartRequested` from the Processes page, which is there only because the page is shown as a tab | S | Open. The page could be handed to the tab strip as a widget; left because it touches tab ordering, which has no test |
| S10 | `io/ProjectCommands.h` is the header ten files include, and it holds every settings struct, the file discovery, and the saving. Its name describes one of its nine keys | M | Fixed in part. It moved to `project/`; renaming it to `Project.h` and splitting types from reading is left, because it is a rename across the tests with no change in behavior |
| S11 | `programDirectory()` is declared in `syntax/LanguageRegistry.h` and used by `main.cpp`, `MainWindow`, and `FileIconTheme` | S | Fixed. It is in `io/ProgramPaths.h` |
| S12 | `Types.h` at the root mixes syntax enums with `Session` and `SessionTab`, which only `SessionStore` and `TabWorkspace` use | S | Fixed. The session types are in `io/SessionStore.h`, the syntax types in `syntax/SyntaxTypes.h`, and `Types.h` is gone |
| S13 | `CMakeLists.txt` lists each test's sources by hand, so `GitClientTests` names `ProcessLaunch.cpp` and `ProcessOrchestrator.cpp`, and a moved file has to be edited in up to five lists | S | Fixed. One library per module |

## DRY

| Id | Finding | Size | Outcome |
| --- | --- | --- | --- |
| D1 | Posting a pool result to the UI thread is written out 17 times: take `QCoreApplication::instance()`, check it, `invokeMethod` with a queued lambda, check a `QPointer`. `TabWorkspace` has four, `SymbolIndex` and `SourceControl` and `AgentHost` three each | S | Fixed. `postToUi(owner, fn)` in `process/UiPost.h`. The five pool tasks `MainWindow` started posted to the window itself; they use it too |
| D2 | Five classes own a `QProcess` with a `ProcessLaunch` and repeat the same parts: taking the record's token, ignoring `FailedToStart` while `retrying()`, choosing UTF-8 or the local code page by `distro().isEmpty()` (five times), `stopTree` then `kill`, and detaching a process that is still running in the destructor | M | Open. One `ChildProcess` class would hold it. Left because `CommandRunner`, `SyntaxRunner`, and `CompletionSession` have no tests, and the restart and replace rules differ in each |
| D3 | Process keys are built wherever they are needed: `syntax:%1` in 12 places and `command:%1` in 13, across `MainWindow` and the runners | S | Fixed. Each runner has one function that names its key |
| D4 | Path comparison has four private copies: `samePath` in `ExplorerPanel` and in `ExplorerModel`, `normalizedPath` in `TabWorkspace` and in `SymbolIndex`. "Is this path inside that folder" is written out in `ExplorerPanel` (three times), `SourceControl::repositoryFor`, `SymbolIndex::insideProject`, `ImportAliases`, and `ExplorerModel::groupAppliesTo` | S | Fixed. `io/PathCompare.h` has `absolutePath`, `samePath`, and `pathInside`. The copies wrote "inside" as the folder plus a slash, which never matches under a drive root; the shared function handles it. `AgentPolicy::inside` keeps its own rule, because it resolves a relative path against the session's folder first |
| D5 | The owner label "title — path" is built in five places: `MainWindow::workOwner`, and four in `TabWorkspace` | S | Fixed. `TabWorkspace::ownerFor` |
| D6 | `TabWorkspace` finds a page by path with the same loop nine times, repeats the for-each-editor loop eight times beside an `editors()` function, and has open-or-focus twice (`openFile`, `revealDefinition`). "Close the tab, and open an untitled one if none is left" is in five places across `TabWorkspace` and `MainWindow` | M | Fixed |
| D7 | `ExplorerModel` builds a virtual-folder node in two places, moves a row between parents in two, and sorts files into group buckets in two | S | Fixed |
| D8 | `CodeEditor` restarts highlighting with the same five lines in three functions and clears diagnostics in two | S | Fixed |
| D9 | `MainWindow::closeEvent` repeats its stop sequence in both branches; the same four lines guard four pairs of toggles against re-entry | S | Fixed |
| D10 | The path of `wsl.exe` is a constant in `ProcessLaunch.cpp`, `WslPath.cpp`, and `TerminalPanel.cpp` | S | Fixed. `WslPath::executable()` |
| D11 | Turning a cursor's selection into text with newlines is in `MainWindow`, `AgentController`, and `AgentHost`; stripping `\r` from a buffer before sending it is in eight places | S | Fixed. `CodeEditor::selectedTextPlain` and `CodeEditor::bufferText` |
| D12 | "Does this pattern have a wildcard" is in `NamePattern`, `FileIconTheme`, and twice in `ExplorerPanel` | S | Fixed. `isWildcard` in `io/NamePattern.h` |
| D13 | `SymbolIndex` converts a scan into a slice in three places | S | Fixed |

## Guards and fallbacks

| Id | Finding | Size | Outcome |
| --- | --- | --- | --- |
| G1 | `m_orchestrator != nullptr` is checked 20 times in `CommandRunner`, `SyntaxRunner`, `JsonLineProcess`, `CodeEditor`, and `SymbolIndex`. The orchestrator is set once, before anything runs, in the application and in every test | S | Fixed in `SymbolIndex` and `TabWorkspace`, which now take the orchestrator in their constructors. Not a guard in `CodeEditor`: the two sides of the Diff tab are editors with no orchestrator, and the header now says so. Open in the three process clients, with D2 |
| G2 | Pool tasks check `QCoreApplication::instance()` for null 8 times. The orchestrator waits for its pool before the application object goes | S | Fixed, by D1 |
| G3 | `CodeEditor` checks `m_completionPopup != nullptr` six times; it is created in the constructor. `m_theme != nullptr` is checked in some paint paths and dereferenced unchecked in others | S | Fixed for the popup. The theme is set by `TabWorkspace` before the editor is shown; its checks stay until the editor takes the theme in its constructor |
| G4 | `ProcessOrchestrator::submitOnThread` carries a comment about `token > 1` that describes code which is no longer there, and declares `Submission` twice (once in an anonymous namespace, once as a nested struct that inherits it) | S | Fixed |

## Correctness

Found while reading; not a structure problem.

| Id | Finding | Size | Outcome |
| --- | --- | --- | --- |
| C1 | A failed save loses the document. `DocumentFile::saveBytes` ignores a failed `open` (`io/DocumentFile.cpp:36`), and `TabWorkspace::writePage` then marks the tab unmodified. A read-only file, a full disk, or a share that went away leaves a tab that looks saved; closing it asks nothing, and the session snapshot no longer carries the text. A disk write is the kind of output the happy-path rule says to check | S | Fixed. `save` reports failure, the tab stays modified, and the status bar says the file was not written |
| C2 | `SessionStore::save` ignores a failed `open` and `commit` the same way. The previous snapshot survives, because `QSaveFile` only replaces it on success | S | Open. Nothing is lost; nothing is reported either |
| C3 | Renaming a folder in the explorer gave the files shown in its virtual folders a path through the group's name (`sub/Notes/file` for `sub/file`), because the rename rewrote every row's path as its parent's path plus its name. Found while changing the lookup in M4 | S | Fixed, with a test |
| C4 | The agent's write was answered as done whether or not the file was written, on both paths: an open editor's save and a file written on the pool | S | Fixed. A write the disk refuses is answered with an error |
| C5 | A file created by Save As was never watched: the watch was added before the file existed, which `QFileSystemWatcher` refuses. A later change to it on disk went unnoticed | S | Fixed. The watch is added when the write lands |
| C6 | Text typed in the moment after a save was offered back as a conflict: the file watcher reported the editor's own write, the buffer no longer matched the file, and the tab was modified, so "has changed on disk, reload and discard your edits?" appeared | S | Fixed. The editor remembers what it last wrote and does not treat that as a change. Covered by `TabWorkspaceTests` |

## Tests

Every suite opens with what it confirms and why it exists, and each case carries its reasoning, which is the standard the project asks for. Nothing needs rewriting.

Added with the refactor: `IoTests` (how paths compare, and that a save reports whether the file was written) and a case in `ExplorerModelTests` (a file in a virtual folder is found by its real path, and keeps it when its folder is renamed). Added since: `TabWorkspaceTests` (open, save, Save As, close, and what a save off the UI thread must not lose), `CompletionSessionTests`, and `tests/autocomplete_tests.py` (a definition request through the session and through the script).

What has no test:

| Area | Why it matters | Suggested test |
| --- | --- | --- |
| `ProcessOrchestrator` | Tokens, debounce replacing a running task, and `release` ignoring a stale token are the rules every feature leans on | Submit, replace, cancel, and release against a real orchestrator; no widgets needed |
| `SymbolScanner`, `ExternalLookup`, `ImportAliases` | Pure functions over text and a folder, with many special cases recorded only in [navigation.md](../navigation.md) | Table-driven cases from that document, before B1 is decided either way |
| `Highlighter` fold levels | The README calls it the single authority, and the state is bit-packed | Fold level per line for one file of each fold mode |
| `DocumentFile` | Encoding, BOM, and line-ending round trips decide whether Save changes a file it should not | Round-trip each encoding and ending |
| `CommandRunner`, `SyntaxRunner`, `CompletionSession` | Restart-while-running and stop paths; blocks D2 | A shell one-liner per case, as `GitClientTests` does with git |
| `ProcessRouter` | A key must reach the feature that registered it and no other: `agent` is not `agent-terminal:t1` | A few keys against a few routes |
| `TabWorkspace`, `CodeEditor`, `MainWindow`, and the controllers | The classes this refactor changed most | Needs `QApplication` in the test; start with `TabWorkspace` open, save, close, and restore. The controllers were written to take what they need in their constructors, so each can be built with a real `TabWorkspace` and a fake script |

## The questions this review raised, and their answers

Answered on 2026-11-19. Each answer is recorded in the decision it belongs to.

| Question | Answer | Record |
| --- | --- | --- |
| Does the JavaScript navigation code (B1) move out of the editor? | In stages. Ctrl+click asks the completion script for a definition; the built-in code is the fallback and is removed once the script covers it | [0021](../decisions/0021-definitions-come-from-the-completion-script.md) |
| Is built-in source control (B2) a deliberate exception to the bodyless rule? | Yes, like the terminal | [0013](../decisions/0013-source-control-runs-git.md) |
| Is there a startup or memory figure to stay under (M2, M3)? | No. Rule 2 stays a principle | [0003](../decisions/0003-qt-widgets-not-a-browser.md) |
| May Save return before the bytes are on disk (T2)? | Yes, for every file. The tab stays modified until the write is confirmed | [0022](../decisions/0022-save-runs-off-the-ui-thread.md) |
| Why one instance per user? | One window was not a choice. Several windows in one process are wanted, and built | [0023](../decisions/0023-several-windows.md) |
| Why a 30-second snapshot? | A default, not a measured trade | [0015](../decisions/0015-session-and-single-instance.md) |
