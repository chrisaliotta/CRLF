#pragma once

#include <QColor>
#include <QList>
#include <QObject>
#include <QStringList>

#include <functional>

class ConPtySession;
class TerminalView;

// The shells of one window. A shell is a pseudoconsole and the view that
// draws it, and it keeps running wherever that view is shown: the Terminal
// panel under the editor or a tab among the documents. The panel and the tab
// strip show views; this class starts, names, and ends the shells behind
// them, and is what the agent and ${terminal} ask for "the terminal the user
// is using". See docs/decisions/0024-shells-belong-to-the-window.md.
class TerminalSessions : public QObject
{
    Q_OBJECT

public:
    // One shell as the agent is told about it.
    struct Entry
    {
        QString id;
        QString name;
        bool current = false;
    };

    // `directory` is where a new shell starts.
    explicit TerminalSessions(std::function<QString()> directory, QObject *parent = nullptr);

    void setColors(const QColor &foreground, const QColor &background, const QColor &selection,
                   const QList<QColor> &palette);
    // Starts a shell. The caller puts the view on screen before control
    // returns to the event loop, which is when the shell is given its size.
    TerminalView *open();
    void restart(TerminalView *view);
    // Ends the shell and deletes its view. closed is emitted first.
    void close(TerminalView *view);
    // Ends every shell without waiting, as the window closes.
    void closeAll();
    // An empty name restores the shell's own label.
    void rename(TerminalView *view, const QString &name);
    QString name(const TerminalView *view) const;

    // The shells by id, for the agent. `current` is the one whose view last
    // had the keyboard, or the newest when none has had it yet.
    QList<Entry> list() const;
    bool isEmpty() const { return m_sessions.isEmpty(); }
    bool has(const QString &id) const;
    // Empty when there is no shell.
    QString currentId() const;
    QString name(const QString &id) const;
    // Scrollback, then the visible rows, as plain text.
    QString transcript(const QString &id) const;
    // Types `text` into the shell, as if it were keyed in.
    void sendInput(const QString &id, const QString &text);

signals:
    void closed(TerminalView *view);
    // The name changed, by rename() or because a restart launched another shell.
    void renamed(TerminalView *view);
    // A shell's view took or gave up the keyboard.
    void focusChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    // `label` names the shell that was launched. `alias` is the name the
    // user gave it, and replaces the label while it is not empty. `distro`
    // is set for a shell inside WSL, which takes Linux paths.
    struct Session
    {
        int id = 0;
        ConPtySession *pty = nullptr;
        TerminalView *view = nullptr;
        QString label;
        QString alias;
        QString name;
        QString distro;
    };

    struct Launch
    {
        QString program;
        QStringList arguments;
        QString workingDirectory;
        QString label;
        QString distro;
    };

    Launch launchFor(const QString &directory) const;
    QString uniqueLabel(const QString &base, const TerminalView *ignore) const;
    Session &session(const TerminalView *view);
    const Session &session(const TerminalView *view) const;
    const Session &session(const QString &id) const;
    // Pastes dropped files as the paths this shell names them by.
    void pastePaths(TerminalView *view, const QStringList &paths);

    std::function<QString()> m_directory;
    QColor m_foreground = Qt::white;
    QColor m_background = QColor(0x1e, 0x1e, 0x1e);
    QColor m_selection = QColor(0x26, 0x4f, 0x78);
    QList<QColor> m_palette;
    QList<Session> m_sessions;
    int m_nextId = 0;
    int m_current = 0;
};
