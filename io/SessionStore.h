#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

// One tab as captured for session persistence. Buffer contents (text, or
// bytes for hex tabs) are carried only for modified tabs; clean tabs reload
// from disk on restore.
struct SessionTab {
    QString path;
    QString title;
    // Syntax name chosen for the tab; empty means detect from the path.
    QString language;
    // True when the tab shows the hex editor instead of the text editor.
    bool hex = false;
    // Pinned tabs stay at the left and are skipped by Close All, Close
    // Others, and Close to the Right.
    bool pinned = false;
    QString text;
    QByteArray bytes;
    bool modified = false;
    // Text cursor position, or byte offset for hex tabs.
    int cursorPosition = 0;
};

// The tabs of one window.
struct Session {
    int activeIndex = 0;
    QList<SessionTab> tabs;
};

// One window as it is put back at the next start: where it was, the folder
// its explorer is scoped to, which panels were showing, and its tabs. This
// is the state two windows cannot share, so it is kept per window here and
// not in the application's settings.
struct WindowSession {
    // The scoped folder. Empty when none was chosen.
    QString folder;
    // Where Save As opens.
    QString saveDirectory;
    // QWidget::saveGeometry(). Empty for a window that has not been placed.
    QByteArray geometry;
    bool explorer = false;
    bool sourceControl = false;
    bool agent = false;
    bool terminal = false;
    // Empty when Remember Unsaved Edits is off: the window comes back, its
    // tabs do not.
    Session documents;
};

// Persists the open windows as one JSON file in the application data
// directory, so each window, its tabs, and the unsaved text in them survive
// an application exit or crash.
class SessionStore
{
public:
    // The session file of the application.
    SessionStore();
    explicit SessionStore(const QString &filePath);

    void save(const QList<WindowSession> &windows) const;
    // A file written before there were several windows holds one window's
    // tabs and nothing else, and is read as that one window. No file is no
    // windows.
    QList<WindowSession> load() const;

private:
    QString m_filePath;
};
