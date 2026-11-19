#include "git/GitController.h"

#include "editor/CodeEditor.h"
#include "git/GitClient.h"
#include "git/SourceControlPanel.h"
#include "io/DocumentFile.h"
#include "process/ProcessRouter.h"
#include "workspace/OutputPanel.h"
#include "workspace/TabWorkspace.h"

#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QToolButton>

GitController::GitController(SourceControl *sourceControl, SourceControlPanel *panel, GitClient *client,
                             TabWorkspace *tabs, OutputPanel *output, ProcessRouter *router, QObject *parent)
    : QObject(parent)
    , m_sourceControl(sourceControl)
    , m_panel(panel)
    , m_client(client)
    , m_tabs(tabs)
    , m_output(output)
    , m_branchButton(new QToolButton)
{
    m_branchButton->setObjectName(QStringLiteral("branchButton"));
    m_branchButton->setAutoRaise(true);
    m_branchButton->setFocusPolicy(Qt::NoFocus);
    m_branchButton->setToolTip(QStringLiteral("Branches"));
    m_branchButton->hide();
    connect(m_branchButton, &QToolButton::clicked, this,
            [this] { showBranches(m_branchButton->mapToGlobal(QPoint(0, 0))); });

    connect(m_panel, &SourceControlPanel::fileActivated, m_tabs, &TabWorkspace::openFile);
    connect(m_panel, &SourceControlPanel::diffRequested, this, &GitController::openDiff);

    const auto statusMoved = [this] {
        emit badgesChanged(m_sourceControl->badges());
        refreshState();
    };
    connect(m_sourceControl, &SourceControl::repositoriesChanged, this, statusMoved);
    connect(m_sourceControl, &SourceControl::statusChanged, this, statusMoved);
    connect(m_sourceControl, &SourceControl::repositoriesChanged, this, [this] {
        emit enabledChanged(m_sourceControl->enabled());
        refreshAllDiffBases();
    });
    connect(m_sourceControl, &SourceControl::baseChanged, this, [this](const QString &root) {
        for (CodeEditor *editor : m_tabs->editors()) {
            if (m_sourceControl->repositoryFor(editor->filePath()) == root)
                refreshDiffBase(editor);
        }
    });
    connect(m_sourceControl, &SourceControl::message, this, &GitController::message);
    connect(m_sourceControl, &SourceControl::operationStarted, this, [this](const QString &root, const QString &title) {
        const QString log = logName(root);
        m_logs.insert(log, root);
        m_output->record(log, QStringLiteral("$ %1\n").arg(title));
        m_output->setState(log, true, 0);
    });
    connect(m_sourceControl, &SourceControl::operationFinished, this,
            [this](const QString &root, const QString &, int exitCode, const QString &output) {
                const QString log = logName(root);
                QString text = output;
                if (!text.isEmpty() && !text.endsWith(QLatin1Char('\n')))
                    text += QLatin1Char('\n');
                m_output->record(log, text);
                m_output->setState(log, false, exitCode);
                if (exitCode != 0)
                    m_output->showCommand(log);
            });
    connect(m_output, &OutputPanel::stopRequested, this, [this](const QString &name) {
        if (m_logs.contains(name))
            m_sourceControl->cancel(m_logs.value(name));
    });

    connect(m_tabs, &TabWorkspace::statusChanged, this, &GitController::refreshState);
    connect(m_tabs, &TabWorkspace::editorOpened, this, &GitController::refreshDiffBase);
    connect(m_tabs, &TabWorkspace::editorRetargeted, this, &GitController::refreshDiffBase);
    connect(m_tabs, &TabWorkspace::sessionRestored, this, &GitController::refreshAllDiffBases);
    connect(m_tabs, &TabWorkspace::fileSaved, this, [this](const QString &directory) {
        const QString root = m_sourceControl->repositoryFor(directory);
        if (!root.isEmpty())
            m_sourceControl->refresh(root);
    });

    router->add(GitClient::keyPrefix(), {[this](const QString &key) {
                    QMetaObject::invokeMethod(m_client, [client = m_client, key] { client->cancel(key); },
                                              Qt::QueuedConnection);
                },
                {}});
}

QString GitController::root() const
{
    const QString path = m_tabs->fileFor(m_tabs->currentWidget()).path();
    const QString root = path.isEmpty() ? QString() : m_sourceControl->repositoryFor(path);
    return root.isEmpty() ? m_panel->currentRoot() : root;
}

bool GitController::fileTracked() const
{
    const CodeEditor *editor = m_tabs->currentEditor();
    return editor != nullptr && !editor->filePath().isEmpty()
           && !m_sourceControl->repositoryFor(editor->filePath()).isEmpty();
}

void GitController::pull()
{
    m_sourceControl->pull(root());
}

void GitController::push()
{
    m_sourceControl->push(root());
}

void GitController::stash()
{
    m_sourceControl->stash(root());
}

void GitController::popStash()
{
    m_sourceControl->popStash(root());
}

void GitController::commit()
{
    m_panel->setCurrentRoot(root());
    emit panelRequested();
    m_panel->focusMessage();
}

void GitController::showBranches(const QPoint &globalPos)
{
    m_panel->showBranchMenu(root(), globalPos);
}

void GitController::openChanges()
{
    if (!fileTracked())
        return;
    const QString path = m_tabs->currentEditor()->filePath();
    GitDiffRequest request;
    request.root = m_sourceControl->repositoryFor(path);
    request.path = m_sourceControl->relativePath(request.root, path);
    request.leftObject = QLatin1Char(':') + request.path;
    request.rightWorking = true;
    request.leftLabel = QStringLiteral("Index");
    request.rightLabel = QStringLiteral("Working Tree");
    openDiff(request);
}

void GitController::showFileHistory()
{
    if (!fileTracked())
        return;
    const QString path = m_tabs->currentEditor()->filePath();
    const QString root = m_sourceControl->repositoryFor(path);
    m_panel->showHistory(root, m_sourceControl->relativePath(root, path));
}

void GitController::stopAll()
{
    QMetaObject::invokeMethod(m_client, [client = m_client] { client->cancelAll(); }, Qt::QueuedConnection);
}

void GitController::refreshState()
{
    const QString repository = root();
    const GitStatus *status = repository.isEmpty() ? nullptr : m_sourceControl->status(repository);
    m_branchButton->setVisible(status != nullptr);
    if (status != nullptr) {
        QString text = QStringLiteral("\u2387 ") + (status->branch.isEmpty() ? status->head.left(7) : status->branch);
        if (status->ahead > 0)
            text += QStringLiteral(" \u2191%1").arg(status->ahead);
        if (status->behind > 0)
            text += QStringLiteral(" \u2193%1").arg(status->behind);
        if (!status->changes.isEmpty())
            text += QStringLiteral(" \u2022%1").arg(status->changes.size());
        m_branchButton->setText(text);
        m_branchButton->setToolTip(QStringLiteral("%1 — branches").arg(QDir::toNativeSeparators(repository)));
    }
    emit stateChanged();
}

void GitController::refreshDiffBase(CodeEditor *editor)
{
    const QString path = editor->filePath();
    const QString root = path.isEmpty() ? QString() : m_sourceControl->repositoryFor(path);
    if (root.isEmpty()) {
        editor->clearDiffBase();
        return;
    }
    QPointer<CodeEditor> alive(editor);
    m_sourceControl->readObject(root, QLatin1Char(':') + m_sourceControl->relativePath(root, path),
                                [alive, path](bool found, const QByteArray &bytes) {
                                    // The tab may have closed, or been saved
                                    // under another name, while git ran.
                                    if (alive.isNull() || alive->filePath() != path)
                                        return;
                                    if (found)
                                        alive->setDiffBase(DocumentFile().decode(bytes));
                                    else
                                        alive->clearDiffBase();
                                });
}

void GitController::refreshAllDiffBases()
{
    for (CodeEditor *editor : m_tabs->editors())
        refreshDiffBase(editor);
}

void GitController::openDiff(GitDiffRequest request)
{
    const QString path = m_sourceControl->absolutePath(request.root, request.path);
    // An open editor's text is newer than the file.
    if (request.rightWorking) {
        if (CodeEditor *editor = m_tabs->editorForPath(path)) {
            request.hasWorkingText = true;
            request.workingText = editor->toPlainText();
        }
    }
    const QString title = QStringLiteral("%1 (%2 \u2194 %3)")
                              .arg(QFileInfo(path).fileName(), request.leftLabel, request.rightLabel);
    m_sourceControl->loadDiff(request, [this, request, path, title](const QString &left, const QString &right,
                                                                    const QList<LineChange> &changes) {
        DiffContent content;
        content.title = title;
        content.path = path;
        content.leftLabel = request.leftLabel;
        content.rightLabel = request.rightLabel;
        content.left = left;
        content.right = right;
        m_tabs->showDiff(content, changes);
    });
}

QString GitController::logName(const QString &root)
{
    return QStringLiteral("git: ") + QDir(root).dirName();
}
