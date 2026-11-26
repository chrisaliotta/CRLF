# 0030: A .crlf file's own variables are filled in when the file is read

- **Status:** accepted
- **Date:** 2026-11-25
- **Modules:** `project/ProjectCommands`, `project/ProjectMerge`, `project/WorkspaceSeed`, `process/CommandVariables`

## Context

The shipped agents named their price list as `--prices "${appDir}/prices.json"` on every command line. Copy Application Files to Workspace rewrote the script and rule paths in its copy of the application file and copied those files, but did neither for the price list, so a copied workspace still read the application folder's. The request was for a way to define a value in a `.crlf` file and override it from another, in place of redefining each agent's whole command line.

The `${...}` names were a fixed list filled in when a command starts. Workspace trust ([0009](0009-workspace-trust-outside-the-project.md)) pins the command line of each entry it holds, and runs an application file's entry without asking when its line names nothing in the project.

## Decision

A `.crlf` file may have `variables`, an object of names and string values. `${name}` in a `command` is replaced by the value.

- **They are filled in as the files are read,** in `project/ProjectCommands`, not at launch. The editor's own names in a value are left for the launch.
- **They merge by name, first definition wins,** as every key does ([0008](0008-crlf-files-merge-first-definition-wins.md)). That is the override: a workspace file defines the name again.
- **The editor's own names cannot be defined.**
- **A value is not read again** for the file's own names.
- **They apply to `command` only.**
- **A command that uses a workspace file's variable is the workspace's for trust,** whichever file its entry is in.
- **The application file's variables come with any key a workspace inherits.**
- **Copy Application Files to Workspace** copies the application's `prices.json` into the workspace's `.crlf` folder and rewrites `${appDir}/prices.json` in its copy of the settings.
- **The shipped application file names its price list once,** as the variable `prices`.

## Rationale

- Filling the names in at the boundary keeps the rest of the program as it was: the runners, the review, and the pin all see one command line, and it is the one that runs. Filled in at launch, the pin would hold `${prices}` and a changed value would run without the review.
- An application entry runs untrusted because its author is the user. A workspace variable in that line makes part of it someone else's, so it has to be held like a workspace entry, or defining a variable would be a way to run text without trust.
- Leaving the editor's names in a value means a path given as `${appDir}/...` still becomes a Linux path in a WSL distro, by the code that already does that.
- No variable built from another keeps the result of a merge easy to predict: each name has one value, from one file.
- An `inherit` list that named `agents` and not `variables` would have left `${prices}` unfilled in every inherited agent, with no error.
- The price list is part of what the settings name, so a copy meant to stand alone has to carry it.

## Alternatives rejected

- **Overriding by redefining the entry.** It was the only way before, and it repeats a long command line for each agent to change one path.
- **Only fixing the copy.** It mends the reported case and leaves the next value that differs between two workspaces with the same problem.

## Consequences

- A variable cannot be used in `cwd`, `watch`, or `scope`.
- A workspace that overrides a variable used by the application's agents has those agents held until the folder is trusted. That is new for a workspace that only inherited before.
- An existing `application.crlf` in the application folder is not replaced by an upgrade, so it keeps `${appDir}/prices.json` written out until its owner edits it. Both spellings work.
- The copy rewrites four spellings and no others; a price list named some other way is left pointing where it did.
- A typo in a name is not reported: an undefined `${name}` is left for the shell, as before.

## Sources

The question and the request of 2026-11-25.
