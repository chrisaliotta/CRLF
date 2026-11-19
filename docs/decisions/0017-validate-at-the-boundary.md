# 0017: Validate where input enters, and take the happy path after that

- **Status:** accepted
- **Date:** backfilled 2026-11-19 from the project's coding rules, [navigation.md](../navigation.md), and [diagnostics.md](../diagnostics.md)
- **Modules:** all

## Context

Code written defensively at every level checks the same value several times, carries fallback branches that never run, and hides the one check that matters among the ones that do not. The November 2026 review counted 20 null checks on an orchestrator that is always present.

## Decision

Input is validated once, at the point it enters the process, and only where the output is not deterministic: a file on disk, a script's output, a protocol message, a path sent by a model, the result of a write. Below that point, code assumes its data and its collaborators are what they should be. There are no guards or fallback behavior at each level.

## Rationale

- One check per input is easy to find and easy to test.
- A fallback for a case that cannot occur is untested code that looks intentional to the next reader.
- A null check on an object that is always constructed says the author was not sure of the design; the fix is to pass the object to the constructor.

## Alternatives rejected

- **Defensive checks throughout.** Rejected by the project's rules.

## Consequences

- The boundaries are listed in [architecture.md](../architecture.md#validation). A new kind of input adds a row there and one checking function.
- A check stays where the thing checked is really optional (the current tab may be the hex view) or where an operation can fail for reasons outside the program.
- A failed write is such a boundary. `DocumentFile::save` reports whether the file was written, and a tab whose save failed stays modified. Before this was recorded, a failed save marked the tab as saved (finding C1).
- A crash on impossible input is preferred to continuing with a guess; the tests and the boundary checks are what keep the input possible.

## Sources

The project's coding rules as given for the November 2026 review; [navigation.md](../navigation.md), goal 5; [diagnostics.md](../diagnostics.md), goal 4.
