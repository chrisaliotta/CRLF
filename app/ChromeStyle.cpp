#include "app/ChromeStyle.h"

#include "syntax/Theme.h"

namespace {

QString rgbaString(const QColor &color)
{
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.alpha());
}

} // namespace

QColor chromeBorder(const Theme &theme)
{
    const bool dark = theme.background.lightness() < 128;
    return dark ? theme.background.lighter(190) : theme.background.darker(122);
}

QColor chromeColor(const Theme &theme)
{
    const bool dark = theme.background.lightness() < 128;
    return dark ? theme.background.lighter(135) : theme.background.darker(106);
}

// The whole window chrome (title bar, tabs, menus, find bar, status bar)
// is styled from the active editor theme so it follows dark/light switches.
QString chromeStyleSheet(const Theme &theme)
{
    const bool dark = theme.background.lightness() < 128;
    const QColor chrome = chromeColor(theme);
    const QColor border = chromeBorder(theme);
    const QColor hover = dark ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 18);
    const QColor pressed = dark ? QColor(255, 255, 255, 38) : QColor(0, 0, 0, 32);
    const QColor scrollHandle = dark ? QColor(255, 255, 255, 50) : QColor(0, 0, 0, 60);

    // The explorer tree has no text color. A stylesheet color replaces the
    // palette the row delegate sets, and the muted, path, and open-file
    // names would all come out the same.
    return QStringLiteral(R"(
QMainWindow { background: %1; }
#TitleBar { background: %1; }
#TitleBar QLabel { color: %2; background: transparent; }
#TitleBar QToolButton { border: none; background: transparent; color: %9; outline: none; }
#TitleBar QToolButton:hover, #TitleBar QToolButton:focus { background: %4; color: %2; }
#TitleBar QToolButton:pressed { background: %5; color: %2; }
#closeButton:hover, #closeButton:focus { background: #e81123; color: #ffffff; }
#closeButton:pressed { background: #f1707a; color: #ffffff; }
QMenuBar { background: transparent; color: %2; }
QMenuBar::item { background: transparent; color: %9; padding: 4px 10px; border-radius: 6px; }
QMenuBar::item:hover { color: %2; }
QMenuBar::item:selected { background: %4; color: %2; }
QMenuBar::item:pressed, QMenuBar::item:open { background: %5; color: %2; }
QMenu { background: %1; color: %2; border: 1px solid %3; border-radius: 8px; padding: 4px; }
QMenu::item { padding: 5px 28px 5px 16px; border-radius: 5px; }
QMenu::item:selected { background: %6; }
QMenu::separator { height: 1px; background: %3; margin: 4px 8px; }
QTabWidget::pane { border: none; }
QTabBar { background: transparent; qproperty-drawBase: 0; }
QPlainTextEdit { border: none; }
QTabBar::tab { background: transparent; color: %2; padding: 5px 0;
               margin: 3px 2px 0 2px;
               border-top-left-radius: 7px; border-top-right-radius: 7px; }
QTabBar::tab:selected { background: %7; }
QTabBar::tab:hover:!selected { background: %4; }
#newTabLabel { color: %2; background: transparent; }
#tabCloseButton { border: none; border-radius: 4px; background: transparent; color: %2; padding: 0; }
#tabCloseButton:hover { background: %4; }
#tabCloseButton:pressed { background: %5; }
QStatusBar { background: %1; color: %2; }
QStatusBar QLabel { color: %2; padding: 0 6px; }
QStatusBar::item { border: none; }
FindBar { background: %1; }
FindBar QLabel { color: %2; }
FindBar QToolButton { border: none; border-radius: 5px; color: %2; padding: 3px; }
FindBar QToolButton:hover { background: %4; }
FindBar QListWidget { background: %7; color: %2; border: none; outline: 0; }
FindBar QListWidget::item { padding: 2px 8px; }
FindBar QListWidget::item:selected { background: %6; color: %2; }
OutputPanel, TerminalPanel, ProblemsPanel, ProcessesPanel, BottomPanel { background: %1; }
OutputPanel QLabel, TerminalPanel QLabel, ProblemsPanel QLabel, ProcessesPanel QLabel, BottomPanel QLabel { color: %2; }
OutputPanel QToolButton, TerminalPanel QToolButton, BottomPanel QToolButton, ProcessesPanel QToolButton { border: none; border-radius: 5px; color: %2; padding: 3px 8px; }
OutputPanel QToolButton:hover, TerminalPanel QToolButton:hover, BottomPanel QToolButton:hover, ProcessesPanel QToolButton:hover { background: %4; }
ProcessesPanel QToolButton:disabled { color: %3; }
#outputPage:checked, #problemsPage:checked, #terminalPage:checked, #processesPage:checked, #processSection:checked { background: %5; }
OutputPanel QPlainTextEdit { background: %7; color: %2; }
ProblemsPanel QTreeWidget { background: %1; color: %2; border: none; outline: 0; }
ProblemsPanel QTreeWidget::item { padding: 2px 4px; }
ProblemsPanel QTreeWidget::item:hover { background: %4; }
ProblemsPanel QTreeWidget::item:selected { background: %6; color: %2; }
ProblemsPanel QHeaderView::section { background: %1; color: %2; border: none; padding: 4px; }
ProcessesPanel QTableWidget { background: %1; color: %2; border: none; outline: 0; gridline-color: %3; }
ProcessesPanel QTableWidget::item { padding: 2px 8px; }
ProcessesPanel QTableWidget::item:selected { background: %6; color: %2; }
ProcessesPanel QHeaderView::section { background: %1; color: %2; padding: 4px 8px;
    border: none; border-right: 1px solid %3; border-bottom: 1px solid %3; }
ProcessesPanel QPlainTextEdit { background: %7; color: %2; border: none; }
OutputPanel QComboBox, TerminalPanel QComboBox { background: %7; color: %2; border: 1px solid %3; border-radius: 6px; padding: 2px 8px; }
OutputPanel QComboBox QAbstractItemView, TerminalPanel QComboBox QAbstractItemView { background: %1; color: %2; selection-background-color: %6; }
TerminalPanel QComboBox QLineEdit { background: transparent; border: none; padding: 0; }
ExplorerPanel { background: %1; }
#explorerTitle { color: %2; font-weight: bold; padding: 6px 12px; }
#explorerLoading { color: %2; }
ExplorerPanel QToolButton { border: none; border-radius: 4px; background: transparent; color: %2; }
ExplorerPanel QToolButton:hover { background: %4; }
ExplorerPanel QToolButton:pressed { background: %5; }
ExplorerPanel QToolButton:disabled { color: %3; }
ExplorerPanel QTreeView { background: %1; border: none; outline: 0; padding-left: 12px; }
ExplorerPanel QTreeView::item { padding: 2px 0; }
ExplorerPanel QTreeView::item:hover { background: %4; }
ExplorerPanel QTreeView::item:selected { background: %6; }
SourceControlPanel, DiffView { background: %1; }
#sourceControlTitle { color: %2; font-weight: bold; padding: 6px 12px; }
#sourceControlEmpty, #diffLabel { color: %2; padding: 0 6px; }
SourceControlPanel QToolButton, DiffView QToolButton { border: none; border-radius: 4px; background: transparent; color: %2; padding: 2px 6px; }
SourceControlPanel QToolButton:hover, DiffView QToolButton:hover { background: %4; }
SourceControlPanel QToolButton:pressed, SourceControlPanel QToolButton:checked, DiffView QToolButton:pressed { background: %5; }
SourceControlPanel QTreeWidget { background: %1; color: %2; border: none; outline: 0; }
SourceControlPanel QTreeWidget::item { padding: 2px 0; }
SourceControlPanel QTreeWidget::item:hover { background: %4; }
SourceControlPanel QTreeWidget::item:selected { background: %6; }
SourceControlPanel QPlainTextEdit { background: %7; color: %2; border: 1px solid %3; border-radius: 6px; padding: 2px; }
SourceControlPanel QComboBox { background: %7; color: %2; border: 1px solid %3; border-radius: 6px; padding: 2px 8px; }
SourceControlPanel QComboBox QAbstractItemView { background: %1; color: %2; selection-background-color: %6; }
AgentPanel, #agentDock, #agentGraph { background: %1; }
#agentDock QToolButton, #agentGraph QToolButton { border: none; border-radius: 4px; background: transparent; color: %2; padding: 2px 6px; }
#agentDock QToolButton:hover, #agentGraph QToolButton:hover { background: %4; }
#agentDock QToolButton:pressed, #agentGraph QToolButton:pressed { background: %5; }
#agentDock QToolButton:disabled, #agentGraph QToolButton:disabled { color: %3; }
#agentDock QToolButton::menu-indicator { image: none; }
#agentGraph QLabel { color: %9; }
#agentTabs QTabBar::tab { padding: 4px 10px; margin: 2px 1px 0 1px; }
#agentScope { color: %9; padding: 0 12px; }
#agentTitle { color: %2; font-weight: bold; padding: 0 4px; }
#agentStatus, #agentUsage { color: %9; padding: 0 12px; }
AgentPanel QTextBrowser { background: %7; color: %2; border: none; padding: 6px 10px; }
AgentPanel QPlainTextEdit { background: %7; color: %2; border: 1px solid %3; border-radius: 6px; padding: 2px; }
AgentPanel QToolButton { border: none; border-radius: 4px; background: transparent; color: %2; padding: 2px 6px; }
AgentPanel QToolButton:hover { background: %4; }
AgentPanel QToolButton:pressed, AgentPanel QToolButton:checked { background: %5; }
#agentAutopilot:checked, #autopilotIndicator { background: %10; color: %7; }
#agentAutopilot:disabled { color: %3; }
#agentAutopilotBar QLabel { color: %10; }
#autopilotIndicator { border: none; border-radius: 4px; padding: 0 8px; font-weight: bold; }
#agentChip { background: %7; border: 1px solid %3; border-radius: 9px; padding: 1px 8px; }
#agentOptionLabel { color: %9; }
AgentPanel QComboBox { background: %7; color: %2; border: 1px solid %3; border-radius: 6px; padding: 2px 8px; }
AgentPanel QComboBox QAbstractItemView { background: %1; color: %2; selection-background-color: %6; }
AgentPanel QCheckBox { color: %2; }
#agentCard { background: %7; border: 1px solid %3; border-radius: 8px; }
#agentCard QLabel { color: %2; }
#agentCardTitle { font-weight: bold; }
#branchButton { border: none; border-radius: 4px; color: %2; padding: 0 6px; }
#branchButton:hover { background: %4; }
QSplitter::handle { background: %3; }
QLineEdit { background: %7; color: %2; border: 1px solid %3; border-radius: 6px;
            padding: 3px 8px; selection-background-color: %6; }
QLineEdit:focus { border-color: %6; }
QPushButton { background: transparent; color: %2; border: 1px solid %3;
              border-radius: 6px; padding: 3px 12px; }
QPushButton:hover { background: %4; }
QPushButton:pressed { background: %5; }
QScrollBar:vertical { background: transparent; width: 12px; }
QScrollBar:horizontal { background: transparent; height: 12px; }
QScrollBar::handle { background: %8; border-radius: 4px; margin: 2px; }
QScrollBar::handle:vertical { min-height: 24px; }
QScrollBar::handle:horizontal { min-width: 24px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
CodeEditor QScrollBar:vertical { background: %7; width: 14px; border: none; margin: 0; }
CodeEditor QScrollBar:horizontal { background: %7; height: 14px; border: none; margin: 0; }
CodeEditor QScrollBar::groove { background: %7; border: none; }
CodeEditor QScrollBar::add-page, CodeEditor QScrollBar::sub-page { background: %7; border: none; }
CodeEditor QScrollBar::handle:vertical { background: %8; min-height: 24px; border-radius: 2px; margin: 2px 5px; }
CodeEditor QScrollBar::handle:horizontal { background: %8; min-width: 24px; border-radius: 2px; margin: 5px 2px; }
CodeEditor QScrollBar[expanded="true"]::handle:vertical { margin: 1px; border-radius: 5px; }
CodeEditor QScrollBar[expanded="true"]::handle:horizontal { margin: 1px; border-radius: 5px; }
)")
        .arg(chrome.name(), theme.foreground.name(), border.name(), rgbaString(hover),
             rgbaString(pressed), theme.selection.name(), theme.background.name(),
             rgbaString(scrollHandle), theme.gutterForeground.name())
        // The multi-argument overload stops at nine. Autopilot is drawn in
        // the theme's warning color.
        .arg(theme.diagnosticWarning.name());
}
