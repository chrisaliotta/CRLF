# Start here: what to read before changing CRLF, and the five rules

Read `AGENTS.md` in the project root before any change. It names the documents to read and the rules every change keeps.

In short:

1. Nothing blocks the UI thread.
2. Start fast, use little memory.
3. The editor is the front end; feature logic belongs in a script behind a protocol.
4. Ship a starting script; let the user replace it.
5. One folder per module, includes point downward, `MainWindow` holds no feature state.

The full text is `docs/principles.md`. Fetch the other rules that bear on the task: `architecture`, `threading`, `code-style`, `testing`, `decisions`.
