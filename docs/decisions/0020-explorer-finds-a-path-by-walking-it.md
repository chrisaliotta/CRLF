# 0020: The explorer finds a path by walking it, not by an index

- **Status:** accepted
- **Date:** 2026-11-19
- **Modules:** `explorer/ExplorerModel`

## Context

The explorer looks a row up by path constantly: for each folder the watch names, when each listing finishes, for each listed folder on a full refresh, and when a file is revealed. The lookup visited every row in the tree and cleaned both paths at every comparison. A build or a branch switch names many folders at once, so the cost was the number of changed folders times the size of the tree, on the UI thread. [todo.md](../../todo.md) recorded the result as a laggy explorer.

## Decision

`ExplorerModel::find` cleans the path once, checks that it lies under the root, and walks down one name at a time, looking for each name among the entries of the folder it has reached, including the files shown inside that folder's virtual folders. The model keeps no map from path to row.

## Rationale

- The cost is the depth of the path times the entries of each folder on the way, with a name comparison and no allocation per entry. That removes the tree's size from the cost.
- A map from path to row would answer in constant time and hold a second copy of every path, so its memory grows with the tree, for a lookup that is already cheap enough ([principles](../principles.md) rule 2).
- A map has to be kept right through inserts, removals, renames of whole subtrees, and files moving into and out of virtual folders. The walk reads the tree that is already there, so it cannot be stale.

## Alternatives rejected

- **A hash from lower-cased path to row.** Rejected for the memory and the upkeep above.
- **Leaving the lookup and coalescing refreshes instead.** Fewer lookups, each still as slow.

## Consequences

- A row's path must equal its parent's path plus its name. A rename rewrites the paths below it, and a virtual folder keeps the path of the directory it is shown in.
- A folder with many thousands of entries costs a linear scan per lookup that passes through it. If that shows in a profile, sort-aware search within one folder is the next step, not a global map.
- Each listing and each finished task still publishes the full record list to the Processes page (finding M5). If the explorer is still slow under a burst of changes, that is where to look next.

## Sources

[review/2026-11-findings.md](../review/2026-11-findings.md), finding M4; `tests/ExplorerModelTests.cpp`.
