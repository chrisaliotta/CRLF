#include "services/SyntaxController.h"

#include "editor/CodeEditor.h"
#include "process/ProcessOrchestrator.h"
#include "process/ProcessRouter.h"
#include "services/SyntaxRunner.h"
#include "workspace/ProblemsPanel.h"
#include "workspace/TabWorkspace.h"

SyntaxController::SyntaxController(SyntaxRunner *runner, ProcessOrchestrator *orchestrator, TabWorkspace *tabs,
                                   ProblemsPanel *problems, ProcessRouter *router, Variables variables,
                                   QObject *parent)
    : QObject(parent)
    , m_runner(runner)
    , m_orchestrator(orchestrator)
    , m_tabs(tabs)
    , m_problems(problems)
    , m_variables(std::move(variables))
{
    connect(m_tabs, &TabWorkspace::syntaxRequested, this, &SyntaxController::run);
    connect(m_tabs, &TabWorkspace::editorClosed, this, &SyntaxController::forget);
    connect(m_tabs, &TabWorkspace::editorRetargeted, this, &SyntaxController::retarget);
    connect(m_runner, &SyntaxRunner::completed, this, &SyntaxController::apply, Qt::QueuedConnection);
    connect(m_runner, &SyntaxRunner::failed, this,
            [this](quintptr, const QString &text) { emit message(text); }, Qt::QueuedConnection);
    connect(m_problems, &ProblemsPanel::diagnosticActivated, m_tabs, &TabWorkspace::goToDiagnostic);

    router->add(SyntaxRunner::keyPrefix(),
                {[this](const QString &key) { cancel(ProcessRouter::idOf(key).toULongLong()); },
                 [this](const QString &key) {
                     if (CodeEditor *editor = m_tabs->editorFor(ProcessRouter::idOf(key).toULongLong()))
                         run(editor);
                 }});
}

void SyntaxController::setProject(const ServiceSettings &settings, bool held, const QString &projectDirectory)
{
    const bool enabled = settings.enabled && !settings.command.isEmpty() && !held;
    const bool changed = enabled != m_enabled || settings.command != m_command
                         || settings.workingDirectory != m_directory;
    m_enabled = enabled;
    m_command = settings.command;
    m_directory = settings.workingDirectory;
    m_problems->setProjectDirectory(projectDirectory);
    if (changed)
        m_tabs->setSyntaxEnabled(m_enabled);
    if (m_enabled)
        return;
    stopAll();
    m_problems->clear();
    m_problemsKeys.clear();
}

void SyntaxController::restart()
{
    if (!m_enabled)
        return;
    for (CodeEditor *editor : m_tabs->editors())
        run(editor);
}

void SyntaxController::stopAll()
{
    QMetaObject::invokeMethod(m_runner, [runner = m_runner] { runner->cancelAll(); }, Qt::QueuedConnection);
}

void SyntaxController::run(CodeEditor *editor)
{
    if (!m_enabled)
        return;
    SyntaxRequest request;
    request.editorId = quintptr(editor);
    request.command = m_command;
    request.workingDirectory = m_directory;
    request.variables = m_variables(editor);
    request.text = editor->bufferText();
    request.revision = editor->documentRevision();
    m_orchestrator->submit(SyntaxRunner::keyFor(request.editorId), QStringLiteral("Syntax"), m_tabs->ownerFor(editor), 0,
                           request.command, [runner = m_runner, request] { runner->start(request); },
                           ProcessLane::Hold);
}

void SyntaxController::apply(quintptr editorId, int revision, const QList<Diagnostic> &spans)
{
    if (!m_enabled)
        return;
    // The tab may have closed, or the buffer changed, while the check ran.
    CodeEditor *editor = m_tabs->editorFor(editorId);
    if (editor == nullptr || editor->documentRevision() != revision)
        return;
    editor->setDiagnostics(spans);
    const QString key = problemsKey(editor);
    const QString previous = m_problemsKeys.value(editorId);
    if (!previous.isEmpty() && previous != key)
        m_problems->removeFile(previous);
    if (spans.isEmpty()) {
        m_problems->removeFile(key);
        m_problemsKeys.remove(editorId);
        return;
    }
    m_problemsKeys.insert(editorId, key);
    m_problems->setFile(key, editor->filePath(), m_tabs->titleFor(editor), editorId, spans);
}

void SyntaxController::forget(quintptr editorId)
{
    cancel(editorId);
    const QString key = m_problemsKeys.take(editorId);
    if (!key.isEmpty())
        m_problems->removeFile(key);
}

void SyntaxController::retarget(CodeEditor *editor)
{
    const quintptr editorId = quintptr(editor);
    const QString previous = m_problemsKeys.value(editorId);
    const QString key = problemsKey(editor);
    if (previous.isEmpty() || key == previous)
        return;
    m_problems->retarget(previous, key, editor->filePath(), m_tabs->titleFor(editor), editorId);
    m_problemsKeys.insert(editorId, key);
}

void SyntaxController::cancel(quintptr editorId)
{
    QMetaObject::invokeMethod(m_runner, [runner = m_runner, editorId] { runner->cancel(editorId); },
                              Qt::QueuedConnection);
}

QString SyntaxController::problemsKey(const CodeEditor *editor)
{
    if (editor->filePath().isEmpty())
        return QStringLiteral("unsaved:%1").arg(quintptr(editor));
    return editor->filePath();
}
