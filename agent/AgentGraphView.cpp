#include "agent/AgentGraphView.h"

#include "agent/AgentHub.h"
#include "syntax/Theme.h"

#include <QContextMenuEvent>
#include <QDir>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

namespace {

constexpr int kRedrawMs = 100;
constexpr int kNodeWidth = 230;
constexpr int kNodeHeight = 96;
constexpr int kGapX = 28;
constexpr int kGapY = 56;
constexpr int kMargin = 28;
constexpr int kPadding = 10;

QString stateLine(const AgentInfo &info)
{
    switch (info.state) {
    case AgentState::Starting:
        return QStringLiteral("Starting");
    case AgentState::Ready:
        return QStringLiteral("Ready");
    case AgentState::Working:
        return QStringLiteral("Working");
    case AgentState::Waiting:
        return QStringLiteral("Waiting for you");
    case AgentState::Ended:
        break;
    }
    return QStringLiteral("Ended");
}

} // namespace

// The drawing surface. It keeps where each node was drawn, so a click can
// be told to its agent, and reports clicks through the two functions.
class AgentGraphView::Canvas : public QWidget
{
public:
    explicit Canvas(QWidget *parent)
        : QWidget(parent)
    {
        setMouseTracking(true);
    }

    std::function<void(int id)> clicked;
    std::function<void(int id, const QPoint &globalPosition)> menuRequested;

    void setColors(const Theme &theme)
    {
        m_theme = theme;
        update();
    }

    void display(const QList<AgentInfo> &agents, int selected)
    {
        m_agents = agents;
        m_selected = selected;
        arrange();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), m_theme.background);
        if (m_agents.isEmpty()) {
            painter.setPen(m_theme.gutterForeground);
            painter.drawText(rect().adjusted(kMargin, kMargin, -kMargin, -kMargin), Qt::AlignTop | Qt::AlignLeft,
                             QStringLiteral("No agents are open. Open one with + in the Agent panel."));
            return;
        }
        QColor line = m_theme.foreground;
        line.setAlpha(90);
        // From the bottom of a starter to the top of each agent it started.
        painter.setPen(QPen(line, 1.5));
        for (const AgentInfo &agent : std::as_const(m_agents)) {
            if (!m_places.contains(agent.parent))
                continue;
            const QPointF from(m_places.value(agent.parent).center().x(), m_places.value(agent.parent).bottom());
            const QPointF to(m_places.value(agent.id).center().x(), m_places.value(agent.id).top());
            QPainterPath path(from);
            path.cubicTo(from.x(), from.y() + kGapY / 2.0, to.x(), to.y() - kGapY / 2.0, to.x(), to.y());
            painter.drawPath(path);
        }
        for (const AgentInfo &agent : std::as_const(m_agents))
            drawNode(painter, agent, m_places.value(agent.id));
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        const int id = agentAt(event->pos());
        if (event->button() == Qt::LeftButton && id != 0)
            clicked(id);
    }

    void contextMenuEvent(QContextMenuEvent *event) override
    {
        const int id = agentAt(event->pos());
        if (id != 0)
            menuRequested(id, event->globalPos());
    }

private:
    int agentAt(const QPoint &position) const
    {
        for (auto place = m_places.cbegin(); place != m_places.cend(); ++place) {
            if (place.value().contains(position))
                return place.key();
        }
        return 0;
    }

    QColor stateColor(AgentState state) const
    {
        switch (state) {
        case AgentState::Ready:
            return m_theme.gitAdded;
        case AgentState::Working:
            return m_theme.gitModified;
        case AgentState::Waiting:
            return m_theme.diagnosticWarning;
        case AgentState::Starting:
        case AgentState::Ended:
            break;
        }
        return m_theme.gutterForeground;
    }

    // The agents the user opened stand in a row. Each one's workers stand
    // in a row under it, and it is centered over them.
    void arrange()
    {
        m_places.clear();
        int left = kMargin;
        int deepest = kMargin + kNodeHeight;
        for (const AgentInfo &root : std::as_const(m_agents)) {
            if (root.parent != 0)
                continue;
            QList<int> workers;
            for (const AgentInfo &agent : std::as_const(m_agents)) {
                if (agent.parent == root.id)
                    workers.append(agent.id);
            }
            const int columns = qMax(1, int(workers.size()));
            const int span = columns * kNodeWidth + (columns - 1) * kGapX;
            m_places.insert(root.id, QRect(left + (span - kNodeWidth) / 2, kMargin, kNodeWidth, kNodeHeight));
            for (int column = 0; column < workers.size(); ++column) {
                m_places.insert(workers.at(column), QRect(left + column * (kNodeWidth + kGapX),
                                                          kMargin + kNodeHeight + kGapY, kNodeWidth, kNodeHeight));
                deepest = kMargin + 2 * kNodeHeight + kGapY;
            }
            left += span + kGapX;
        }
        setMinimumSize(left - kGapX + kMargin, deepest + kMargin);
    }

    void drawNode(QPainter &painter, const AgentInfo &agent, const QRect &place)
    {
        const bool selected = agent.id == m_selected;
        const bool ended = agent.state == AgentState::Ended;
        QColor fill = m_theme.background.lightness() < 128 ? m_theme.background.lighter(140)
                                                           : m_theme.background.darker(105);
        QColor border = m_theme.foreground;
        border.setAlpha(70);
        // A waiting agent is the one that needs the user, so its outline
        // says so before its text is read.
        if (agent.state == AgentState::Waiting)
            border = m_theme.diagnosticWarning;
        if (selected)
            border = m_theme.foreground;
        painter.setPen(QPen(border, selected ? 2.0 : 1.2));
        painter.setBrush(fill);
        painter.drawRoundedRect(place, 8, 8);

        const QRect inner = place.adjusted(kPadding, kPadding - 2, -kPadding, -kPadding + 2);
        const QFontMetrics metrics(font());
        const int lineHeight = metrics.height() + 2;
        QColor text = m_theme.foreground;
        if (ended)
            text = m_theme.gutterForeground;

        QFont bold = font();
        bold.setBold(true);
        painter.setFont(bold);
        painter.setPen(text);
        int nameWidth = inner.width();
        if (agent.autopilot) {
            // Autopilot is drawn as a tag in the warning color.
            const QString tag = QStringLiteral("AUTOPILOT");
            QFont small = font();
            small.setPointSizeF(font().pointSizeF() * 0.8);
            small.setBold(true);
            const QFontMetrics tagMetrics(small);
            const QRect tagRect(inner.right() - tagMetrics.horizontalAdvance(tag) - 8, inner.top(),
                                tagMetrics.horizontalAdvance(tag) + 8, lineHeight);
            painter.setPen(Qt::NoPen);
            painter.setBrush(m_theme.diagnosticWarning);
            painter.drawRoundedRect(tagRect, 4, 4);
            painter.setFont(small);
            painter.setPen(m_theme.background);
            painter.drawText(tagRect, Qt::AlignCenter, tag);
            painter.setFont(bold);
            painter.setPen(text);
            nameWidth -= tagRect.width() + 6;
        }
        painter.drawText(QRect(inner.left(), inner.top(), nameWidth, lineHeight), Qt::AlignLeft | Qt::AlignVCenter,
                         QFontMetrics(bold).elidedText(agent.name, Qt::ElideRight, nameWidth));

        painter.setFont(font());
        painter.setPen(m_theme.gutterForeground);
        QString second = agent.entry == agent.name ? QString() : agent.entry;
        if (!agent.scope.isEmpty()) {
            second += (second.isEmpty() ? QString() : QStringLiteral(" \u00B7 "))
                      + QStringLiteral("scope %1").arg(QDir(agent.scope).dirName());
        }
        painter.drawText(QRect(inner.left(), inner.top() + lineHeight, inner.width(), lineHeight),
                         Qt::AlignLeft | Qt::AlignVCenter, metrics.elidedText(second, Qt::ElideMiddle, inner.width()));

        const QRect stateRect(inner.left(), inner.top() + 2 * lineHeight, inner.width(), lineHeight);
        painter.setPen(Qt::NoPen);
        painter.setBrush(stateColor(agent.state));
        painter.drawEllipse(QPointF(stateRect.left() + 5, stateRect.center().y() + 1), 4, 4);
        painter.setPen(text);
        painter.drawText(stateRect.adjusted(16, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, stateLine(agent));

        painter.setPen(m_theme.gutterForeground);
        painter.drawText(QRect(inner.left(), inner.top() + 3 * lineHeight, inner.width(), lineHeight),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         metrics.elidedText(agent.activity.simplified(), Qt::ElideRight, inner.width()));
    }

    Theme m_theme;
    QList<AgentInfo> m_agents;
    QHash<int, QRect> m_places;
    int m_selected = 0;
};

AgentGraphView::AgentGraphView(AgentHub *hub, const Theme *theme, QWidget *parent)
    : QWidget(parent)
    , m_hub(hub)
{
    setObjectName(QStringLiteral("agentGraph"));
    setAttribute(Qt::WA_StyledBackground, true);

    m_canvas = new Canvas(this);
    m_canvas->clicked = [this](int id) {
        select(id);
        emit openRequested(id);
    };
    m_canvas->menuRequested = [this](int id, const QPoint &globalPosition) { showMenu(id, globalPosition); };
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(m_canvas);

    m_selected = new QLabel(this);
    const auto button = [this](const QString &text, const QString &toolTip) {
        auto *made = new QToolButton(this);
        made->setText(text);
        made->setToolTip(toolTip);
        made->setAutoRaise(true);
        return made;
    };
    m_open = button(QStringLiteral("Open"), QStringLiteral("Bring this agent's conversation to the front"));
    m_autopilot = button(QStringLiteral("Autopilot"),
                         QStringLiteral("Let this agent use the terminal without asking"));
    m_autopilot->setObjectName(QStringLiteral("agentAutopilot"));
    m_autopilot->setCheckable(true);
    m_stop = button(QStringLiteral("Stop"),
                    QStringLiteral("Switch its autopilot off, end its turn, and interrupt what it is running"));
    m_terminate = button(QStringLiteral("Terminate"),
                         QStringLiteral("End this agent's process, and those of the agents it started. Its "
                                        "conversation stays until its tab is closed."));

    auto *strip = new QHBoxLayout;
    strip->setContentsMargins(12, 4, 12, 6);
    strip->setSpacing(6);
    strip->addWidget(m_selected, 1);
    strip->addWidget(m_open);
    strip->addWidget(m_autopilot);
    strip->addWidget(m_stop);
    strip->addWidget(m_terminate);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(scroll, 1);
    layout->addLayout(strip);

    m_redraw = new QTimer(this);
    m_redraw->setSingleShot(true);
    m_redraw->setInterval(kRedrawMs);
    connect(m_redraw, &QTimer::timeout, this, &AgentGraphView::refresh);
    const auto later = [this] {
        if (!m_redraw->isActive())
            m_redraw->start();
    };
    connect(m_hub, &AgentHub::opened, this, later);
    connect(m_hub, &AgentHub::closed, this, later);
    connect(m_hub, &AgentHub::changed, this, later);

    connect(m_open, &QToolButton::clicked, this, [this] { emit openRequested(m_selectedId); });
    connect(m_autopilot, &QToolButton::clicked, this,
            [this](bool checked) { m_hub->setAutopilot(m_selectedId, checked); });
    connect(m_stop, &QToolButton::clicked, this, [this] { m_hub->stop(m_selectedId); });
    connect(m_terminate, &QToolButton::clicked, this, [this] { m_hub->terminate(m_selectedId); });

    setTheme(theme);
    refresh();
}

void AgentGraphView::setTheme(const Theme *theme)
{
    m_canvas->setColors(*theme);
}

void AgentGraphView::select(int id)
{
    m_selectedId = id;
    refresh();
}

void AgentGraphView::showMenu(int id, const QPoint &globalPosition)
{
    select(id);
    const AgentInfo info = m_hub->info(id);
    QMenu menu(this);
    menu.addAction(QStringLiteral("Open"), this, [this, id] { emit openRequested(id); });
    QAction *autopilot = menu.addAction(QStringLiteral("Autopilot"));
    autopilot->setCheckable(true);
    autopilot->setChecked(info.autopilot);
    autopilot->setEnabled(info.canAutopilot || info.autopilot);
    connect(autopilot, &QAction::triggered, this, [this, id](bool on) { m_hub->setAutopilot(id, on); });
    menu.addAction(QStringLiteral("Stop"), this, [this, id] { m_hub->stop(id); });
    menu.addSeparator();
    menu.addAction(QStringLiteral("Terminate"), this, [this, id] { m_hub->terminate(id); })
        ->setEnabled(info.state != AgentState::Ended);
    menu.exec(globalPosition);
}

void AgentGraphView::refresh()
{
    // The selected agent's tab may have been closed since.
    if (!m_hub->contains(m_selectedId))
        m_selectedId = 0;
    m_canvas->display(m_hub->agents(), m_selectedId);

    const bool any = m_selectedId != 0;
    const AgentInfo info = any ? m_hub->info(m_selectedId) : AgentInfo();
    m_selected->setText(any ? info.name : QStringLiteral("Click an agent to select it and open its conversation."));
    m_open->setEnabled(any);
    m_autopilot->setEnabled(any && (info.canAutopilot || info.autopilot));
    m_autopilot->setChecked(info.autopilot);
    m_stop->setEnabled(any && info.state != AgentState::Ended);
    m_terminate->setEnabled(any && info.state != AgentState::Ended);
}
