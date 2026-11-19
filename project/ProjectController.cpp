#include "project/ProjectController.h"

#include "io/ProgramPaths.h"
#include "process/ProcessOrchestrator.h"
#include "process/UiPost.h"
#include "project/TrustBar.h"

#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QPointer>
#include <QSettings>
#include <QTimer>

namespace {

// The name of the application file in use, among those in the application folder.
constexpr auto kApplicationFileSetting = "applicationFile";
constexpr int kChangeDelayMs = 200;

QTimer *changeTimer(QObject *parent)
{
    auto *timer = new QTimer(parent);
    timer->setSingleShot(true);
    timer->setInterval(kChangeDelayMs);
    return timer;
}

} // namespace

ProjectController::ProjectController(ProcessOrchestrator *orchestrator, TrustBar *bar, Start start, QObject *parent)
    : QObject(parent)
    , m_orchestrator(orchestrator)
    , m_bar(bar)
    , m_start(std::move(start))
    , m_gate(new ProjectTrustGate(this))
    , m_watcher(new QFileSystemWatcher(this))
    , m_filesChanged(changeTimer(this))
    , m_folderChanged(changeTimer(this))
{
    m_gate->setOrchestrator(m_orchestrator);
    connect(m_gate, &ProjectTrustGate::checked, this, &ProjectController::trustChecked);
    connect(m_gate, &ProjectTrustGate::blocked, this, &ProjectController::updateBar, Qt::QueuedConnection);

    connect(m_bar, &TrustBar::reviewRequested, this, &ProjectController::review);
    connect(m_bar, &TrustBar::trustRequested, this, [this] { m_gate->schedule(TrustFollowup::Trust); });
    connect(m_bar, &TrustBar::restrictRequested, this, [this] {
        m_gate->restrictFolder();
        reload();
    });

    connect(m_watcher, &QFileSystemWatcher::fileChanged, m_filesChanged, qOverload<>(&QTimer::start));
    connect(m_filesChanged, &QTimer::timeout, this, [this] { reload(true); });
    // A settings file was added to the project root or removed from it. The
    // services start again only when their own settings changed.
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, m_folderChanged, qOverload<>(&QTimer::start));
    connect(m_folderChanged, &QTimer::timeout, this, [this] { reload(); });
}

QString ProjectController::applicationFile() const
{
    return activeApplicationFile(applicationFolder(), QSettings().value(kApplicationFileSetting).toString());
}

void ProjectController::chooseApplicationFile(const QString &name)
{
    QSettings().setValue(kApplicationFileSetting, name);
    reload();
}

void ProjectController::reload(bool restart)
{
    const QString start = m_start();
    const int generation = ++m_generation;
    const QString folder = applicationFolder();
    const QString program = programDirectory();
    QPointer<ProjectController> alive(this);
    m_orchestrator->submit(QStringLiteral("project"), QStringLiteral("Project"), start, 0,
                           start.isEmpty() ? QFileInfo(applicationFile()).fileName() : start,
                           [alive, start, folder, program, generation, restart] {
        // The settings a user had before the application folder keep applying.
        const QString adopted = seedApplicationFolder(folder, program);
        if (!adopted.isEmpty())
            QSettings().setValue(kApplicationFileSetting, adopted);
        const Project project = projectFor(
            start, activeApplicationFile(folder, QSettings().value(kApplicationFileSetting).toString()));
        postToUi(alive, [alive, project, generation, restart] {
            // The file was renamed on disk, whether or not a newer load has
            // replaced this one.
            if (!project.renamedFrom.isEmpty())
                emit alive->legacyRenamed(project.renamedFrom, project.renamedTo, project.directory);
            if (generation == alive->m_generation)
                alive->apply(project, restart);
        });
    });
}

void ProjectController::save(const QString &directory, std::function<bool(const QString &directory)> write)
{
    QPointer<ProjectController> alive(this);
    m_orchestrator->submit(QStringLiteral("project-save"), QStringLiteral("Project"), directory, 0, directory,
                           [alive, directory, write] {
        const bool saved = write(directory);
        postToUi(alive, [alive, saved] {
            if (saved)
                alive->reload();
            else
                emit alive->message(QStringLiteral("Couldn't write the workspace settings"));
        });
    });
}

bool ProjectController::holds(const QString &id) const
{
    return m_pending || (m_gate->decision() != TrustDecision::Allow && m_gate->pin().gates(id));
}

QList<AgentSettings> ProjectController::startableAgents(const Project &project) const
{
    // The pin is still on the pool. No agent starts from a guess.
    if (!m_gate->ready())
        return {};
    QList<AgentSettings> agents;
    for (const AgentSettings &agent : project.agents) {
        if (!holds(QStringLiteral("agent:") + agent.name))
            agents.append(agent);
    }
    return agents;
}

bool ProjectController::allowsCommand(const QString &name)
{
    // allows() does not touch the disk. A pin that is still being read, or
    // one that refuses this command, opens the review once that read ends.
    if (m_gate->allows(QStringLiteral("command:") + name))
        return true;
    m_gate->schedule(TrustFollowup::Review);
    return false;
}

void ProjectController::review()
{
    if (!m_directory.isEmpty())
        m_gate->schedule(TrustFollowup::Review);
}

void ProjectController::apply(const Project &project, bool restart)
{
    const QStringList watched = m_watcher->files() + m_watcher->directories();
    if (!watched.isEmpty())
        m_watcher->removePaths(watched);
    m_directory = project.directory;
    // `files` is never empty: the application file applies when nothing else does.
    m_watcher->addPaths(project.files + project.syntax.watch + project.autocomplete.watch);
    if (!m_directory.isEmpty())
        m_watcher->addPath(m_directory);

    emit loaded(project);
    if (!project.error.isEmpty())
        emit message(project.error);

    m_project = project;
    m_restart = restart;
    m_gate->setProject(project);
    // Scripts stay off until the pool reports the pin. This returns at once.
    m_pending = true;
    emit executablesChanged(project, restart);
    updateBar();
    m_gate->schedule(TrustFollowup::None);
}

void ProjectController::trustChecked(TrustFollowup followup)
{
    if (followup == TrustFollowup::Trust || followup == TrustFollowup::Restrict) {
        reload();
        return;
    }
    m_pending = false;
    emit executablesChanged(m_project, m_restart);
    updateBar();
    if (followup != TrustFollowup::Review)
        return;
    const TrustChoice choice =
        execTrustReview(m_bar->window(), trustReviewText(m_gate->pin(), m_gate->difference()));
    if (choice == TrustChoice::Trust) {
        m_gate->schedule(TrustFollowup::Trust);
    } else if (choice == TrustChoice::Restrict) {
        m_gate->restrictFolder();
        reload();
    }
}

void ProjectController::updateBar()
{
    const TrustDecision decision = m_gate->decision();
    if (m_gate->ready() && (decision == TrustDecision::Untrusted || decision == TrustDecision::Mismatch))
        m_bar->showDecision(decision, m_gate->difference());
    else
        m_bar->hide();
}
