#include "agent/AgentDock.h"

#include "agent/AgentHub.h"
#include "agent/AgentPanel.h"

#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

constexpr auto kAgentId = "agentId";

QString stateText(const AgentInfo &info)
{
    switch (info.state) {
    case AgentState::Starting:
        return QStringLiteral("Starting");
    case AgentState::Ready:
        return QStringLiteral("Ready");
    case AgentState::Working:
        return info.activity.isEmpty() ? QStringLiteral("Working") : QStringLiteral("Working: %1").arg(info.activity);
    case AgentState::Waiting:
        return QStringLiteral("Waiting for you: %1").arg(info.activity);
    case AgentState::Ended:
        break;
    }
    return QStringLiteral("Ended");
}

} // namespace

AgentDock::AgentDock(AgentHub *hub, QWidget *parent)
    : QWidget(parent)
    , m_hub(hub)
{
    setObjectName(QStringLiteral("agentDock"));
    setAttribute(Qt::WA_StyledBackground, true);
    setMinimumWidth(260);

    auto *title = new QLabel(QStringLiteral("Agents"), this);
    title->setObjectName(QStringLiteral("agentTitle"));
    const auto button = [this](const QString &text, const QString &toolTip) {
        auto *made = new QToolButton(this);
        made->setText(text);
        made->setToolTip(toolTip);
        made->setAutoRaise(true);
        return made;
    };
    QToolButton *open = button(QStringLiteral("+"), QStringLiteral("Open a conversation with an agent"));
    open->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(open);
    open->setMenu(menu);
    // The entries are whatever the .crlf files hold when the menu opens.
    connect(menu, &QMenu::aboutToShow, this, [this, menu] { fillMenu(menu); });
    QToolButton *graph = button(QStringLiteral("Graph"),
                                QStringLiteral("Show every agent of this window, and which started which"));
    m_stopAll = button(QStringLiteral("Stop All"),
                       QStringLiteral("For every agent: switch autopilot off, end its turn, stop the commands it "
                                      "started, and send Ctrl+C to the terminal it typed into (Shift+Pause)"));
    m_stopAll->setObjectName(QStringLiteral("agentStopAll"));
    QToolButton *close = button(QStringLiteral("\u2715"), QStringLiteral("Close"));

    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("agentTabs"));
    m_tabs->setDocumentMode(true);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->tabBar()->setExpanding(false);
    m_tabs->tabBar()->setElideMode(Qt::ElideRight);
    m_empty = new QLabel(this);
    m_empty->setObjectName(QStringLiteral("agentStatus"));
    m_empty->setWordWrap(true);
    m_empty->setAlignment(Qt::AlignTop | Qt::AlignLeft);

    auto *header = new QHBoxLayout;
    header->setContentsMargins(8, 4, 6, 0);
    header->setSpacing(6);
    header->addWidget(title);
    header->addWidget(open);
    header->addWidget(graph);
    header->addStretch(1);
    header->addWidget(m_stopAll);
    header->addWidget(close);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    layout->addLayout(header);
    layout->addWidget(m_tabs, 1);
    layout->addWidget(m_empty, 1);

    connect(graph, &QToolButton::clicked, this, &AgentDock::graphRequested);
    connect(m_stopAll, &QToolButton::clicked, m_hub, &AgentHub::stopAll);
    connect(close, &QToolButton::clicked, this, &AgentDock::closeRequested);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, [this](int index) { m_hub->close(idAt(index)); });
    connect(m_hub, &AgentHub::opened, this, &AgentDock::add);
    connect(m_hub, &AgentHub::closed, this, &AgentDock::remove);
    connect(m_hub, &AgentHub::changed, this, &AgentDock::refresh);
    connect(m_hub, &AgentHub::entriesChanged, this, &AgentDock::updateEmpty);
    updateEmpty();
}

int AgentDock::idAt(int index) const
{
    return m_tabs->widget(index)->property(kAgentId).toInt();
}

int AgentDock::indexOf(int id) const
{
    return m_tabs->indexOf(m_hub->panel(id));
}

int AgentDock::current() const
{
    return m_tabs->count() == 0 ? 0 : idAt(m_tabs->currentIndex());
}

void AgentDock::bringToFront(int id)
{
    m_tabs->setCurrentIndex(indexOf(id));
}

void AgentDock::focusInput()
{
    if (auto *panel = static_cast<AgentPanel *>(m_tabs->currentWidget()))
        panel->focusInput();
}

void AgentDock::add(int id)
{
    AgentPanel *panel = m_hub->panel(id);
    panel->setProperty(kAgentId, id);
    // A worker opens behind the conversation the user is in.
    const bool worker = m_hub->info(id).parent != 0;
    const int index = m_tabs->addTab(panel, QString());
    refresh(id);
    if (!worker)
        m_tabs->setCurrentIndex(index);
    updateEmpty();
}

void AgentDock::remove(int id)
{
    m_tabs->removeTab(indexOf(id));
    updateEmpty();
}

void AgentDock::refresh(int id)
{
    const AgentInfo info = m_hub->info(id);
    const int index = indexOf(id);
    // The mark is for a conversation that cannot go on until it is answered.
    const QString mark = info.state == AgentState::Waiting ? QStringLiteral(" \u25CF")
                         : info.state == AgentState::Ended ? QStringLiteral(" (ended)")
                                                           : QString();
    m_tabs->setTabText(index, info.name + mark);
    QStringList lines{info.entry, stateText(info)};
    if (!info.scope.isEmpty())
        lines.append(QStringLiteral("Scoped to %1").arg(QDir::toNativeSeparators(info.scope)));
    if (info.autopilot)
        lines.append(QStringLiteral("Autopilot is on"));
    m_tabs->setTabToolTip(index, lines.join(QLatin1Char('\n')));
}

void AgentDock::fillMenu(QMenu *menu)
{
    menu->clear();
    const QStringList entries = m_hub->entries();
    if (entries.isEmpty()) {
        menu->addAction(QStringLiteral("No agents are set up"))->setEnabled(false);
        return;
    }
    for (const QString &entry : entries)
        menu->addAction(entry, this, [this, entry] { m_hub->open(entry); });
    menu->addSeparator();
    QMenu *scoped = menu->addMenu(QStringLiteral("Scoped to Folder"));
    for (const QString &entry : entries)
        scoped->addAction(entry + QStringLiteral("\u2026"), this, [this, entry] { openScoped(entry); });
}

void AgentDock::openScoped(const QString &entry)
{
    const QString folder = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Scope %1 to a Folder").arg(entry), m_hub->workingDirectory(entry));
    if (!folder.isEmpty())
        m_hub->open(entry, QDir::cleanPath(folder));
}

void AgentDock::updateEmpty()
{
    const bool none = m_tabs->count() == 0;
    m_empty->setText(m_hub->entries().isEmpty()
                         ? QStringLiteral("Add an agent to the `agents` list in a .crlf file to start one.")
                         : QStringLiteral("No conversation is open. Use + to open one."));
    m_empty->setVisible(none);
    m_tabs->setVisible(!none);
    m_stopAll->setEnabled(!none);
}
