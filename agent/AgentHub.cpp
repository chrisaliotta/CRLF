#include "agent/AgentHub.h"

#include "agent/AgentHost.h"
#include "agent/AgentPanel.h"
#include "agent/AgentSession.h"
#include "agent/JsonRpc.h"
#include "io/PathCompare.h"
#include "process/ProcessRouter.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QSettings>

#include <algorithm>

namespace {

// The entry last used, which the first conversation of a window opens with.
constexpr auto kAgentSetting = "agent";
constexpr int kTaskLength = 600;

QString stateName(AgentState state)
{
    switch (state) {
    case AgentState::Starting:
        return QStringLiteral("starting");
    case AgentState::Ready:
        return QStringLiteral("ready");
    case AgentState::Working:
        return QStringLiteral("working");
    case AgentState::Waiting:
        return QStringLiteral("waiting for the user");
    case AgentState::Ended:
        break;
    }
    return QStringLiteral("ended");
}

} // namespace

AgentHub::AgentHub(const Services &services, ProcessRouter *router, QObject *parent)
    : QObject(parent)
    , m_services(services)
{
    // Cancel stops the agent, and the next message starts it again. Reload
    // starts a new session with an empty transcript. A row that outlived
    // its conversation has nothing left to act on.
    router->add(AgentSession::keyPrefix(),
                {[this](const QString &key) {
                     if (const Unit *unit = find(ProcessRouter::idOf(key).toInt()))
                         unit->controller->stop();
                 },
                 [this](const QString &key) {
                     if (const Unit *unit = find(ProcessRouter::idOf(key).toInt()))
                         unit->controller->restart();
                 }});
    // agent-terminal:<agent>:<terminal>
    router->add(AgentSession::terminalKeyPrefix(),
                {[this](const QString &key) {
                     const QString rest = ProcessRouter::idOf(key);
                     if (const Unit *unit = find(rest.section(QLatin1Char(':'), 0, 0).toInt()))
                         unit->controller->killTerminal(rest.section(QLatin1Char(':'), 1));
                 },
                 {}});
}

void AgentHub::setAgents(const QList<AgentSettings> &agents)
{
    m_agents = agents;
    for (const Unit &unit : std::as_const(m_units))
        unit.controller->setAgents(agents);
    emit entriesChanged();
}

QStringList AgentHub::entries() const
{
    QStringList names;
    for (const AgentSettings &agent : m_agents)
        names.append(agent.name);
    return names;
}

const AgentSettings *AgentHub::entry(const QString &name) const
{
    const auto found = std::find_if(m_agents.cbegin(), m_agents.cend(),
                                    [&name](const AgentSettings &agent) { return agent.name == name; });
    return found == m_agents.cend() ? nullptr : &*found;
}

QString AgentHub::workingDirectory(const QString &name) const
{
    return entry(name)->process.workingDirectory;
}

QString AgentHub::bound(const AgentSettings &settings)
{
    return settings.scope.isEmpty() ? settings.process.workingDirectory : settings.scope;
}

QString AgentHub::defaultEntry() const
{
    const QString last = QSettings().value(kAgentSetting).toString();
    return entry(last) != nullptr || m_agents.isEmpty() ? last : m_agents.first().name;
}

int AgentHub::open(const QString &name, const QString &scope)
{
    if (m_roster.full()) {
        emit refused(QStringLiteral("This window already has %1 agents. Close one to open another.")
                         .arg(AgentRoster::kMaxAgents));
        return 0;
    }
    // The folder comes from the explorer or a folder dialog.
    if (!scope.isEmpty() && !pathInside(scope, bound(*entry(name)))) {
        emit refused(QStringLiteral("%1 is not inside the folder %2 works in, %3.")
                         .arg(QDir::toNativeSeparators(scope), name,
                              QDir::toNativeSeparators(bound(*entry(name)))));
        return 0;
    }
    QSettings().setValue(kAgentSetting, name);
    return create(name, scope, 0, QString(), !scope.isEmpty());
}

void AgentHub::ensureOne()
{
    if (m_units.isEmpty() && !m_agents.isEmpty())
        open(defaultEntry());
}

int AgentHub::create(const QString &name, const QString &scope, int parent, const QString &given, bool fixedEntry)
{
    Unit unit;
    unit.id = m_roster.add(parent, scope.isEmpty() ? entry(name)->scope : scope);
    unit.given = given;
    // The session is set up here and then lives on the orchestrator's
    // thread, where every later call to it is queued.
    unit.session = new AgentSession(unit.id);
    unit.session->setOrchestrator(m_services.orchestrator);
    unit.session->setLaunchAllowed(m_services.launchAllowed);
    unit.session->moveToThread(m_services.thread);
    // The Agent panel takes the panel as a tab; until then it has no parent.
    unit.panel = new AgentPanel;
    unit.host = new AgentHost(unit.session, unit.panel, m_services.tabs, m_services.sourceControl,
                              m_services.terminals, m_services.orchestrator, this);
    unit.controller = new AgentController(unit.session, unit.host, unit.panel, m_services.tabs, m_services.output,
                                          m_services.orchestrator, m_services.variables, name, scope, fixedEntry,
                                          this);
    const int id = unit.id;
    AgentController *controller = unit.controller;
    connect(controller, &AgentController::changed, this, [this, id, controller] {
        // A conversation can be moved to an entry with another scope.
        m_roster.setScope(id, controller->scope());
        emit changed(id);
    });
    connect(controller, &AgentController::autopilotChanged, this,
            [this] { emit autopilotCountChanged(autopilotCount()); });
    connect(controller, &AgentController::entryChosen, this,
            [](const QString &chosen) { QSettings().setValue(kAgentSetting, chosen); });
    connect(controller, &AgentController::turnFinished, this, [this, id] { finishWaits(id); });
    connect(unit.host, &AgentHost::agentRequested, this,
            [this, id](const AgentRequest &request) { handle(id, request); });
    m_units.append(unit);
    emit opened(id);
    controller->setAgents(m_agents);
    controller->ensureStarted();
    return id;
}

void AgentHub::close(int id)
{
    terminate(id);
    // The tab goes first, which takes the panel out of the Agent panel
    // while the hub can still say which panel that is.
    emit closed(id);
    const auto found = std::find_if(m_units.cbegin(), m_units.cend(), [id](const Unit &unit) { return unit.id == id; });
    const Unit unit = *found;
    m_units.erase(found);
    m_roster.remove(id);
    m_waiters.removeIf([id](const Waiter &waiter) { return waiter.parent == id || waiter.worker == id; });
    delete unit.controller;
    delete unit.host;
    unit.panel->deleteLater();
    // terminate() queued the stop; the session is deleted after it, on its
    // own thread. Nothing here calls it again.
    unit.session->deleteLater();
    emit autopilotCountChanged(autopilotCount());
}

void AgentHub::terminate(int id)
{
    const QList<int> workers = m_roster.workers(id);
    for (int worker : workers)
        terminate(worker);
    find(id)->controller->stop();
}

void AgentHub::stop(int id)
{
    find(id)->controller->emergencyStop();
}

void AgentHub::stopAll()
{
    for (const Unit &unit : std::as_const(m_units))
        unit.controller->emergencyStop();
}

void AgentHub::setAutopilot(int id, bool on)
{
    find(id)->controller->setAutopilot(on);
}

void AgentHub::toggleAutopilot(int id)
{
    AgentController *controller = find(id)->controller;
    controller->setAutopilot(!controller->autopilot());
}

void AgentHub::autopilotOff()
{
    for (const Unit &unit : std::as_const(m_units))
        unit.controller->setAutopilot(false);
}

int AgentHub::autopilotCount() const
{
    return int(std::count_if(m_units.cbegin(), m_units.cend(),
                             [](const Unit &unit) { return unit.controller->autopilot(); }));
}

void AgentHub::attach(int id, const QStringList &paths)
{
    find(id)->controller->attach(paths);
}

const AgentHub::Unit *AgentHub::find(int id) const
{
    const auto found = std::find_if(m_units.cbegin(), m_units.cend(), [id](const Unit &unit) { return unit.id == id; });
    return found == m_units.cend() ? nullptr : &*found;
}

bool AgentHub::contains(int id) const
{
    return find(id) != nullptr;
}

QList<AgentInfo> AgentHub::agents() const
{
    QList<AgentInfo> all;
    for (const Unit &unit : m_units)
        all.append(info(unit.id));
    return all;
}

AgentInfo AgentHub::info(int id) const
{
    const Unit *unit = find(id);
    const auto label = [](const Unit &named) {
        return named.given.isEmpty() ? named.controller->entry() : named.given;
    };
    // Two agents that would read the same are told apart by a number.
    int number = 1;
    for (const Unit &other : m_units) {
        if (other.id < id && label(other) == label(*unit))
            ++number;
    }
    AgentInfo info;
    info.id = id;
    info.parent = m_roster.parent(id);
    info.name = number > 1 ? QStringLiteral("%1 %2").arg(label(*unit)).arg(number) : label(*unit);
    info.entry = unit->controller->entry();
    info.scope = unit->controller->scope();
    info.state = unit->controller->state();
    info.activity = unit->controller->activity();
    info.autopilot = unit->controller->autopilot();
    info.canAutopilot = unit->controller->canAutopilot();
    return info;
}

AgentPanel *AgentHub::panel(int id) const
{
    return find(id)->panel;
}

QList<AgentSession *> AgentHub::sessions() const
{
    QList<AgentSession *> all;
    for (const Unit &unit : m_units)
        all.append(unit.session);
    return all;
}

void AgentHub::handle(int id, const AgentRequest &request)
{
    AgentHost *host = find(id)->host;
    if (request.method == QLatin1String("_crlf/agent/spawn")) {
        spawn(id, request);
        return;
    }
    if (request.method == QLatin1String("_crlf/agent/list")) {
        QJsonArray workers;
        const QString root = workingDirectory(find(id)->controller->entry());
        for (int worker : m_roster.workers(id)) {
            const AgentInfo listed = info(worker);
            workers.append(QJsonObject{{QStringLiteral("agentId"), QString::number(worker)},
                                       {QStringLiteral("name"), listed.name},
                                       {QStringLiteral("agent"), listed.entry},
                                       {QStringLiteral("scope"), agentPath(root, listed.scope)},
                                       {QStringLiteral("status"), stateName(listed.state)},
                                       {QStringLiteral("activity"), listed.activity}});
        }
        host->answer(request.id, QJsonObject{{QStringLiteral("agents"), workers}});
        return;
    }
    const bool known = request.method == QLatin1String("_crlf/agent/send")
                       || request.method == QLatin1String("_crlf/agent/wait")
                       || request.method == QLatin1String("_crlf/agent/stop");
    if (!known) {
        host->refuse(request.id, RpcCode::MethodNotFound, QStringLiteral("CRLF does not answer %1").arg(request.method));
        return;
    }
    const int worker = workerFor(id, request);
    if (worker == 0)
        return;
    AgentController *controller = find(worker)->controller;
    if (request.method == QLatin1String("_crlf/agent/send")) {
        const QString text = request.params.value(QLatin1String("text")).toString().trimmed();
        if (text.isEmpty()) {
            host->refuse(request.id, RpcCode::InvalidParams, QStringLiteral("There is no text to send."));
            return;
        }
        controller->ask(text);
        host->answer(request.id, QJsonObject());
    } else if (request.method == QLatin1String("_crlf/agent/wait")) {
        if (controller->busy())
            m_waiters.append({worker, id, request.id});
        else
            host->answer(request.id, turnResult(worker));
    } else {
        terminate(worker);
        host->answer(request.id, QJsonObject());
    }
}

void AgentHub::spawn(int id, const AgentRequest &request)
{
    AgentHost *host = find(id)->host;
    const QString name = request.params.value(QLatin1String("agent")).toString();
    const QString task = request.params.value(QLatin1String("task")).toString().trimmed();
    const QString given = request.params.value(QLatin1String("name")).toString().trimmed();
    const QString asked = request.params.value(QLatin1String("scope")).toString();
    // Everything in the request comes from a model, so it is checked here.
    const AgentSettings *settings = entry(name);
    if (settings == nullptr) {
        host->refuse(request.id, RpcCode::InvalidParams,
                     QStringLiteral("There is no agent named %1. The agents are: %2.")
                         .arg(name, entries().join(QStringLiteral(", "))));
        return;
    }
    if (task.isEmpty()) {
        host->refuse(request.id, RpcCode::InvalidParams, QStringLiteral("The agent needs a task."));
        return;
    }
    // A worker that is given no scope keeps its entry's, and without one
    // takes its starter's. Whatever it is, it lies inside the entry's own.
    const QString held = !asked.isEmpty()             ? host->resolve(asked)
                         : !settings->scope.isEmpty() ? settings->scope
                                                      : m_roster.scope(id);
    const QString directory = bound(*settings);
    const QString why = m_roster.refusal(id, held, directory);
    if (!why.isEmpty()) {
        host->refuse(request.id, RpcCode::Rejected, why);
        return;
    }
    QString detail = task.size() > kTaskLength ? task.left(kTaskLength - 1) + QChar(0x2026) : task;
    if (!held.isEmpty())
        detail += QStringLiteral("\n\nScoped to %1").arg(QDir::toNativeSeparators(held));
    const QJsonValue requestId = request.id;
    host->authorizeAgents(request, QStringLiteral("Start the agent %1").arg(name), detail,
                          [this, id, host, requestId, name, held, directory, given, task] {
        // The window can have filled, or the entry gone, while the card waited.
        const QString late = entry(name) == nullptr ? QStringLiteral("The agent %1 is no longer set up.").arg(name)
                                                    : m_roster.refusal(id, held, directory);
        if (!late.isEmpty()) {
            host->refuse(requestId, RpcCode::Rejected, late);
            return;
        }
        const int worker = create(name, held, id, given, true);
        const Unit *unit = find(worker);
        unit->panel->addNote(QStringLiteral("Started by %1.").arg(info(id).name));
        unit->controller->ask(task);
        host->answer(requestId, QJsonObject{{QStringLiteral("agentId"), QString::number(worker)}});
    });
}

int AgentHub::workerFor(int id, const AgentRequest &request)
{
    const QString named = request.params.value(QLatin1String("agentId")).toVariant().toString();
    const int worker = named.toInt();
    if (m_roster.owns(id, worker))
        return worker;
    find(id)->host->refuse(request.id, RpcCode::NotFound,
                           QStringLiteral("You have not started an agent with the id %1.").arg(named));
    return 0;
}

QJsonObject AgentHub::turnResult(int worker) const
{
    const AgentController *controller = find(worker)->controller;
    return {{QStringLiteral("stopReason"), controller->lastStopReason()},
            {QStringLiteral("reply"), controller->lastReply()},
            {QStringLiteral("status"), stateName(controller->state())}};
}

void AgentHub::finishWaits(int worker)
{
    const QList<Waiter> waiting = m_waiters;
    m_waiters.removeIf([worker](const Waiter &waiter) { return waiter.worker == worker; });
    for (const Waiter &waiter : waiting) {
        if (waiter.worker == worker)
            find(waiter.parent)->host->answer(waiter.request, turnResult(worker));
    }
}
