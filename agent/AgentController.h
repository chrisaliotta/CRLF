#pragma once

#include "agent/AgentSession.h"
#include "project/ProjectCommands.h"

#include <QList>
#include <QObject>
#include <QSet>
#include <QStringList>

#include <functional>

class AgentHost;
class AgentPanel;
class OutputPanel;
class ProcessOrchestrator;
class QFileSystemWatcher;
class QTimer;
class TabWorkspace;

// What one agent is doing, as the Agent panel's tabs and the agent graph
// show it. Waiting: a card of its is open and it cannot go on until the
// user answers. Ended: its process is not running.
enum class AgentState { Starting, Ready, Working, Waiting, Ended };

// One conversation: starts and stops its agent and carries each turn
// between its panel and its session. The session runs on the orchestrator
// thread; this object and the host stay on the UI thread. A window has one
// of these for each agent, made by AgentHub. See docs/agent.md.
class AgentController : public QObject
{
    Q_OBJECT

public:
    // `variables` gives the ${...} values a starting agent's command is
    // filled with. `entry` is the `agents` entry the conversation opens
    // with. `scope` holds the conversation to a folder whatever the entry
    // says; empty leaves the entry's own. `fixedEntry` takes the choice of
    // another entry away, for a conversation that was opened for this one.
    AgentController(AgentSession *session, AgentHost *host, AgentPanel *panel, TabWorkspace *tabs,
                    OutputPanel *output, ProcessOrchestrator *orchestrator,
                    std::function<CommandVariables()> variables, const QString &entry, const QString &scope,
                    bool fixedEntry, QObject *parent = nullptr);

    // The project's `agents`. A running agent whose entry changed or disappeared
    // is stopped; the next prompt starts it again.
    void setAgents(const QList<AgentSettings> &agents);
    // Starts the chosen agent unless it is already running.
    void ensureStarted();
    // A new session, with an empty transcript.
    void restart();
    void stop();
    // Adds files to the next message: from the Attach button, a drop on the
    // panel, or the explorer. This is where the paths enter, so it is where
    // anything that is not a file is left out.
    void attach(const QStringList &paths);
    // Autopilot: the agent's terminal actions run without a card. It is the
    // user's to switch on, for the running session only: it is not kept in
    // the settings, no .crlf key sets it, and a new session starts without
    // it. Switching it off pauses the agent at its next terminal action,
    // and switching it on again resumes it. It switches itself off when its
    // budget of commands or minutes is used up. Ignored while no agent is
    // running or the project denies the terminal.
    // See docs/decisions/0026-autopilot-overrides-the-terminal-permission.md.
    void setAutopilot(bool on);
    // The emergency stop: autopilot off, the turn cancelled, the agent's own
    // commands killed, and Ctrl+C sent to the terminal it typed into.
    void emergencyStop();
    bool autopilot() const { return m_autopilot; }
    // An agent is running that the project lets use the terminal, and it
    // has no scope.
    bool canAutopilot() const;
    // From the Processes page.
    void killTerminal(const QString &terminalId);

    AgentState state() const;
    // The tool the agent is running, or the title of the card it waits at.
    QString activity() const;
    // The `agents` entry in use, and the folder the agent is held to: the
    // conversation's scope, or else the entry's. Empty for none.
    QString entry() const { return m_chosen; }
    QString scope() const;
    // A message from an orchestrating agent. It is sent, or waits its turn,
    // as one typed in the panel does.
    void ask(const QString &text);
    bool busy() const { return m_busy; }
    // What the agent said in its last turn, and how that turn ended:
    // ACP's stop reason, or "ended" when the agent stopped under it.
    QString lastReply() const { return m_reply; }
    QString lastStopReason() const { return m_stopReason; }

signals:
    void autopilotChanged(bool on);
    // The state, the activity, the entry, or autopilot changed.
    void changed();
    void turnFinished(const QString &stopReason);
    // The user picked another entry for this conversation.
    void entryChosen(const QString &name);

private:
    const AgentSettings *current() const;
    void start();
    void send(const AgentPrompt &prompt);
    // The Attach button: a file dialog that opens in the agent's folder.
    void pickAttachments();
    // `files` are the attached ones. The file in front is sent first when
    // `attachCurrentFile` is set, and once when it is also attached.
    void submit(const QString &text, const QStringList &files, bool attachCurrentFile);
    void cancelTurn();
    void ended(const QString &stopReason);
    void watchCurrent();
    void setOption(const QString &id, const QVariant &value);
    // Sends the next remembered setting that the new session offers and
    // does not already have, one at a time, because one choice (the model)
    // can change what the others offer. Queued prompts wait for the last.
    void restoreNextOption();
    // Where the choice for one of the running agent's settings is kept.
    QString optionSetting(const QString &id) const;
    // The agent is not running any more: by stop(), or because it exited.
    void halt();
    // Keeps the last reply and the tool in use from the session's updates.
    void follow(const AgentUpdate &update);
    // `note` goes in the transcript. An empty one says nothing.
    void switchAutopilot(bool on, const QString &note);
    // A session began or ended: autopilot is off, and whether it can be
    // switched on is announced again.
    void resetAutopilot();
    void countUnattended(const QString &what);

    AgentSession *m_session;
    AgentHost *m_host;
    AgentPanel *m_panel;
    TabWorkspace *m_tabs;
    OutputPanel *m_output;
    ProcessOrchestrator *m_orchestrator;
    QFileSystemWatcher *m_watcher = nullptr;
    std::function<CommandVariables()> m_variables;
    QList<AgentSettings> m_agents;
    QString m_chosen;
    // The conversation's own scope. Empty leaves the entry's.
    QString m_scope;
    bool m_fixedEntry = false;
    // The agent was stopped because the project's entries changed under it.
    bool m_interrupted = false;
    QString m_tool;
    QString m_reply;
    QString m_stopReason;
    // The entry the running process was started from.
    AgentSettings m_running;
    bool m_started = false;
    bool m_ready = false;
    bool m_busy = false;
    QList<AgentPrompt> m_queued;
    // What the session last said it offers.
    QList<AgentConfigOption> m_options;
    bool m_restoring = false;
    QSet<QString> m_restored;
    // Numbers each attach, for its Processes key.
    int m_attachments = 0;
    bool m_autopilot = false;
    // What autopilot has run since it was last switched on, and the timer
    // that ends it.
    int m_unattended = 0;
    QTimer *m_autopilotLimit = nullptr;
};
