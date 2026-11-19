# Principles

The rules every change to CRLF is held to. [about.md](../about.md) is why the project exists. [architecture.md](architecture.md) is how the code is organized to keep these rules, and [decisions/](decisions/README.md) records the choices made under them.

## Rules:
1. Absolutely nothing must block the main UI thread.
2. The application must load quickly and use as a little memory as possible.
3. The application is being built as a "bodyless" tool, meaning that it's primary purpose is to provide a frontend where all the backend business logic can be controlled outside of the application. This can be done through bash, python, or any other types of scripts that can be directly interfaced through either a command or IPC system.
4. The user should be able to provide their "own batteries" in terms of supplying the business logic for critical IDE functionalities; however, we will provide the starting logic (namely python scripts) should that the user is free to change or use.
5. The application should be built in a modular fashion with an orchestrator handling different processes. A dynamically linked library plugin approach will be implemented at some point in the future.

## Definition of "Bodyless"
The term comes from the concept of a "headless" systems. Headless systems are typically described as APIs that lack a frontend or user interface. Our application takes the opposite approach. We are creating a system where the focus is on creating a frontend that has all the abilities to support modern IDE functions, without the need to have these behaviors coded into the application. This allows the user to decide how they want autocomplete to behave, what LLM agent they wish to use, how code will be formatted, what scripts will be run, and how the application will look and feel.

## Code hygiene

- SOLID and DRY where they earn their place. Not everything needs an abstraction; a hard dependency on a concrete class is fine.
- Happy-path code. Validation happens once, where input enters the process, and only where the output is not deterministic. No guards or fallback behavior at every level below that.
- A test confirms a behavior the application is meant to have, and says what that behavior is and why the test exists.

## Where each rule is recorded

| Rule | Decision | How the code keeps it |
| --- | --- | --- |
| 1 | [0002](decisions/0002-nothing-blocks-the-ui-thread.md) | [processes.md](processes.md) |
| 2 | [0003](decisions/0003-qt-widgets-not-a-browser.md) | [architecture.md](architecture.md#readability-and-performance) |
| 3, 4 | [0001](decisions/0001-bodyless-front-end.md) | [autocomplete.md](autocomplete.md), [diagnostics.md](diagnostics.md), [agent.md](agent.md), [commands.md](commands.md) |
| 5 | [0016](decisions/0016-one-folder-per-module.md), [0018](decisions/0018-plugins-as-libraries.md) | [architecture.md](architecture.md) |
| Hygiene | [0017](decisions/0017-validate-at-the-boundary.md) | [architecture.md](architecture.md#validation) |
