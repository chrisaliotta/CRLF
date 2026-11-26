#pragma once

#include <QList>
#include <QWidget>

class QComboBox;
class QStackedWidget;
class QTimer;
class QToolButton;
class TerminalSessions;
class TerminalView;

// The shells docked under the editor: a list to pick one from and the view
// of the one picked. Each keeps running while another is on screen. The
// shells themselves belong to TerminalSessions; a shell moved to a tab
// leaves this panel and goes on running. Double-clicking the session name
// renames it; an empty name restores the shell's own label.
class TerminalPanel : public QWidget
{
    Q_OBJECT

public:
    explicit TerminalPanel(TerminalSessions *sessions, QWidget *parent = nullptr);

    // Opens a shell when none is docked here.
    void ensureSession();
    void focusCurrent();
    // No shell is docked here: none is open, or each is in a tab.
    bool isEmpty() const { return m_views.isEmpty(); }
    // Docks a running shell here and shows it, as when it comes back from a tab.
    void add(TerminalView *view);

signals:
    // Move to Tab. The view has left the panel and wants a tab.
    void tabRequested(TerminalView *view);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    TerminalView *current() const;
    void beginRename();
    // `commit` keeps the typed name; otherwise the name shown before is restored.
    void endRename(bool commit);
    // Takes the view out of the list and the stack. The shell is untouched.
    void remove(TerminalView *view);
    void moveCurrentToTab();
    void showSession(int index);
    void updateButtons();

    TerminalSessions *m_sessions;
    // In the order of the list.
    QList<TerminalView *> m_views;
    QComboBox *m_sessionsCombo = nullptr;
    // A click on the name opens the list once a double-click can no longer follow.
    QTimer *m_openList = nullptr;
    QStackedWidget *m_stack = nullptr;
    QToolButton *m_moveToTab = nullptr;
    QToolButton *m_restart = nullptr;
    QToolButton *m_closeSession = nullptr;
};
