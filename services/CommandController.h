#pragma once

#include "process/CommandVariables.h"
#include "project/ProjectCommands.h"

#include <QHash>
#include <QObject>
#include <QSet>

#include <functional>

class CommandRunner;
class OutputPanel;
class ProcessOrchestrator;
class ProcessRouter;
class QMenu;
class QMenuBar;
class TabWorkspace;
class TerminalSessions;

// The project's menu commands: puts each one on the menu path it names,
// starts it with the focused document's variables, and keeps its Output log
// and its menu check mark in step. The runner lives on the orchestrator
// thread; this object stays on the UI thread. See docs/commands.md.
class CommandController : public QObject
{
    Q_OBJECT

public:
    // The ${...} values for the document in front.
    using Variables = std::function<CommandVariables()>;
    // Whether the command may start now. False when the folder is not
    // trusted to run it; the caller has then offered the review.
    using Allowed = std::function<bool(const QString &name)>;

    CommandController(CommandRunner *runner, ProcessOrchestrator *orchestrator, TabWorkspace *tabs,
                      OutputPanel *output, TerminalSessions *terminals, QMenuBar *menuBar, QMenu *runMenu,
                      ProcessRouter *router, Variables variables, Allowed allowed, QObject *parent = nullptr);

    // The project's `commands`. `held` says whether an entry's function key
    // stays unbound because the folder is not trusted to run it.
    void setCommands(const QList<ProjectCommand> &commands, const std::function<bool(const QString &id)> &held);
    void run(const QString &name);
    // Stops every command. Does not wait.
    void stopAll();

private:
    // The variables for one launch. A command that names ${buffer} or
    // ${terminal} gets the path of a file written for it.
    CommandVariables launchContext(const QString &command) const;
    void stop(const QString &name);

    CommandRunner *m_runner;
    ProcessOrchestrator *m_orchestrator;
    TabWorkspace *m_tabs;
    OutputPanel *m_output;
    TerminalSessions *m_terminals;
    QMenuBar *m_menuBar;
    QMenu *m_runMenu;
    Variables m_variables;
    Allowed m_allowed;
    QSet<QString> m_running;
    // Commands whose output replaces the editor's text.
    QSet<QString> m_editorCommands;
    QHash<QString, QString> m_commandTexts;
};
