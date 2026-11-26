# Decisions

One file per decision: what was decided, why, and what was decided against. The feature documents in [docs/](../README.md) say how a thing works; these say why it works that way, so that a later change, by a person or an AI agent, does not undo a choice without knowing it was one.

## Index

| No. | Decision | Status | Modules |
| --- | --- | --- | --- |
| [0001](0001-bodyless-front-end.md) | The editor is a front end; the logic lives in scripts | accepted | all |
| [0002](0002-nothing-blocks-the-ui-thread.md) | Nothing blocks the UI thread; one orchestrator thread owns the work | accepted | `process/` |
| [0003](0003-qt-widgets-not-a-browser.md) | C++ and Qt Widgets, not a browser shell | accepted | all |
| [0004](0004-one-place-starts-a-child-process.md) | One class starts every child process, inside a kill-on-close job | accepted | `process/` |
| [0005](0005-highlighter-owns-fold-levels.md) | The highlighter is the single authority on fold levels | accepted | `syntax/`, `editor/` |
| [0006](0006-pool-results-post-to-the-application.md) | A pool task posts its result to the application object | accepted | `process/` |
| [0007](0007-resources-are-files-beside-the-program.md) | Languages, themes, icons, and fonts are files beside the program | accepted | `syntax/`, `explorer/`, `io/` |
| [0008](0008-crlf-files-merge-first-definition-wins.md) | A project is every `.crlf` file in its root, and the first definition wins | accepted | `project/` |
| [0009](0009-workspace-trust-outside-the-project.md) | Workspace trust is stored outside the project and pins the scripts it allows | accepted | `project/` |
| [0010](0010-syntax-checks-are-a-script.md) | A syntax check is a script that reads the buffer and writes JSON | accepted | `services/` |
| [0011](0011-completion-is-a-session.md) | Completion is one long-lived script speaking JSON lines; the script speaks LSP | accepted | `services/` |
| [0012](0012-the-agent-is-an-acp-program.md) | The agent is an external program speaking the Agent Client Protocol | accepted | `agent/` |
| [0013](0013-source-control-runs-git.md) | Source control runs the `git` program, one job per repository at a time, and is built in on purpose | accepted | `git/` |
| [0014](0014-navigation-reads-memory-on-hover.md) | Definition navigation is an in-memory index; hover never reads the disk | accepted | `editor/`, `syntax/` |
| [0015](0015-session-and-single-instance.md) | One instance per user, and unsaved edits survive exit | accepted; one window superseded by 0023 | `app/`, `io/`, `workspace/` |
| [0016](0016-one-folder-per-module.md) | One folder per module, includes point downward, and `MainWindow` holds no feature state | accepted | all |
| [0017](0017-validate-at-the-boundary.md) | Validate where input enters, and take the happy path after that | accepted | all |
| [0018](0018-plugins-as-libraries.md) | Plugins will be dynamically linked libraries | proposed | none yet |
| [0019](0019-a-tab-change-reloads-the-project-only-without-a-folder.md) | A tab change reloads the project only when no folder is scoped | accepted | `app/`, `project/` |
| [0020](0020-explorer-finds-a-path-by-walking-it.md) | The explorer finds a path by walking it, not by an index | accepted | `explorer/` |
| [0021](0021-definitions-come-from-the-completion-script.md) | Ctrl+click asks the completion script for a definition | accepted | `services/`, `editor/`, `scripts/` |
| [0022](0022-save-runs-off-the-ui-thread.md) | A save is written off the UI thread, and the tab stays modified until it lands | accepted | `workspace/`, `agent/`, `app/` |
| [0023](0023-several-windows.md) | Several independent windows in one process | accepted | `app/`, `io/` |
| [0024](0024-shells-belong-to-the-window.md) | A window's shells belong to the window, and one can be shown in a tab | accepted | `terminal/`, `workspace/`, `app/` |
| [0025](0025-the-agent-addresses-the-users-terminals.md) | The agent addresses the user's terminals by id, and waits for output itself | accepted | `agent/`, `terminal/`, `scripts/` |
| [0026](0026-autopilot-overrides-the-terminal-permission.md) | Autopilot is a runtime override of the terminal permission that only the user switches on | accepted; controls amended by 0027 | `agent/`, `app/` |
| [0027](0027-several-agents-per-window.md) | A window holds several agents, owned by a hub, and each has its own autopilot | accepted | `agent/`, `app/`, `workspace/` |
| [0028](0028-a-folder-scope-refuses-and-always-asks.md) | A folder scope refuses file access outside it and always asks for the terminal | accepted | `agent/`, `project/`, `scripts/` |
| [0029](0029-orchestration-is-five-editor-methods.md) | Orchestration is five editor methods, and the agent's script decides how work is divided | accepted | `agent/`, `scripts/` |
| [0030](0030-variables-are-filled-in-when-the-file-is-read.md) | A `.crlf` file's own variables are filled in when the file is read | accepted | `project/`, `process/` |
| [0031](0031-an-agent-says-which-setting-is-not-remembered.md) | An agent says which of its settings is not remembered; Orchestrate is one | accepted | `agent/`, `scripts/` |

## Waiting on an answer

Records 0001 to 0015, 0017, and 0018 were backfilled from documents and comments that already existed. Where those did not give a reason, the record says so instead of supplying one. Records 0016, 0019, and 0020 were made during the November 2026 refactor, and 0021 to 0023 from the answers to the questions that review raised. Records 0024 and 0025 were made with the terminal tabs and the agent's use of the user's terminal, and 0026 with autopilot. Records 0027 to 0029 were made with several agents per window, folder scopes, and orchestration, 0030 with the `variables` key, and 0031 with the Orchestrate setting.

| Record | Question |
| --- | --- |
| [0018](0018-plugins-as-libraries.md) | What should a plugin be able to do that a script cannot? |
| [0021](0021-definitions-come-from-the-completion-script.md) | Does the script route cover the Tailwind and stylesheet links? That decides when the built-in code is removed |

## Writing a record

1. Copy [template.md](template.md) to the next number, with a file name that states the decision.
2. Fill in every section. "None recorded" is an acceptable answer under Alternatives rejected; a guess is not.
3. Add a row to the index above.
4. Commit it with the change it describes.

Write one when a change:

- adds a module, or an include that crosses a boundary in [architecture.md](../architecture.md);
- adds or changes a protocol between the editor and a script;
- chooses between two workable designs, where the next reader would otherwise have to guess why;
- sets a limit, a default, or a timeout that someone will later want to change;
- reverses or narrows an earlier record.

Do not write one for a bug fix, a rename, or anything the code and its comments already explain.

## Changing a decision

An accepted record is not edited to say something else. Write a new record, and change the old one's status line to `superseded by [NNNN](NNNN-title.md)`. Both stay in the index, so the history of a choice can be read in order. Fixing a typo, a broken link, or a file path that moved is not a change of decision.

An open question is answered by editing the record that asks it: replace the question with the answer and take the note off its status.
