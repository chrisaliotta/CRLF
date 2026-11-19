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

struct Session {
    int activeIndex = 0;
    QList<SessionTab> tabs;
};

// Persists the workspace session (open tabs including unsaved buffer
// content) as a JSON file in the application data directory, so edits
// survive an application exit or crash without being saved to their files.
class SessionStore
{
public:
    SessionStore();

    void save(const Session &session) const;
    Session load() const;
    void clear() const;

private:
    QString m_filePath;
};
