#include "agent/AgentController.h"

#include "agent/AgentHost.h"
#include "agent/AgentPanel.h"
#include "editor/CodeEditor.h"
#include "io/PathCompare.h"
#include "process/ProcessOrchestrator.h"
#include "process/UiPost.h"
#include "workspace/OutputPanel.h"
#include "workspace/TabWorkspace.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QPointer>
#include <QFileSystemWatcher>
#include <QSettings>
#include <QTextCursor>
#include <QTimer>

#include <algorithm>

namespace {

constexpr auto kShowThinkingSetting = "agentShowThinking";
// Autopilot's budget: it switches itself off after this many commands, or
// this long, whichever comes first, counted from when it was switched on.
constexpr int kAutopilotCommands = 25;
constexpr int kAutopilotMinutes = 15;

bool sameAgent(const AgentSettings &a, const AgentSettings &b)
{
    return a.name == b.name && a.process.command == b.process.command
           && a.process.workingDirectory == b.process.workingDirectory && a.permissions.read == b.permissions.read
           && a.permissions.write == b.permissions.write && a.permissions.terminal == b.permissions.terminal
           && a.permissions.agents == b.permissions.agents && a.scope == b.scope;
}

QString endNote(const QString &stopReason)
{
    if (stopReason == QLatin1String("cancelled"))
        return QStringLiteral("Stopped.");
    if (stopReason == QLatin1String("max_tokens"))
        return QStringLiteral("The agent reached its token limit.");
    if (stopReason == QLatin1String("max_turn_requests"))
        return QStringLiteral("The agent reached its limit of requests for one turn.");
    if (stopReason == QLatin1String("refusal"))
        return QStringLiteral("The agent declined.");
    return {};
}

} // namespace

AgentController::AgentController(AgentSession *session, AgentHost *host, AgentPanel *panel, TabWorkspace *tabs,
                                 OutputPanel *output, ProcessOrchestrator *orchestrator,
                                 std::function<CommandVariables()> variables, const QString &entry,
                                 const QString &scope, bool fixedEntry, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_host(host)
    , m_panel(panel)
    , m_tabs(tabs)
    , m_output(output)
    , m_orchestrator(orchestrator)
    , m_watcher(new QFileSystemWatcher(this))
    , m_variables(std::move(variables))
    , m_chosen(entry)
    , m_scope(scope)
    , m_fixedEntry(fixedEntry)
{
    m_panel->setEntryLocked(fixedEntry);
    connect(m_session, &AgentSession::ready, this, [this](const QString &name) {
        m_ready = true;
        m_panel->setStatus(QStringLiteral("%1 is ready").arg(name));
        m_restored.clear();
        m_restoring = true;
        restoreNextOption();
        emit changed();
    }, Qt::QueuedConnection);
    connect(m_session, &AgentSession::configOptionsChanged, this, [this](const QList<AgentConfigOption> &options) {
        m_options = options;
        m_panel->setConfigOptions(options);
        if (m_restoring)
            restoreNextOption();
    }, Qt::QueuedConnection);
    connect(m_session, &AgentSession::updated, m_panel, &AgentPanel::applyUpdate, Qt::QueuedConnection);
    connect(m_session, &AgentSession::updated, this, &AgentController::follow, Qt::QueuedConnection);
    connect(m_panel, &AgentPanel::cardsChanged, this, &AgentController::changed);
    connect(m_session, &AgentSession::requested, m_host, &AgentHost::handle, Qt::QueuedConnection);
    connect(m_session, &AgentSession::turnEnded, this, &AgentController::ended, Qt::QueuedConnection);
    connect(m_session, &AgentSession::failed, this, [this](const QString &message) {
        m_panel->addNote(message);
        // An agent that failed before it was ready will not become ready.
        // It is ended, so the next message, or New, starts it afresh, and
        // an agent waiting for it is told.
        if (!m_ready)
            stop();
        m_panel->setStatus(message);
    }, Qt::QueuedConnection);
    m_autopilotLimit = new QTimer(this);
    m_autopilotLimit->setSingleShot(true);
    m_autopilotLimit->setInterval(kAutopilotMinutes * 60 * 1000);
    connect(m_autopilotLimit, &QTimer::timeout, this, [this] {
        switchAutopilot(false, QStringLiteral("Autopilot switched itself off after %1 minutes. Switch it on again "
                                              "to go on.").arg(kAutopilotMinutes));
    });
    connect(m_host, &AgentHost::ranUnattended, this, &AgentController::countUnattended);
    connect(m_panel, &AgentPanel::autopilotRequested, this, &AgentController::setAutopilot);
    connect(m_panel, &AgentPanel::stopEverythingRequested, this, &AgentController::emergencyStop);

    connect(m_session, &AgentSession::stopped, this, [this] {
        halt();
        m_panel->setStatus(QStringLiteral("%1 exited. The next message starts it again.").arg(m_running.name));
    }, Qt::QueuedConnection);
    connect(m_session, &AgentSession::terminalOutput, m_output, &OutputPanel::record, Qt::QueuedConnection);
    connect(m_session, &AgentSession::terminalState, m_output, &OutputPanel::setState, Qt::QueuedConnection);

    connect(m_panel, &AgentPanel::agentChosen, this, [this](const QString &name) {
        if (name == m_chosen)
            return;
        m_chosen = name;
        emit entryChosen(name);
        watchCurrent();
        restart();
    });
    connect(m_panel, &AgentPanel::restartRequested, this, &AgentController::restart);
    connect(m_panel, &AgentPanel::configOptionChosen, this, [this](const QString &id, const QVariant &value) {
        // A choice the agent says belongs to this conversation is not kept
        // for the next one.
        const bool remembered = std::all_of(m_options.cbegin(), m_options.cend(), [&id](const AgentConfigOption &option) {
            return option.id != id || option.remembered;
        });
        if (remembered)
            QSettings().setValue(optionSetting(id), value);
        setOption(id, value);
    });
    m_panel->setShowThinking(QSettings().value(kShowThinkingSetting, true).toBool());
    connect(m_panel, &AgentPanel::showThinkingToggled, this,
            [](bool show) { QSettings().setValue(kShowThinkingSetting, show); });
    connect(m_panel, &AgentPanel::promptSubmitted, this, &AgentController::submit);
    connect(m_panel, &AgentPanel::attachRequested, this, &AgentController::pickAttachments);
    connect(m_panel, &AgentPanel::filesDropped, this, &AgentController::attach);
    connect(m_panel, &AgentPanel::cancelRequested, this, &AgentController::cancelTurn);
    connect(m_panel, &AgentPanel::locationActivated, this, [this](const QString &path, int line) {
        m_tabs->revealDefinition(path, 0, qMax(1, line), 1);
    });
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
        m_watcher->addPath(path);
        if (!m_started)
            return;
        restart();
        m_panel->addNote(QStringLiteral("Started again because %1 changed.").arg(QFileInfo(path).fileName()));
    });
}


void AgentController::setAgents(const QList<AgentSettings> &agents)
{
    m_agents = agents;
    QStringList names;
    for (const AgentSettings &agent : agents)
        names.append(agent.name);
    // A conversation opened for one entry, with a scope or by another
    // agent, does not move to a different entry when its own goes. An
    // empty list is the project being read again, with every entry held
    // until workspace trust is known: the choice is kept for when they
    // come back.
    if (!names.contains(m_chosen) && !m_fixedEntry && !names.isEmpty())
        m_chosen = names.first();
    m_panel->setAgents(names, m_chosen);
    watchCurrent();

    const AgentSettings *agent = current();
    if (m_started && (agent == nullptr || !sameAgent(*agent, m_running))) {
        stop();
        m_interrupted = true;
    }
    if (m_started)
        return;
    // An agent this stopped is started again once its entry is back, as a
    // reload of the project has always done. One the user ended stays ended.
    if (m_interrupted && agent != nullptr) {
        start();
        return;
    }
    m_panel->setStatus(agent != nullptr ? QString()
                       : m_fixedEntry   ? QStringLiteral("The agent %1 is no longer in the .crlf files.").arg(m_chosen)
                                        : QStringLiteral("Add an agent to the `agents` list in a .crlf file to start "
                                                         "one."));
    emit changed();
}

void AgentController::ensureStarted()
{
    if (!m_started && current() != nullptr)
        start();
}

void AgentController::restart()
{
    m_panel->clearTranscript();
    m_queued.clear();
    if (current() != nullptr)
        start();
}

void AgentController::stop()
{
    const bool running = m_started;
    halt();
    if (running)
        m_panel->setStatus(QStringLiteral("%1 was ended. The next message starts it again.").arg(m_running.name));
    QMetaObject::invokeMethod(m_session, [session = m_session] { session->stop(); }, Qt::QueuedConnection);
}

void AgentController::halt()
{
    const bool busy = m_busy;
    m_started = false;
    m_ready = false;
    m_busy = false;
    m_restoring = false;
    m_tool.clear();
    m_queued.clear();
    m_panel->setBusy(false);
    m_panel->dismissAll();
    m_panel->setConfigOptions({});
    m_panel->clearUsage();
    resetAutopilot();
    // Whoever waits for this agent's turn is told that it will not end.
    if (busy) {
        m_stopReason = QStringLiteral("ended");
        emit turnFinished(m_stopReason);
    }
    emit changed();
}

AgentState AgentController::state() const
{
    if (!m_started)
        return AgentState::Ended;
    if (!m_ready)
        return AgentState::Starting;
    if (!m_panel->waitingTitle().isEmpty())
        return AgentState::Waiting;
    return m_busy ? AgentState::Working : AgentState::Ready;
}

QString AgentController::activity() const
{
    return state() == AgentState::Waiting ? m_panel->waitingTitle() : state() == AgentState::Working ? m_tool : QString();
}

QString AgentController::scope() const
{
    if (!m_scope.isEmpty())
        return m_scope;
    const AgentSettings *agent = m_started ? &m_running : current();
    return agent != nullptr ? agent->scope : QString();
}

void AgentController::follow(const AgentUpdate &update)
{
    if (update.kind == AgentUpdateKind::AgentText) {
        m_reply += update.text;
        return;
    }
    if (update.kind != AgentUpdateKind::ToolCall && update.kind != AgentUpdateKind::ToolCallUpdate)
        return;
    // The tool the agent is in the middle of, for the graph.
    const bool finished = update.status == QLatin1String("completed") || update.status == QLatin1String("failed");
    if (finished)
        m_tool.clear();
    else if (!update.title.isEmpty())
        m_tool = update.title;
    emit changed();
}

void AgentController::ask(const QString &text)
{
    submit(text, {}, false);
}

bool AgentController::canAutopilot() const
{
    // A scoped agent's commands always ask, so there is nothing for
    // autopilot to do for it.
    return m_started && m_running.permissions.terminal != AgentAccess::Deny && scope().isEmpty();
}

void AgentController::setAutopilot(bool on)
{
    switchAutopilot(on, on ? QStringLiteral("Autopilot is on. Terminal actions run without asking, up to %1 "
                                            "commands or %2 minutes.").arg(kAutopilotCommands).arg(kAutopilotMinutes)
                           : QStringLiteral("Autopilot is off. The next terminal action asks."));
}

void AgentController::switchAutopilot(bool on, const QString &note)
{
    if (on == m_autopilot || (on && !canAutopilot()))
        return;
    m_autopilot = on;
    m_unattended = 0;
    if (on)
        m_autopilotLimit->start();
    else
        m_autopilotLimit->stop();
    m_panel->setAutopilot(on);
    if (!note.isEmpty())
        m_panel->addNote(note);
    emit autopilotChanged(on);
    emit changed();
    // Last: switching on answers the cards that were waiting, and each of
    // those is counted against the budget that starts here.
    m_host->setAutopilot(on);
}

void AgentController::resetAutopilot()
{
    switchAutopilot(false, QString());
    m_panel->setAutopilotAvailable(canAutopilot());
}

void AgentController::countUnattended(const QString &what)
{
    m_panel->addNote(QStringLiteral("Autopilot ran: %1").arg(what.simplified()));
    if (++m_unattended < kAutopilotCommands)
        return;
    switchAutopilot(false, QStringLiteral("Autopilot switched itself off after %1 commands. Switch it on again to "
                                          "go on.").arg(kAutopilotCommands));
}

void AgentController::emergencyStop()
{
    switchAutopilot(false, QString());
    m_panel->addNote(QStringLiteral("Stopped: autopilot is off, and what the agent was running was "
                                    "interrupted."));
    if (m_busy)
        cancelTurn();
    QMetaObject::invokeMethod(m_session, [session = m_session] { session->killTerminals(); }, Qt::QueuedConnection);
    m_host->interruptTerminal();
}

void AgentController::killTerminal(const QString &terminalId)
{
    QMetaObject::invokeMethod(m_session, [session = m_session, terminalId] { session->killTerminal(terminalId); },
                              Qt::QueuedConnection);
}

const AgentSettings *AgentController::current() const
{
    for (const AgentSettings &agent : m_agents) {
        if (agent.name == m_chosen)
            return &agent;
    }
    return nullptr;
}

void AgentController::start()
{
    m_running = *current();
    m_interrupted = false;
    m_started = true;
    m_ready = false;
    m_restoring = false;
    m_busy = !m_queued.isEmpty();
    m_panel->setBusy(m_busy);
    m_panel->dismissAll();
    m_panel->setConfigOptions({});
    m_panel->clearUsage();
    m_tool.clear();
    m_host->begin(m_running.process.workingDirectory, m_running.permissions, scope());
    resetAutopilot();
    m_panel->setScope(scope().isEmpty() ? QString()
                                        : QDir::toNativeSeparators(QDir(m_running.process.workingDirectory)
                                                                       .relativeFilePath(scope())));
    m_panel->setStatus(QStringLiteral("Starting %1\u2026").arg(m_running.name));
    const AgentLaunch launch{m_running.name, m_running.process.command, m_running.process.workingDirectory,
                             m_variables(), scope()};
    m_orchestrator->submit(m_session->key(), m_running.name, launch.workingDirectory, 0, launch.command,
                           [session = m_session, launch] { session->start(launch); }, ProcessLane::Hold);
    emit changed();
}

void AgentController::attach(const QStringList &paths)
{
    // A drop can carry folders, and only files can be linked. Telling them
    // apart reads the disk, which can be a slow share.
    QPointer<AgentController> alive(this);
    m_orchestrator->submit(QStringLiteral("agent-attach:%1:%2").arg(m_session->id()).arg(++m_attachments), QStringLiteral("Agent attach"),
                           QString(), 0, paths.join(QLatin1Char('\n')), [alive, paths] {
        QStringList files;
        for (const QString &path : paths) {
            if (QFileInfo(path).isFile())
                files.append(absolutePath(path));
        }
        postToUi(alive, [alive, files] { alive->m_panel->addAttachments(files); });
    });
}

void AgentController::pickAttachments()
{
    const AgentSettings *agent = current();
    const QStringList paths = QFileDialog::getOpenFileNames(
        m_panel, QStringLiteral("Attach Files"), agent != nullptr ? agent->process.workingDirectory : QString());
    if (!paths.isEmpty())
        attach(paths);
}

void AgentController::submit(const QString &text, const QStringList &files, bool attachCurrentFile)
{
    AgentPrompt prompt;
    prompt.text = text;
    CodeEditor *editor = m_tabs->currentEditor();
    if (attachCurrentFile && editor != nullptr && !editor->filePath().isEmpty()) {
        prompt.files.append(editor->filePath());
        const QString selection = editor->selectedTextPlain();
        if (!selection.isEmpty()) {
            prompt.selectionPath = editor->filePath();
            prompt.selection = selection;
        }
    }
    // The file in front may also be one of the attached files.
    for (const QString &file : files) {
        if (prompt.files.isEmpty() || !samePath(prompt.files.first(), file))
            prompt.files.append(file);
    }
    m_panel->addUserMessage(text, prompt.files);
    if (current() == nullptr) {
        m_panel->addNote(QStringLiteral("No agent is set up for this project."));
        return;
    }
    if (m_ready && !m_busy) {
        send(prompt);
        return;
    }
    m_queued.append(prompt);
    m_busy = true;
    m_reply.clear();
    m_panel->setBusy(true);
    ensureStarted();
    emit changed();
}

void AgentController::send(const AgentPrompt &prompt)
{
    m_busy = true;
    m_reply.clear();
    m_panel->setBusy(true);
    m_panel->setStatus(QStringLiteral("%1 is working\u2026").arg(m_running.name));
    emit changed();
    QMetaObject::invokeMethod(m_session, [session = m_session, prompt] { session->prompt(prompt); },
                              Qt::QueuedConnection);
}

void AgentController::cancelTurn()
{
    m_panel->dismissAll();
    // Nothing has been sent yet while the agent starts or takes its settings.
    if (!m_ready || m_restoring) {
        m_queued.clear();
        m_busy = false;
        m_panel->setBusy(false);
        m_stopReason = QStringLiteral("cancelled");
        emit turnFinished(m_stopReason);
        emit changed();
        return;
    }
    QMetaObject::invokeMethod(m_session, [session = m_session] { session->cancel(); }, Qt::QueuedConnection);
}

void AgentController::ended(const QString &stopReason)
{
    m_busy = false;
    m_panel->setBusy(false);
    m_panel->dismissAll();
    m_panel->setStatus(QStringLiteral("%1 is ready").arg(m_running.name));
    const QString note = endNote(stopReason);
    if (!note.isEmpty())
        m_panel->addNote(note);
    m_tool.clear();
    m_stopReason = stopReason;
    emit turnFinished(stopReason);
    emit changed();
    if (!m_queued.isEmpty())
        send(m_queued.takeFirst());
}

void AgentController::setOption(const QString &id, const QVariant &value)
{
    QMetaObject::invokeMethod(m_session, [session = m_session, id, value] { session->setConfigOption(id, value); },
                              Qt::QueuedConnection);
}

void AgentController::restoreNextOption()
{
    for (const AgentConfigOption &option : std::as_const(m_options)) {
        if (m_restored.contains(option.id) || !option.remembered)
            continue;
        const QVariant stored = QSettings().value(optionSetting(option.id));
        if (!stored.isValid())
            continue;
        // The settings store hands a bool back as text.
        const bool boolean = option.type == QLatin1String("boolean");
        const QVariant wanted = boolean ? QVariant(stored.toBool()) : QVariant(stored.toString());
        bool offered = boolean;
        for (const AgentConfigChoice &choice : option.choices)
            offered = offered || choice.value == wanted.toString();
        if (!offered || wanted == option.currentValue)
            continue;
        m_restored.insert(option.id);
        setOption(option.id, wanted);
        return;
    }
    m_restoring = false;
    if (!m_queued.isEmpty())
        send(m_queued.takeFirst());
}

QString AgentController::optionSetting(const QString &id) const
{
    return QStringLiteral("agentOptions/%1/%2").arg(m_running.name, id);
}

void AgentController::watchCurrent()
{
    if (!m_watcher->files().isEmpty())
        m_watcher->removePaths(m_watcher->files());
    const AgentSettings *agent = current();
    if (agent != nullptr && !agent->process.watch.isEmpty())
        m_watcher->addPaths(agent->process.watch);
}
