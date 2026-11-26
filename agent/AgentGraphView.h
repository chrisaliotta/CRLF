#pragma once

#include <QWidget>

class AgentHub;
class QLabel;
class QTimer;
class QToolButton;
class Theme;

// Every agent of the window as a node, with a line from an orchestrating
// agent to each worker it started; an agent in no orchestration stands on
// its own. A node shows what the hub reports for it: its name, entry and
// scope, whether autopilot is on, and whether it is starting, ready,
// working, waiting for the user, or ended. A click selects an agent and
// asks for its conversation to be brought to the front; the strip under
// the graph, and a right-click, act on the selected one. It draws and
// reports; AgentHub does. See docs/agent.md.
class AgentGraphView : public QWidget
{
    Q_OBJECT

public:
    AgentGraphView(AgentHub *hub, const Theme *theme, QWidget *parent = nullptr);

    void setTheme(const Theme *theme);

signals:
    // Bring this agent's conversation to the front of the Agent panel.
    void openRequested(int id);

private:
    class Canvas;

    void select(int id);
    void showMenu(int id, const QPoint &globalPosition);
    // Draws what the hub reports now. Changes arrive in bursts while an
    // agent streams, so they are gathered and drawn at most every 100 ms.
    void refresh();

    AgentHub *m_hub;
    Canvas *m_canvas = nullptr;
    QTimer *m_redraw = nullptr;
    QLabel *m_selected = nullptr;
    QToolButton *m_open = nullptr;
    QToolButton *m_autopilot = nullptr;
    QToolButton *m_stop = nullptr;
    QToolButton *m_terminate = nullptr;
    int m_selectedId = 0;
};
