#pragma once

#include "agent/AgentController.h"
#include "agent/AgentRoster.h"
#include "project/ProjectCommands.h"

#include <QJsonValue>
#include <QList>
#include <QObject>
#include <QStringList>

#include <functional>

class AgentHost;
class AgentPanel;
class AgentSession;
class OutputPanel;
class ProcessOrchestrator;
class ProcessRouter;
class QThread;
class SourceControl;
class TabWorkspace;
class TerminalSessions;

// One agent as the Agent panel's tabs and the agent graph show it.
struct AgentInfo
{
    int id = 0;
    // The agent that started this one, or 0 for one the user opened.
    int parent = 0;
    // What the tab and the node are labelled: the name its orchestrator
    // gave it, or its entry's, with a number when two would read the same.
    QString name;
    QString entry;
    // The folder it is held to, absolute. Empty for none.
    QString scope;
    AgentState state = AgentState::Ended;
    // The tool it is running, or the title of the card it waits at.
    QString activity;
    bool autopilot = false;
    bool canAutopilot = false;
};

// The agents of one window. Each is a session on the orchestrator thread
// with its host, controller, and panel on the UI thread; this class opens
// and ends them, routes the Processes page to the right one, and answers
// the requests by which one agent starts and directs others. The Agent
// panel shows its panels as tabs and the agent graph draws what it reports.
// See docs/decisions/0027-several-agents-per-window.md and
// docs/decisions/0029-orchestration-is-five-editor-methods.md.
class AgentHub : public QObject
{
    Q_OBJECT

public:
    // What every agent of the window is built with.
    struct Services
    {
        ProcessOrchestrator *orchestrator = nullptr;
        // The orchestrator's thread, where each session lives.
        QThread *thread = nullptr;
        TabWorkspace *tabs = nullptr;
        SourceControl *sourceControl = nullptr;
        TerminalSessions *terminals = nullptr;
        OutputPanel *output = nullptr;
        // The ${...} values a starting agent's command is filled with.
        std::function<CommandVariables()> variables;
        // Workspace trust, asked on the session's thread before it starts.
        std::function<bool(const QString &id)> launchAllowed;
    };

    AgentHub(const Services &services, ProcessRouter *router, QObject *parent = nullptr);

    // The project's `agents`, handed to every conversation.
    void setAgents(const QList<AgentSettings> &agents);
    QStringList entries() const;
    QString workingDirectory(const QString &entry) const;
    // The entry a first conversation opens with: the one last used.
    QString defaultEntry() const;

    // Opens a conversation with an `agents` entry and starts its agent.
    // `scope` holds it to a folder inside the entry's working directory.
    // Returns its id, or 0 when the window is full or the scope is not in
    // that folder, which `refused` then says.
    int open(const QString &entry, const QString &scope = QString());
    // Opens one with the default entry when there is none and there are
    // entries: what showing the Agent panel does.
    void ensureOne();
    // Ends the agent and its workers and forgets the agent: its tab closed.
    void close(int id);
    // Ends the agent's process and its workers'. It stays listed as ended,
    // with its transcript, and a message to it starts it again.
    void terminate(int id);
    // The emergency stop, for one agent and for all of them.
    void stop(int id);
    void stopAll();
    void setAutopilot(int id, bool on);
    void toggleAutopilot(int id);
    void autopilotOff();
    int autopilotCount() const;
    void attach(int id, const QStringList &paths);

    bool contains(int id) const;
    QList<AgentInfo> agents() const;
    AgentInfo info(int id) const;
    AgentPanel *panel(int id) const;
    // For the window, which stops and deletes them on their thread as it closes.
    QList<AgentSession *> sessions() const;

signals:
    void opened(int id);
    // The agent is about to be forgotten. It can still be asked about.
    void closed(int id);
    void entriesChanged();
    // What info(id) answers changed.
    void changed(int id);
    void autopilotCountChanged(int count);
    // Why an agent could not be opened.
    void refused(const QString &message);

private:
    struct Unit
    {
        int id = 0;
        // The name an orchestrator gave it. Empty for the entry's.
        QString given;
        AgentSession *session = nullptr;
        AgentHost *host = nullptr;
        AgentController *controller = nullptr;
        AgentPanel *panel = nullptr;
    };
    // An agent waiting, with _crlf/agent/wait, for a worker's turn to end.
    struct Waiter
    {
        int worker = 0;
        int parent = 0;
        QJsonValue request;
    };

    const Unit *find(int id) const;
    const AgentSettings *entry(const QString &name) const;
    // The folder an entry's agent cannot be taken out of: its scope, or
    // its working directory without one.
    static QString bound(const AgentSettings &settings);
    int create(const QString &entry, const QString &scope, int parent, const QString &given, bool fixedEntry);
    // The _crlf/agent/ requests of agent `id`.
    void handle(int id, const AgentRequest &request);
    void spawn(int id, const AgentRequest &request);
    // The worker a request names, or 0 with the request refused: the id
    // comes from a model, and an agent reaches only the workers it started.
    int workerFor(int id, const AgentRequest &request);
    QJsonObject turnResult(int worker) const;
    void finishWaits(int worker);

    Services m_services;
    QList<AgentSettings> m_agents;
    QList<Unit> m_units;
    AgentRoster m_roster;
    QList<Waiter> m_waiters;
};
