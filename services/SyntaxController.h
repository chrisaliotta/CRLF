#pragma once

#include "editor/Diagnostic.h"
#include "process/CommandVariables.h"
#include "project/ProjectCommands.h"

#include <QHash>
#include <QObject>

#include <functional>

class CodeEditor;
class ProblemsPanel;
class ProcessOrchestrator;
class ProcessRouter;
class SyntaxRunner;
class TabWorkspace;

// The project's syntax check for the open editors: starts one when an
// editor's buffer has been still, draws what it reports, and keeps the
// Problems page in step. The runner lives on the orchestrator thread; this
// object stays on the UI thread. See docs/diagnostics.md.
class SyntaxController : public QObject
{
    Q_OBJECT

public:
    // The ${...} values for the document on `page`.
    using Variables = std::function<CommandVariables(QWidget *page)>;

    SyntaxController(SyntaxRunner *runner, ProcessOrchestrator *orchestrator, TabWorkspace *tabs,
                     ProblemsPanel *problems, ProcessRouter *router, Variables variables, QObject *parent = nullptr);

    // The project's `syntax` entry. `held` keeps it off while the folder is
    // not trusted to run it. Turning checks off clears every mark.
    void setProject(const ServiceSettings &settings, bool held, const QString &projectDirectory);
    // Checks every open editor again.
    void restart();
    // Stops every check. Does not wait.
    void stopAll();

signals:
    // A check failed. For the status bar.
    void message(const QString &text);

private:
    void run(CodeEditor *editor);
    void apply(quintptr editorId, int revision, const QList<Diagnostic> &spans);
    void forget(quintptr editorId);
    void retarget(CodeEditor *editor);
    void cancel(quintptr editorId);
    // The Problems row of an editor: its path, or a name for an unsaved one.
    static QString problemsKey(const CodeEditor *editor);

    SyntaxRunner *m_runner;
    ProcessOrchestrator *m_orchestrator;
    TabWorkspace *m_tabs;
    ProblemsPanel *m_problems;
    Variables m_variables;
    bool m_enabled = false;
    QString m_command;
    QString m_directory;
    // Editor to the Problems row it currently fills.
    QHash<quintptr, QString> m_problemsKeys;
};
