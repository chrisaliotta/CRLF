# 0022: A save is written off the UI thread, and the tab stays modified until it lands

- **Status:** accepted
- **Date:** 2026-11-19
- **Modules:** `workspace/TabWorkspace`, `agent/AgentHost`, `app/`

## Context

Saving wrote the file on the UI thread. On a WSL share or a network drive the window stalled for the length of the write, which is the stall rule 1 forbids ([0002](0002-nothing-blocks-the-ui-thread.md)).

## Decision

Save takes the text on the UI thread and writes it on the orchestrator's pool, for every file. Save returns before the bytes are on disk.

- The tab stays modified until the write is confirmed. It is then marked saved only if the document has not been edited since the text was taken.
- A write that fails leaves the tab modified and is reported on the status bar.
- Whatever needs the outcome waits for it: closing a tab with Save chosen closes it when the write succeeds, the agent's write is answered when it lands, and closing a window with unsaved documents waits for their writes.

## Rationale

- The modified mark is the user's only evidence of whether the text is safe. Clearing it before the write lands would say "saved" about a file that may not be.
- Comparing the document's revision keeps an edit typed during a slow write from being marked saved.
- One rule for every path is simpler than deciding which folders are slow, and a local write that takes a millisecond is not made worse by it.

## Alternatives rejected

- **Asynchronous only for WSL and network paths.** Two code paths, and "slow" is not known from the path: an external drive or a virus scanner makes a local write slow too.
- **Keeping Save synchronous.** Breaks rule 1 in the most common action in the editor.

## Consequences

- Code that saves cannot assume the file is on disk on the next line. It passes a function that runs when the write has finished, with whether it succeeded.
- Two saves of one document are written in the order they were asked for.
- With Remember Unsaved Edits on, exit does not wait for anything: the session snapshot carries the text of every modified tab, including one whose write is still in flight.
- The file watcher sees the editor's own write. The reload compares the file with the buffer and does nothing when they are equal.
- Reading a file's bytes for the hex view moves off the UI thread the same way.
- Explorer file operations and the session snapshot still run on the UI thread (findings T3, T4).

## Sources

[review/2026-11-findings.md](../review/2026-11-findings.md), findings T2 and T9.
