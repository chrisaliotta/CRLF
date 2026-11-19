# Architecture: where code goes and which module may include which

Read `docs/architecture.md` before adding a file, a class, or an `#include` of another folder.

- Each folder at the root is a module. A feature's widgets, controller, and process client share a folder.
- Includes point downward: `app` → features (`agent`, `git`, `services`, `explorer`) → `workspace` → `editor`, `hex`, `terminal`, `project` → `syntax`, `process` → `io`.
- Only `app/` includes `app/`.
- A feature that runs a program is a session (orchestrator thread), a controller (UI thread, holds the state), and a panel.
- `MainWindow` constructs and connects. It holds widgets, actions, and controllers only.

The cross-feature includes that are allowed are listed in that document. Another one needs a decision record.
