# 0029: Orchestration is five editor methods, and the agent's script decides how work is divided

- **Status:** accepted
- **Date:** 2026-11-25
- **Modules:** `agent/AgentHub`, `agent/AgentRoster`, `agent/AgentHost`, `agent/AgentPermissions.h`, `scripts/agent/tools/agents.py`

## Context

The request was for orchestration agents that can start new agents to divide work among them, with every agent visible and under the user's control. With several agents in a window ([0027](0027-several-agents-per-window.md)), an agent the editor starts on another agent's behalf is the same thing as one the user opens.

## Decision

The protocol between the editor and an agent gains five methods: `_crlf/agent/spawn`, `list`, `send`, `wait`, and `stop`. `AgentHub` answers them. The editor starts, messages, and ends agents; what to start and how to split a task is decided by the agent's script.

- **A worker is an `agents` entry,** named by the request. It is a conversation like any other, with its own tab, cards, and permissions.
- **Starting one is a new permission, `agents`,** `ask` by default: a card with the entry, the task, and the scope.
- **A worker cannot start workers.**
- **A window holds eight agents** ([0027](0027-several-agents-per-window.md)).
- **A worker's scope lies inside its starter's scope** and inside its own entry's folder or scope. Given none, it takes its starter's.
- **An agent addresses only the workers it started.**
- **Nothing is inherited:** not autopilot, not what the user allowed the starter.
- **Ending an agent ends its workers.**
- **`wait` answers when the worker's turn ends,** with its stop reason and what it said in that turn. A worker that stops under the turn answers `ended`.
- **The shipped agent offers the tools only with `--orchestrator`,** and its `wait_agent` reads the worker's status once a second and asks for `wait` when the turn is over.

Every value in a request comes from a model, so each rule is checked where the request enters, in `AgentHub` against `AgentRoster` ([0017](0017-validate-at-the-boundary.md)).

## Rationale

- How to divide a task is a judgement, and under [0001](0001-bodyless-front-end.md) judgement belongs in a script the user can replace. The editor's part is mechanical, as it is for the terminal ([0025](0025-the-agent-addresses-the-users-terminals.md)).
- Using `agents` entries means a worker's command line is one workspace trust has already covered. A request that carried a command line would be a model choosing what program to run.
- One level of workers, and a count limit, are what stop a model from starting agents without end. Each is a process and a paid conversation.
- A worker that inherited its starter's grants or autopilot would turn one approval into many. A worker scoped wider than its starter would make starting a worker a way out of a scope.
- An agent that could address any conversation could type into one the user is having with another agent.
- The shipped tool polls because a request that blocks until the worker finishes cannot be interrupted by Stop in the orchestrator's own turn.
- `--orchestrator` is a flag because most conversations should not be offered the means to multiply themselves.

## Alternatives rejected

None recorded.

## Consequences

- What a task costs, and how quickly a provider's rate limit is reached, multiply with the number of agents running. Nothing in the editor budgets that.
- A worker waiting at a card holds its orchestrator's `wait_agent` until the user answers in the worker's tab. The tab's mark and the graph are how the user finds it.
- Two workers can be given overlapping work and write the same file ([0027](0027-several-agents-per-window.md)). Scopes are the means of keeping them apart, and using them is the orchestrator's choice.
- Closing an orchestrator's tab leaves its workers' conversations, ended, with no parent. One started again by a message is then an agent of the user's, and may start workers if its entry allows.
- Another ACP agent can call these methods if it knows them. None is known to.
- The limits are `AgentRoster::kMaxAgents` and the one-level rule in `AgentRoster::refusal`.

## Sources

The request and the plan agreed on 2026-11-25.
