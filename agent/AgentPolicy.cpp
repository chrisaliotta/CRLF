#include "agent/AgentPolicy.h"

#include <QDir>

namespace {

#ifdef Q_OS_WIN
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;
#else
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif

} // namespace

AgentPolicy::AgentPolicy(const QString &root, const AgentPermissions &permissions, const QString &scope)
    : m_root(QDir::cleanPath(QDir::fromNativeSeparators(root)))
    , m_scope(scope.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(scope)))
    , m_permissions(permissions)
{
}

QString AgentPolicy::resolve(const QString &path) const
{
    const QString native = QDir::fromNativeSeparators(path);
    return QDir::cleanPath(QDir::isAbsolutePath(native) ? native : m_root + QLatin1Char('/') + native);
}

bool AgentPolicy::inside(const QString &path) const
{
    const QString clean = resolve(path);
    return clean.compare(folder(), kPathCase) == 0 || clean.startsWith(folder() + QLatin1Char('/'), kPathCase);
}

bool AgentPolicy::canGrant(AgentAction action, const QString &path) const
{
    return inside(path) && !(scoped() && action == AgentAction::Terminal);
}

AgentAccess AgentPolicy::decide(AgentAction action, const QString &path) const
{
    return decide(action, path, m_autopilot);
}

bool AgentPolicy::unattended(AgentAction action, const QString &path) const
{
    return decide(action, path, m_autopilot) == AgentAccess::Allow
           && decide(action, path, false) != AgentAccess::Allow;
}

AgentAccess AgentPolicy::decide(AgentAction action, const QString &path, bool autopilot) const
{
    AgentAccess access = action == AgentAction::Read       ? m_permissions.read
                         : action == AgentAction::Write    ? m_permissions.write
                         : action == AgentAction::Terminal ? m_permissions.terminal
                                                           : m_permissions.agents;
    if (access == AgentAccess::Deny)
        return access;
    const bool within = inside(path);
    if (scoped()) {
        if (!within && (action == AgentAction::Read || action == AgentAction::Write))
            return AgentAccess::Deny;
        if (action == AgentAction::Terminal)
            return AgentAccess::Ask;
    }
    if (within && (m_granted.contains(int(action)) || (autopilot && action == AgentAction::Terminal)))
        return AgentAccess::Allow;
    if (!within && access == AgentAccess::Allow)
        return AgentAccess::Ask;
    return access;
}

void AgentPolicy::grant(AgentAction action)
{
    m_granted.insert(int(action));
}
