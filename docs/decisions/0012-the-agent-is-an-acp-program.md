# 0012: The agent is an external program speaking the Agent Client Protocol

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from [agent.md](../agent.md)
- **Modules:** `agent/`, `scripts/agent/`

## Context

An AI coding agent is a model, a provider, a key, a prompt, a tool loop, and a conversation. Each of those changes often and differs by user.

## Decision

The editor holds none of it. An agent is a command listed under `agents` in a `.crlf` file, and the editor is a client of the [Agent Client Protocol](https://agentclientprotocol.com): it shows the conversation and answers the agent's requests for files, commands, and editor state. A reference agent ships as Python under `scripts/agent/`.

## Rationale

- Swapping providers or models is a different command line. Nothing in the editor changes.
- Any ACP agent works, including ones the project did not write.
- The agent reads files through the editor, so it sees unsaved edits, and writes arrive as a reviewable change instead of landing on disk.
- The settings row is drawn from whatever options the agent reports, so a new model setting needs no editor change.

## Alternatives rejected

- **AI logic in the editor.** That is the logic rule 3 keeps out, and it would tie the editor to providers.

Whether a protocol of the project's own was considered before ACP is not recorded.

## Consequences

- The requests the editor adds to the protocol are namespaced `_crlf/`, so an agent that does not know them is unaffected.
- `AgentPolicy` is the one place an agent's request is checked. A path comes from a model, so it is the one input the editor does not trust; a path outside the session's folder always asks.
- What the agent does in its own process (listing, searching, its index, reading rules) does not pass through the editor's `read` permission. [agent.md](../agent.md#permissions) states the limit.
- Usage and cost are reported by the agent; no provider reports prices, so they come from a model list shipped with the agent.
- The reference agent is the project's largest body of script code and has its own tests (`tests/reference_agent_tests.py`).

## Sources

[agent.md](../agent.md); [agent-tools.md](../agent-tools.md).
