# 0031: An agent says which of its settings is not remembered; Orchestrate is one

- **Status:** accepted
- **Date:** 2026-11-26
- **Modules:** `agent/AcpTypes`, `agent/AgentController`, `scripts/agent/crlf_agent.py`

## Context

The reference agent offered its model the tools that start other agents only when its command line had `--orchestrator` ([0029](0029-orchestration-is-five-editor-methods.md)). Using them meant editing a `.crlf` file or picking the one entry that had the flag. The request was to turn orchestration on and off from the application, for one agent chat at a time.

The Agent panel already draws whatever settings an agent reports as ACP session config options, a check box for a boolean one, and `AgentController` keeps each choice per agent name and sends it to that agent's next session.

## Decision

- **Orchestrate is a boolean config option of the reference agent's session,** offered to CRLF only. `--orchestrator` stays, as the value a session starts with. A change builds the session's tools and system prompt again.
- **An option may carry `"_meta": {"crlf": {"remember": false}}`.** The editor sends such a choice to the session and does not store it or restore it. Without the mark an option is remembered, as before.
- **The agent marks Orchestrate this way,** so the choice lasts for one session: New, another entry, or a restart begins from the command line again.

## Rationale

- The setting is the script's, so the editor gains no knowledge of orchestration: it draws a check box it was told about. That is rule 3.
- Which settings are a conversation's and which are a preference is something only the agent knows, so the agent says it. `_meta` is where ACP leaves room for this, and another agent that omits it behaves as before.
- Remembered per agent name, one tick would have turned orchestration on for every later chat with that agent, which is not per chat.

## Alternatives rejected

- **A check box built into the panel.** The editor would have had to tell the agent by a method of its own and know which agents can orchestrate.
- **Leaving the id out of the remembered ones by name in `AgentController`.** That writes one script's option id into the editor.
- **A second entry per agent with the flag.** It was the state before, and it doubles the list for one switch.

## Consequences

- A session is as long as the choice lasts. The agent is restarted, and the box cleared, when the project reloads its entry.
- Changing it costs one uncached request, since the start of every request changes.
- A worker's conversation shows the box. Ticking it offers the worker's model the tools, and the editor still refuses a worker's request to start an agent.
- The starting permission is unchanged: the user is still asked before each agent starts, unless `agents` says otherwise.

## Sources

The question and the request of 2026-11-26.
