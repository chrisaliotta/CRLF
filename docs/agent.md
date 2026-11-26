# Agent: design notes

This document records how the Agent panel works and why the editor holds none of the AI logic.

The editor is a client of the [Agent Client Protocol](https://agentclientprotocol.com) (ACP). An agent is a program named in a `.crlf` file. It owns everything an agent decides: the model and its provider, the API key, the prompt, the tool loop, and the conversation. The editor shows the conversation and answers the agent's requests for files, commands, and its own state. Swapping OpenAI for Anthropic, Grok, or a local model is a different command line. Nothing in the editor changes.

The setup keys are in [crlf.md](crlf.md#agents). The reference agent's tools, its code index, and worked examples of each are in [agent-tools.md](agent-tools.md). Threading is in [processes.md](processes.md).

## Choosing an agent

```json
"agents": [
  { "name": "Claude", "command": "python \"${programDir}/scripts/agent/crlf_agent.py\" --provider anthropic --model claude-sonnet-4-5" },
  { "name": "Grok", "command": "python \"${programDir}/scripts/agent/crlf_agent.py\" --provider xai --model grok-4.7" },
  { "name": "Local", "command": "python \"${programDir}/scripts/agent/crlf_agent.py\" --provider ollama --model qwen3-coder" },
  { "name": "Claude Code", "command": "npx @zed-industries/claude-code-acp" }
]
```

The first three run the reference agent that ships beside the program; the model names are examples to replace with the ones your account offers. The last one is Claude Code behind Zed's ACP adapter. Any program that speaks ACP on standard input and output works the same way; Gemini CLI, for one, has an ACP mode. Check each adapter's own instructions for its command and sign-in.

View > Agent (Ctrl+Shift+A) opens the panel, with a conversation with the entry last used. The picker at a conversation's top lists the entries in merge order: the workspace files' first, then those inherited from `application.crlf`. The agent starts when its conversation opens, and runs until the project changes its entry, another entry is picked, New starts a fresh session, or the conversation is closed. Several agents can run at once, each in its own conversation; see [Several agents](#several-agents).

An entry can live in a workspace file or in the application file. The `application.crlf` that ships already lists five agents that run the reference agent: Claude, GPT, Grok, Local, and Orchestrator, which is Claude with Orchestrate already on, so it has the tools that start other agents; any of them can be given those tools for one conversation with the [Orchestrate setting](#orchestration). Each works once its key file exists in the application folder, such as `%APPDATA%\CRLF\CRLF\.crlf\keys\openai`; Local needs none. The application's entries are offered in every folder that has no settings of its own, and in a workspace that inherits `agents`; a name defined in both is the workspace's. An application entry names its script and key with `${programDir}` and `${appDir}`; see [crlf.md](crlf.md#application-settings).

## The panel

The Agent panel holds one tab for each conversation. Above the tabs are the controls that are about all of them:

| Control | What it does |
| --- | --- |
| `+` | Lists the `agents` entries and opens a conversation with the one chosen. Scoped to Folder asks for a folder first and holds the new agent to it; see [Scopes](#scopes) |
| Graph | Shows the [agent graph](#the-agent-graph) as a tab beside the documents. View > Agent Graph does the same |
| Stop All | The emergency stop for every agent; see [Autopilot](#autopilot). Shift+Pause does the same |
| A tab | The agent's name, with a dot while a card of its is waiting for you and `(ended)` once its process has stopped. Its tooltip has the entry, the state, and the scope. Closing the tab ends the agent |

Each tab is one conversation:

| Part | What it does |
| --- | --- |
| Picker | The agents from the `.crlf` files. Choosing one starts a new session with it in this conversation. The choice is remembered. It is fixed in a conversation that was opened with a scope or started by another agent |
| Thinking | On: the agent's thinking is shown in full as it streams, above the reply it led to. Off: one "Thinking…" line while it streams. The choice is remembered |
| Autopilot | Beside the status. On: this agent's terminal actions run without a card, and a bar under the status says so. See [Autopilot](#autopilot) |
| Stop Agent | Beside Autopilot, always there. The emergency stop for this agent |
| Scoped to | The folder the agent is held to, under the status, when it has one |
| New | Ends the session and starts another with an empty transcript |
| Settings | One list or check box for each setting the agent offers, such as its model. See [Settings](#settings) |
| Status | Starting, ready, working, or the last error |
| Usage | How full the agent's context is, the tokens the session has used, and an estimated cost, when the agent reports them. See [Usage](#usage) |
| Transcript | Your messages, the agent's replies as Markdown, its thinking, each tool call with its state, and its plan. A file named by a tool call is a link that opens it at that line |
| Cards | Questions waiting for you: a permission, a command, or a write to review. A card stays until it is answered or the turn ends |
| Prompt | Enter sends; Shift+Enter starts a new line. Send is Stop while a turn runs |
| Attachments | The files the next message is sent with, each a chip above the prompt. Attach… picks files, starting in the agent's folder. A file dropped anywhere on the panel, from the explorer or from Windows, is attached, and so is one chosen with Attach to Agent on the explorer's menu, which also opens the panel. A click on a chip removes it. A folder is not attached. The chips go when the message is sent |
| Include the current file | Sends the file in front as a link, and the selection as text. A file that is also attached is sent once |

Every file a message was sent with is listed under it in the transcript, as a link that opens it. A file is sent as a link, not as its text: the agent reads it through the editor when it needs it, so a file outside the agent's folder still asks first.

Stop sends `session/cancel`. Cards still open are answered as cancelled, and the agent ends the turn with `cancelled`.

## Settings

The editor does not know what a model or a reasoning level is. The agent says which settings its session has, as ACP [session config options](https://agentclientprotocol.com/protocol/session-config-options), and the panel draws one control for each, in the agent's order: a list for a `select`, a check box for a `boolean`. An option of the `model` category gets a row to itself. The option's description is the control's tooltip. A type the editor cannot draw is left out, and the agent keeps that option's value.

- The list arrives with the `session/new` reply. A choice is sent as `session/set_config_option`, and the agent answers with the whole list again, because one choice can change the others: another model can take other settings. The agent can also send the list itself, as a `config_option_update`.
- A choice may be made while a turn runs. The agent decides when it applies; the reference agent uses it for its next model reply.
- A refused choice shows the agent's error, and the control goes back to the value the agent still has.
- Each choice is remembered per agent name. A new session is sent every remembered value it still offers and does not already have, one at a time, before any waiting message. So the command line in the `.crlf` file sets where an agent starts, and the panel's choices replace that once made.
- An option the agent marks `"_meta": {"crlf": {"remember": false}}` is the exception: its choice is sent to the session and kept nowhere, so it lasts for that conversation and the agent's next session starts where its command line says. The reference agent marks Orchestrate this way. See [decision 0031](decisions/0031-an-agent-says-which-setting-is-not-remembered.md).

Thinking arrives as `agent_thought_chunk` updates. Whether an agent sends any is the agent's business; how much is shown is the Thinking button's.

## Usage

The line under the status shows what the session has used:

```
Context 42% (84k of 200k) · session 312k in (250k cached), 18k out · about $0.42
```

It is drawn from ACP's `usage_update`, which an agent sends when it has the figures. The editor works none of them out, and shows only the parts that arrived.

An agent that does not know the size of its model's context cannot send that update, which requires a size. The reference agent then sends the same figures without one, as `_crlf/usage`, and the line starts with the tokens alone:

```
Context 84k tokens · session 312k in (250k cached), 18k out
```

| Part | From | Meaning |
| --- | --- | --- |
| `Context 42% (84k of 200k)` | `used` and `size` | The tokens in the agent's context now, against the size it is measured by. At 90 percent or more the line adds "nearly full" |
| `session 312k in (250k cached), 18k out` | `_meta.crlf`, which the reference agent adds | The tokens every request of the session sent, how many of them the provider read from its cache, and the tokens the model wrote. The same conversation is sent again with each request, so the input total grows faster than the context |
| `about $0.42` | `cost` | The session's cost so far, in the currency the agent names. A currency other than US dollars is shown by its code, such as `about 0.42 EUR`. An amount under a cent reads `less than $0.01` |

- **No line.** An agent that sends neither `usage_update` nor `_crlf/usage` has none, and no agent has one before its first reply.
- **When it changes.** The reference agent sends an update after each model reply, and when the model or the Context option changes.
- **When it is cleared.** With the session: on New, on another agent, and when the agent stops.
- **The size.** The reference agent measures against the Context budget when one is set, and otherwise against the most input the model accepts, or its whole window when the provider does not state that.
- **The cost is an estimate.** The reference agent multiplies the tokens the provider reported by prices from the list of models it ships with and a file the user keeps over it; see [Usage and prices](agent-tools.md#usage-and-prices). No provider reports a price, and none gives an ordinary API key its balance, so the line has no funds remaining.

## Permissions

Each request is checked once, where it enters the editor, by `AgentPolicy`. The paths an agent sends come from a model, so they are the one input the editor checks; nothing after that point does.

| Action | Covers | Default |
| --- | --- | --- |
| `read` | `fs/read_text_file`, open files, problems, git status, the list of your terminals, a terminal's text | `allow` |
| `write` | `fs/write_text_file`, `_crlf/fs/delete` | `review` |
| `terminal` | `terminal/create`, typing into one of your terminals. [Autopilot](#autopilot) allows both while it is on | `ask` |
| `agents` | `_crlf/agent/spawn`: starting another agent. See [Orchestration](#orchestration) | `ask` |

`allow` answers at once. `ask` shows a card with Allow, Always Allow, and Reject. `review` is for writes: the card shows how many lines change, and Open Diff shows the change in the Diff tab. `deny` answers with an error, which the agent sees.

A deletion has no diff to review, so under `review` and under `ask` its card is the one with Allow, Always Allow, and Reject. The card says whether the file moves to the Recycle Bin or is deleted for good. Always Allow there allows every write for the session, not only deletions.

The card for typing into a terminal names the terminal and shows the text that will be typed. Always Allow there allows the `terminal` action for the session, which is also what lets `terminal/create` run a command without asking: the two share one permission.

A path outside the session's working directory is never allowed without a card, whatever the setting. Always Allow and Accept All last for the session and apply only inside the working directory. A relative path is resolved against the working directory, and `..` is resolved before the check, so `src/../../secrets` is outside.

These checks cover what an agent asks the editor for. An agent is a program on the same machine, and what it reads from the disk itself never reaches the editor. The reference agent's `list_dir`, `file_search`, `grep_search`, `codebase_search` and its index, `fetch_rules`, and `diff_history` read the disk in the agent's own process, so they do not pass through the `read` permission.

An agent's own `session/request_permission` is a card with the agent's buttons, such as Allow once and Always allow. Claude Code asks this way before it edits or runs anything.

A [scope](#scopes) changes two of these answers for the agent that has one: a read or a write outside the scope is refused without a card, and a terminal action always shows its card.

## Several agents

A window can hold up to eight agents at once. Each is its own process and its own conversation, with its own tab, cards, settings, usage line, and autopilot, and each works without waiting for the others. `AgentHub` owns them; the reasons are in [decision 0027](decisions/0027-several-agents-per-window.md).

- **Opening one.** `+` on the Agent panel, New Agent Scoped to This Folder on a folder in the explorer, or another agent; see [Orchestration](#orchestration). A ninth is refused with a message in the status bar.
- **Names.** A conversation is called by its entry, with a number when two would read the same: Claude, Claude 2. An agent started by another carries the name that agent gave it.
- **Closing a tab** ends the agent, and the agents it started. Conversations are not kept: none comes back at the next start.
- **An ended agent** keeps its tab and transcript. A message to it, or New, starts it again. An agent that fails before it is ready, for a missing key or a command that does not start, is ended with the error as its status.
- **Processes.** An agent is the row `agent:<id>`, and a command it runs is `agent-terminal:<id>:<n>`. The id is the agent's number in the window.
- **Attach to Agent** in the explorer attaches the file to the conversation in front.
- **Two agents and one file.** Each write is reviewed on its own card in its own tab. A `write_file` is a whole file, so when two agents change the same file the write accepted last is what the file holds.
- **Two shipped agents and one index.** They share the index in `.crlf/data`. It is a SQLite file in WAL mode, so one waits while the other writes, and a refresh that cannot get the file is logged and tried again at the next search.

## Scopes

A scope holds an agent to one folder inside its working directory. It is set when the conversation opens and does not change for as long as the conversation lasts. [Decision 0028](decisions/0028-a-folder-scope-refuses-and-always-asks.md) has the reasoning and the limits.

Where a scope comes from:

- `"scope": "src/ui"` on an `agents` entry, relative to the entry's working directory. An entry whose scope points outside that folder is left out of the list.
- New Agent Scoped to This Folder on a folder in the explorer, which opens a conversation with the entry last used.
- Scoped to Folder on the Agent panel's `+` menu.
- An orchestrating agent, when it starts a worker.

What it does:

| Request | A scoped agent |
| --- | --- |
| `fs/read_text_file`, `fs/write_text_file`, `_crlf/fs/delete` | Inside the scope, the `read` and `write` permissions apply as usual. Outside it the request is refused with an error that names the scope. No card is shown |
| `terminal/create`, `_crlf/terminal/send` | Always shows its card, whatever `terminal` is set to. The card has no Always Allow and says that a command is not confined to the scope. Autopilot is not available. A command with no `cwd` starts in the scope |
| `_crlf/editor/state`, `_crlf/problems` | Only the open files inside the scope |
| `_crlf/git/status` | The repositories the scope is in or holds, with only the changes inside the scope |

The agent is told its scope with `session/new`, as `_meta.crlf.scope`; the working directory stays the entry's, so key files, rule folders, and the index resolve as before. The reference agent keeps `list_dir`, `file_search`, `grep_search`, `codebase_search`, and `diff_history` to the scope, starts its commands there, and says so in its system prompt.

What a scope does not confine:

- **A command you allow.** A shell can read and write anywhere your account can. That is why every command of a scoped agent asks.
- **An agent that reads the disk itself.** The editor holds what it is asked for. Another ACP agent, such as Claude Code, that opens files in its own process is confined only for the requests it sends the editor.
- **The text of your terminals,** the names of rule files, and what `fetch_rules` returns.

## Orchestration

An agent can start other agents and direct them, so that a task is divided among several conversations. The editor provides five methods and holds the rules; how the work is divided is the agent's script's to decide ([decision 0029](decisions/0029-orchestration-is-five-editor-methods.md)).

| Method | Answer |
| --- | --- |
| `_crlf/agent/spawn` | Opens a conversation with the `agents` entry named `agent`, sends it `task` as its first message, and answers `agentId` at once. `name` labels it, and `scope` holds it to a folder |
| `_crlf/agent/list` | `agents`: the caller's own workers, each with `agentId`, `name`, `agent`, `scope`, `status` (`starting`, `ready`, `working`, `waiting for the user`, or `ended`), and `activity` |
| `_crlf/agent/send` | Sends a worker `text` as another message. It waits its turn when the worker is busy |
| `_crlf/agent/wait` | Answers when the worker's turn ends, with `stopReason`, `reply` (what it said in that turn), and `status`. It answers at once when no turn is running. `stopReason` is `ended` when the worker stopped under the turn |
| `_crlf/agent/stop` | Ends a worker's process. Its tab stays, marked ended |

The rules, checked where the request enters:

- **Starting an agent is the `agents` permission,** `ask` by default. The card names the entry and shows the task and the scope. Always Allow lasts for the session; `"agents": "deny"` refuses.
- **A worker is an entry from the `.crlf` files.** Workspace trust already covers its command line, and it runs under its own entry's `permissions`.
- **Nothing is inherited.** A worker starts without autopilot and without anything the user allowed its starter. Its cards appear in its own tab; the tab's dot and its node in the graph show that it is waiting for you.
- **Scopes only narrow.** A worker of a scoped agent is scoped inside that scope, and takes the same scope when it is given none. A worker's scope also lies inside its own entry's folder or scope.
- **An agent reaches only the workers it started.** Any other id is answered as unknown.
- **A worker starts no workers,** and the window holds eight agents in all.
- **Ending an agent ends its workers.** Closing an orchestrator's tab leaves its workers' tabs, ended, as conversations of their own.

The reference agent has these as `spawn_agent`, `list_agents`, `send_agent`, `wait_agent`, and `stop_agent`, offered to its model only while the session's Orchestrate setting is on, and only to CRLF.

**Orchestrate is a check box among the conversation's settings in the Agent panel.** It belongs to the conversation it is ticked in: another tab running the same agent has its own, and it is not remembered, so New, another entry, or a restart of the agent begins again where the command line says. That is off, unless the entry's command line has `--orchestrator`, as the shipped Orchestrator entry's does. It may be changed while a turn runs and applies from the model's next reply. A session with it off is told in its system prompt that it cannot start agents and where the setting is, so that it says so when asked and does not imitate agents with background processes, which would appear in no tab and on no graph. A worker's conversation shows the box too, and ticking it gives the worker's model the tools, but the editor still refuses a worker that asks to start one.

No `.crlf` file has to change for this: every entry that runs the shipped script has the setting. Each worker is a separate model conversation, so what a task costs, and how fast a provider's rate limit is reached, multiply with the number running.

## The agent graph

Graph on the Agent panel, or View > Agent Graph, opens a tab that draws every agent of the window as a node. An agent you opened stands on its own; an agent's workers hang under it, joined to it by a line.

| On a node | Meaning |
| --- | --- |
| Name, entry, scope | As on its tab. The scope is shown by its folder's name |
| AUTOPILOT | Autopilot is on for this agent |
| The dot and the state | Starting, Ready, Working, Waiting for you, or Ended. A waiting agent's outline is in the warning color |
| The last line | The tool a working agent is running, or the title of the card a waiting agent is stopped at |

The graph follows the agents as they change, redrawn at most every 100 ms.

- **A click** selects the agent and brings its conversation to the front of the Agent panel, opening the panel if it was closed. You type to the agent there, with the graph still in view.
- **The strip under the graph,** and a right-click on a node, act on the selected agent: Open, Autopilot, Stop (the emergency stop for that agent), and Terminate.
- **Terminate** ends the agent's process and those of the agents it started. Their tabs stay, marked ended, so the transcripts can be read. Closing a tab is what removes a node.

The graph is not kept in the session.

## Autopilot

Autopilot lets an agent use the terminal with nobody answering cards. It belongs to one agent: each conversation has its own. While it is on, that agent's `terminal/create` and `_crlf/terminal/send` are allowed at once when they are inside its working directory. Nothing else changes: writes are still reviewed, a working directory outside the agent's folder still asks, and `"terminal": "deny"` still refuses and makes autopilot unavailable. It is also unavailable for an agent with a [scope](#scopes), whose commands always ask. The reason for each choice is in [decision 0026](decisions/0026-autopilot-overrides-the-terminal-permission.md), and [0027](decisions/0027-several-agents-per-window.md) is why the controls are where they are.

The controls are on the Agent panel and the agent graph, not on a menu:

| Control | Where | Does |
| --- | --- | --- |
| Autopilot | The button beside a conversation's status, the same button under the graph, and the Pause key, which acts on the conversation in front | Switches it on or off for that agent |
| Autopilot on | A label in the status bar, shown while any agent has it on, with the number of them when there is more than one | A click switches it off for every agent |
| Stop Agent | The button beside Autopilot, always there, and Stop under the graph | The emergency stop for that agent; see below |
| Stop All | Above the Agent panel's tabs, and Shift+Pause | The emergency stop for every agent |

Pause is a key a shell does not use, so both keys work while a terminal has the keyboard. They are window shortcuts with no menu entry.

- **Pause and resume.** Switching autopilot off is the pause. A command already started runs on; the agent's next terminal action shows its card and the agent waits there, for as long as the card is open. Allow and Reject on that card still work, one command at a time. Switching autopilot on again answers the waiting terminal cards as allowed, and the agent goes on.
- **What it ran.** Each action autopilot allowed is a line in the transcript, `Autopilot ran: …`, with the command and its folder or the text typed. An action the project's `"terminal": "allow"`, or an earlier Always Allow, would have let through anyway is not listed.
- **The budget.** Autopilot switches itself off after 25 commands or 15 minutes, whichever comes first, counted from when it was switched on, and says so in the transcript. The next terminal action then asks. Switching it on again starts a new budget.
- **Only you switch it on.** It is off when the editor starts and off for every new session: New, another agent, an agent that exits or is started again. It is not kept in the settings, no key in a `.crlf` file turns it on, and an agent that starts another does not pass it on.
- **The emergency stop.** Switches the agent's autopilot off, cancels its turn (which answers every open card as cancelled), kills the commands it started with `terminal/create`, and sends Ctrl+C to the terminal of yours it last typed into. It can be used whether or not autopilot is on. Stop All does this for each agent in turn.

Limits:

- A pause stops the next terminal action, not the model. The agent can still read, and can still propose writes, which wait for review as always.
- Ctrl+C is all the emergency stop does in your terminal. A program that ignores it keeps running, and a shell that was already back at its prompt shows `^C`.
- An agent that asks before each command with its own `session/request_permission`, as Claude Code does, keeps its cards. Autopilot does not press an agent's buttons.
- Nothing inspects what a command does. Autopilot allows whatever the model sends.

## What the editor answers

| Method | Answer |
| --- | --- |
| `fs/read_text_file` | The open editor's text, unsaved edits included, otherwise the file read on the pool. `line` and `limit` select lines |
| `fs/write_text_file` | After review: an open file is replaced as one undo step and saved; any other file is written on the pool, keeping its encoding and line endings. A new file's folders are created |
| `session/request_permission` | The button you press, or `cancelled` |
| `terminal/create` | Starts the command and returns its id |
| `terminal/output`, `terminal/wait_for_exit`, `terminal/kill`, `terminal/release` | Answered on the orchestrator thread from the running command |

The editor also answers twelve methods of its own. ACP reserves names that start with `_` for these. Seven are below, and the five that start and direct other agents are under [Orchestration](#orchestration):

| Method | Answer |
| --- | --- |
| `_crlf/editor/state` | `files` (path and whether it has unsaved edits), and for the file in front `activeFile`, `line`, `column`, and `selection` |
| `_crlf/problems` | `problems`: each check span with `path`, `line`, `column`, `severity`, and `message` |
| `_crlf/git/status` | `enabled` and `repositories`: root, branch, head, upstream, ahead, behind, merging, and `changes` with git's two status letters |
| `_crlf/terminal/list` | `terminals`: the window's shells, in the Terminal panel and in tabs, each with `id`, `name`, and `current`. The current one is the shell that last had the keyboard |
| `_crlf/terminal/read` | `text`: the scrollback and screen of the terminal whose id is `terminal`, or of the current one when `terminal` is left out |
| `_crlf/terminal/send` | Types `text` into that terminal, after a `terminal` check. The bytes are written as they are, so Enter is `\r`. The answer is `{}` and comes at once: the editor does not wait for what the shell prints |
| `_crlf/fs/delete` | Deletes the file at `path`, after a `write` check: to the Recycle Bin, or for good inside a WSL distro. Files only: a folder is answered as a path that does not exist. An open tab keeps its text, and the explorer row stays until its folder is listed again. The answer is `{}` |

A `terminal` id comes from the model, so it is checked where it enters: an id the window does not have is answered with an error, and so is a read or a send when no terminal is open, or when the terminal was closed while its card was waiting. [Decision 0025](decisions/0025-the-agent-addresses-the-users-terminals.md) is why the wait for output is the agent's and not the editor's.

It also takes one notification of its own:

| Notification | Effect |
| --- | --- |
| `_crlf/usage` | `sessionId` and `update`, which has the fields of a `usage_update` less `sessionUpdate` and `size`: `used`, and optionally `cost` and `_meta.crlf`. The usage line shows them without a percentage |

It sends one field of its own: `_meta.crlf.scope` in `session/new`, the folder a scoped agent is held to.

An agent that does not know these names never calls them. The reference agent offers them to its model only when `initialize` names the client `CRLF`.

## Writes

The agent's write waits for its reply while the card is open, so the agent does not run the tests against the old file. Accept writes the file and replies; Reject replies with an error the agent can act on. With `"write": "allow"` the write happens at once and git is the undo.

An open file is changed in its editor, so its undo history keeps the change and its tab never asks whether to reload. Line endings in the agent's text are dropped before the write; the file keeps the ones it had.

## Commands

`terminal/create` runs through `ProcessLaunch`, as a menu command does: `cmd.exe /d /s /c` on Windows, `bash -lc` inside a WSL distro, each in a kill-on-close job. The command and its arguments are joined into one line, with an argument quoted when it needs it. `outputByteLimit` keeps the end of the output. Each command is a row on the Processes page, `agent-terminal:<agent>:<n>`, which Cancel stops, and an Output log named `agent: <command>`.

## Paths and WSL

An agent whose working directory is inside a WSL distro runs in that distro and sees Linux paths. The session converts `path`, `cwd`, and `scope` in the agent's requests to the `\\wsl.localhost` form, converts the editor's links and its own answers back, and gives `session/new` the Linux working directory.

The programs the agent's command needs have to be installed inside the distro. For the reference agent that is `python3`, any package installed with that distro's `pip`, and `rg` and `git` when they are wanted.

The files it needs do not have to be copied there. `${programDir}` and `${appDir}` are given to the command as `/mnt/<drive>/...` paths, so the shipped scripts in the install folder and the key and rule files in the application folder are read from the Windows side. That depends on WSL mounting the Windows drives, which it does by default. An entry used in both environments gives `command` as an object with a `windows` and a `wsl` line, because the interpreter is `python` in one and `python3` in the other. [crlf.md](crlf.md#windows-and-wsl) has the details, and File > Copy Application Files to Workspace is the alternative that puts the scripts in the project. None of this has been run in a distro.

## Where it runs

`AgentSession` lives on the orchestrator thread with its process, through the same `JsonLineProcess` that runs the autocomplete session. It sends `initialize` and `session/new`, sends each prompt, and passes every other request to the UI thread as an `AgentRequest`. `AgentHost`, on the UI thread, answers each method from a table of handlers, after `AgentPolicy`. A file it has to read or write goes to the pool. `AgentController` starts and stops the agent, carries each turn between the panel and the session, and remembers the settings chosen for each agent. `AgentPanel` only draws what it is told and reports what you do.

A window has one of each of those four for every agent. `AgentHub`, on the UI thread, makes them when a conversation opens and ends them when it closes, routes the Processes page to the right one, and answers the `_crlf/agent/` requests; `AgentRoster` holds which agent started which and the rules those requests are checked against. `AgentDock` is the Agent panel, which shows the hub's panels as tabs, and `AgentGraphView` draws what the hub reports. A session is made on the UI thread and then lives on the orchestrator's; when its conversation closes it is stopped and deleted there.

A session is the Processes row `agent:<id>`. Cancel stops the agent; Reload starts a new session. A file listed under the agent's `watch` starts a new session when it is saved, so an edit to an agent script takes effect.

## The reference agent

`scripts/agent/crlf_agent.py` is an ACP agent in Python. It needs no packages beyond the standard library. Vector search with local embeddings is the one feature that needs a package, and two more packages are used for speed when they are installed; see [agent-tools.md](agent-tools.md#optional-speed-ups).

| Provider | Server | Key |
| --- | --- | --- |
| `openai` | `https://api.openai.com/v1` | `OPENAI_API_KEY` |
| `anthropic` | `https://api.anthropic.com` | `ANTHROPIC_API_KEY` |
| `xai` | `https://api.x.ai/v1` | `XAI_API_KEY` |
| `ollama` | `http://localhost:11434/v1` | none |
| `lmstudio` | `http://localhost:1234/v1` | none |
| `openai-compatible` | `--base-url` | `--api-key-file` or `--api-key-env`, when the server wants one |

`providers.py` has one adapter per wire format: the Responses API for `openai`, the Messages API for `anthropic`, and Chat Completions for the rest. `--base-url` moves any of them.

### Models and settings

A session lists the provider's models (`GET /models`) and offers them as the `model` option. OpenAI's list is cut to chat models: embeddings, speech, image, realtime, search, and moderation ids are left out, and so are dated snapshots. When the list cannot be read, only `--model` is offered and the log says why. The other options depend on the provider and the model:

| Provider | Option | Values | Sent as |
| --- | --- | --- | --- |
| `openai` | Reasoning | Default, minimal, low, medium, high | `reasoning.effort` |
| `openai` | Thinking | Summary, off | `reasoning.summary: "auto"` |
| `openai` | Verbosity | Default, low, medium, high | `text.verbosity` |
| `anthropic` | Thinking | Off, 4k, 16k, 32k tokens, adaptive | `thinking` with `budget_tokens`, or `{"type": "adaptive"}` |
| `xai` | Reasoning | Default, low, high | `reasoning_effort`, for `grok-3-mini` models only |
| all | Max tokens | A few sizes; Default except for `anthropic` | `max_output_tokens`, or `max_tokens` |
| all, CRLF only | Orchestrate | On, off | Not sent. On offers the model the [agent tools](#orchestration). `--orchestrator` sets where it starts, and the choice is not remembered |
| all | Context | Unlimited, 50k, 100k, 200k tokens | Not sent. The agent shortens the oldest tool results before a model call when its estimate of the conversation passes the budget |

Context (id `context_budget`) is the agent's own option and is listed last. `--context-budget` sets where it starts, and the default is `unlimited`. [agent-tools.md](agent-tools.md#the-context-option) shows what shortening looks like.

Default leaves the field out, so the provider decides. OpenAI's reasoning options are offered for the o-series and for GPT-5 and later; not every model takes every level, and the provider's error says so when one does not. `--model`, `--max-tokens`, `--reasoning-effort`, and `--thinking` are the values a session starts with. A value that is not in a list, such as `--max-tokens 1234`, is added to it.

### Thinking

- **OpenAI.** A reasoning model's thinking is only available through the Responses API, as a summary, not the raw reasoning. It streams as the agent's thinking. An organization that is not verified is refused summaries; the agent then asks once more without one and logs the refusal. Requests set `store: false`, so nothing is kept at OpenAI; the reasoning item comes back encrypted and is sent again with the next request, ahead of the tool call it led to.
- **Anthropic.** Thinking is off until the Thinking option turns it on. The budget is added to Max tokens, so the answer keeps its room; a model with a lower output limit rejects a sum above it. While thinking is on, each reply's thinking blocks are kept with their signatures and sent back first in that reply, which the API requires before a tool result. Newer Claude models take Adaptive instead of a budget.
- **xAI and local servers.** `reasoning_content` in a Chat Completions stream is shown as thinking when the server sends it.

What a provider must be handed back stays in the conversation history as that adapter's own `provider_state`, and is dropped when the model changes.

`--max-tokens` and the rest only start a session:

```json
{ "name": "GPT", "command": "python scripts/agent/crlf_agent.py --provider openai --model gpt-5 --reasoning-effort low --api-key-file .crlf/keys/openai" }
```

### Keys

`--api-key-file` names a file that holds the key, relative to the agent's working directory; whitespace around the key is dropped. It wins over the environment, and `--api-key-env` names another variable. The key is read again for every session, so a rotated key is used after New, with no restart. Keep key files out of git: this repository ignores `.crlf/keys/`. An agent in `application.crlf` keeps its key in the application folder and names it `"${appDir}/keys/openai"`, so one file serves every workspace and is in no repository.

```json
{ "name": "GPT", "command": "python scripts/agent/crlf_agent.py --provider openai --model gpt-5 --api-key-file .crlf/keys/openai" }
```

A key file keeps the key out of the `.crlf` files, which are usually committed, and out of the command line, which the Processes page and the system's process list show. A missing, unreadable, or empty key fails `session/new`, so the panel names the file or variable before the first message.

### Tools

The model's tools are in the `tools/` package, one module for each area. [agent-tools.md](agent-tools.md#the-tools) has an example call and result for each.

| Tool | What it does | Goes through |
| --- | --- | --- |
| `read_file` | Reads a file with numbered lines, 400 at a time, or with `outline` only the lines that define classes and functions | `fs/read_text_file`, so it sees unsaved edits |
| `write_file` | Creates or replaces a whole file | `fs/write_text_file`, so it is reviewed |
| `edit_file` | Replaces an exact passage that has to occur once, or several passages given as `edits`, sent as one write | `fs/read_text_file` and `fs/write_text_file` |
| `delete_file` | Deletes a file. Offered only to CRLF | `_crlf/fs/delete` |
| `list_dir` | Lists a folder as a tree | The disk, in the agent's process |
| `file_search` | Finds files by name: the best 20 paths | The disk, in the agent's process |
| `codebase_search` | Finds code by what it does: the best 8 passages from the index | The disk and the index, in the agent's process |
| `grep_search` | Finds lines by regular expression, 50 at most, with `rg` when it is installed | The disk, in the agent's process |
| `run_terminal_cmd` | Runs a command and waits up to `timeout_seconds`, then reads the output and releases the terminal. With `background` it returns the terminal's id at once and keeps the terminal | `terminal/create` and the other `terminal/` methods |
| `read_command_output`, `stop_command` | Read and end a background command | `terminal/output`, `terminal/kill`, `terminal/release` |
| `fetch_rules` | Lists the project's rule files, or reads one. Offered only when at least one rules folder exists as the session starts | The disk, in the agent's process |
| `diff_history` | The session's own writes, then `git status --short` and `git log --oneline -n 10` | Its own record, and `git` run in the agent's process |
| `editor_state`, `problems`, `git_status` | What the editor shows. Offered only to CRLF | The `_crlf/` methods |
| `spawn_agent`, `wait_agent`, `send_agent`, `list_agents`, `stop_agent` | Start another agent on a task, wait for its answer, message it, list the ones started, and end one. Offered only while Orchestrate is on and only to CRLF. `wait_agent` reads the agent's status every second until its turn is over, so that Stop can interrupt the wait | The `_crlf/agent/` methods; the user is asked before an agent is started |
| `list_terminals`, `read_terminal` | The user's terminals, and the end of one's text: the one named, or the one last used. Offered only to CRLF | `_crlf/terminal/list`, `_crlf/terminal/read` |
| `send_terminal` | Types into one of the user's terminals, with Enter unless `enter` is false, then reads it until its text has been still for a second or `wait_seconds` (30 by default) have passed, and returns what appeared. Offered only to CRLF | `_crlf/terminal/send`, so the user is asked, then `_crlf/terminal/read` |

These replace `list_directory`, `search`, and `run_command`, which are now `list_dir`, `grep_search`, and `run_terminal_cmd`.

- **A scoped session.** When `session/new` carries `_meta.crlf.scope`, `list_dir`, `file_search`, `grep_search`, `codebase_search`, and `diff_history` see only that folder, a path outside it is answered with an error, and commands start in it. The index still covers the project; passages outside the scope are dropped from a search's results.
- **Files on disk.** The tools that read the disk list the files git tracks or would add when the folder is a repository, so `.gitignore` is respected. Elsewhere they skip dot folders, `node_modules`, and `__pycache__`. They do not pass through the `read` permission; see [Permissions](#permissions).
- **Result limits.** Each tool's result is cut to its own limit before the model gets it, and the transcript shows the first 2,000 characters.
- **Two kinds of terminal.** `run_terminal_cmd` starts a process of the agent's own, which the user sees on the Processes page and in an Output log. `send_terminal` types into a shell the user has open and is working in, where they see each keystroke and can type between two of them. The system prompt tells the model to use the second when the user asks for help in their terminal.
- **Background commands.** A command started with `background` runs until `stop_command` or the end of the session, when the agent releases every terminal it still holds.

### The code index

`codebase_search` asks an index that `--index` chooses: `grep` keeps nothing and reads the files for each search, `fts` (the default) keeps a full-text index in SQLite, and `vector` keeps an embedding of each passage and needs `--embed-provider`. The index is kept in `--index-dir`, by default `.crlf/data` in the session's working directory. The `.crlf` folder is a dot folder, so the explorer hides it while Hide Dot Folders is on. It is refreshed on a background thread when the session starts and before each search, and a search does not wait for it. Progress is the row's Activity, such as `indexing 120/480`. Choosing an index, the embedding providers, and their install steps are in [agent-tools.md](agent-tools.md#choosing-an-index).

```json
{ "name": "Claude", "command": "python scripts/agent/crlf_agent.py --provider anthropic --model claude-sonnet-4-5 --api-key-file .crlf/keys/anthropic --index vector --embed-provider local" }
```

### Rules

`--rules` names a folder of `.md` files, by default `.crlf/rules` in the session's working directory. It may be given more than once, and giving it replaces the default, so an entry that wants the workspace's rules and the application's names both: `--rules .crlf/rules --rules "${appDir}/rules"`. A rule name found in two folders is the earlier folder's. When at least one folder exists, the system prompt lists the rule names and the model reads the ones it needs with `fetch_rules`. See [agent-tools.md](agent-tools.md#rules).

### Prompt caching

The system prompt and the tool definitions are built once for each session and keep their order, so every request of a session starts with the same text. Turning Orchestrate on or off builds both again, so the next request is not a cached one. OpenAI discounts a repeated start by itself. Anthropic caches only up to a marked block, so the Anthropic adapter marks the system block, the last tool definition, and the newest message with `cache_control`.

### Turns and logs

A turn ends when the model answers without a tool call, after 60 model replies (`max_turn_requests`), or when it is cancelled. Logs go to standard error, which is the Processes page log; `CRLF_STATUS:` lines set the row's Activity.

## Tests

`AgentTests` covers `AgentPolicy`, including that autopilot allows the terminal only while it is on and never past a `deny` or the working directory, and that a scoped agent is refused outside its scope and always asked for the terminal. It covers `AgentRoster`: a worker starts no workers, the window's limit, a worker's scope inside its starter's, and that an agent reaches only its own workers. It also covers the reading of JSON-RPC messages, session updates, and config options, including the mark that keeps a choice from being remembered. `AgentSessionTests` drives `tests/fake_acp_agent.py` through a whole turn: a link for each of two attached files, the reads the editor answers, a command it runs, and the stop reason. A second case sets a config option and has one refused. A third runs two sessions at once under their own keys, each told its own scope. `ReferenceAgentTests` runs `tests/reference_agent_tests.py`, which plays each provider from a local HTTP server: the three stream formats, the thinking each provider must be handed back, the model list, and a setting chosen over ACP reaching the request. It covers `send_terminal` waiting for the terminal to go quiet before it answers, a scoped session's own tools keeping to the scope, the agent tools being offered only with `--orchestrator`, Orchestrate being offered to CRLF as a setting that is not remembered and adding and removing those tools when it changes, and `spawn_agent` followed by `wait_agent` handing back the worker's answer. It also covers the default index and rules folders under `.crlf`, and two rules folders with the first winning a shared name. The last two need `python` on `PATH`. `ProjectTests` covers what the editor does with an agent entry before it starts: the merge of `agents` across files, the `scope` key and the `agents` permission, the `windows` and `wsl` command lines, and `${appDir}` and `${programDir}` as `/mnt` paths.
