# Code style: happy path, say it once, comments say why

The practices are in `docs/architecture.md` under Validation and Practices. The reasoning is `docs/decisions/0017-validate-at-the-boundary.md`.

- Validate input once, where it enters: a file, a script's output, a protocol message, the result of a write. No guards or fallbacks below that.
- No null checks on objects that always exist. Pass a required collaborator to the constructor.
- Do not add an interface for one implementation. A hard dependency is fine.
- Search before writing a helper: `io/PathCompare.h`, `io/NamePattern.h`, `process/UiPost.h`.
- Comments explain why: the constraint, the platform quirk, the bug that shaped the line. Not what the code does.
- C++17, Qt 6 Widgets, four spaces, `QStringLiteral` and `QLatin1String` for literals, as the surrounding code does.
- Logic that decides how an IDE feature behaves is a script, not C++. Ask before compiling it in.
