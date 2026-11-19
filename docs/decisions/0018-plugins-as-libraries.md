# 0018: Plugins will be dynamically linked libraries

- **Status:** proposed
- **Date:** backfilled 2026-11-19 from [principles.md](../principles.md)
- **Modules:** none yet

## Context

Rule 5 in [principles.md](../principles.md) says the application is modular, with an orchestrator handling processes, and that a dynamically linked library plugin approach will be implemented at some point.

## Decision

Not yet made in detail. The stated direction is that a feature module could be built as a library the application loads, in addition to the scripts that already supply a feature's logic.

## Rationale

Not recorded beyond the rule itself. Questions to answer when the work starts:

- What should a plugin be able to do that a script behind a protocol cannot?
- Which modules are candidates? After [0016](0016-one-folder-per-module.md) each feature is a folder with a controller that `MainWindow` constructs, which is one place a plugin could attach.
- How is a plugin trusted, given [0009](0009-workspace-trust-outside-the-project.md)?

## Alternatives rejected

None recorded.

## Consequences

Until this is accepted, nothing in the code should be shaped for it. The module layout keeps the option open by keeping features out of `MainWindow` and includes pointing one way.

## Sources

[principles.md](../principles.md) rule 5.
