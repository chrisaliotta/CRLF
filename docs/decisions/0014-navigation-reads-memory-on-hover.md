# 0014: Definition navigation is an in-memory index; hover never reads the disk

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from [navigation.md](../navigation.md)
- **Modules:** `editor/SymbolIndex`, `editor/ExternalLookup`, `editor/ImportAliases`, `editor/TailwindNames`, `syntax/SymbolScanner`

## Context

Ctrl+hover underlines a name that can be opened, and it runs on the UI thread on every mouse move. A project can hold `node_modules` with hundreds of thousands of files.

## Decision

Scans run on the pool and fill an index of names and positions kept on the UI thread. Hover reads only that index and one short regex over the current line. What counts as a declaration is a list of regexes in each language's JSON file. `node_modules` is never walked; a name that resolves to no project file is marked external on hover and looked up under `node_modules` on click, on a worker, with caps on file size and file count.

## Rationale

- Hover must never block ([0002](0002-nothing-blocks-the-ui-thread.md)), so it may only read memory.
- The index holds names and positions, not file contents, to keep memory low.
- Declarations live in language JSON so a language is added without C++ ([0007](0007-resources-are-files-beside-the-program.md)). C++ holds only what a pattern cannot express: imports, stylesheet keys, Tailwind, and the external lookup.
- Every scan carries a generation number and a stale result is dropped, which makes debouncing and rescoping safe without locks.
- Hover detection is regex-based per line. Unusual formatting can miss a link; that is accepted in exchange for zero parsing cost.

## Alternatives rejected

- **Indexing `node_modules`.** Too many files; external code is resolved on click instead.
- **An incremental name map.** `rebuild()` regenerates the whole map after each scan, chosen for simplicity. To be revisited if profiling shows a cost.

## Consequences

- The limits in [navigation.md](../navigation.md#limits) (1 MiB per source file, 8 MiB per declaration file, 24 files per package click, 120 per global click, depth 4) are part of the design.
- `exportTarget` must return when a `package.json` `exports` value is not a string, array, or object. An earlier version recursed forever on common packages and overflowed the worker's stack. Any rewrite of that reader needs the same check.
- External navigation is TypeScript and JavaScript only.
- One path breaks the hover rule today: import aliases (`tsconfig`, Vite) are read from disk the first time a name is hovered in each folder. Finding T5.

## The JavaScript-specific code is on its way out

`ExternalLookup`, `ImportAliases`, `TailwindNames`, and the class-attribute handling in `CodeEditor` are about 1,150 lines of TypeScript, React, Tailwind, and Sass knowledge compiled into the editor. A language server answers the same question, and the autocomplete script already runs one. Decided 2026-11-19: Ctrl+click asks the completion script for a definition, and this code stays only as the fallback until the script covers what it does. [0021](0021-definitions-come-from-the-completion-script.md) has the order, and the condition for removing it.

The index itself, and the hover rule above, stay.

## Sources

[navigation.md](../navigation.md).
