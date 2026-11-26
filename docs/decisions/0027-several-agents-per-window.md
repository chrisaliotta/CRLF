# 0027: A window holds several agents, owned by a hub, and each has its own autopilot

- **Status:** accepted
- **Date:** 2026-11-25
- **Modules:** `agent/`, `app/MainWindow`, `workspace/TabWorkspace`

## Context

A window had one agent: `MainWindow` built one session, one host, one controller, and one panel, and the Processes keys `agent` and `agent-terminal:<id>` named them. The request was for several agents open and running in parallel as tabs, for the autopilot controls to move off the menu and onto the panel, and for a graph of every agent ([todo.md](../../todo.md), "Multiple agent chats"). Orchestration ([0029](0029-orchestration-is-five-editor-methods.md)) needs agents the user did not open by hand.

## Decision

`agent/AgentHub` owns the agents of one window. For each it makes an `AgentSession` on the orchestrator's thread and an `AgentHost`, `AgentController`, and `AgentPanel` on the UI thread: the four classes one agent already had, unchanged in what each does.

- **The Agent panel is `AgentDock`,** a tab for each conversation. The user chose tabs inside the side panel, with the graph as a tab among the documents, on 2026-11-25.
- **Keys carry the agent's id:** `agent:<id>`, `agent-terminal:<id>:<n>`, `agent-io:<id>:<n>`, `agent-attach:<id>:<n>`. The hub registers the two families the Processes page acts on and routes by id.
- **A window holds at most eight agents** (`AgentRoster::kMaxAgents`).
- **Closing a tab ends the agent** and forgets it. Terminating one ends its process and keeps the tab, and a message to it starts it again.
- **Conversations are not in the session file.**
- **Autopilot is per agent,** and its controls are on the panel: Autopilot and Stop Agent beside each conversation's status, Stop All above the tabs, and the same on the agent graph. The View menu has neither. Pause switches autopilot for the conversation in front, and Shift+Pause is Stop All; both are window shortcuts with no menu entry. The status bar label counts the agents that have it on, and a click switches all of them off. This amends where [0026](0026-autopilot-overrides-the-terminal-permission.md) put the controls; what autopilot is and its limits stand.
- **The agent graph is `AgentGraphView`,** shown with the new `TabWorkspace::showToolPage`. It reads the hub and asks it to act.
- **An agent that fails before it is ready is ended,** with the error as its status.

## Rationale

- Keeping one session, host, controller, and panel per agent meant the single-agent code needed its keys and its constructor changed and nothing else. The alternative was one controller that knew about many sessions.
- `MainWindow` holds no feature state ([0016](0016-one-folder-per-module.md)), so the list of agents needed an owner in `agent/`. The hub is to this feature what a controller is to a feature with one process.
- Keys without an id would have made the second agent's start replace the first, since the orchestrator keeps one record per key.
- Each agent is a process and a model conversation, and an orchestrator can ask for more. A limit that is a constant is one the user can find and change.
- A stop for every agent has to be reachable without finding the right tab first, hence Stop All and its key at the level of the panel.
- An agent stuck at "Starting" forever would leave an orchestrator waiting on it forever.

## Alternatives rejected

- **Each conversation as a tab among the documents.** Offered and not chosen.
- **Tabs in the side panel that can also move to the main area,** as terminals do. Offered and not chosen.
- **Keeping conversations across restarts.** Not asked for; an ACP session cannot be resumed by this client (`loadSession` is not used).

## Consequences

- Each agent has its own process, index connection, and model conversation. Several shipped agents share the SQLite index in `.crlf/data`, which is in WAL mode with a 60-second wait; a refresh that still cannot get the file is logged and the session goes on.
- Two agents can be asked to change the same file. Each write is its own review card, and a whole-file write accepted second replaces what the first wrote.
- The Processes rows for agents changed name. Anything that matched the key `agent` exactly no longer does.
- `AgentController` takes its entry in its constructor and no longer reads the last-used entry from the settings; `AgentHub` reads and writes that key.
- `MainWindow` stops and deletes the sessions on the orchestrator's thread as it closes, taking the list from the hub before the hub is deleted. A session whose tab was closed earlier is deleted there at that time.
- `AgentPanel` no longer has a close button or hides its status when empty; the dock closes the panel.

## Sources

The request and the answers given on 2026-11-25, and the plan made from them that day.
