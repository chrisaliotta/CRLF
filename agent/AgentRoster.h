#pragma once

#include <QList>
#include <QString>

// Which agents a window has and how they are related: an agent the user
// opened has no parent, and one that an orchestrating agent started is that
// agent's worker. It also holds the rules a request to start or address a
// worker is checked against, where that request enters the editor: the ids
// and the scope in it come from a model. No widgets and no processes.
// See docs/decisions/0029-orchestration-is-five-editor-methods.md.
class AgentRoster
{
public:
    // The most agents one window holds, whoever opened them. Each one is a
    // process and a model conversation.
    static constexpr int kMaxAgents = 8;

    // `parent` is 0 for an agent the user opened. `scope` is the folder the
    // agent is held to, or empty for none. Returns the new agent's id; ids
    // count up and are not used twice.
    int add(int parent, const QString &scope);
    // Forgets the agent. Its workers stay, and have no parent after this.
    void remove(int id);

    // The agent's conversation moved to an entry with another scope.
    void setScope(int id, const QString &scope);

    bool contains(int id) const;
    // 0 for an agent the user opened.
    int parent(int id) const;
    QString scope(int id) const;
    QList<int> workers(int id) const;
    QList<int> ids() const;
    bool full() const { return m_members.size() >= kMaxAgents; }
    // `worker` is one that `parent` started. An agent may address no other.
    bool owns(int parent, int worker) const;

    // Why `parent` may not start a worker held to `scope`, or empty when it
    // may. `scope` is absolute, or empty for a worker with none, and
    // `bound` is the folder the worker's own entry holds it to. A worker
    // starts no workers, the window has room, and the worker's scope lies
    // inside that bound and inside the parent's scope.
    QString refusal(int parent, const QString &scope, const QString &bound) const;

private:
    struct Member
    {
        int id = 0;
        int parent = 0;
        QString scope;
    };

    const Member *find(int id) const;

    QList<Member> m_members;
    int m_next = 0;
};
