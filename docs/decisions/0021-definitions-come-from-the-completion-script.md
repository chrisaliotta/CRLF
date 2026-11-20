# 0021: Ctrl+click asks the completion script for a definition

- **Status:** accepted
- **Date:** 2026-11-19
- **Modules:** `services/CompletionSession`, `services/CompletionController`, `workspace/TabWorkspace`, `editor/`, `scripts/autocomplete.py`

## Context

Definition navigation is the largest piece of feature logic compiled into the editor. The index of project names is driven by language JSON, which fits the project's rules. Around it sit about 1,150 lines of C++ that know one ecosystem: `package.json` exports, `@types`, pnpm layouts, `tsconfig` paths, Vite aliases, Tailwind classes, Sass variables. A language server answers "where is this defined" for any language it serves, and `scripts/autocomplete.py` already runs one for completion in C, C++, and C#.

## Decision

The autocomplete protocol has a `definition` request. On Ctrl+click:

1. A name the built-in index resolves to a project file opens at once, as before.
2. Any other name, including one the index marks as external, is sent to the completion script when the session serves that file. The script asks the language server (`textDocument/definition`) and replies with a path, line, and column, or with nothing.
3. When the script is off, does not serve the file, or replies with nothing, the built-in external lookup runs, while it still exists.

Hover is unchanged: it reads the index in memory and never waits on the script.

The built-in JavaScript-specific code (`ExternalLookup`, `ImportAliases`, `TailwindNames`, and the class-attribute handling in `CodeEditor`) is removed in a later change, once the script route has been used on real projects and covers what is relied on.

## Rationale

- This is the bodyless rule applied to navigation ([0001](0001-bodyless-front-end.md)): the editor asks, a script decides.
- Staging it keeps navigation working where no language server is installed, and lets the script's answers be compared with the built-in ones before anything is deleted.
- The index answers first because it is instant, needs no server, and already sees unsaved buffers. A click on a project name does not get slower.
- The request rides the session that is already running, so there is no second process and no second protocol.

## Alternatives rejected

- **Moving it all out in one change.** Navigation would stop for every file whose language server is not installed, and nothing would show whether the script covers Tailwind and Sass names.
- **Keeping the code as a shipped exception.** It would keep growing one ecosystem at a time, in C++.
- **Asking the script on hover.** Hover runs on every mouse move and may only read memory ([0014](0014-navigation-reads-memory-on-hover.md)).

## Consequences

- A name only the language server knows is not underlined on hover. Ctrl+click on it still asks the script and opens the answer. Underlining from the server would need a cache of its answers; that is not built.
- A reply is matched by id and document revision, like a completion, and dropped when a newer click or an edit has overtaken it.
- The shipped script has no provider for TypeScript, JavaScript, or stylesheets. Until it has, a click in those files goes to the built-in lookup, exactly as before, and the new request serves C, C++, and C#.
- Before the built-in code is deleted: add those providers to the script, then confirm that a Tailwind language server resolves class names to theme variables, and that stylesheet names (classes, ids, Sass variables and mixins) resolve through a CSS server. If they do not, that part stays or the link is dropped; either is a new record.
- Finding T5 (import aliases read on the UI thread at first hover) goes away with `ImportAliases`.

## Sources

[review/2026-11-findings.md](../review/2026-11-findings.md), finding B1; [autocomplete.md](../autocomplete.md); [navigation.md](../navigation.md).
