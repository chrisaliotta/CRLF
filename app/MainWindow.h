#pragma once

#include "app/Actions.h"
#include "explorer/IconThemes.h"
#include "io/SessionStore.h"
#include "process/CommandVariables.h"
#include "process/ProcessOrchestrator.h"
#include "process/ProcessRouter.h"
#include "project/ProjectCommands.h"
#include "syntax/Theme.h"

#include <QList>
#include <QMainWindow>
#include <QPointer>

#include <functional>

class AgentDock;
class AgentGraphView;
class AgentHub;
class BottomPanel;
class CommandController;
class CommandRunner;
class CompletionController;
class CompletionSession;
class ExplorerPanel;
class FindBar;
class GitClient;
class GitController;
class ProjectController;
class QActionGroup;
class QLabel;
class QMenu;
class QMenuBar;
class QSplitter;
class QThread;
class QToolButton;
class SourceControl;
class SourceControlPanel;
class SyntaxController;
class SyntaxRunner;
class TabWorkspace;
class TerminalSessions;
class TerminalView;
class TitleBar;
class TrustBar;
class WindowManager;

// One window. It builds every module, lays the panels out, owns the menus
// and the status bar, and connects one feature's signals to another's. What
// a feature knows and does lives in that feature's controller; this class
// holds widgets, actions, and controllers. A window has its own
// orchestrator, tabs, and controllers, and shares the languages, themes,
// and application-wide choices through its WindowManager. See
// docs/architecture.md.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(WindowManager *manager);
    ~MainWindow() override;

    // Puts the window where `state` had it, scopes its folder, shows its
    // panels, and restores its tabs. `paths` open on top, and the window is
    // left with at least one tab.
    void restore(const WindowSession &state, const QStringList &paths);
    // The window as the session keeps it. Without `withTabs` its tabs are
    // left out, for when unsaved edits are not remembered.
    WindowSession captureWindowSession(bool withTabs) const;
    // Files handed over by a second application launch.
    void openForwardedPaths(const QStringList &paths);
    // Where this window's work runs. The manager reads the session on it.
    ProcessOrchestrator *orchestrator() const { return m_orchestrator; }

    // The application-wide choices, as the manager hands them to each window.
    void applyTheme(const Theme *theme);
    void chooseIconTheme(const QString &name);
    void setLineNumbersVisible(bool visible);
    void setBytesPerRow(int columns);
    void showRemembersEdits(bool enabled);

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    // Replaces the native title bar with the custom one while keeping the
    // OS-provided resize borders, drag, snapping, and rounded corners.
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    void buildLayout();
    void buildStatusBar();
    void buildMenus();
    void buildControllers();
    void applyCustomFrame();
    void connectActions();
    void connectPanels();
    void connectGit();

    void openFileDialog();
    // Returns false when the user cancels the folder picker.
    bool chooseExplorerFolder();
    void chooseWslFolder();
    void offerWslDistros(const QStringList &names);
    void offerWslPath(const QString &distro, const QString &home);
    void gotoLine();
    void editIconTemplates();
    void refreshStatus();
    // The terminal Edit > Copy and Paste act on: the one with the keyboard,
    // or the one whose tab is in front. Null when neither is a terminal.
    TerminalView *activeTerminal() const;
    // Shows the agent graph as a tab, making it the first time.
    void showAgentGraph();
    void refreshCompletionStatus();
    void refreshGitActions();
    void finishStartup(const QStringList &paths);

    // Where the search for the project starts: the scoped folder, or the
    // focused file when no folder is scoped.
    QString projectStart() const;
    // The project's display settings, handed to the explorer, the tabs, and
    // source control.
    void applyProject(const Project &project);
    // The project's programs, handed to the services and the agent. Each is
    // held while the folder is not trusted to run it.
    void applyExecutables(const Project &project, bool restart);
    // Runs `write` on the pool with the folder whose workspace files take an
    // edited setting, then reloads the project.
    void saveProjectSetting(std::function<bool(const QString &directory)> write);
    // One checkable item per <name>.crlf file in the application folder,
    // then the items that open the active file and the folder.
    void fillApplicationMenu(QMenu *menu);
    // File > Copy Application Files to Workspace, for the scoped folder.
    void copyApplicationFiles();

    // The ${...} values for the document on `page`, or for the project
    // alone when `page` is not a document.
    CommandVariables variablesFor(QWidget *page) const;

    // Processes page requests. A key no feature registered (a scan, a read)
    // can be cancelled and cannot be reloaded.
    void cancelProcess(const QString &key);
    // Autocomplete and every open editor's check, when the project enables
    // them. These are the processes that run without being chosen from a menu.
    void restartServices();
    // The explorer and Source Control share the left column, which hides when
    // neither is open.
    void updateSidebar();

    WindowManager *m_manager;
    IconThemes m_icons;
    Actions m_actions;
    ProcessRouter m_router;

    // The orchestrator and the process clients that live on its thread.
    QThread *m_thread = nullptr;
    ProcessOrchestrator *m_orchestrator = nullptr;
    SyntaxRunner *m_syntaxRunner = nullptr;
    CompletionSession *m_completionSession = nullptr;
    CommandRunner *m_commandRunner = nullptr;
    GitClient *m_gitClient = nullptr;

    TabWorkspace *m_tabs = nullptr;
    ExplorerPanel *m_explorer = nullptr;
    FindBar *m_findBar = nullptr;
    TrustBar *m_trustBar = nullptr;
    BottomPanel *m_bottom = nullptr;
    // The window's shells, shown by the Terminal panel and by terminal tabs.
    TerminalSessions *m_terminals = nullptr;
    AgentDock *m_agentDock = nullptr;
    // The tab strip deletes the graph when its tab is closed.
    QPointer<AgentGraphView> m_agentGraph;
    SourceControlPanel *m_sourcePanel = nullptr;
    QSplitter *m_sidebar = nullptr;

    SourceControl *m_sourceControl = nullptr;
    ProjectController *m_project = nullptr;
    SyntaxController *m_syntax = nullptr;
    CompletionController *m_completion = nullptr;
    CommandController *m_commands = nullptr;
    GitController *m_git = nullptr;
    // The window's agents: what a controller is to a feature with one process.
    AgentHub *m_agentHub = nullptr;

    // A toggle action and the panel it shows each set the other. These stop
    // the echo.
    bool m_syncingTerminal = false;
    bool m_syncingProcesses = false;
    // The last records the orchestrator published, for a Processes page
    // opened later.
    QList<ProcessRecord> m_liveProcesses;
    QList<ProcessRecord> m_recentProcesses;
    QString m_scopedRoot;
    // Where Save As opens: the scoped folder, then the folder of the last save.
    QString m_saveDirectory;

    QMenuBar *m_menuBar = nullptr;
    QMenu *m_runMenu = nullptr;
    QMenu *m_gitMenu = nullptr;
    TitleBar *m_titleBar = nullptr;
    QActionGroup *m_languageGroup = nullptr;
    QActionGroup *m_themeGroup = nullptr;
    QActionGroup *m_iconThemeGroup = nullptr;
    QToolButton *m_autopilotIndicator = nullptr;
    QLabel *m_cursorLabel = nullptr;
    QLabel *m_completionLabel = nullptr;
    QLabel *m_languageLabel = nullptr;
    QLabel *m_encodingLabel = nullptr;
    QLabel *m_eolLabel = nullptr;
};
