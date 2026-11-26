# 0028: A folder scope refuses file access outside it and always asks for the terminal

- **Status:** accepted
- **Date:** 2026-11-25
- **Modules:** `agent/AgentPolicy`, `agent/AgentHost`, `agent/AgentController`, `project/ProjectCommands`, `scripts/agent/`

## Context

An agent's limit was its working directory: inside it the `permissions` applied, and outside it every request asked. The request was for an optional, narrower limit, "scope to this directory", for an agent the user wants kept to one part of a project, and for the workers an orchestrator starts.

The editor decides only what an agent asks it for. A command, once started, can touch any file the user's account can, and an agent's own process can read the disk without asking anyone.

## Decision

A scope is one folder inside the agent's working directory, fixed for the life of a conversation.

- **It comes from** `"scope"` on an `agents` entry, from the explorer or the Agent panel when a conversation is opened, or from an orchestrator when it starts a worker. An entry whose scope is not inside its working directory is left out of the project's agents.
- **A read, write, or delete outside the scope is refused,** with an error that names the scope. It does not ask.
- **A terminal action always asks.** `"terminal": "allow"`, Always Allow, and autopilot do not lift the question; the card has no Always Allow and says a command is not confined to the scope. `deny` still denies. The user chose this on 2026-11-25.
- **What the editor shows the agent is narrowed:** the open files, the problems, and git's changes are those inside the scope.
- **The agent is told** with `session/new`, as `_meta.crlf.scope`. Its working directory does not change.
- **The shipped agent keeps to it** in the tools that read the disk in its own process, and starts its commands in it.

## Rationale

- Refusing is what makes a scope a limit. A card for each file outside it would hand the decision back to the user many times a turn, and Allow on any of them would undo the scope.
- A scope that let commands through unasked would be a scope in name only, since `cat ../secret` is a command. Asking every time keeps the user as the one who decides what leaves the folder.
- Keeping the working directory means key files, rule folders, the index, and relative paths in the command line resolve as they do for an unscoped agent. Moving the working directory to the scope would have broken each of those.
- The scope is checked in `AgentPolicy`, which is already the one place a model's paths are checked ([0017](0017-validate-at-the-boundary.md)).
- An entry with a bad scope is dropped, not read without it, because the second would start the agent with less of a limit than its author asked for.

## Alternatives rejected

- **Refuse the terminal altogether for a scoped agent.** Offered and not chosen.
- **Follow the normal terminal permission, with only the working directory held inside the scope.** Offered and not chosen.

## Consequences

- A scope does not confine a command the user allows, and the card says so.
- It does not confine an agent that reads the disk itself. Another ACP agent, such as Claude Code, is held only for what it asks the editor. The shipped agent holds itself.
- The text of the user's terminals, and the project's rule files, remain readable by a scoped agent.
- Autopilot is unavailable for a scoped agent, because it would have nothing to allow.
- The picker is fixed in a conversation opened with a scope, so the scope cannot end up outside another entry's folder.
- `AgentPolicy::inside` now means "inside the folder the agent works in": the scope when there is one. Code that asks it for the working directory is asking the wrong question.

## Sources

The request and the answers given on 2026-11-25, and the plan made from them that day.
