#pragma once

#include "agent/AgentPermissions.h"

#include <QSet>
#include <QString>

// Decides each request from the agent. The paths an agent sends come from a
// model, so they are the one input the editor checks; nothing past this
// point does. See docs/agent.md.
class AgentPolicy
{
public:
    AgentPolicy() = default;
    // `root` is the session's working directory. `scope` is a folder inside
    // it that the agent is held to, or empty for the whole of it.
    AgentPolicy(const QString &root, const AgentPermissions &permissions, const QString &scope = QString());

    // Absolute and clean. A relative path is resolved against the root.
    QString resolve(const QString &path) const;
    // In the folder the agent works in: its scope, or the root without one.
    bool inside(const QString &path) const;
    // The project's setting for `action`, after any grant and after
    // autopilot. A path outside the root is never allowed without asking.
    AgentAccess decide(AgentAction action, const QString &path) const;
    // "Always allow" for the rest of the session, inside the root.
    void grant(AgentAction action);
    // Whether a card for `action` at `path` may offer "Always allow".
    bool canGrant(AgentAction action, const QString &path) const;

    // A scoped agent is refused every read and write outside its scope: it
    // does not ask, because the scope is the answer. Its terminal actions
    // always ask, whatever the setting, a grant, or autopilot says, because
    // a command, once it runs, is not confined to any folder.
    // See docs/decisions/0028-a-folder-scope-refuses-and-always-asks.md.
    bool scoped() const { return !m_scope.isEmpty(); }
    // The scope, or the root without one.
    const QString &folder() const { return scoped() ? m_scope : m_root; }

    // Autopilot allows terminal actions inside the root without asking,
    // for as long as it is on. Unlike a grant it can be taken back, and it
    // is read on every decide, so switching it off holds from the next
    // request. It never lifts a `deny`, and it leaves reads and writes
    // alone. See docs/decisions/0026-autopilot-overrides-the-terminal-permission.md.
    void setAutopilot(bool on) { m_autopilot = on; }
    bool autopilot() const { return m_autopilot; }
    // `action` at `path` is allowed only because autopilot is on: the
    // project's setting and the session's grants would have asked.
    bool unattended(AgentAction action, const QString &path) const;

private:
    AgentAccess decide(AgentAction action, const QString &path, bool autopilot) const;

    QString m_root;
    QString m_scope;
    AgentPermissions m_permissions;
    QSet<int> m_granted;
    bool m_autopilot = false;
};
