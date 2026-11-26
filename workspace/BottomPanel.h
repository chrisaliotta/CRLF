#pragma once

#include <QWidget>

class OutputPanel;
class ProblemsPanel;
class QStackedWidget;
class QToolButton;
class TerminalPanel;
class TerminalSessions;

// Output log and interactive shells share the strip under the editor.
class BottomPanel : public QWidget
{
    Q_OBJECT

public:
    // `sessions` are the window's shells, which the Terminal page docks.
    explicit BottomPanel(TerminalSessions *sessions, QWidget *parent = nullptr);

    OutputPanel *output() const { return m_output; }
    ProblemsPanel *problems() const { return m_problems; }
    TerminalPanel *terminal() const { return m_terminal; }

    QSize sizeHint() const override;

    void showTerminal();
    // Hides the strip when the terminal page is the one showing.
    void hideTerminal();
    // Opens the Problems page. `revealProblems` does that only while the
    // strip is hidden, so a visible terminal or output log stays put.
    void showProblems();
    void revealProblems();
    void setProblemCount(int count);

signals:
    void terminalActive(bool active);
    void opened();

private:
    void presentOutput();
    void showIfHidden();
    void dismiss();
    void setPageChecked(QToolButton *active);
    void refreshProblemCount();

    OutputPanel *m_output = nullptr;
    ProblemsPanel *m_problems = nullptr;
    TerminalPanel *m_terminal = nullptr;
    QStackedWidget *m_stack = nullptr;
    QToolButton *m_outputPage = nullptr;
    QToolButton *m_problemsPage = nullptr;
    QToolButton *m_terminalPage = nullptr;
};
