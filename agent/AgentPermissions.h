#pragma once

#include <QString>

// The permission types of one `agents` entry. They are in their own header,
// with no code behind it, so the .crlf reader in project/ can name them
// without depending on the rest of the agent module.

// How the editor answers one kind of agent request. Review applies to writes:
// the change is shown as a diff and waits to be accepted.
enum class AgentAccess { Allow, Ask, Review, Deny };

// Read: files, editor state, problems, git status, and the terminal's text.
// Write: fs/write_text_file and _crlf/fs/delete. Terminal: running a command or typing into the
// user's terminal. Agents: starting another agent as a worker, with _crlf/agent/spawn.
enum class AgentAction { Read, Write, Terminal, Agents };

// The `permissions` object of one `agents` entry in a .crlf file.
struct AgentPermissions
{
    AgentAccess read = AgentAccess::Allow;
    AgentAccess write = AgentAccess::Review;
    AgentAccess terminal = AgentAccess::Ask;
    AgentAccess agents = AgentAccess::Ask;
};

// allow, ask, review, or deny. Anything else is `fallback`.
inline AgentAccess accessNamed(const QString &name, AgentAccess fallback)
{
    if (name == QLatin1String("allow"))
        return AgentAccess::Allow;
    if (name == QLatin1String("ask"))
        return AgentAccess::Ask;
    if (name == QLatin1String("review"))
        return AgentAccess::Review;
    if (name == QLatin1String("deny"))
        return AgentAccess::Deny;
    return fallback;
}
