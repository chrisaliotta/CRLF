# Decisions: why things are the way they are, and when to record a new one

The index is `docs/decisions/README.md`. Read the records for the modules a task touches before changing them; a line that looks arbitrary may be a recorded choice.

Add a record, from `docs/decisions/template.md`, in the same commit as a change that:

- adds a module, or an include that crosses a boundary in `docs/architecture.md`;
- adds or changes a protocol between the editor and a script;
- chooses between two workable designs;
- sets a limit, a default, or a timeout;
- reverses an earlier record. Supersede the old one; do not rewrite it.

If the reason for something is not recorded, ask the user. Do not write a reason nobody gave.
