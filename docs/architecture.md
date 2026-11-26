# Architecture

How the C++ source is organized, which module may use which, and the practices new code follows. The rules it serves are in [principles.md](principles.md). The reasons behind individual choices are in [decisions/](decisions/README.md). The review this layout came out of is [review/2026-11-findings.md](review/2026-11-findings.md).

## Modules

Each folder at the repository root is one module. A feature's widgets, its controller, and its process client live in the same folder.

| Module | Owns | Classes |
| --- | --- | --- |
| `io/` | Files, paths, and text on disk. No widgets, no processes it waits on from the UI thread | `DocumentFile`, `SessionStore`, `FileOperations`, `LineDiff`, `NamePattern`, `PathCompare`, `ProgramPaths`, `WslPath` |
| `process/` | Where work runs and how a child process starts. No widgets | `ProcessOrchestrator`, `ProcessLaunch`, `JsonLineProcess`, `ProcessRouter`, `CommandVariables`, `UiPost.h` |
| `syntax/` | Language definitions, themes, the highlighter, and the symbol scanner | `LanguageDefinition`, `LanguageRegistry`, `Theme`, `Highlighter`, `SymbolScanner`, `BlockData.h`, `SyntaxTypes.h` |
| `project/` | The `.crlf` files: finding, merging, reading, saving, and workspace trust | `ProjectCommands`, `ProjectMerge`, `ProjectTrust`, `ProjectTrustGate`, `WorkspaceSeed`, `TrustBar`, `ProjectController` |
| `editor/` | The text editing surface and definition navigation | `CodeEditor`, `Gutter`, `FoldController`, `FoldingLayout.h`, `CompletionPopup`, `CompletionItem.h`, `Diagnostic`, `ChangeMark.h`, `SymbolIndex`, `SymbolLocation.h`, `ImportAliases`, `ExternalLookup`, `TailwindNames` |
| `hex/` | The hex view | `HexView` |
| `terminal/` | The interactive shells: the window's set of them, the view of one, and the panel that docks them | `ConPtySession`, `TerminalView`, `TerminalSessions`, `TerminalPanel` |
| `workspace/` | The open documents and the panes around them | `TabWorkspace`, `DocumentTabBar`, `DiffView`, `FindBar`, `ProcessesPanel`, `BottomPanel`, `OutputPanel`, `ProblemsPanel` |
| `services/` | Programs the project runs: autocomplete, syntax checks, menu commands | `CompletionSession`, `CompletionController`, `SyntaxRunner`, `SyntaxController`, `CommandRunner`, `CommandController` |
| `explorer/` | The folder tree and file icons | `ExplorerPanel`, `ExplorerModel`, `FolderWatch`, `FileIconTheme`, `IconThemes`, `TemplateDialog` |
| `git/` | Source control | `GitTypes`, `GitParse`, `GitDiscovery`, `GitClient`, `SourceControl`, `SourceControlPanel`, `GitController` |
| `agent/` | The Agent Client Protocol, the window's agents, the Agent panel, and the agent graph | `JsonRpc`, `AcpTypes`, `AgentPermissions.h`, `AgentPolicy`, `AgentRoster`, `AgentSession`, `AgentTerminals`, `AgentHost`, `AgentController`, `AgentHub`, `AgentPanel`, `AgentDock`, `AgentGraphView` |
| `app/` | The windows. A window builds every module and connects them | `main.cpp`, `WindowManager`, `MainWindow`, `ChromeStyle`, `Actions`, `TitleBar`, `SingleInstance`, `OpenWith` |

`scripts/`, `resources/`, `packaging/`, `tests/`, and `third_party/` are described in the [README](../README.md).

## Which module may include which

An arrow means "may include". Nothing includes a module above it.

```mermaid
flowchart TD
  app[app]
  agent[agent]
  git[git]
  services[services]
  explorer[explorer]
  workspace[workspace]
  editor[editor]
  hex[hex]
  terminal[terminal]
  project[project]
  syntax[syntax]
  process[process]
  io[io]
  app --> agent
  app --> git
  app --> services
  app --> explorer
  agent --> workspace
  git --> workspace
  services --> workspace
  explorer --> project
  workspace --> editor
  workspace --> hex
  workspace --> terminal
  workspace --> project
  editor --> syntax
  editor --> process
  hex --> syntax
  terminal --> io
  project --> process
  syntax --> io
  process --> io
```

The rules the diagram stands for:

1. **Nothing but `app/` includes `app/`.** `MainWindow` is the one place that knows every feature. A feature that needs something from the window is given it in its constructor.
2. **`io/`, `process/`, and `syntax/` include nothing above themselves.** They are what the tests build without a window.
3. **A feature may use `workspace/`.** The agent, the completion controller, and git all act on the open documents, and that is what `TabWorkspace` is.
4. **One feature including another is allowed when it is constructed with it, and is written down here.** There are three:
   - `agent/AgentHost` uses `git/SourceControl` and `terminal/TerminalSessions`, because the agent can ask for git status, read a terminal, and type into one. `services/CommandController` uses `TerminalSessions` too, for `${terminal}`.
   - `explorer/ExplorerPanel` uses `git/GitTypes.h` for the change badge it draws. `MainWindow` carries the badges from `GitController` to the explorer, so `git/` does not include `explorer/`.
   - `project/ProjectCommands.h` uses `agent/AgentPermissions.h`, a header of two enums and a struct with no code behind it, because an `agents` entry carries permissions.
5. **Inside a feature folder, the files with no widgets include only the modules below the features.** In `agent/` that is the protocol, the policy, the roster, the session, and its terminals; in `git/` the parsers, the search, and the client; in `project/` everything but `TrustBar` and `ProjectController`. These are the parts the tests link.

`CMakeLists.txt` builds a static library for each module from `io/` to `workspace/` and for `explorer/`, and one for the widget-free part of `agent/`, `git/`, and `project/`. A library links only the libraries it may include, so a `.cpp` in one of them that reaches upward fails to link. The controllers and panels of those three features, and all of `services/`, are compiled into the application with `app/`; for them the diagram is kept by review.

## The shape of a feature

A feature that runs a program has three parts. The agent is the model; completion, syntax checks, and git follow it.

```mermaid
flowchart LR
  subgraph orchestratorThread [Orchestrator thread]
    session[Session or Runner]
  end
  subgraph uiThread [UI thread]
    controller[Controller]
    panel[Panel or editor]
  end
  session -->|queued signal| controller
  controller -->|queued call| session
  controller --> panel
  panel -->|signal| controller
```

- **Session or runner** (`AgentSession`, `CompletionSession`, `SyntaxRunner`, `CommandRunner`, `GitClient`). Owns the child process. Lives on the orchestrator thread. Has no widgets and knows nothing about tabs. Speaks in plain structs.
- **Controller** (`AgentController`, `CompletionController`, `SyntaxController`, `CommandController`, `GitController`, `ProjectController`). Lives on the UI thread. Holds the feature's state: what is enabled, which request is the newest, what the session last reported. Every call to the session is queued; every signal from it arrives queued.
- **Panel or editor**. Draws. Emits what the user did. Holds no feature state beyond what it shows.

`MainWindow` constructs the three, hands each what it needs, and connects signals between features. It holds no feature state. A member added to `MainWindow` that is not a widget, an action, or a controller is in the wrong class. What a controller needs from the window (the `${...}` variables of the document in front, whether a command may start) is given to its constructor as a function.

A feature that shows rows on the Processes page registers its key prefix with `ProcessRouter`, with what Cancel and Reload do, and names its key with a function on its runner (`SyntaxRunner::keyFor`, `CommandRunner::keyFor`, `CompletionSession::key`, `AgentSession::key`). `MainWindow` does not parse keys.

There can be several windows ([decision 0023](decisions/0023-several-windows.md)). `WindowManager` owns them and what they share: the `LanguageRegistry`, the themes, the installed icon themes, the application-wide choices in the settings (theme, line numbers, hex columns, Remember Unsaved Edits), and the `SessionStore` with its snapshot timer. A `MainWindow` owns everything else: its orchestrator, tabs, panels, and controllers. A window never reaches into another window; a choice that applies to all of them goes to the manager, which tells each. A window's folder, geometry, panels, and tabs are a `WindowSession` in the session file, not settings.

The agent is the one feature with several sessions at once. `AgentHub` stands where a controller does for the others: `MainWindow` holds it, and it makes a session, a host, a controller, and a panel for each agent ([decision 0027](decisions/0027-several-agents-per-window.md)). `AgentDock` shows those panels as tabs. A feature's own page among the document tabs, such as the agent graph, is shown with `TabWorkspace::showToolPage`.

A window's shells belong to its `TerminalSessions`, not to the widget that shows them ([decision 0024](decisions/0024-shells-belong-to-the-window.md)). The Terminal panel and the tab strip each show `TerminalView`s and report what the user did; `MainWindow` carries a view from one to the other.

The project is the one thing every feature takes part in. `ProjectController` reads the `.crlf` files and announces the result twice: `loaded`, with the settings that only change what is shown, and `executablesChanged`, with what may run. `MainWindow::applyProject` and `applyExecutables` hand each part to its feature.

## Threading

[processes.md](processes.md) is the rule and the table of what runs where. In short:

- Widgets, the text document, and painting stay on the UI thread. A child process, a wait, a directory walk, a file read or write, and a scan do not.
- Work leaves the UI thread through `ProcessOrchestrator::submit`. Nothing calls `QThreadPool::globalInstance()` or constructs a `QProcess` outside `ProcessLaunch`'s callers.
- A pool task returns its result with `postToUi(owner, fn)` from `process/UiPost.h`. It posts to the application object and checks that `owner` is still alive on the UI thread. [Decision 0006](decisions/0006-pool-results-post-to-the-application.md) is why it is not `invokeMethod(owner, ...)`.
- A result carries what it was computed for (a document revision, a generation, a token) and is dropped when that is no longer current. There are no locks around UI state.

The findings list where file work still runs on the UI thread (T2 to T5, T7 to T9). New code does not add to that list.

A tab change does not reload the project while a folder is scoped ([decision 0019](decisions/0019-a-tab-change-reloads-the-project-only-without-a-folder.md)). Work that runs on every tab switch or every cursor move is held to the same standard as work at startup.

## Validation

Input is checked once, where it enters, and trusted after that.

| Boundary | Checked in |
| --- | --- |
| `.crlf` files | `project/ProjectCommands.cpp` |
| Language, theme, and icon JSON | `LanguageDefinition`, `Theme`, `FileIconTheme` |
| Output of a syntax script | `diagnosticsFromJson` in `editor/Diagnostic.cpp` |
| Lines from the autocomplete script | `CompletionSession::take` |
| Agent messages, and the paths in them | `agent/AcpTypes.cpp`, `AgentPolicy` |
| git output | `git/GitParse.cpp` |
| Files under `node_modules` | `editor/ExternalLookup.cpp` |
| Writing a file | `DocumentFile::save` returns whether it was written |

Below those, code takes the happy path: no null checks on objects that are always constructed, no fallback values for cases that cannot occur, no re-validation of a struct a parser already produced. A check stays where the thing checked is genuinely optional (the current tab may not be an editor) or where the result of an operation is not deterministic (the disk, a child process, the user).

## Readability and performance

Readability wins by default. These are the places where speed was chosen over the simpler code, and where a change should be measured:

| Code | What it trades |
| --- | --- |
| `syntax/Highlighter` | Lexer state, embedded-language index, and fold depth are bit-packed into one block state so an edit rehighlights only as far as it has to. A large file is highlighted 200 blocks per event-loop pass |
| `editor/FoldingLayout`, `FoldController` | Folding hides blocks in the layout instead of editing the document |
| `explorer/ExplorerModel` | A re-read changes only the rows that differ, and a path is looked up by walking one name per folder level instead of visiting every row ([decision 0020](decisions/0020-explorer-finds-a-path-by-walking-it.md)) |
| `terminal/TerminalView` | Paints from libvterm's cell grid; no document |
| `editor/SymbolIndex` | Hover reads hash maps only. The name map is rebuilt whole after each scan, which is the simple choice and a known limit |
| `process/ProcessLaunch` | Win32 job objects set at process creation, so a child's own children die with it |

Elsewhere, a clear loop over a `QList` is preferred to a cache, and a function is preferred to a clever expression.

## Practices

- **One reason to change.** A class that needs a second paragraph to describe is two classes. `MainWindow` is the cautionary example.
- **Say it once.** Before writing a helper, search for it: path comparison is `io/PathCompare.h`, name patterns are `io/NamePattern.h`, posting to the UI thread is `process/UiPost.h`, a process key is named by the runner that owns it, an editor's text for a script is `CodeEditor::bufferText`, and "the open document on this path" is `TabWorkspace::editorForPath`.
- **Hard dependencies are fine.** A class takes the concrete class it works with. An interface is added when there are two implementations, not before.
- **Constructors take what the object cannot work without.** A setter called once after construction, followed by null checks everywhere, is a constructor argument that was missed.
- **Comments say why.** What the code does is the code's job. The existing comments are the standard: they record the constraint, the platform quirk, or the bug that shaped the line.
- **Settings keys** are `constexpr` names at the top of the file that reads them, and each key is read in one file.

## Tests

A test confirms one behavior the application is meant to have. Its file opens with what the suite confirms and why it exists; each case says what would go wrong without it. `tests/ProjectTests.cpp` is the model.

- Tests run the real thing where it is cheap: a real git against a temporary repository, a real child process speaking the agent protocol, a real folder under the explorer model. No mocks of the project's own classes.
- A test is not written to raise coverage, to pin an implementation detail, or to re-check what a parser already validated.
- The suites link the module libraries, so a new source file is added in one place.
- The findings list what has no test yet and what each gap blocks.

```
cmake --build build
ctest --test-dir build --output-on-failure
```

`GitClientTests` needs `git` on `PATH`; `AgentSessionTests` and `ReferenceAgentTests` need `python`.

## Adding a feature

1. Decide whether it belongs in the editor at all. [principles.md](principles.md) says the editor is the front end, and the logic is a script behind a protocol.
2. Put it in the module that owns the thing it changes, or a new folder when it owns something new. Add the folder to the tables above.
3. Follow the session, controller, panel shape when it runs a program.
4. Submit its work to the orchestrator, add its row to the table in [processes.md](processes.md), and register its key with `ProcessRouter`.
5. Read its `.crlf` key in `project/ProjectCommands.cpp` and document it in [crlf.md](crlf.md).
6. Write a decision record when it adds a module, crosses a boundary in the diagram, or reverses a recorded decision.
