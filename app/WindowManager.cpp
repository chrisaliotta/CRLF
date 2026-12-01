#include "app/WindowManager.h"

#include "app/MainWindow.h"
#include "app/OpenWith.h"
#include "io/ProgramPaths.h"
#include "process/ProcessOrchestrator.h"
#include "process/UiPost.h"

#include <QDir>
#include <QSettings>
#include <QTimer>

#include <algorithm>

namespace {

constexpr auto kThemeSetting = "theme";
constexpr auto kPersistSetting = "persistUnsavedEdits";
constexpr auto kHexColumnsSetting = "hexBytesPerRow";
constexpr auto kLineNumbersSetting = "lineNumbers";
constexpr int kSessionSnapshotIntervalMs = 30000;

// Set once the session file holds windows. Before there were several
// windows, what is now kept per window was kept in these settings, and the
// first window of the first run after the upgrade takes it from them.
constexpr auto kWindowsInSessionSetting = "windowsInSession";
constexpr auto kOldExplorerRootSetting = "explorerRoot";
constexpr auto kOldSaveDirectorySetting = "saveDirectory";
constexpr auto kOldExplorerVisibleSetting = "explorerVisible";
constexpr auto kOldSourceControlVisibleSetting = "sourceControlVisible";
constexpr auto kOldAgentVisibleSetting = "agentVisible";
constexpr auto kOldTerminalVisibleSetting = "terminalVisible";

QList<Theme> loadThemes()
{
    QList<Theme> themes;
    const QDir dir(QDir(programDirectory()).filePath(QStringLiteral("themes")));
    for (const QString &file : dir.entryList({QStringLiteral("*.json")}, QDir::Files)) {
        const Theme theme = Theme::fromJsonFile(dir.filePath(file));
        const auto same = std::find_if(themes.begin(), themes.end(),
                                       [&theme](const Theme &other) { return other.name == theme.name; });
        if (same == themes.end())
            themes.append(theme);
        else
            *same = theme;
    }
    return themes;
}

void takeOldSettings(WindowSession &window)
{
    const QSettings settings;
    window.folder = settings.value(kOldExplorerRootSetting).toString();
    window.saveDirectory = settings.value(kOldSaveDirectorySetting).toString();
    window.explorer = settings.value(kOldExplorerVisibleSetting).toBool();
    window.sourceControl = settings.value(kOldSourceControlVisibleSetting).toBool();
    window.agent = settings.value(kOldAgentVisibleSetting).toBool();
    window.terminal = settings.value(kOldTerminalVisibleSetting).toBool();
}

} // namespace

WindowManager::WindowManager()
    : m_themes(loadThemes())
    , m_iconThemes(FileIconTheme::loadInstalled())
    , m_snapshot(new QTimer(this))
{
    m_snapshot->setInterval(kSessionSnapshotIntervalMs);
    connect(m_snapshot, &QTimer::timeout, this, &WindowManager::saveSession);
}

WindowManager::~WindowManager()
{
    for (const QPointer<MainWindow> &window : std::as_const(m_made))
        delete window.data();
}

void WindowManager::start(const QStringList &paths)
{
    // The first window is made now and shown once the session has been
    // read, off the UI thread, on that window's own orchestrator.
    MainWindow *first = addWindow();
    QPointer<WindowManager> alive(this);
    first->orchestrator()->submit(QStringLiteral("session-load"), QStringLiteral("Session"), QString(), 0,
                                  QStringLiteral("session"), [alive, store = m_store, paths] {
        const QList<WindowSession> windows = store.load();
        postToUi(alive, [alive, windows, paths] { alive->restore(windows, paths); });
    });

    QStringList extensions;
    for (const LanguageDefinition &definition : m_registry.definitions())
        extensions.append(definition.extensions);
    first->orchestrator()->submit(QStringLiteral("associations"), QStringLiteral("File associations"), QString(), 0,
                                  QStringLiteral("registry"), [extensions] { registerOpenWith(extensions); });
}

void WindowManager::restore(QList<WindowSession> windows, const QStringList &paths)
{
    if (windows.isEmpty())
        windows.append(WindowSession());
    if (!QSettings().value(kWindowsInSessionSetting).toBool())
        takeOldSettings(windows.first());

    m_restoring = windows.size();
    MainWindow *first = m_windows.first();
    first->restore(windows.first(), paths);
    first->show();
    for (const WindowSession &window : windows.mid(1)) {
        MainWindow *next = addWindow();
        next->restore(window, {});
        next->show();
    }
    first->raise();
    first->activateWindow();
}

void WindowManager::windowRestored()
{
    if (m_restored || --m_restoring > 0)
        return;
    m_restored = true;
    // Written now, so the file holds windows before the settings say it does.
    saveSession();
    QSettings().setValue(kWindowsInSessionSetting, true);
    m_snapshot->start();
}

void WindowManager::openPaths(const QStringList &paths)
{
    MainWindow *target = m_front.isNull() ? m_windows.first() : m_front.data();
    target->openForwardedPaths(paths);
}

void WindowManager::newWindow(const QString &folder)
{
    openWindow(folder, {});
}

void WindowManager::openFileInNewWindow(const QString &path)
{
    openWindow({}, {path});
}

void WindowManager::openWindow(const QString &folder, const QStringList &paths)
{
    WindowSession state;
    state.folder = folder;
    state.saveDirectory = folder;
    state.explorer = !folder.isEmpty();
    const QPointer<MainWindow> front = m_front;
    MainWindow *window = addWindow();
    window->restore(state, paths);
    // Stepped off the window it was opened from, so both can be seen.
    if (!front.isNull())
        window->move(front->pos() + QPoint(32, 32));
    window->show();
    saveSession();
}

void WindowManager::quit()
{
    m_quitting = true;
    saveSession();
    const QList<MainWindow *> open = m_windows;
    for (MainWindow *window : open) {
        // A window with unsaved text that is not remembered asks, and the
        // answer can be to stay.
        if (!window->close()) {
            m_quitting = false;
            saveSession();
            return;
        }
    }
}

MainWindow *WindowManager::addWindow()
{
    auto *window = new MainWindow(this);
    m_windows.append(window);
    m_made.append(window);
    return window;
}

const Theme *WindowManager::theme() const
{
    const QString name = QSettings().value(kThemeSetting, QStringLiteral("Dark")).toString();
    for (const Theme &theme : m_themes) {
        if (theme.name == name)
            return &theme;
    }
    return &m_themes.first();
}

void WindowManager::chooseTheme(const Theme *theme)
{
    QSettings().setValue(kThemeSetting, theme->name);
    for (MainWindow *window : std::as_const(m_windows))
        window->applyTheme(theme);
}

void WindowManager::chooseIconTheme(const QString &name)
{
    for (MainWindow *window : std::as_const(m_windows))
        window->chooseIconTheme(name);
}

bool WindowManager::lineNumbers() const
{
    return QSettings().value(kLineNumbersSetting, true).toBool();
}

void WindowManager::setLineNumbers(bool visible)
{
    QSettings().setValue(kLineNumbersSetting, visible);
    for (MainWindow *window : std::as_const(m_windows))
        window->setLineNumbersVisible(visible);
}

int WindowManager::bytesPerRow() const
{
    return QSettings().value(kHexColumnsSetting, 16).toInt();
}

void WindowManager::setBytesPerRow(int columns)
{
    QSettings().setValue(kHexColumnsSetting, columns);
    for (MainWindow *window : std::as_const(m_windows))
        window->setBytesPerRow(columns);
}

bool WindowManager::remembersEdits() const
{
    return QSettings().value(kPersistSetting, true).toBool();
}

void WindowManager::setRemembersEdits(bool enabled)
{
    QSettings().setValue(kPersistSetting, enabled);
    for (MainWindow *window : std::as_const(m_windows))
        window->showRemembersEdits(enabled);
    // On, the tabs are in the session from now. Off, they leave it now.
    saveSession();
}

void WindowManager::windowActivated(MainWindow *window)
{
    m_front = window;
}

bool WindowManager::keepsOnClose(const MainWindow *) const
{
    return m_quitting || m_windows.size() == 1;
}

void WindowManager::windowClosed(MainWindow *window)
{
    // A window that will come back is written before it leaves the list. A
    // quit wrote every window before it closed the first.
    const bool kept = keepsOnClose(window);
    if (kept && !m_quitting)
        saveSession();
    m_windows.removeOne(window);
    if (!kept)
        saveSession();
    if (m_front == window)
        m_front = m_windows.isEmpty() ? nullptr : m_windows.last();
    if (m_windows.isEmpty())
        m_snapshot->stop();
    window->deleteLater();
}

void WindowManager::saveSession()
{
    if (!m_restored)
        return;
    const bool withTabs = remembersEdits();
    QList<WindowSession> windows;
    for (MainWindow *window : std::as_const(m_windows))
        windows.append(window->captureWindowSession(withTabs));
    m_store.save(windows);
}
