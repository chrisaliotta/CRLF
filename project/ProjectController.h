#pragma once

#include "project/ProjectCommands.h"
#include "project/ProjectTrustGate.h"

#include <QObject>

#include <functional>

class ProcessOrchestrator;
class QFileSystemWatcher;
class QTimer;
class TrustBar;

// The project in use: finds and reads its .crlf files off the UI thread,
// reads them again when one changes, and decides, with the trust gate, which
// of its programs may start. It announces the result; the window hands each
// part to the feature it belongs to. See docs/crlf.md.
class ProjectController : public QObject
{
    Q_OBJECT

public:
    // Where the search for the project starts: the scoped folder, or the
    // focused file when no folder is scoped.
    using Start = std::function<QString()>;

    ProjectController(ProcessOrchestrator *orchestrator, TrustBar *bar, Start start, QObject *parent = nullptr);

    // Asked by each process client, on its own thread, before it starts.
    ProjectTrustGate *gate() const { return m_gate; }
    // The project root. Empty when only the application file applies.
    const QString &directory() const { return m_directory; }

    // The application file in use: the one chosen under View > Edit
    // Defaults > Application Settings, or application.crlf.
    QString applicationFile() const;
    void chooseApplicationFile(const QString &name);

    // Reads the project again. `restart` also restarts the services once the
    // files are read, because a .crlf file or a script it watches changed.
    void reload(bool restart = false);
    // Runs `write` on the pool with `directory`, the folder whose workspace
    // files take an edited setting, then reloads the project.
    void save(const QString &directory, std::function<bool(const QString &directory)> write);

    // True while `id` may not start: the pin is still being read, or the
    // folder is not trusted to run it.
    bool holds(const QString &id) const;
    // The agents the panel may start. None while the pin is being read.
    QList<AgentSettings> startableAgents(const Project &project) const;
    // False when the command is held. The review is then opened once the
    // pin has been read.
    bool allowsCommand(const QString &name);
    // File > Workspace Scripts.
    void review();

signals:
    // The settings that only change what is shown: groups, hide, icons,
    // indent, navigation, git.
    void loaded(const Project &project);
    // What may run changed: once with everything held while the pin is
    // read, and again when it is known. `restart` is reload()'s.
    void executablesChanged(const Project &project, bool restart);
    // A legacy file named `.crlf` was renamed as the project loaded.
    void legacyRenamed(const QString &from, const QString &to, const QString &directory);
    void message(const QString &text);

private:
    void apply(const Project &project, bool restart);
    void trustChecked(TrustFollowup followup);
    void updateBar();

    ProcessOrchestrator *m_orchestrator;
    TrustBar *m_bar;
    Start m_start;
    ProjectTrustGate *m_gate;
    // The settings files in use, every file the services list under `watch`,
    // and the project root, where a settings file can appear or go. One save
    // fires several changes, so they are gathered by m_filesChanged, and
    // those of the folder by m_folderChanged.
    QFileSystemWatcher *m_watcher;
    QTimer *m_filesChanged;
    QTimer *m_folderChanged;
    QString m_directory;
    // A newer reload replaces one that has not been applied yet.
    int m_generation = 0;
    // The project whose pin is in flight or was just applied, and whether
    // that load restarts the services once the pin is known.
    Project m_project;
    bool m_restart = false;
    bool m_pending = false;
};
