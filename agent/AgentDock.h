#pragma once

#include <QWidget>

class AgentHub;
class QLabel;
class QMenu;
class QTabWidget;
class QToolButton;

// The Agent side panel: one tab for each of the window's conversations,
// and the controls that are about all of them. `+` opens a conversation,
// Graph shows the agent graph, and Stop All is the emergency stop for every
// agent. Each tab is an AgentPanel that AgentHub made; this class shows what
// the hub reports and tells it what the user chose. See docs/agent.md.
class AgentDock : public QWidget
{
    Q_OBJECT

public:
    explicit AgentDock(AgentHub *hub, QWidget *parent = nullptr);

    // The conversation in front, or 0 when there is none.
    int current() const;
    // Brings a conversation's tab to the front.
    void bringToFront(int id);
    void focusInput();
    QSize sizeHint() const override { return {380, 600}; }

signals:
    void closeRequested();
    void graphRequested();

private:
    int idAt(int index) const;
    int indexOf(int id) const;
    void add(int id);
    void remove(int id);
    // The tab's label and tooltip, from what the hub reports.
    void refresh(int id);
    // One item for each `agents` entry, then the same list under Scoped to
    // Folder, which asks for the folder first.
    void fillMenu(QMenu *menu);
    void openScoped(const QString &entry);
    void updateEmpty();

    AgentHub *m_hub;
    QTabWidget *m_tabs = nullptr;
    QLabel *m_empty = nullptr;
    QToolButton *m_stopAll = nullptr;
};
