# Testing: what a test is for, and how to build and run

The policy is in `docs/architecture.md` under Tests. The commands are in `AGENTS.md` under Build and test.

- A test confirms one behavior the application is meant to have.
- The file opens with what the suite confirms and why it exists. Each case says what would go wrong without it. `tests/ProjectTests.cpp` is the model.
- Use the real thing where it is cheap: a real git, a real child process, a real temporary folder. Do not mock the project's own classes.
- Do not write tests for coverage or to pin an implementation detail.
- Build and run every suite before saying a change is done: `cmake --build build`, then `ctest --test-dir build --output-on-failure`.
- `TabWorkspace`, `CodeEditor`, and `MainWindow` have no automated tests. Say what was and was not exercised by hand.
