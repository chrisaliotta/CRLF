#pragma once

#include "explorer/FileIconTheme.h"
#include "io/SessionStore.h"
#include "syntax/LanguageRegistry.h"
#include "syntax/Theme.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>

class MainWindow;
class QTimer;

// The windows of the application, and what they share. Each window is
// independent: its own folder, tabs, panels, orchestrator, and agent. What
// is read once and the same for all of them lives here: the languages, the
// themes, the file-icon themes, the application-wide choices, and the one
// session file that holds every window. See docs/decisions/0023-several-windows.md.
class WindowManager : public QObject
{
    Q_OBJECT

public:
    WindowManager();
    // Deletes the windows while the application object still exists.
    ~WindowManager() override;

    // Puts back the windows of the last run, or opens one. `paths` are the
    // files named on the command line; they open in the first window.
    void start(const QStringList &paths);
    // Files handed over by a second launch. They open in the window that
    // was last in front, which is raised.
    void openPaths(const QStringList &paths);
    // A new window, scoped to `folder` when one is given.
    void newWindow(const QString &folder = QString());
    // A new window with `path` open. The tab it was opened from stays.
    void openFileInNewWindow(const QString &path);
    // Closes every window. Each is kept in the session.
    void quit();

    const LanguageRegistry *registry() const { return &m_registry; }
    // Every JSON in the program folder's themes directory. A later file with
    // the same name replaces the earlier one. Pointers into this list stay
    // valid: nothing is added after startup.
    const QList<Theme> &themes() const { return m_themes; }
    const QList<FileIconTheme> &iconThemes() const { return m_iconThemes; }
    const QList<MainWindow *> &windows() const { return m_windows; }

    // The application-wide choices. Each is kept in the settings and shown
    // by every window.
    const Theme *theme() const;
    void chooseTheme(const Theme *theme);
    void chooseIconTheme(const QString &name);
    bool lineNumbers() const;
    void setLineNumbers(bool visible);
    int bytesPerRow() const;
    void setBytesPerRow(int columns);
    // File > Remember Unsaved Edits. Off, a window comes back at the next
    // start without its tabs.
    bool remembersEdits() const;
    void setRemembersEdits(bool enabled);

    // The window has its tabs back. Once every window of the last run does,
    // the session is written from the open windows.
    void windowRestored();
    // The window came to the front.
    void windowActivated(MainWindow *window);
    // Closing this window now leaves it in the session, to come back at the
    // next start: it is the last one, or the application is quitting. A
    // window closed while others stay open is gone for good.
    bool keepsOnClose(const MainWindow *window) const;
    // The window has accepted its close. It is deleted once the event that
    // closed it has returned.
    void windowClosed(MainWindow *window);

private:
    MainWindow *addWindow();
    void restore(QList<WindowSession> windows, const QStringList &paths);
    // An empty folder is a window with no explorer. `paths` open in it.
    void openWindow(const QString &folder, const QStringList &paths);
    // Writes every open window to the session file. Nothing is written
    // until every window of the last run has its tabs back, or the file
    // would be replaced by a part of itself.
    void saveSession();

    LanguageRegistry m_registry;
    QList<Theme> m_themes;
    QList<FileIconTheme> m_iconThemes;
    SessionStore m_store;
    // The open windows, in the order they were opened.
    QList<MainWindow *> m_windows;
    // Every window made, so one that is closed and not yet deleted when the
    // application ends is still deleted.
    QList<QPointer<MainWindow>> m_made;
    QPointer<MainWindow> m_front;
    // Periodic snapshot so unsaved edits also survive crashes and power
    // loss, not just graceful exits.
    QTimer *m_snapshot;
    // Windows of the last run still reading their tabs.
    int m_restoring = 0;
    bool m_restored = false;
    bool m_quitting = false;
};
