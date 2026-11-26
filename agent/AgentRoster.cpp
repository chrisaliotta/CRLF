#include "agent/AgentRoster.h"

#include "io/PathCompare.h"

#include <QDir>

#include <algorithm>

int AgentRoster::add(int parent, const QString &scope)
{
    m_members.append({++m_next, parent, scope});
    return m_next;
}

void AgentRoster::remove(int id)
{
    m_members.removeIf([id](const Member &member) { return member.id == id; });
    for (Member &member : m_members) {
        if (member.parent == id)
            member.parent = 0;
    }
}

void AgentRoster::setScope(int id, const QString &scope)
{
    for (Member &member : m_members) {
        if (member.id == id)
            member.scope = scope;
    }
}

const AgentRoster::Member *AgentRoster::find(int id) const
{
    const auto found = std::find_if(m_members.cbegin(), m_members.cend(),
                                    [id](const Member &member) { return member.id == id; });
    return found == m_members.cend() ? nullptr : &*found;
}

bool AgentRoster::contains(int id) const
{
    return find(id) != nullptr;
}

int AgentRoster::parent(int id) const
{
    return find(id)->parent;
}

QString AgentRoster::scope(int id) const
{
    return find(id)->scope;
}

QList<int> AgentRoster::workers(int id) const
{
    QList<int> found;
    for (const Member &member : m_members) {
        if (member.parent == id)
            found.append(member.id);
    }
    return found;
}

QList<int> AgentRoster::ids() const
{
    QList<int> found;
    for (const Member &member : m_members)
        found.append(member.id);
    return found;
}

bool AgentRoster::owns(int parent, int worker) const
{
    const Member *member = find(worker);
    return member != nullptr && parent != 0 && member->parent == parent;
}

QString AgentRoster::refusal(int parent, const QString &scope, const QString &bound) const
{
    const Member *starter = find(parent);
    if (starter->parent != 0)
        return QStringLiteral("An agent that was started by another agent cannot start agents.");
    if (full())
        return QStringLiteral("This window already has %1 agents, which is the most it holds.").arg(kMaxAgents);
    if (!scope.isEmpty() && !pathInside(scope, bound)) {
        return QStringLiteral("The scope %1 is not inside that agent's folder, %2.")
            .arg(QDir::toNativeSeparators(scope), QDir::toNativeSeparators(bound));
    }
    if (!starter->scope.isEmpty() && (scope.isEmpty() || !pathInside(scope, starter->scope))) {
        return QStringLiteral("You are scoped to %1, so an agent you start has to be scoped inside it.")
            .arg(QDir::toNativeSeparators(starter->scope));
    }
    return {};
}
