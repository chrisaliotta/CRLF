#pragma once

#include "agent/AgentPolicy.h"
#include "agent/AgentSession.h"

#include <QHash>
#include <QMap>
#include <QObject>

#include <functional>

class AgentPanel;
class ProcessOrchestrator;
class SourceControl;
class TabWorkspace;
class TerminalSessions;

// Answers the agent's requests on the UI thread with the editor's own
// services: open buffers, files, git status, problems, and the terminal.
// Every request passes AgentPolicy first; a question goes to the Agent panel.
// Each method is one handler in a table, so adding one leaves the rest
// alone. See docs/agent.md.
class AgentHost : public QObject
{
    Q_OBJECT

public:
    AgentHost(AgentSession *session, AgentPanel *panel, TabWorkspace *tabs, SourceControl *sourceControl,
              TerminalSessions *terminals, ProcessOrchestrator *orchestrator, QObject *parent = nullptr);

    // A new session: its working directory, the project's permissions, and
    // the folder inside the working directory it is held to, if any.
    void begin(const QString &workingDirectory, const AgentPermissions &permissions, const QString &scope);
    void handle(const AgentRequest &request);
    // For the hub, which answers the _crlf/agent/ requests this host hands
    // it: the reply, the refusal, and the question to the user that
    // starting another agent is put behind (the `agents` permission).
    void answer(const QJsonValue &id, const QJsonValue &result);
    void refuse(const QJsonValue &id, int code, const QString &message);
    void authorizeAgents(const AgentRequest &request, const QString &title, const QString &detail,
                         std::function<void()> allowed);
    // Absolute. A relative path is resolved against the working directory.
    QString resolve(const QString &path) const { return m_policy.resolve(path); }
    // On: terminal actions inside the working directory run without a
    // card, and the terminal cards already waiting are answered as allowed,
    // which is how a paused agent resumes. Off: the next one asks again.
    void setAutopilot(bool on);
    // Sends Ctrl+C to the user's terminal this session last typed into,
    // when it is still open. A command already running there is not
    // stopped by taking autopilot away.
    void interruptTerminal();

signals:
    // Autopilot allowed a terminal action the user would otherwise have
    // been asked about. `what` is the command line or the text typed.
    void ranUnattended(const QString &what);
    // A request to start or direct another agent. The hub answers it.
    void agentRequested(const AgentRequest &request);

private:
    using Handler = void (AgentHost::*)(const AgentRequest &);

    void readFile(const AgentRequest &request);
    void writeFile(const AgentRequest &request);
    // A write as far as the policy goes. An open tab keeps its text, as it
    // does when the explorer deletes its file.
    void deleteFile(const AgentRequest &request);
    void requestPermission(const AgentRequest &request);
    void createTerminal(const AgentRequest &request);
    void editorState(const AgentRequest &request);
    void problems(const AgentRequest &request);
    void gitStatus(const AgentRequest &request);
    void listTerminals(const AgentRequest &request);
    void readTerminal(const AgentRequest &request);
    void sendTerminal(const AgentRequest &request);

    // The id of the terminal a request names, or of the one in use when it
    // names none. The id comes from the model: when the window has no such
    // terminal the request is rejected and the id returned is empty.
    QString terminalFor(const AgentRequest &request);
    // False, with the request rejected, when the user closed the terminal
    // while its card was waiting.
    bool terminalStillOpen(const QJsonValue &id, const QString &terminal);
    // The Processes key of one file read or write. It carries the agent's
    // id, so two agents' work does not share a key.
    QString ioKey();
    // What a scoped agent is told about: a path inside its scope. An agent
    // without a scope is told about every open file, as before.
    bool visible(const QString &path) const;
    // What a refused agent is told. A path outside the scope is named.
    QString denial(AgentAction action, const QString &path) const;
    // Runs `allowed` when the policy, or the user on a card, permits it.
    void authorize(const AgentRequest &request, AgentAction action, const QString &path, const QString &title,
                   const QString &detail, std::function<void()> allowed);
    // The open buffer, or the file read on the pool. `exists` is false for
    // a file that is neither open nor on disk.
    void currentText(const QString &path, std::function<void(bool exists, const QString &text)> done);
    void reviewWrite(const AgentRequest &request, const QString &path, const QString &text);
    void applyWrite(const AgentRequest &request, const QString &path, const QString &text);
    void reply(const QJsonValue &id, const QJsonValue &result);
    void reject(const QJsonValue &id, int code, const QString &message);
    QString shown(const QString &path) const;

    AgentSession *m_session;
    AgentPanel *m_panel;
    TabWorkspace *m_tabs;
    SourceControl *m_sourceControl;
    TerminalSessions *m_terminals;
    ProcessOrchestrator *m_orchestrator;
    QHash<QString, Handler> m_handlers;
    QString m_root;
    AgentPolicy m_policy;
    int m_reads = 0;
    // A terminal card that is waiting for an answer and that autopilot may
    // give: its card in the panel, and what it would run.
    struct Waiting
    {
        int card = 0;
        QString what;
    };
    // In the order they were asked.
    QMap<int, Waiting> m_waiting;
    int m_asked = 0;
    // The user's terminal this session last typed into. Empty before the first.
    QString m_typedInto;
};
