# 0016: One folder per module, includes point downward, and `MainWindow` holds no feature state

- **Status:** accepted
- **Date:** 2026-11-19
- **Modules:** all

## Context

After several cycles of AI-assisted feature work, `app/` held 37 classes for six unrelated features, and `MainWindow` had grown to 2,190 lines holding the state of autocomplete, syntax checks, project loading, trust, and git wiring. `editor/` included `app/`, and `syntax/` and `editor/` included each other. A change to one feature meant reading a file that held four.

## Decision

- Each feature's widgets, controller, and process client live in one folder. The list is in [architecture.md](../architecture.md#modules).
- Includes point downward only, in the order `app` → features → `workspace` → `editor`, `hex`, `terminal`, `project` → `syntax`, `process` → `io`. Only `app/` includes `app/`.
- A feature that runs a program is a session on the orchestrator thread, a controller on the UI thread, and a panel. The controller holds the feature's state.
- `MainWindow` constructs the modules and connects them. It holds widgets, actions, and controllers, and nothing else.
- CMake builds a static library per module up to `workspace/`, and for the widget-free part of each feature, so a source file in one of them that reaches upward fails to link.

## Rationale

- Work on one feature can be given one folder as its context, which is what makes a task small enough to hand to a person or an agent.
- The agent feature already had this shape (`AgentSession`, `AgentController`, `AgentPanel`) and was the easiest part of `MainWindow` to follow. The others were made to match it.
- A link error is a rule that does not depend on anyone remembering it.
- `TabWorkspace` became its own module, `workspace/`, because the agent, completion, and git all act on the open documents. Leaving it in `app/` would have made every feature include the top module.

## Alternatives rejected

- **Interfaces between features and the tab strip.** The project's rule is that a hard dependency is fine and an interface is added when there are two implementations. There is one `TabWorkspace`.
- **Keeping `ProcessesPanel` in `process/`.** `process/` has no widgets so that tests can link it without a window. The page is in `workspace/`, where it is shown.
- **Putting `CommandVariables` in `project/`.** `JsonLineProcess` fills a command line with it, and `project/` uses the orchestrator; one of the two had to be lower. The variables are part of how a process starts, so they are in `process/`.

## Consequences

- Three cross-feature includes are allowed and are listed in [architecture.md](../architecture.md#which-module-may-include-which). Another needs a record.
- A new feature adds a folder and a row in that document.
- `agent/`, `git/`, and `project/` each hold a widget-free core that is a library and UI files that are compiled into the application. The split is by file, not by folder.
- Processes page routing moved from string parsing in `MainWindow` to `ProcessRouter`, where each feature registers its key prefix.

## Sources

[review/2026-11-findings.md](../review/2026-11-findings.md), findings S1 to S13.
