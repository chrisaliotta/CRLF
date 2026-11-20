#include "services/CompletionController.h"

#include "editor/CodeEditor.h"
#include "process/ProcessOrchestrator.h"
#include "process/ProcessRouter.h"
#include "services/CompletionSession.h"
#include "syntax/LanguageDefinition.h"
#include "workspace/TabWorkspace.h"

#include <QTextCursor>

CompletionController::CompletionController(CompletionSession *session, ProcessOrchestrator *orchestrator,
                                           TabWorkspace *tabs, ProcessRouter *router, Variables variables,
                                           QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_orchestrator(orchestrator)
    , m_tabs(tabs)
    , m_variables(std::move(variables))
{
    connect(m_tabs, &TabWorkspace::completionRequested, this, &CompletionController::askCompletion);
    connect(m_tabs, &TabWorkspace::signatureRequested, this, &CompletionController::askSignature);
    connect(m_tabs, &TabWorkspace::documentationRequested, this, &CompletionController::askDocumentation);
    connect(m_tabs, &TabWorkspace::definitionRequested, this, &CompletionController::askDefinition);
    connect(m_tabs, &TabWorkspace::editorRetargeted, this, [this](CodeEditor *editor) {
        warm(editor);
        emit statusChanged();
    });
    connect(m_tabs, &QTabWidget::currentChanged, this, &CompletionController::tabChanged);

    connect(m_session, &CompletionSession::completed, this, &CompletionController::applyCompletion,
            Qt::QueuedConnection);
    connect(m_session, &CompletionSession::resolved, this, &CompletionController::applyResolved,
            Qt::QueuedConnection);
    connect(m_session, &CompletionSession::signatureReady, this, &CompletionController::applySignature,
            Qt::QueuedConnection);
    connect(m_session, &CompletionSession::fileStateChanged, this, &CompletionController::applyFileState,
            Qt::QueuedConnection);
    connect(m_session, &CompletionSession::definitionReady, this, &CompletionController::applyDefinition,
            Qt::QueuedConnection);
    connect(m_session, &CompletionSession::failed, this, [this](const QString &text) {
        emit message(text);
        if (CodeEditor *editor = m_tabs->currentEditor())
            editor->showCompletions({});
        // A session that stopped will not answer the click it was asked about.
        fallBack();
    }, Qt::QueuedConnection);

    // The session's record says whether it is running and what its script
    // last reported. Records change often; the status only when this one does.
    connect(m_orchestrator, &ProcessOrchestrator::recordsChanged, this,
            [this](const QList<ProcessRecord> &live, const QList<ProcessRecord> &) {
                bool running = false;
                QString activity;
                for (const ProcessRecord &record : live) {
                    if (record.key == CompletionSession::key()) {
                        running = true;
                        activity = record.activity;
                    }
                }
                if (running == m_running && activity == m_activity)
                    return;
                m_running = running;
                m_activity = activity;
                emit statusChanged();
            },
            Qt::QueuedConnection);

    router->add(CompletionSession::key(), {[this](const QString &) { stop(); }, [this](const QString &) { restart(); }});
}

void CompletionController::setProject(const ServiceSettings &settings, bool held, const QString &projectDirectory,
                                      bool restart)
{
    const bool enabled = settings.enabled && !settings.command.isEmpty() && !held;
    const bool changed = enabled != m_enabled || settings.command != m_command
                         || settings.workingDirectory != m_directory;
    m_enabled = enabled;
    m_command = settings.command;
    m_directory = settings.workingDirectory;
    m_projectDirectory = projectDirectory;
    if (changed)
        m_tabs->setCompletionEnabled(m_enabled);
    if (!m_enabled)
        stop();
    else if (changed && !restart)
        start(false);
    emit statusChanged();
}

void CompletionController::restart()
{
    if (m_enabled)
        start(true);
}

void CompletionController::stop()
{
    QMetaObject::invokeMethod(m_session, [session = m_session] { session->stop(); }, Qt::QueuedConnection);
}

QString CompletionController::status() const
{
    if (!m_running)
        return QStringLiteral("stopped");
    const CodeEditor *editor = m_tabs->currentEditor();
    // A page that is not an editor shows the session as a whole.
    if (editor == nullptr)
        return m_activity.isEmpty() ? QStringLiteral("starting") : m_activity;
    if (editor->filePath().isEmpty())
        return QStringLiteral("not available until the file is saved");
    const auto state = m_fileStates.constFind(editor->filePath());
    if (state == m_fileStates.constEnd())
        return QStringLiteral("starting");
    if (state->state == QLatin1String("unsupported"))
        return QStringLiteral("not available for ") + editor->language()->name;
    return state->message;
}

void CompletionController::start(bool restart)
{
    // The session belongs to the project, not to the document in front.
    const CommandVariables vars = m_variables();
    const QString command = m_command;
    const QString directory = m_directory;
    // A new process knows no files. Each open below is answered with a state.
    m_fileStates.clear();
    m_orchestrator->submit(CompletionSession::key(), QStringLiteral("autocomplete"), m_projectDirectory, 0, command,
                           [session = m_session, command, directory, vars, restart] {
                               session->start(command, directory, vars, restart);
                           },
                           ProcessLane::Hold);
    // Queued behind the start on the same thread, so they reach the new
    // session. Every tab is opened, so its server is loaded before it is
    // selected.
    for (CodeEditor *editor : m_tabs->editors())
        warm(editor);
    emit statusChanged();
}

void CompletionController::warm(CodeEditor *editor)
{
    if (m_enabled && !editor->filePath().isEmpty())
        send(editor, QStringLiteral("open"), 0);
}

bool CompletionController::serves(const CodeEditor *editor) const
{
    if (!m_enabled || editor->filePath().isEmpty())
        return false;
    const QString state = m_fileStates.value(editor->filePath()).state;
    return state != QLatin1String("unsupported") && state != QLatin1String("missing");
}

void CompletionController::send(CodeEditor *editor, const QString &kind, int id, const QString &trigger,
                                const QString &data, int line, int column)
{
    CompletionRequest request;
    request.kind = kind;
    request.id = id;
    request.revision = editor->documentRevision();
    request.path = editor->filePath();
    request.line = line > 0 ? line : editor->textCursor().blockNumber() + 1;
    request.column = line > 0 ? column : editor->textCursor().positionInBlock() + 1;
    request.trigger = trigger;
    request.data = data;
    if (kind != QLatin1String("resolve"))
        request.text = editor->bufferText();
    QMetaObject::invokeMethod(m_session, [session = m_session, request] { session->request(request); },
                              Qt::QueuedConnection);
}

void CompletionController::askCompletion(CodeEditor *editor, const QString &trigger)
{
    if (serves(editor))
        send(editor, QStringLiteral("completion"), ++m_completionId, trigger);
}

void CompletionController::askSignature(CodeEditor *editor)
{
    if (serves(editor))
        send(editor, QStringLiteral("signature"), ++m_signatureId);
}

void CompletionController::askDocumentation(CodeEditor *editor, const CompletionItem &item)
{
    if (item.data == m_resolveData)
        return;
    m_resolveData = item.data;
    send(editor, QStringLiteral("resolve"), ++m_resolveId, QString(), item.data);
}

void CompletionController::askDefinition(CodeEditor *editor, int line, int column, const SymbolLocation &fallback)
{
    m_definitionPending = true;
    m_definitionEditor = editor;
    m_definitionFallback = fallback;
    ++m_definitionId;
    if (m_running && serves(editor))
        send(editor, QStringLiteral("definition"), m_definitionId, QString(), QString(), line, column);
    else
        fallBack();
}

void CompletionController::applyDefinition(int id, const QString &path, int line, int column)
{
    // A newer click, or a change of tab, has overtaken this one.
    if (id != m_definitionId || !m_definitionPending)
        return;
    if (path.isEmpty()) {
        fallBack();
        return;
    }
    m_definitionPending = false;
    m_tabs->revealDefinition(path, 0, line, column);
}

void CompletionController::fallBack()
{
    if (!m_definitionPending)
        return;
    m_definitionPending = false;
    if (m_definitionFallback.external && !m_definitionEditor.isNull())
        m_tabs->openExternal(m_definitionEditor, m_definitionFallback);
}

void CompletionController::applyCompletion(int id, int revision, const QList<CompletionItem> &items, bool incomplete)
{
    if (id != m_completionId)
        return;
    CodeEditor *editor = m_tabs->currentEditor();
    if (editor != nullptr && editor->documentRevision() == revision)
        editor->showCompletions(items, incomplete);
}

void CompletionController::applyResolved(int id, const QString &data, const QString &detail,
                                         const QString &documentation)
{
    if (id != m_resolveId || data != m_resolveData)
        return;
    if (CodeEditor *editor = m_tabs->currentEditor())
        editor->showResolved(data, detail, documentation);
}

void CompletionController::applySignature(int id, int revision, const QList<SignatureHint> &signatures, int active)
{
    if (id != m_signatureId)
        return;
    CodeEditor *editor = m_tabs->currentEditor();
    if (editor != nullptr && editor->documentRevision() == revision)
        editor->showSignatures(signatures, active);
}

void CompletionController::applyFileState(const QString &path, const CompletionFileState &state)
{
    m_fileStates.insert(path, state);
    for (CodeEditor *editor : m_tabs->editors()) {
        if (editor->filePath() == path)
            editor->setCompletionTriggers(state.triggers);
    }
    emit statusChanged();
}

void CompletionController::tabChanged()
{
    // A reply still on its way belongs to the tab that was left.
    ++m_completionId;
    ++m_signatureId;
    m_definitionPending = false;
    if (CodeEditor *editor = m_tabs->currentEditor()) {
        // A tab opened since the session started has no state yet. One
        // reopened on a file the session knows takes that file's triggers.
        const auto state = m_fileStates.constFind(editor->filePath());
        if (state != m_fileStates.constEnd())
            editor->setCompletionTriggers(state->triggers);
        else if (m_running)
            warm(editor);
    }
    emit statusChanged();
}
