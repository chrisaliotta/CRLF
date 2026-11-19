# Documentation

Each file answers one question. Start with the first three; open the rest when the work touches them.

## Read first

| File | Question it answers |
| --- | --- |
| [principles.md](principles.md) | What rules does every change have to keep? |
| [architecture.md](architecture.md) | Where does code go, what may include what, and how is a feature shaped? |
| [decisions/](decisions/README.md) | Why is it built this way, and what was decided against? |

## How each part works

These describe behavior and implementation. Where one explains a choice, it links to the decision record that holds the reasoning.

| File | Question it answers |
| --- | --- |
| [processes.md](processes.md) | What runs on which thread, and how does work leave the UI thread? |
| [crlf.md](crlf.md) | What can a `.crlf` file set, how are several merged, and what is workspace trust? |
| [commands.md](commands.md) | How do menu commands, variables, virtual folders, and icons work for a user? |
| [diagnostics.md](diagnostics.md) | How does a syntax script report problems, and what is the contract? |
| [autocomplete.md](autocomplete.md) | How does the completion session talk to its script? |
| [navigation.md](navigation.md) | How does Ctrl+click find a definition, and what are its limits? |
| [git.md](git.md) | What does source control do, and how does it run git? |
| [agent.md](agent.md) | How does the Agent panel speak the Agent Client Protocol? |
| [agent-tools.md](agent-tools.md) | What can the shipped agent do, with a worked example of each tool? |

## Reviews

| File | What it holds |
| --- | --- |
| [review/2026-11-findings.md](review/2026-11-findings.md) | The November 2026 code review: each finding, the rule it breaks, and what was done with it. The Open rows are the backlog |

## Elsewhere

| File | What it holds |
| --- | --- |
| [../README.md](../README.md) | Features, building, releasing |
| [../about.md](../about.md) | Why the project exists |
| [../todo.md](../todo.md) | Planned features |
| [../AGENTS.md](../AGENTS.md) | What an AI coding agent reads before it changes anything |

## Keeping this current

- A change in behavior updates the file in "How each part works" that describes it, in the same commit.
- A change that adds a module, crosses a boundary in [architecture.md](architecture.md), or reverses a decision adds a record under [decisions/](decisions/README.md).
- A new document is added to the tables above.
