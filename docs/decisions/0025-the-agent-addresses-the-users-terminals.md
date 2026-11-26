# 0025: The agent addresses the user's terminals by id, and waits for output itself

- **Status:** accepted
- **Date:** 2026-11-20
- **Modules:** `agent/AgentHost`, `terminal/TerminalSessions`, `scripts/agent/tools/user_terminal.py`

## Context

The editor already answered `_crlf/terminal/read` and `_crlf/terminal/send` for "the terminal on screen", and the shipped agent offered its model only the read. The request was for an agent that works with the user in the terminal they are using: running a command there while troubleshooting, with the user watching and typing in the same shell. With shells in tabs as well as in the panel ([0024](0024-shells-belong-to-the-window.md)), there is no single terminal on screen to mean.

## Decision

The protocol between the editor and an agent gains one method and one parameter:

- **`_crlf/terminal/list`** answers `terminals`, each with `id`, `name`, and `current`. It is a `read`.
- **`_crlf/terminal/read` and `_crlf/terminal/send` take an optional `terminal` id** and act on the current terminal without one. An id the window does not have is refused where it enters, in `AgentHost`.
- **Typing is gated by the existing `terminal` permission.** Under `ask` a card names the terminal and shows the exact text, with Allow, Always Allow, and Reject.
- **The editor types and answers at once.** It does not wait for the command, and does not decide when a command has finished.

The shipped agent offers `list_terminals`, `read_terminal`, and `send_terminal`. `send_terminal` types the text, with Enter unless told otherwise, then reads the terminal until its text has been still for one second or `wait_seconds` (30 by default) have passed, and returns what appeared from the prompt the text was typed at.

## Rationale

- The user chose the card on 2026-11-20 as what stands between the agent and their shell.
- When a command has finished is a judgement: a prompt can look like anything, and a program can pause. Under [0001](0001-bodyless-front-end.md) a judgement belongs in the script, where the user can change it, and the editor's part stays mechanical: list, read, type.
- Two shells can be on screen at once, so a request has to be able to say which one it means.
- The agent's own commands keep `terminal/create`, which gives an exit code and an output log. The user's shell gives neither, so the two are different tools and the system prompt says when to use which.

## Alternatives rejected

- **Type without pressing Enter,** leaving the user to run the command. Offered as the gate and not chosen. It remains available to a model as `enter: false`.
- **Both,** as a new permission value that types without Enter. Offered and not chosen.

## Consequences

- Always Allow on the typing card grants the `terminal` action for the session, which also lets `terminal/create` run without asking. Separating the two would be a change to the `permissions` key in the `.crlf` files.
- `send_terminal` can return early for a command that is silent for more than a second and then prints more. The model is told to read again with `read_terminal`. The one-second and thirty-second figures are constants at the top of `user_terminal.py`.
- The text is written to the shell as it is given. What the user has half-typed at the prompt is not cleared first.
- The ids are small numbers that count up within a window and are not reused. They mean nothing after a restart.
- Another ACP client does not answer these methods, so the tools are offered only when `initialize` names the client `CRLF`.

## Sources

The plan agreed on 2026-11-20 and the answers given to its two questions that day.
