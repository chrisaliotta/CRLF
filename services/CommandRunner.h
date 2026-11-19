#pragma once

#include "process/CommandVariables.h"
#include "project/ProjectCommands.h"

#include <QHash>
#include <QObject>

#include <functional>

class ProcessOrchestrator;
class QProcess;

// Text of the focused editor for a command whose output is "editor".
// active is false in the hex view; that launch keeps its output in the panel.
struct EditorFeed
{
    bool active = false;
    QString text;
};

// Owns one process per project command. A command keeps running until it
// exits or stop() kills its process tree, so a dev server stays up and a
// build is the same mechanism that happens to finish.
class CommandRunner : public QObject
{
    Q_OBJECT

public:
    explicit CommandRunner(QObject *parent = nullptr);
    ~CommandRunner() override;

    // The Processes key of one command, and the family they share.
    static QString keyFor(const QString &name) { return keyPrefix() + name; }
    static QString keyPrefix() { return QStringLiteral("command:"); }

    void setOrchestrator(ProcessOrchestrator *orchestrator) { m_orchestrator = orchestrator; }
    // requestLaunch reads the providers on this object's thread, then starts
    // the process back here. Restarts take the same path.
    void setUi(QObject *ui) { m_ui = ui; }

    void setProject(const QList<ProjectCommand> &commands);
    // Asked again every time a command starts, including a restart, so
    // ${file} and the rest follow the document focused at that moment.
    void setContextProvider(std::function<CommandVariables(const QString &command)> provider);
    // Asked when a command's output is "editor", at the same moment as the
    // context, so stdin is the document that document's variables describe.
    void setEditorInputProvider(std::function<EditorFeed(const QString &name)> provider);
    // Asked on this thread immediately before the process starts. False
    // leaves the command unstarted. Empty allows every command.
    void setLaunchAllowed(std::function<bool(const QString &id)> allowed) { m_allowed = std::move(allowed); }
    void requestLaunch(const QString &name);
    void start(const QString &name);
    void stop(const QString &name);
    void stopAll();
    bool isRunning(const QString &name) const;
    bool sendsOutputToEditor(const QString &name) const;

signals:
    void outputReceived(const QString &name, const QString &text);
    // Standard output of an "editor" command that exited 0. The file on
    // disk is untouched; the receiver replaces the editor this launch read.
    void editorOutput(const QString &name, const QString &text);
    // exitCode is negative when the user stopped the command.
    void stateChanged(const QString &name, bool running, int exitCode);

private:
    struct Running;

    const ProjectCommand *command(const QString &name) const;
    void launch(const QString &name);
    void stopTree(Running &running);
    // Panel output, or the bytes an "editor" command will apply at exit.
    // A distro's leading CRLF_PGID line is consumed here.
    void absorbStdout(const QString &name, const QByteArray &bytes);
    // Removes the payload files recorded for this launch.
    void discardPayloads(const QString &name);

    QList<ProjectCommand> m_commands;
    std::function<CommandVariables(const QString &command)> m_contextProvider;
    std::function<EditorFeed(const QString &name)> m_editorInput;
    std::function<bool(const QString &id)> m_allowed;
    QHash<QString, Running *> m_running;
    QHash<QString, CommandVariables> m_launchVars;
    QHash<QString, EditorFeed> m_launchFeed;
    ProcessOrchestrator *m_orchestrator = nullptr;
    QObject *m_ui = nullptr;
};
