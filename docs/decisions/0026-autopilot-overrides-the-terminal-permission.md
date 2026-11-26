# 0026: Autopilot is a runtime override of the terminal permission that only the user switches on

- **Status:** accepted; where its controls are, and that it belongs to one agent of several, amended by [0027](0027-several-agents-per-window.md)
- **Date:** 2026-11-25
- **Modules:** `agent/AgentPolicy`, `agent/AgentHost`, `agent/AgentController`, `agent/AgentPanel`, `app/`

## Context

The agent can run commands and type into the user's terminal ([0025](0025-the-agent-addresses-the-users-terminals.md)), and by default each one waits for a card. The request was an "autopilot" in which the agent uses the terminal without intervention, that can be enabled and disabled quickly, paused at any point and resumed, and stopped at once in an emergency. [todo.md](../../todo.md) also asked for circuit breakers on commands the agent runs.

Every terminal action already passes one check, `AgentHost::authorize`, and the agent already waits while a card is open, because its request has no reply yet.

## Decision

Autopilot is one flag on `AgentPolicy` that turns the `terminal` action from asking into allowing, inside the agent's working directory, for as long as it is on.

- **Pause is switching it off.** The flag is read on every decision, so the next terminal action shows its card and the agent waits there. **Resume is switching it on,** which answers the terminal cards that are waiting as allowed.
- **Scope.** Only `AgentAction::Terminal`. Reads and writes keep their settings, a path outside the working directory still asks, and `deny` still denies and makes autopilot unavailable.
- **Only the user switches it on,** with the panel's button, the View menu, or the Pause key. It is held by `AgentController`, is not written to the settings, is off for every new session, and has no `.crlf` key.
- **A budget switches it off:** 25 commands or 15 minutes, whichever comes first, counted from when it was switched on.
- **Each action it allowed is a note in the transcript.**
- **Stop Everything** (Shift+Pause) switches it off, cancels the turn, kills the agent's own commands, and sends Ctrl+C to the user's terminal the agent last typed into.
- **It is always in sight while on:** a label in the status bar and a bar in the Agent panel, in the theme's warning color.

## Rationale

- One flag at the one check means pause and resume need no state of their own: a paused agent is an agent waiting at a card, which already existed. It also needs no change to the protocol, so it works for any agent that uses these methods.
- A grant ("Always Allow") cannot be taken back within a session, so it could not serve as something to pause.
- A workspace file is not trusted to remove the question between a model and a shell. A cloned project could otherwise switch autopilot on for whoever opens it.
- Taking permission away does not stop a command that is already running, so an emergency needs an action that does.
- An unattended loop needs an end that does not depend on someone watching, hence the budget.
- Pause is a key that neither the editor nor a shell uses, so it works wherever the keyboard is.

## Alternatives rejected

- **A list of dangerous command patterns** that would still ask. Shell text is too easy to write another way for a pattern to be a safeguard, and a list would suggest a protection it does not give.
- **A `.crlf` key that enables autopilot.** Rejected for the reason above. A key that forbids it already exists: `"terminal": "deny"`.
- **Answering an agent's own `session/request_permission`** for it. The editor does not know what an agent's buttons mean beyond their labels.
- **Switching off when the user types in the agent's terminal.** Raised and left out of this change; not ruled out.

## Consequences

- A pause stops the next terminal action, not the model's turn. The agent can go on reading and proposing writes.
- While autopilot is on, nothing stands between the model and a shell inside the working directory. The budget, the transcript notes, and Stop Everything limit and record what happens; they do not judge it.
- The limits are `kAutopilotCommands` and `kAutopilotMinutes` at the top of `agent/AgentController.cpp`. They are not settings.
- Ctrl+C is the whole of what Stop Everything does in the user's terminal. A program that ignores it keeps running.
- `AgentPanel::ask` returns a card id and `AgentPanel::choose` presses a card's button, so that the host can answer a waiting card. A later change to cards must keep a card answerable from code.
- An agent with `"terminal": "allow"` gains nothing from autopilot, and its commands are not listed as run by it.

## Sources

The recommendation given and accepted on 2026-11-25, and the plan made from it that day.
