#include "services/CommandController.h"

#include "editor/CodeEditor.h"
#include "process/ProcessOrchestrator.h"
#include "process/ProcessRouter.h"
#include "services/CommandRunner.h"
#include "terminal/TerminalSessions.h"
#include "workspace/OutputPanel.h"
#include "workspace/TabWorkspace.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QMenuBar>
#include <QUuid>

namespace {

constexpr auto kProjectItem = "projectItem";

// A command names ${buffer} or ${terminal}. The value is a path, not the
// text, so a newline in the buffer cannot break the shell command.
QString writePayload(const QString &prefix, const QString &text)
{
    const QString path = QDir(QDir::tempPath()).filePath(
        QStringLiteral("crlf-%1-%2.txt").arg(prefix, QUuid::createUuid().toString(QUuid::Id128)));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return {};
    file.write(text.toUtf8());
    return path;
}

QString menuTitle(const QAction *action)
{
    QString title = action->text();
    title.remove(QLatin1Char('&'));
    return title;
}

QMenu *existingMenu(const QList<QAction *> &actions, const QString &title)
{
    for (QAction *action : actions) {
        if (action->menu() && menuTitle(action).compare(title, Qt::CaseInsensitive) == 0)
            return action->menu();
    }
    return nullptr;
}

// The first path entry is a menu-bar menu. Later entries nest under it.
// Menus this creates are marked so the next reload can remove them without
// touching File, Edit, View, Language, or Run.
QMenu *menuAt(QMenuBar *bar, QMenu *run, const QStringList &path)
{
    if (path.isEmpty())
        return run;
    QMenu *menu = existingMenu(bar->actions(), path.first());
    if (!menu) {
        menu = bar->addMenu(path.first());
        menu->menuAction()->setProperty(kProjectItem, true);
    }
    for (int i = 1; i < path.size(); ++i) {
        QMenu *child = existingMenu(menu->actions(), path.at(i));
        if (!child) {
            child = menu->addMenu(path.at(i));
            child->menuAction()->setProperty(kProjectItem, true);
        }
        menu = child;
    }
    return menu;
}

void removeProjectItems(QMenu *menu)
{
    const QList<QAction *> actions = menu->actions();
    for (QAction *action : actions) {
        if (!action->property(kProjectItem).toBool()) {
            if (QMenu *child = action->menu())
                removeProjectItems(child);
            continue;
        }
        if (QMenu *child = action->menu())
            delete child;
        else
            delete action;
    }
}

void clearProjectItems(QMenuBar *bar)
{
    const QList<QAction *> roots = bar->actions();
    for (QAction *action : roots) {
        QMenu *menu = action->menu();
        if (!menu)
            continue;
        if (action->property(kProjectItem).toBool())
            delete menu;
        else
            removeProjectItems(menu);
    }
}

// Only project commands are checkable for "running". Built-in items such as
// Explorer and the theme entries are checkable too, and setChecked would
// fire their toggled handlers.
void markRunning(QMenu *menu, const QSet<QString> &running)
{
    for (QAction *action : menu->actions()) {
        if (QMenu *child = action->menu())
            markRunning(child, running);
        else if (action->property(kProjectItem).toBool())
            action->setChecked(running.contains(action->text()));
    }
}

} // namespace

CommandController::CommandController(CommandRunner *runner, ProcessOrchestrator *orchestrator, TabWorkspace *tabs,
                                     OutputPanel *output, TerminalSessions *terminals, QMenuBar *menuBar,
                                     QMenu *runMenu, ProcessRouter *router, Variables variables, Allowed allowed,
                                     QObject *parent)
    : QObject(parent)
    , m_runner(runner)
    , m_orchestrator(orchestrator)
    , m_tabs(tabs)
    , m_output(output)
    , m_terminals(terminals)
    , m_menuBar(menuBar)
    , m_runMenu(runMenu)
    , m_variables(std::move(variables))
    , m_allowed(std::move(allowed))
{
    // The runner asks these on this object's thread each time a command
    // starts, so the variables and the input are the focused document's.
    m_runner->setUi(this);
    m_runner->setContextProvider([this](const QString &command) { return launchContext(command); });
    m_runner->setEditorInputProvider([this](const QString &name) {
        m_tabs->rememberCommandEditor(name);
        EditorFeed feed;
        if (CodeEditor *editor = m_tabs->currentEditor()) {
            feed.active = true;
            feed.text = editor->toPlainText();
        }
        return feed;
    });

    connect(m_runner, &CommandRunner::outputReceived, this,
            [this](const QString &name, const QString &text) {
                if (m_editorCommands.contains(name) && m_output->currentName() != name)
                    m_output->showCommand(name);
                m_output->appendOutput(name, text);
            },
            Qt::QueuedConnection);
    connect(m_runner, &CommandRunner::editorOutput, m_tabs, &TabWorkspace::applyCommandOutput,
            Qt::QueuedConnection);
    connect(m_runner, &CommandRunner::stateChanged, this,
            [this](const QString &name, bool running, int exitCode) {
                if (running)
                    m_running.insert(name);
                else
                    m_running.remove(name);
                m_output->setState(name, running, exitCode);
                if (!running && exitCode > 0 && m_editorCommands.contains(name))
                    m_output->showCommand(name);
                for (QAction *action : m_menuBar->actions()) {
                    if (QMenu *menu = action->menu())
                        markRunning(menu, m_running);
                }
            },
            Qt::QueuedConnection);
    connect(m_output, &OutputPanel::stopRequested, this, &CommandController::stop);

    router->add(CommandRunner::keyPrefix(), {[this](const QString &key) { stop(ProcessRouter::idOf(key)); },
                                             [this](const QString &key) { run(ProcessRouter::idOf(key)); }});
}

void CommandController::setCommands(const QList<ProjectCommand> &commands,
                                    const std::function<bool(const QString &id)> &held)
{
    // Queued, so a launch asked for after this finds the new list: both
    // arrive on the runner's thread in this order.
    QMetaObject::invokeMethod(m_runner, [runner = m_runner, commands] { runner->setProject(commands); },
                              Qt::QueuedConnection);
    m_editorCommands.clear();
    m_commandTexts.clear();
    clearProjectItems(m_menuBar);
    for (const ProjectCommand &command : commands) {
        if (command.outputToEditor)
            m_editorCommands.insert(command.name);
        m_commandTexts.insert(command.name, command.command);
        QAction *action = menuAt(m_menuBar, m_runMenu, command.menu)->addAction(command.name);
        action->setProperty(kProjectItem, true);
        action->setCheckable(true);
        action->setChecked(m_running.contains(command.name));
        if (!command.key.isEmpty() && !held(QStringLiteral("command:") + command.name)) {
            action->setShortcut(command.key);
            action->setShortcutContext(Qt::WindowShortcut);
        }
        connect(action, &QAction::triggered, this, [this, name = command.name] { run(name); });
    }
    m_runMenu->menuAction()->setVisible(!m_runMenu->actions().isEmpty());
}

void CommandController::run(const QString &name)
{
    if (!m_allowed(name))
        return;
    if (m_editorCommands.contains(name) && m_tabs->currentEditor() != nullptr)
        m_output->allowReveal();
    else
        m_output->showCommand(name);
    m_orchestrator->submit(CommandRunner::keyFor(name), name, m_tabs->ownerFor(m_tabs->currentWidget()), 0,
                           m_commandTexts.value(name), [runner = m_runner, name] { runner->requestLaunch(name); },
                           ProcessLane::Hold);
}

void CommandController::stopAll()
{
    QMetaObject::invokeMethod(m_runner, [runner = m_runner] { runner->stopAll(); }, Qt::QueuedConnection);
}

CommandVariables CommandController::launchContext(const QString &command) const
{
    CommandVariables vars = m_variables();
    CodeEditor *editor = m_tabs->currentEditor();
    if (command.contains(QStringLiteral("${buffer}")) && editor != nullptr)
        vars.buffer = writePayload(QStringLiteral("buffer"), editor->bufferText());
    if (command.contains(QStringLiteral("${terminal}")) && !m_terminals->isEmpty())
        vars.terminal = writePayload(QStringLiteral("terminal"), m_terminals->transcript(m_terminals->currentId()));
    return vars;
}

void CommandController::stop(const QString &name)
{
    QMetaObject::invokeMethod(m_runner, [runner = m_runner, name] { runner->stop(name); }, Qt::QueuedConnection);
}
