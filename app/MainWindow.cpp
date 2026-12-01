#include "app/MainWindow.h"

#include "agent/AgentDock.h"
#include "agent/AgentGraphView.h"
#include "agent/AgentHub.h"
#include "agent/AgentSession.h"
#include "app/ChromeStyle.h"
#include "app/TitleBar.h"
#include "app/WindowManager.h"
#include "editor/CodeEditor.h"
#include "editor/FoldController.h"
#include "explorer/ExplorerPanel.h"
#include "explorer/TemplateDialog.h"
#include "git/GitClient.h"
#include "git/GitController.h"
#include "git/SourceControl.h"
#include "git/SourceControlPanel.h"
#include "hex/HexView.h"
#include "io/DocumentFile.h"
#include "io/ProgramPaths.h"
#include "io/WslPath.h"
#include "process/UiPost.h"
#include "project/ProjectController.h"
#include "project/TrustBar.h"
#include "project/WorkspaceSeed.h"
#include "services/CommandController.h"
#include "services/CommandRunner.h"
#include "services/CompletionController.h"
#include "services/CompletionSession.h"
#include "services/SyntaxController.h"
#include "services/SyntaxRunner.h"
#include "syntax/LanguageDefinition.h"
#include "terminal/TerminalPanel.h"
#include "terminal/TerminalSessions.h"
#include "terminal/TerminalView.h"
#include "workspace/BottomPanel.h"
#include "workspace/FindBar.h"
#include "workspace/OutputPanel.h"
#include "workspace/ProblemsPanel.h"
#include "workspace/ProcessesPanel.h"
#include "workspace/TabWorkspace.h"

#include <QActionGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QScopeGuard>
#include <QSplitter>
#include <QStatusBar>
#include <QTextCursor>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
constexpr int kResizeMargin = 6;
constexpr int kMessageMs = 5000;

void addJsonFileMenu(QMenu *menu, const QString &directory, TabWorkspace *tabs)
{
    const QDir dir(directory);
    const QStringList files = dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    for (const QString &file : files) {
        const QString path = dir.absoluteFilePath(file);
        menu->addAction(file, tabs, [tabs, path] { tabs->openFile(path); });
    }
}

// Runs `work` unless it is already running. A toggle action and the panel
// it shows each set the other, and this stops the echo.
template <typename Work>
void withoutEcho(bool &busy, Work work)
{
    if (busy)
        return;
    busy = true;
    work();
    busy = false;
}

} // namespace

MainWindow::MainWindow(WindowManager *manager)
    : m_manager(manager)
    , m_icons(manager->iconThemes())
    , m_actions(this)
{
    const Theme *startupTheme = m_manager->theme();

    // The orchestrator comes first: everything that does work is given it.
    // The process clients live on its thread and are reached by queued calls.
    m_thread = new QThread(this);
    m_orchestrator = new ProcessOrchestrator;
    m_syntaxRunner = new SyntaxRunner;
    m_completionSession = new CompletionSession;
    m_commandRunner = new CommandRunner;
    m_gitClient = new GitClient;
    m_orchestrator->moveToThread(m_thread);
    m_syntaxRunner->moveToThread(m_thread);
    m_completionSession->moveToThread(m_thread);
    m_commandRunner->moveToThread(m_thread);
    m_gitClient->moveToThread(m_thread);
    m_syntaxRunner->setOrchestrator(m_orchestrator);
    m_completionSession->setOrchestrator(m_orchestrator);
    m_commandRunner->setOrchestrator(m_orchestrator);
    m_gitClient->setOrchestrator(m_orchestrator);

    m_tabs = new TabWorkspace(m_manager->registry(), startupTheme, m_orchestrator, this);
    m_findBar = new FindBar(this);
    m_trustBar = new TrustBar(this);
    m_explorer = new ExplorerPanel(this);
    m_explorer->setOrchestrator(m_orchestrator);
    m_explorer->hide();
    // A new shell starts in the scoped folder, or beside the file in front.
    m_terminals = new TerminalSessions([this] {
        QString directory = m_explorer->rootPath();
        if (directory.isEmpty() && m_tabs->documentCount() > 0) {
            const QString path = m_tabs->fileFor(m_tabs->currentWidget()).path();
            if (!path.isEmpty())
                directory = QFileInfo(path).absolutePath();
        }
        return directory;
    }, this);
    m_bottom = new BottomPanel(m_terminals, this);
    m_sourceControl = new SourceControl(m_orchestrator, m_gitClient, this);
    m_sourcePanel = new SourceControlPanel(m_sourceControl, this);
    m_sourcePanel->hide();

    // Each process client asks the trust gate, on its own thread, before it
    // starts anything a workspace file named.
    m_project = new ProjectController(m_orchestrator, m_trustBar, [this] { return projectStart(); }, this);
    const auto allowed = [gate = m_project->gate()](const QString &id) { return gate->allows(id); };
    m_syntaxRunner->setLaunchAllowed(allowed);
    m_completionSession->setLaunchAllowed(allowed);
    m_commandRunner->setLaunchAllowed(allowed);
    // The window's agents. Each one's session is made when it is opened
    // and lives on the orchestrator's thread like the clients above.
    AgentHub::Services agentServices;
    agentServices.orchestrator = m_orchestrator;
    agentServices.thread = m_thread;
    agentServices.tabs = m_tabs;
    agentServices.sourceControl = m_sourceControl;
    agentServices.terminals = m_terminals;
    agentServices.output = m_bottom->output();
    agentServices.variables = [this] { return variablesFor(m_tabs->currentWidget()); };
    agentServices.launchAllowed = allowed;
    m_agentHub = new AgentHub(agentServices, &m_router, this);
    m_agentDock = new AgentDock(m_agentHub, this);
    m_agentDock->hide();
    m_thread->start();

    buildLayout();
    buildMenus();
    m_titleBar = new TitleBar(m_menuBar, this);
    setMenuWidget(m_titleBar);
    connect(this, &QWidget::windowTitleChanged, m_titleBar, &TitleBar::setTitle);
    buildControllers();
    buildStatusBar();

    connectActions();
    connectPanels();
    connectGit();

    // The choices every window shares.
    m_actions.persistEdits->setChecked(m_manager->remembersEdits());
    m_tabs->setBytesPerRow(m_manager->bytesPerRow());
    m_actions.lineNumbers->setChecked(m_manager->lineNumbers());
    m_tabs->setLineNumbersVisible(m_actions.lineNumbers->isChecked());

    resize(1100, 750);
    applyTheme(startupTheme);
    chooseIconTheme(m_icons.chosen());
    applyCustomFrame();
    refreshStatus();
    refreshGitActions();
}

MainWindow::~MainWindow()
{
    // The tabs go first, while the orchestrator is still running. Each editor
    // cancels its scans on it as it is destroyed, and the symbol index and
    // the external lookup stop their walks, so the wait below is for work
    // that is already ending. Left to ~QWidget, the tabs would be destroyed
    // after the orchestrator and call into freed memory.
    m_findBar->setEditor(nullptr);
    // A terminal view loses the keyboard as it is destroyed, with the tabs
    // or with the panel, and that must not reach refreshStatus now.
    m_terminals->disconnect(this);
    // The agents' hosts answer with the tabs, so they go before them. The
    // sessions are left for the orchestrator's thread to stop and delete.
    const QList<AgentSession *> agentSessions = m_agentHub->sessions();
    delete m_agentHub;
    m_agentHub = nullptr;
    // The controllers listen to the tabs and outlive them. Removing a tab's
    // pages changes the current tab, which must not reach them now.
    m_tabs->disconnect();
    delete m_tabs;
    m_tabs = nullptr;

    QThread *uiThread = QThread::currentThread();
    QMetaObject::invokeMethod(m_orchestrator, [this, uiThread, agentSessions] {
        m_commandRunner->stopAll();
        m_syntaxRunner->cancelAll();
        m_completionSession->stop();
        for (AgentSession *session : agentSessions)
            session->stop();
        m_gitClient->cancelAll();
        m_orchestrator->shutdown();
        delete m_syntaxRunner;
        delete m_completionSession;
        qDeleteAll(agentSessions);
        delete m_commandRunner;
        delete m_gitClient;
        m_orchestrator->moveToThread(uiThread);
    }, Qt::BlockingQueuedConnection);
    m_thread->quit();
    m_thread->wait();
    delete m_orchestrator;
    m_orchestrator = nullptr;
}

void MainWindow::buildLayout()
{
    m_sidebar = new QSplitter(Qt::Vertical, this);
    m_sidebar->setHandleWidth(1);
    m_sidebar->setChildrenCollapsible(false);
    m_sidebar->addWidget(m_explorer);
    m_sidebar->addWidget(m_sourcePanel);
    m_sidebar->hide();

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setHandleWidth(1);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(m_sidebar);
    splitter->addWidget(m_tabs);
    splitter->addWidget(m_agentDock);
    splitter->setStretchFactor(1, 1);

    auto *vertical = new QSplitter(Qt::Vertical, this);
    vertical->setHandleWidth(1);
    vertical->setChildrenCollapsible(false);
    vertical->addWidget(splitter);
    vertical->addWidget(m_bottom);
    vertical->setStretchFactor(0, 1);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_findBar);
    layout->addWidget(m_trustBar);
    layout->addWidget(vertical, 1);
    setCentralWidget(central);

    connect(m_bottom, &BottomPanel::opened, vertical, [vertical, this] {
        QTimer::singleShot(0, vertical, [vertical, this] {
            if (!m_bottom->isVisible() || vertical->property("bottomSized").toBool())
                return;
            int total = vertical->height();
            if (total < 120)
                total = qMax(400, height() - 120);
            vertical->setProperty("bottomSized", true);
            vertical->setSizes({total - 220, 220});
        });
    });
}

void MainWindow::buildStatusBar()
{
    m_cursorLabel = new QLabel(this);
    m_completionLabel = new QLabel(this);
    m_completionLabel->setToolTip(QStringLiteral(
        "Autocomplete for the file in front. When it is stopped, Restart Services in View > Processes starts it again."));
    m_completionLabel->hide();
    m_languageLabel = new QLabel(this);
    m_encodingLabel = new QLabel(this);
    m_eolLabel = new QLabel(this);
    // Shown only while an agent has autopilot on, so the state is in sight
    // whichever panels are open. A click switches it off for all of them.
    m_autopilotIndicator = new QToolButton(this);
    m_autopilotIndicator->setObjectName(QStringLiteral("autopilotIndicator"));
    m_autopilotIndicator->setToolTip(QStringLiteral(
        "An agent is using the terminal without asking. Click to switch autopilot off for every agent. "
        "Shift+Pause stops them all."));
    m_autopilotIndicator->hide();
    connect(m_autopilotIndicator, &QToolButton::clicked, m_agentHub, &AgentHub::autopilotOff);
    statusBar()->addPermanentWidget(m_autopilotIndicator);
    statusBar()->addPermanentWidget(m_completionLabel);
    statusBar()->addPermanentWidget(m_languageLabel);
    statusBar()->addPermanentWidget(m_encodingLabel);
    statusBar()->addPermanentWidget(m_eolLabel);
    statusBar()->addWidget(m_git->branchButton());
    statusBar()->addWidget(m_cursorLabel);
}

void MainWindow::buildControllers()
{
    const auto showMessage = [this](const QString &text) { statusBar()->showMessage(text, kMessageMs); };

    connect(m_project, &ProjectController::loaded, this, &MainWindow::applyProject);
    connect(m_project, &ProjectController::executablesChanged, this, &MainWindow::applyExecutables);
    connect(m_project, &ProjectController::message, this, showMessage);
    connect(m_project, &ProjectController::legacyRenamed, this,
            [this](const QString &from, const QString &to, const QString &directory) {
                m_tabs->retargetPath(from, to);
                m_explorer->refresh(directory);
                statusBar()->showMessage(QStringLiteral("Renamed .crlf to %1").arg(QFileInfo(to).fileName()),
                                         kMessageMs);
            });

    m_syntax = new SyntaxController(m_syntaxRunner, m_orchestrator, m_tabs, m_bottom->problems(), &m_router,
                                    [this](QWidget *page) { return variablesFor(page); }, this);
    connect(m_syntax, &SyntaxController::message, this, showMessage);

    m_completion = new CompletionController(m_completionSession, m_orchestrator, m_tabs, &m_router,
                                            [this] { return variablesFor(nullptr); }, this);
    connect(m_completion, &CompletionController::message, this, showMessage);
    connect(m_completion, &CompletionController::statusChanged, this, &MainWindow::refreshCompletionStatus);

    m_commands = new CommandController(m_commandRunner, m_orchestrator, m_tabs, m_bottom->output(),
                                       m_terminals, m_menuBar, m_runMenu, &m_router,
                                       [this] { return variablesFor(m_tabs->currentWidget()); },
                                       [this](const QString &name) { return m_project->allowsCommand(name); }, this);

    m_git = new GitController(m_sourceControl, m_sourcePanel, m_gitClient, m_tabs, m_bottom->output(), &m_router,
                              this);
    connect(m_git, &GitController::message, this, showMessage);

    connect(m_orchestrator, &ProcessOrchestrator::recordsChanged, this,
            [this](const QList<ProcessRecord> &live, const QList<ProcessRecord> &recent) {
                m_liveProcesses = live;
                for (ProcessRecord &record : m_liveProcesses)
                    record.reloadable = m_router.canReload(record.key);
                m_recentProcesses = recent;
                if (ProcessesPanel *panel = m_tabs->processes())
                    panel->setRecords(m_liveProcesses, m_recentProcesses);
            },
            Qt::QueuedConnection);
}

void MainWindow::restore(const WindowSession &state, const QStringList &paths)
{
    if (!state.geometry.isEmpty())
        restoreGeometry(state.geometry);
    m_scopedRoot = state.folder;
    m_saveDirectory = state.saveDirectory.isEmpty() ? state.folder : state.saveDirectory;
    m_tabs->setSaveDirectory(m_saveDirectory);

    // The folder may have been deleted or its drive unplugged since. The
    // listing itself reports that; checking it here would stat a WSL share
    // on the UI thread before the window is shown.
    if (!m_scopedRoot.isEmpty()) {
        m_explorer->setRootPath(m_scopedRoot, false);
        m_actions.explorer->setChecked(state.explorer);
    }
    m_actions.sourceControl->setChecked(state.sourceControl);
    m_actions.agent->setChecked(state.agent);
    m_actions.terminal->setChecked(state.terminal);

    if (state.documents.tabs.isEmpty()) {
        finishStartup(paths);
        return;
    }
    connect(m_tabs, &TabWorkspace::sessionRestored, this, [this, paths] { finishStartup(paths); },
            Qt::SingleShotConnection);
    m_tabs->restoreSession(state.documents);
}

WindowSession MainWindow::captureWindowSession(bool withTabs) const
{
    WindowSession state;
    state.folder = m_explorer->rootPath();
    state.saveDirectory = m_saveDirectory;
    state.geometry = saveGeometry();
    state.explorer = m_actions.explorer->isChecked();
    state.sourceControl = m_actions.sourceControl->isChecked();
    state.agent = m_actions.agent->isChecked();
    state.terminal = m_actions.terminal->isChecked();
    if (withTabs)
        state.documents = m_tabs->captureSession();
    return state;
}

void MainWindow::setLineNumbersVisible(bool visible)
{
    m_actions.lineNumbers->setChecked(visible);
    m_tabs->setLineNumbersVisible(visible);
}

void MainWindow::setBytesPerRow(int columns)
{
    m_tabs->setBytesPerRow(columns);
}

void MainWindow::showRemembersEdits(bool enabled)
{
    m_actions.persistEdits->setChecked(enabled);
}

// Forces Windows to resend WM_NCCALCSIZE now that this window handles it,
// which removes the native title bar from the very first frame.
void MainWindow::applyCustomFrame()
{
#ifdef Q_OS_WIN
    SetWindowPos(reinterpret_cast<HWND>(winId()), nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
#endif
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange)
        m_titleBar->setMaximized(isMaximized());
    // Work done in a terminal or another program shows up on return.
    if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
        m_manager->windowActivated(this);
        m_sourceControl->refresh();
        m_explorer->refreshListed();
    }
}

bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    MSG *msg = static_cast<MSG *>(message);

    // Claiming the entire window as client area removes the native caption
    // while WS_THICKFRAME keeps native shadows, snapping, animations, and
    // Windows 11 rounded corners. When maximized, Windows extends the window
    // past the monitor by the frame width, so inset the client to compensate.
    if (msg->message == WM_NCCALCSIZE && msg->wParam) {
        auto *params = reinterpret_cast<NCCALCSIZE_PARAMS *>(msg->lParam);
        if (IsZoomed(msg->hwnd)) {
            const int frame = GetSystemMetrics(SM_CXSIZEFRAME)
                              + GetSystemMetrics(SM_CXPADDEDBORDER);
            params->rgrc[0].left += frame;
            params->rgrc[0].top += frame;
            params->rgrc[0].right -= frame;
            params->rgrc[0].bottom -= frame;
        }
        *result = 0;
        return true;
    }

    // With the caption gone, tell Windows which regions still act as resize
    // borders and which part of the custom title bar drags the window.
    if (msg->message == WM_NCHITTEST) {
        const QPoint pos = mapFromGlobal(QCursor::pos());
        if (!rect().contains(pos))
            return false;
        *result = HTCLIENT;
        if (!isMaximized()) {
            const bool left = pos.x() < kResizeMargin;
            const bool right = pos.x() >= width() - kResizeMargin;
            const bool top = pos.y() < kResizeMargin;
            const bool bottom = pos.y() >= height() - kResizeMargin;
            if (top && left) *result = HTTOPLEFT;
            else if (top && right) *result = HTTOPRIGHT;
            else if (bottom && left) *result = HTBOTTOMLEFT;
            else if (bottom && right) *result = HTBOTTOMRIGHT;
            else if (left) *result = HTLEFT;
            else if (right) *result = HTRIGHT;
            else if (top) *result = HTTOP;
            else if (bottom) *result = HTBOTTOM;
        }
        if (*result == HTCLIENT && m_titleBar->geometry().contains(pos)
            && m_titleBar->isDraggableAt(m_titleBar->mapFrom(this, pos))) {
            *result = HTCAPTION;
        }
        return true;
    }
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

void MainWindow::finishStartup(const QStringList &paths)
{
    for (const QString &path : paths)
        m_tabs->openFile(path);
    if (paths.isEmpty() && m_tabs->documentCount() == 0)
        m_tabs->newDocument();
    m_manager->windowRestored();
}

void MainWindow::openForwardedPaths(const QStringList &paths)
{
    for (const QString &path : paths)
        m_tabs->openFile(path);
    setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    raise();
    activateWindow();
}

void MainWindow::buildMenus()
{
    m_menuBar = new QMenuBar(this);

    QMenu *file = m_menuBar->addMenu(QStringLiteral("&File"));
    file->addAction(m_actions.newFile);
    file->addAction(m_actions.newWindow);
    file->addAction(m_actions.open);
    file->addAction(m_actions.openFolder);
    file->addAction(m_actions.openFolderInNewWindow);
    file->addAction(m_actions.openWslFolder);
    file->addAction(m_actions.copyApplicationFiles);
    file->addAction(m_actions.workspaceScripts);
    file->addSeparator();
    file->addAction(m_actions.save);
    file->addAction(m_actions.saveAs);
    file->addSeparator();
    file->addAction(m_actions.persistEdits);
    file->addSeparator();
    file->addAction(m_actions.closeTab);
    file->addAction(m_actions.quit);

    QMenu *edit = m_menuBar->addMenu(QStringLiteral("&Edit"));
    edit->addAction(m_actions.undo);
    edit->addAction(m_actions.redo);
    edit->addSeparator();
    edit->addAction(m_actions.cut);
    edit->addAction(m_actions.copy);
    edit->addAction(m_actions.paste);
    edit->addSeparator();
    edit->addAction(m_actions.find);
    edit->addAction(m_actions.gotoLine);

    QMenu *view = m_menuBar->addMenu(QStringLiteral("&View"));
    view->addAction(m_actions.explorer);
    view->addAction(m_actions.sourceControl);
    view->addAction(m_actions.agent);
    view->addAction(m_actions.agentGraph);
    view->addAction(m_actions.terminal);
    view->addAction(m_actions.newTerminalTab);
    view->addAction(m_actions.processes);
    view->addSeparator();
    view->addAction(m_actions.wordWrap);
    view->addAction(m_actions.lineNumbers);
    view->addAction(m_actions.hexMode);
    view->addAction(m_actions.byteColumns);
    view->addSeparator();
    view->addAction(m_actions.zoomIn);
    view->addAction(m_actions.zoomOut);
    view->addAction(m_actions.zoomReset);
    view->addSeparator();
    QMenu *themeMenu = view->addMenu(QStringLiteral("&Theme"));
    m_themeGroup = new QActionGroup(this);
    for (const Theme &theme : m_manager->themes()) {
        QAction *action = themeMenu->addAction(theme.name);
        action->setCheckable(true);
        m_themeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, theme = &theme] { m_manager->chooseTheme(theme); });
    }
    QMenu *iconMenu = view->addMenu(QStringLiteral("&File Icons"));
    iconMenu->addAction(QStringLiteral("Templates…"), this, [this] { editIconTemplates(); });
    iconMenu->addSeparator();
    m_iconThemeGroup = new QActionGroup(this);
    for (const FileIconTheme &theme : m_icons.installed()) {
        QAction *action = iconMenu->addAction(theme.name);
        action->setCheckable(true);
        m_iconThemeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, name = theme.name] { m_manager->chooseIconTheme(name); });
    }
    QMenu *defaults = view->addMenu(QStringLiteral("Edit Defaults"));
    // The files are whatever the application folder holds when the menu opens.
    QMenu *application = defaults->addMenu(QStringLiteral("Application Settings"));
    connect(application, &QMenu::aboutToShow, this, [this, application] { fillApplicationMenu(application); });
    fillApplicationMenu(application);
    addJsonFileMenu(defaults->addMenu(QStringLiteral("Themes")),
                    QDir(programDirectory()).filePath(QStringLiteral("themes")), m_tabs);
    addJsonFileMenu(defaults->addMenu(QStringLiteral("Syntax")),
                    QDir(programDirectory()).filePath(QStringLiteral("styles")), m_tabs);
    view->addSeparator();
    view->addAction(m_actions.foldAll);
    view->addAction(m_actions.unfoldAll);

    // Manual syntax choice for the active tab, so an unsaved buffer can be
    // styled (e.g. as Markdown) before it has a file extension. The checked
    // entry tracks the active tab via refreshStatus.
    QMenu *language = m_menuBar->addMenu(QStringLiteral("&Language"));
    m_languageGroup = new QActionGroup(this);
    for (const LanguageDefinition &definition : m_manager->registry()->definitions()) {
        QAction *action = language->addAction(definition.name);
        action->setCheckable(true);
        m_languageGroup->addAction(action);
        connect(action, &QAction::triggered, this,
                [this, def = &definition] { m_tabs->setCurrentLanguage(def); });
    }

    m_gitMenu = m_menuBar->addMenu(QStringLiteral("&Git"));
    m_gitMenu->addAction(m_actions.gitRefresh);
    m_gitMenu->addAction(m_actions.gitFetchAll);
    m_gitMenu->addSeparator();
    m_gitMenu->addAction(m_actions.gitPull);
    m_gitMenu->addAction(m_actions.gitPush);
    m_gitMenu->addAction(m_actions.gitCommit);
    m_gitMenu->addAction(m_actions.gitBranches);
    m_gitMenu->addSeparator();
    m_gitMenu->addAction(m_actions.gitStash);
    m_gitMenu->addAction(m_actions.gitPopStash);
    m_gitMenu->addSeparator();
    m_gitMenu->addAction(m_actions.gitOpenChanges);
    m_gitMenu->addAction(m_actions.gitFileHistory);
    m_gitMenu->menuAction()->setVisible(false);

    m_runMenu = m_menuBar->addMenu(QStringLiteral("&Run"));
    m_runMenu->menuAction()->setVisible(false);

    QMenu *help = m_menuBar->addMenu(QStringLiteral("&Help"));
    help->addAction(QStringLiteral("&About"), this, [this] {
        const QString name = QCoreApplication::applicationName();
        const QString path = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toHtmlEscaped();
        QMessageBox::about(this, QStringLiteral("About %1").arg(name),
                           QStringLiteral("<p style='text-align:center'><b>%1</b><br>Version %2</p>"
                                          "<p style='text-align:center'>%3</p>"
                                          "<p style='text-align:center'>Dedicated to my wife and children.</p>")
                               .arg(name, QCoreApplication::applicationVersion(), path));
    });
}

void MainWindow::connectActions()
{
    connect(m_actions.newFile, &QAction::triggered, m_tabs, &TabWorkspace::newDocument);
    connect(m_actions.newWindow, &QAction::triggered, this, [this] { m_manager->newWindow(); });
    connect(m_actions.openFolderInNewWindow, &QAction::triggered, this, [this] {
        const QString path = QFileDialog::getExistingDirectory(this, QStringLiteral("Open Folder in New Window"),
                                                               m_explorer->rootPath());
        if (!path.isEmpty())
            m_manager->newWindow(path);
    });
    connect(m_actions.open, &QAction::triggered, this, &MainWindow::openFileDialog);
    connect(m_actions.openFolder, &QAction::triggered, this, [this] {
        if (chooseExplorerFolder())
            m_actions.explorer->setChecked(true);
    });
    connect(m_actions.openWslFolder, &QAction::triggered, this, &MainWindow::chooseWslFolder);
    connect(m_actions.copyApplicationFiles, &QAction::triggered, this, &MainWindow::copyApplicationFiles);
    connect(m_actions.workspaceScripts, &QAction::triggered, m_project, &ProjectController::review);
    connect(m_actions.save, &QAction::triggered, m_tabs, &TabWorkspace::saveCurrent);
    connect(m_actions.saveAs, &QAction::triggered, this, [this] { m_tabs->saveCurrentAs(m_saveDirectory); });
    connect(m_actions.persistEdits, &QAction::toggled, m_manager, &WindowManager::setRemembersEdits);
    connect(m_actions.closeTab, &QAction::triggered, this,
            [this] { m_tabs->closeTabKeepingOne(m_tabs->currentIndex()); });
    connect(m_actions.quit, &QAction::triggered, m_manager, &WindowManager::quit);

    connect(m_actions.undo, &QAction::triggered, this, [this] { m_tabs->currentEditor()->undo(); });
    connect(m_actions.redo, &QAction::triggered, this, [this] { m_tabs->currentEditor()->redo(); });
    connect(m_actions.cut, &QAction::triggered, this, [this] {
        if (m_explorer->hasTreeFocus())
            m_explorer->cutSelection();
        else
            m_tabs->currentEditor()->cut();
    });
    // Copy and Paste go to the explorer or the terminal in use, and to the
    // editor otherwise.
    connect(m_actions.copy, &QAction::triggered, this, [this] {
        if (m_explorer->hasTreeFocus())
            m_explorer->copySelection();
        else if (TerminalView *terminal = activeTerminal())
            terminal->copySelection();
        else
            m_tabs->currentEditor()->copy();
    });
    connect(m_actions.paste, &QAction::triggered, this, [this] {
        if (m_explorer->hasTreeFocus())
            m_explorer->pasteSelection();
        else if (TerminalView *terminal = activeTerminal())
            terminal->pasteClipboard();
        else
            m_tabs->currentEditor()->paste();
    });
    connect(m_actions.find, &QAction::triggered, this, [this] { m_findBar->open(); });
    connect(m_actions.gotoLine, &QAction::triggered, this, &MainWindow::gotoLine);

    connect(m_actions.explorer, &QAction::toggled, this, [this](bool visible) {
        if (visible && m_explorer->rootPath().isEmpty() && !chooseExplorerFolder()) {
            m_actions.explorer->setChecked(false);
            return;
        }
        m_explorer->setVisible(visible);
        updateSidebar();
    });
    connect(m_actions.sourceControl, &QAction::toggled, this, [this](bool visible) {
        m_sourcePanel->setVisible(visible);
        updateSidebar();
    });
    connect(m_actions.agent, &QAction::toggled, this, [this](bool visible) {
        m_agentDock->setVisible(visible);
        if (!visible)
            return;
        m_agentHub->ensureOne();
        m_agentDock->focusInput();
    });
    connect(m_actions.agentGraph, &QAction::triggered, this, &MainWindow::showAgentGraph);
    // The autopilot controls are on the Agent panel. These two are their
    // keys, which are on no menu: they belong to the window so that they
    // work wherever the keyboard is.
    addAction(m_actions.autopilot);
    addAction(m_actions.agentStop);
    connect(m_actions.autopilot, &QAction::triggered, this, [this] {
        if (m_agentDock->current() != 0)
            m_agentHub->toggleAutopilot(m_agentDock->current());
    });
    connect(m_actions.agentStop, &QAction::triggered, m_agentHub, &AgentHub::stopAll);
    connect(m_agentHub, &AgentHub::autopilotCountChanged, this, [this](int count) {
        m_autopilotIndicator->setText(count > 1 ? QStringLiteral("Autopilot on (%1)").arg(count)
                                                : QStringLiteral("Autopilot on"));
        m_autopilotIndicator->setVisible(count > 0);
    });
    connect(m_agentHub, &AgentHub::refused, this,
            [this](const QString &message) { statusBar()->showMessage(message, kMessageMs); });
    connect(m_actions.terminal, &QAction::toggled, this, [this](bool visible) {
        withoutEcho(m_syncingTerminal, [this, visible] {
            if (visible)
                m_bottom->showTerminal();
            else
                m_bottom->hideTerminal();
        });
    });
    connect(m_actions.newTerminalTab, &QAction::triggered, this, [this] {
        TerminalView *view = m_terminals->open();
        m_tabs->addTerminalPage(view, m_terminals->name(view));
    });
    connect(m_actions.processes, &QAction::toggled, this, [this](bool visible) {
        withoutEcho(m_syncingProcesses, [this, visible] {
            if (!visible) {
                m_tabs->closeProcesses();
                return;
            }
            m_tabs->showProcesses();
            m_tabs->processes()->setRecords(m_liveProcesses, m_recentProcesses);
        });
    });

    connect(m_actions.wordWrap, &QAction::toggled, m_tabs, &TabWorkspace::setWordWrap);
    connect(m_actions.lineNumbers, &QAction::toggled, m_manager, &WindowManager::setLineNumbers);
    // triggered (not toggled): refreshStatus syncs the checked state to the
    // active tab and must not re-enter the mode switch.
    connect(m_actions.hexMode, &QAction::triggered, m_tabs, &TabWorkspace::setCurrentHexMode);
    connect(m_actions.byteColumns, &QAction::triggered, this, [this] {
        bool accepted = false;
        const int columns = QInputDialog::getInt(this, QStringLiteral("Byte Columns"),
                                                 QStringLiteral("Columns:"), m_tabs->bytesPerRow(),
                                                 1, 64, 1, &accepted);
        if (accepted)
            m_manager->setBytesPerRow(columns);
    });
    connect(m_actions.zoomIn, &QAction::triggered, this, [this] { m_tabs->currentEditor()->zoom(1); });
    connect(m_actions.zoomOut, &QAction::triggered, this, [this] { m_tabs->currentEditor()->zoom(-1); });
    connect(m_actions.zoomReset, &QAction::triggered, this, [this] { m_tabs->currentEditor()->resetZoom(); });
    connect(m_actions.foldAll, &QAction::triggered, this,
            [this] { m_tabs->currentEditor()->foldController()->foldAll(); });
    connect(m_actions.unfoldAll, &QAction::triggered, this,
            [this] { m_tabs->currentEditor()->foldController()->unfoldAll(); });
}

void MainWindow::connectPanels()
{
    connect(m_tabs, &TabWorkspace::statusChanged, this, &MainWindow::refreshStatus);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this] {
        m_findBar->setEditor(m_tabs->currentEditor());
        // With a folder scoped, the project does not depend on the tab. With
        // none, it is found from the file in front.
        if (m_explorer->rootPath().isEmpty())
            m_project->reload();
    });
    connect(m_tabs, &QTabWidget::tabCloseRequested, m_tabs, &TabWorkspace::closeTabKeepingOne);
    connect(m_tabs, &TabWorkspace::fileSaved, this, [this](const QString &directory) {
        m_saveDirectory = directory;
        m_project->reload();
    });
    connect(m_tabs, &TabWorkspace::saveFailed, this, [this](const QString &path) {
        statusBar()->showMessage(QStringLiteral("Couldn't write %1").arg(QDir::toNativeSeparators(path)),
                                 kMessageMs);
    });
    connect(m_tabs, &TabWorkspace::fileRevealed, m_explorer, &ExplorerPanel::reveal);

    connect(m_tabs, &TabWorkspace::processCancelRequested, this, &MainWindow::cancelProcess);
    connect(m_tabs, &TabWorkspace::processReloadRequested, this, [this](const QString &key) { m_router.reload(key); });
    connect(m_tabs, &TabWorkspace::processServicesRestartRequested, this, &MainWindow::restartServices);
    connect(m_tabs, &TabWorkspace::processesCurrent, this, [this](bool visible) {
        withoutEcho(m_syncingProcesses, [this, visible] { m_actions.processes->setChecked(visible); });
    });
    connect(m_bottom, &BottomPanel::terminalActive, this, [this](bool visible) {
        withoutEcho(m_syncingTerminal, [this, visible] { m_actions.terminal->setChecked(visible); });
    });

    // A shell moves between the Terminal panel and a tab as the same view,
    // so it keeps running and keeps its scrollback.
    connect(m_bottom->terminal(), &TerminalPanel::tabRequested, this, [this](TerminalView *view) {
        m_tabs->addTerminalPage(view, m_terminals->name(view));
        // The last docked shell has left, and an empty panel shows nothing.
        if (m_bottom->terminal()->isEmpty())
            m_actions.terminal->setChecked(false);
    });
    connect(m_tabs, &TabWorkspace::terminalDockRequested, this, [this](TerminalView *view) {
        m_bottom->terminal()->add(view);
        m_bottom->showTerminal();
    });
    connect(m_tabs, &TabWorkspace::terminalClosed, m_terminals, &TerminalSessions::close);
    connect(m_tabs, &TabWorkspace::terminalRenamed, m_terminals, &TerminalSessions::rename);
    connect(m_terminals, &TerminalSessions::renamed, this, [this](TerminalView *view) {
        m_tabs->setTerminalTitle(view, m_terminals->name(view));
    });
    // Edit > Copy and Paste follow the keyboard into and out of a terminal.
    connect(m_terminals, &TerminalSessions::focusChanged, this, &MainWindow::refreshStatus);

    connect(m_explorer, &ExplorerPanel::rootPathChanged, this, [this](const QString &path) {
        m_actions.copyApplicationFiles->setEnabled(!path.isEmpty());
        if (path != m_scopedRoot) {
            m_scopedRoot = path;
            if (!path.isEmpty()) {
                m_saveDirectory = path;
                m_tabs->setSaveDirectory(path);
            }
        }
        m_project->reload();
    });
    connect(m_explorer, &ExplorerPanel::newWindowRequested, m_manager, &WindowManager::newWindow);
    connect(m_tabs, &TabWorkspace::newWindowRequested, m_manager, &WindowManager::openFileInNewWindow);
    connect(m_explorer, &ExplorerPanel::fileActivated, m_tabs, &TabWorkspace::openFile);
    connect(m_explorer, &ExplorerPanel::pathMoved, m_tabs, &TabWorkspace::retargetPath);
    connect(m_explorer, &ExplorerPanel::pathClosed, m_tabs, &TabWorkspace::closeDocumentsAt);
    connect(m_explorer, &ExplorerPanel::closeRequested, this,
            [this] { m_actions.explorer->setChecked(false); });
    connect(m_explorer, &ExplorerPanel::virtualFoldersEdited, this, [this](const QList<FileGroup> &groups) {
        saveProjectSetting([groups, application = m_project->applicationFile()](const QString &directory) {
            return saveProjectGroups(directory, groups, application);
        });
    });

    connect(m_agentDock, &AgentDock::closeRequested, this, [this] { m_actions.agent->setChecked(false); });
    connect(m_agentDock, &AgentDock::graphRequested, this, &MainWindow::showAgentGraph);
    // The Agent panel opens, with a conversation if it had none, so the
    // attached file is seen above the prompt of the one in front.
    connect(m_explorer, &ExplorerPanel::attachRequested, this, [this](const QString &path) {
        m_actions.agent->setChecked(true);
        if (m_agentDock->current() != 0)
            m_agentHub->attach(m_agentDock->current(), {path});
    });
    // A new conversation with the entry last used, held to the folder.
    connect(m_explorer, &ExplorerPanel::agentScopeRequested, this, [this](const QString &folder) {
        if (m_agentHub->entries().isEmpty()) {
            statusBar()->showMessage(QStringLiteral("No agent is set up for this project."), kMessageMs);
            return;
        }
        if (m_agentHub->open(m_agentHub->defaultEntry(), folder) != 0)
            m_actions.agent->setChecked(true);
    });
}

void MainWindow::showAgentGraph()
{
    if (m_agentGraph.isNull()) {
        m_agentGraph = new AgentGraphView(m_agentHub, m_manager->theme(), this);
        // A click on an agent brings its conversation to the front of the
        // Agent panel, which opens if it was closed.
        connect(m_agentGraph, &AgentGraphView::openRequested, this, [this](int id) {
            m_actions.agent->setChecked(true);
            m_agentDock->bringToFront(id);
        });
    }
    m_tabs->showToolPage(m_agentGraph, QStringLiteral("Agents"));
}

void MainWindow::connectGit()
{
    connect(m_sourcePanel, &SourceControlPanel::closeRequested, this,
            [this] { m_actions.sourceControl->setChecked(false); });
    connect(m_explorer, &ExplorerPanel::pathMoved, m_sourceControl, qOverload<>(&SourceControl::refresh));
    connect(m_git, &GitController::badgesChanged, m_explorer, &ExplorerPanel::setGitBadges);
    connect(m_git, &GitController::stateChanged, this, &MainWindow::refreshGitActions);
    connect(m_git, &GitController::enabledChanged, m_gitMenu->menuAction(), &QAction::setVisible);
    connect(m_git, &GitController::panelRequested, this, [this] { m_actions.sourceControl->setChecked(true); });

    connect(m_actions.gitRefresh, &QAction::triggered, m_sourceControl, qOverload<>(&SourceControl::refresh));
    connect(m_actions.gitFetchAll, &QAction::triggered, m_sourceControl, &SourceControl::fetchAll);
    connect(m_actions.gitPull, &QAction::triggered, m_git, &GitController::pull);
    connect(m_actions.gitPush, &QAction::triggered, m_git, &GitController::push);
    connect(m_actions.gitStash, &QAction::triggered, m_git, &GitController::stash);
    connect(m_actions.gitPopStash, &QAction::triggered, m_git, &GitController::popStash);
    connect(m_actions.gitCommit, &QAction::triggered, m_git, &GitController::commit);
    connect(m_actions.gitBranches, &QAction::triggered, this,
            [this] { m_git->showBranches(mapToGlobal(rect().center())); });
    connect(m_actions.gitOpenChanges, &QAction::triggered, m_git, &GitController::openChanges);
    connect(m_actions.gitFileHistory, &QAction::triggered, m_git, &GitController::showFileHistory);
}

void MainWindow::refreshGitActions()
{
    const bool repository = !m_git->root().isEmpty();
    for (QAction *action : {m_actions.gitPull, m_actions.gitPush, m_actions.gitCommit, m_actions.gitBranches,
                            m_actions.gitStash, m_actions.gitPopStash})
        action->setEnabled(repository);
    const bool tracked = m_git->fileTracked();
    m_actions.gitOpenChanges->setEnabled(tracked);
    m_actions.gitFileHistory->setEnabled(tracked);
}

void MainWindow::updateSidebar()
{
    m_sidebar->setVisible(m_explorer->isVisibleTo(m_sidebar) || m_sourcePanel->isVisibleTo(m_sidebar));
}

void MainWindow::openFileDialog()
{
    const QStringList paths = QFileDialog::getOpenFileNames(this, QStringLiteral("Open Files"));
    for (const QString &path : paths)
        m_tabs->openFile(path);
}

bool MainWindow::chooseExplorerFolder()
{
    const QString path = QFileDialog::getExistingDirectory(this, QStringLiteral("Open Folder"),
                                                           m_explorer->rootPath());
    if (path.isEmpty())
        return false;
    m_explorer->setRootPath(path);
    return true;
}

// wsl.exe is asked on the orchestrator thread, where a slow answer stalls
// nothing, and each dialog opens when its answer arrives.
void MainWindow::chooseWslFolder()
{
    QPointer<MainWindow> alive(this);
    m_orchestrator->submit(QStringLiteral("wsl-distros"), QStringLiteral("WSL distros"), QString(), 0,
                           QStringLiteral("wsl --list --verbose"), [alive] {
        const QStringList names = WslPath::distros();
        postToUi(alive, [alive, names] { alive->offerWslDistros(names); });
    }, ProcessLane::Thread);
}

void MainWindow::offerWslDistros(const QStringList &names)
{
    if (names.isEmpty()) {
        QMessageBox::warning(this, QCoreApplication::applicationName(),
                             QStringLiteral("WSL is not available."));
        return;
    }

    QString distro = names.first();
    if (names.size() > 1) {
        bool accepted = false;
        distro = QInputDialog::getItem(this, QCoreApplication::applicationName(),
                                       QStringLiteral("Distro:"), names, 0, false, &accepted);
        if (!accepted || distro.isEmpty())
            return;
    }

    QPointer<MainWindow> alive(this);
    m_orchestrator->submit(QStringLiteral("wsl-home"), QStringLiteral("WSL home"), distro, 0, distro,
                           [alive, distro] {
        const QString home = WslPath::home(distro);
        postToUi(alive, [alive, distro, home] { alive->offerWslPath(distro, home); });
    }, ProcessLane::Thread);
}

void MainWindow::offerWslPath(const QString &distro, const QString &home)
{
    // What the user types is the one Linux path that enters the editor, so
    // it is made absolute here: `~` is the distro's home, and a bare name is
    // taken from the root.
    const QString start = home.isEmpty() ? QStringLiteral("/") : home;
    bool accepted = false;
    QString linuxPath = QInputDialog::getText(this, QCoreApplication::applicationName(),
                                              QStringLiteral("Linux path:"), QLineEdit::Normal, start, &accepted)
                            .trimmed();
    if (!accepted)
        return;
    if (linuxPath.isEmpty() || linuxPath == QLatin1String("~"))
        linuxPath = start;
    else if (linuxPath.startsWith(QLatin1String("~/")))
        linuxPath = home + linuxPath.mid(1);
    else if (!linuxPath.startsWith(QLatin1Char('/')))
        linuxPath.prepend(QLatin1Char('/'));

    m_explorer->setRootPath(WslPath::toWindows(distro, linuxPath));
    m_actions.explorer->setChecked(true);
}

void MainWindow::gotoLine()
{
    CodeEditor *editor = m_tabs->currentEditor();
    bool accepted = false;
    const int line = QInputDialog::getInt(this, QStringLiteral("Go to Line"),
                                          QStringLiteral("Line:"),
                                          editor->textCursor().blockNumber() + 1, 1,
                                          editor->blockCount(), 1, &accepted);
    if (!accepted)
        return;
    QTextCursor cursor(editor->document()->findBlockByNumber(line - 1));
    editor->setTextCursor(cursor);
    editor->centerCursor();
    editor->setFocus();
}

void MainWindow::chooseIconTheme(const QString &name)
{
    m_icons.choose(name);
    for (QAction *action : m_iconThemeGroup->actions())
        action->setChecked(action->text() == name);
    m_explorer->setIconTheme(m_icons.current());
    m_tabs->setFileIcon([this](const QString &fileName) {
        const FileIconTheme *theme = m_icons.current();
        return theme != nullptr ? theme->iconFor(fileName, false) : QIcon();
    });
}

void MainWindow::editIconTemplates()
{
    TemplateDialog dialog(m_icons.installed(), m_icons.projectIcons(), m_icons.chosen(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    if (m_project->directory().isEmpty() && m_explorer->rootPath().isEmpty()) {
        statusBar()->showMessage(QStringLiteral("Open a folder before saving icon rules"), kMessageMs);
        return;
    }
    saveProjectSetting([icons = dialog.icons(), application = m_project->applicationFile()](const QString &directory) {
        return saveProjectIcons(directory, icons, application);
    });
}

void MainWindow::fillApplicationMenu(QMenu *menu)
{
    menu->clear();
    const QString active = QFileInfo(m_project->applicationFile()).fileName();
    const QStringList files = settingsFiles(applicationFolder());
    for (const QString &path : files) {
        const QString name = QFileInfo(path).fileName();
        QAction *action = menu->addAction(name);
        action->setCheckable(true);
        action->setChecked(name.compare(active, Qt::CaseInsensitive) == 0);
        connect(action, &QAction::triggered, this, [this, name] { m_project->chooseApplicationFile(name); });
    }
    menu->addSeparator();
    menu->addAction(QStringLiteral("Edit Active File"), this,
                    [this] { m_tabs->openFile(m_project->applicationFile()); });
    menu->addAction(QStringLiteral("Open Application Folder"), this,
                    [] { QDesktopServices::openUrl(QUrl::fromLocalFile(applicationFolder())); });
}

void MainWindow::saveProjectSetting(std::function<bool(const QString &directory)> write)
{
    const QString directory = m_project->directory().isEmpty() ? m_explorer->rootPath() : m_project->directory();
    m_project->save(directory, std::move(write));
}

void MainWindow::copyApplicationFiles()
{
    const QString target = m_explorer->rootPath();
    const QString application = m_project->applicationFile();
    QMessageBox dialog(QMessageBox::Question, QStringLiteral("Copy Application Files to Workspace"),
                       QStringLiteral("Copy the application's settings, scripts, and rules into this folder?\n\n%1")
                           .arg(QDir::toNativeSeparators(target)),
                       QMessageBox::Cancel, this);
    dialog.setInformativeText(QStringLiteral(
        "%1 is copied into the folder as application.crlf, and the scripts and rules go into its .crlf folder. "
        "A folder with no settings of its own also gets an empty workspace.crlf, which is read first. "
        "An existing workspace.crlf is not changed, and key files are not copied.")
                                  .arg(QFileInfo(application).fileName()));
    auto *replace = new QCheckBox(QStringLiteral("Replace existing files"), &dialog);
    dialog.setCheckBox(replace);
    QPushButton *copy = dialog.addButton(QStringLiteral("Copy"), QMessageBox::AcceptRole);
    dialog.exec();
    if (dialog.clickedButton() != copy)
        return;

    const QString scripts = QDir(programDirectory()).filePath(QStringLiteral("scripts"));
    const bool replaceExisting = replace->isChecked();
    QPointer<MainWindow> alive(this);
    m_orchestrator->submit(QStringLiteral("workspace-seed"), QStringLiteral("Copy Application Files"), target, 0,
                           target, [alive, application, scripts, target, replaceExisting] {
        const SeedCounts counts = seedWorkspace(application, scripts, target, replaceExisting);
        postToUi(alive, [alive, counts, target] {
            QString message = QStringLiteral("Copied %1 files, replaced %2, skipped %3")
                                  .arg(counts.copied).arg(counts.replaced).arg(counts.skipped);
            if (counts.failed > 0)
                message += QStringLiteral(", couldn't write %1").arg(counts.failed);
            alive->statusBar()->showMessage(message, 8000);
            alive->m_explorer->refresh(target);
            alive->m_project->reload();
        });
    });
}

void MainWindow::applyTheme(const Theme *theme)
{
    m_tabs->setTheme(theme);
    if (!m_agentGraph.isNull())
        m_agentGraph->setTheme(theme);
    m_terminals->setColors(theme->foreground, theme->background, theme->selection, theme->terminal);
    m_explorer->setNameColors(theme->explorerForeground, theme->explorerPath, theme->explorerOpen,
                              theme->explorerActive);
    m_explorer->setGitColors(theme->gitAdded, theme->gitModified, theme->gitDeleted, theme->gitConflicted);
    m_sourcePanel->setToneColors(theme->gitAdded, theme->gitModified, theme->gitDeleted, theme->gitConflicted);
    setStyleSheet(chromeStyleSheet(*theme));
    // After the stylesheet, so polish does not clear the scroll buttons' fill.
    m_tabs->setTabColors(theme->foreground, theme->gutterForeground, chromeBorder(*theme),
                         chromeColor(*theme));
    for (QAction *action : m_themeGroup->actions())
        action->setChecked(action->text() == theme->name);
}

TerminalView *MainWindow::activeTerminal() const
{
    if (auto *focused = qobject_cast<TerminalView *>(focusWidget()))
        return focused;
    return qobject_cast<TerminalView *>(m_tabs->currentWidget());
}

void MainWindow::refreshStatus()
{
    // Tab changes and saves both raise statusChanged, which is what calls this.
    QWidget *page = m_tabs->currentWidget();
    const bool document = page != nullptr && !m_tabs->isToolPage(page);
    m_explorer->setActivePath(document ? m_tabs->fileFor(page).path() : QString());
    m_explorer->setOpenPaths(m_tabs->documentPaths());

    // Whatever the tab in front leaves enabled, a terminal in use takes
    // Copy and Paste.
    const auto terminalActions = qScopeGuard([this] {
        if (activeTerminal() == nullptr)
            return;
        m_actions.copy->setEnabled(true);
        m_actions.paste->setEnabled(true);
    });
    if (m_tabs->isToolPage(page)) {
        setWindowTitle(QStringLiteral("%1 - %2").arg(m_tabs->titleFor(page), QCoreApplication::applicationName()));
        m_actions.hexMode->setChecked(false);
        m_actions.byteColumns->setEnabled(false);
        m_actions.setTextEditingEnabled(false);
        m_languageGroup->setEnabled(false);
        return;
    }
    if (m_tabs->documentCount() == 0) {
        setWindowTitle(QCoreApplication::applicationName());
        return;
    }
    const DocumentFile &file = m_tabs->fileFor(page);
    setWindowTitle(QStringLiteral("%1 - %2").arg(m_tabs->titleFor(page), QCoreApplication::applicationName()));
    m_encodingLabel->setText(file.encodingName());

    HexView *hex = m_tabs->currentHexView();
    m_actions.hexMode->setChecked(hex != nullptr);
    m_actions.byteColumns->setEnabled(hex != nullptr);
    m_actions.setTextEditingEnabled(hex == nullptr);
    m_languageGroup->setEnabled(hex == nullptr);

    if (hex) {
        m_findBar->hide();
        m_cursorLabel->setText(QStringLiteral("Offset 0x%1")
                                   .arg(QString::number(hex->cursorOffset(), 16)
                                            .rightJustified(8, QLatin1Char('0'))
                                            .toUpper()));
        m_languageLabel->setText(QStringLiteral("Hex"));
        m_eolLabel->setText(QStringLiteral("%1 bytes").arg(hex->data().size()));
        return;
    }

    CodeEditor *editor = m_tabs->currentEditor();
    const QTextCursor cursor = editor->textCursor();
    m_cursorLabel->setText(QStringLiteral("Ln %1, Col %2")
                               .arg(cursor.blockNumber() + 1)
                               .arg(cursor.positionInBlock() + 1));
    m_languageLabel->setText(editor->language()->name);
    for (QAction *action : m_languageGroup->actions())
        action->setChecked(action->text() == editor->language()->name);
    m_eolLabel->setText(file.lineEndingName());
}

void MainWindow::refreshCompletionStatus()
{
    m_completionLabel->setVisible(m_completion->enabled());
    if (m_completion->enabled())
        m_completionLabel->setText(QStringLiteral("Autocomplete: ") + m_completion->status());
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // A window that comes back at the next start with its unsaved text
    // loses nothing by closing, so it asks nothing: the last window, or any
    // window when the application quits, with Remember Unsaved Edits on.
    // Any other close is the last chance to keep that text, so it asks.
    if (!m_manager->keepsOnClose(this) || !m_manager->remembersEdits()) {
        const TabWorkspace::CloseResult closed = m_tabs->closeAllDocuments();
        // A document whose Save was chosen closes when its file is written.
        // The window closes after the last of them; one that could not be
        // written keeps its tab, and the window stays.
        if (closed == TabWorkspace::CloseResult::Saving) {
            connect(m_tabs, &TabWorkspace::writesFinished, this, [this] {
                if (m_tabs->documentCount() == 0)
                    close();
            }, Qt::SingleShotConnection);
        }
        if (closed != TabWorkspace::CloseResult::Closed) {
            event->ignore();
            return;
        }
    }
    m_terminals->closeAll();
    m_commands->stopAll();
    m_syntax->stopAll();
    m_git->stopAll();
    m_manager->windowClosed(this);
    event->accept();
}

CommandVariables MainWindow::variablesFor(QWidget *page) const
{
    CommandVariables vars;
    vars.programDir = programDirectory();
    vars.appDir = QDir(applicationFolder()).filePath(QLatin1String(kProjectFolder));
    vars.project = m_project->directory();
    vars.folder = m_explorer->rootPath();

    CodeEditor *editor = qobject_cast<CodeEditor *>(page);
    HexView *hex = qobject_cast<HexView *>(page);
    if (!editor && !hex)
        return vars;

    const DocumentFile &file = m_tabs->fileFor(page);
    vars.file = file.path();
    if (vars.file.isEmpty()) {
        vars.fileName = m_tabs->titleFor(page);
    } else {
        const QFileInfo info(vars.file);
        vars.fileName = info.fileName();
        vars.fileBase = info.completeBaseName();
        vars.fileExt = info.suffix();
        vars.fileDir = info.absolutePath();
        if (!vars.project.isEmpty())
            vars.relativeFile = QDir(vars.project).relativeFilePath(vars.file);
    }

    if (hex) {
        vars.language = QStringLiteral("Hex");
        return vars;
    }

    const QTextCursor cursor = editor->textCursor();
    vars.line = QString::number(cursor.blockNumber() + 1);
    vars.column = QString::number(cursor.positionInBlock() + 1);
    vars.selection = editor->selectedTextPlain();
    vars.language = editor->language()->name;
    return vars;
}

void MainWindow::cancelProcess(const QString &key)
{
    m_orchestrator->cancel(key);
    m_router.cancel(key);
}

void MainWindow::restartServices()
{
    m_completion->restart();
    m_syntax->restart();
}

QString MainWindow::projectStart() const
{
    const QString root = m_explorer->rootPath();
    if (!root.isEmpty() || m_tabs->documentCount() == 0)
        return root;
    return m_tabs->fileFor(m_tabs->currentWidget()).path();
}

void MainWindow::applyProject(const Project &project)
{
    const QString root = m_explorer->rootPath();
    // With no workspace, the application's groups apply to the scoped folder.
    m_explorer->setGroups(project.directory.isEmpty() ? root : project.directory, project.groups);
    m_explorer->setHidden(project.hide);
    m_icons.setProjectIcons(project.icons);
    m_explorer->setIconTheme(m_icons.current());
    m_tabs->setFileIcon([this](const QString &fileName) {
        const FileIconTheme *theme = m_icons.current();
        return theme != nullptr ? theme->iconFor(fileName, false) : QIcon();
    });
    m_tabs->setSymbolNavigation(project.navigation);
    m_tabs->setExternalNavigation(project.externalNavigation);
    m_tabs->setSymbolProject(root, project.hide);
    m_tabs->setIndent(project.indent);
    m_sourceControl->setProject(project.git, root.isEmpty() ? project.directory : root, project.hide);
}

void MainWindow::applyExecutables(const Project &project, bool restart)
{
    const auto held = [this](const QString &id) { return m_project->holds(id); };
    m_orchestrator->setUnlimitedLog(project.unlimitedLog);
    m_syntax->setProject(project.syntax, held(QStringLiteral("syntax")), project.directory);
    m_completion->setProject(project.autocomplete, held(QStringLiteral("autocomplete")), project.directory, restart);
    if (restart)
        restartServices();
    m_agentHub->setAgents(m_project->startableAgents(project));
    if (m_actions.agent->isChecked())
        m_agentHub->ensureOne();
    m_commands->setCommands(project.commands, held);
    m_actions.workspaceScripts->setEnabled(!m_project->directory().isEmpty());
}
