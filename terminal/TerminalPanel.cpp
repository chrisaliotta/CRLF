#include "terminal/TerminalPanel.h"

#include "terminal/TerminalSessions.h"
#include "terminal/TerminalView.h"

#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

constexpr int kMarginX = 6;
constexpr int kMarginY = 4;

} // namespace

TerminalPanel::TerminalPanel(TerminalSessions *sessions, QWidget *parent)
    : QWidget(parent)
    , m_sessions(sessions)
{
    setAttribute(Qt::WA_StyledBackground, true);

    m_sessionsCombo = new QComboBox(this);
    m_sessionsCombo->setEditable(true);
    m_sessionsCombo->setInsertPolicy(QComboBox::NoInsert);
    m_sessionsCombo->lineEdit()->setReadOnly(true);
    m_sessionsCombo->lineEdit()->setCursor(Qt::ArrowCursor);
    m_sessionsCombo->lineEdit()->installEventFilter(this);
    m_openList = new QTimer(this);
    m_openList->setSingleShot(true);
    m_openList->setInterval(QApplication::doubleClickInterval());
    connect(m_openList, &QTimer::timeout, m_sessionsCombo, &QComboBox::showPopup);
    auto *newSession = new QToolButton(this);
    newSession->setText(QStringLiteral("+"));
    newSession->setToolTip(QStringLiteral("New terminal"));
    newSession->setAutoRaise(true);
    m_moveToTab = new QToolButton(this);
    m_moveToTab->setText(QStringLiteral("Move to Tab"));
    m_moveToTab->setToolTip(QStringLiteral("Show this terminal in a tab beside the documents"));
    m_moveToTab->setAutoRaise(true);
    m_restart = new QToolButton(this);
    m_restart->setText(QStringLiteral("Restart"));
    m_restart->setToolTip(QStringLiteral("Restart"));
    m_restart->setAutoRaise(true);
    m_closeSession = new QToolButton(this);
    m_closeSession->setText(QStringLiteral("Close Session"));
    m_closeSession->setToolTip(QStringLiteral("Close session"));
    m_closeSession->setAutoRaise(true);

    m_stack = new QStackedWidget(this);

    auto *header = new QHBoxLayout;
    header->setContentsMargins(kMarginX, kMarginY, kMarginX, kMarginY);
    header->setSpacing(8);
    header->addWidget(m_sessionsCombo, 1);
    header->addWidget(newSession);
    header->addWidget(m_moveToTab);
    header->addWidget(m_restart);
    header->addWidget(m_closeSession);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(header);
    layout->addWidget(m_stack, 1);

    connect(m_sessionsCombo, &QComboBox::currentIndexChanged, this, &TerminalPanel::showSession);
    connect(newSession, &QToolButton::clicked, this, [this] { add(m_sessions->open()); });
    connect(m_moveToTab, &QToolButton::clicked, this, &TerminalPanel::moveCurrentToTab);
    connect(m_restart, &QToolButton::clicked, this, [this] { m_sessions->restart(current()); });
    connect(m_closeSession, &QToolButton::clicked, this, [this] { m_sessions->close(current()); });
    // A shell in a tab is closed and renamed through the same object, so
    // only the views docked here are acted on.
    connect(m_sessions, &TerminalSessions::closed, this, [this](TerminalView *view) {
        if (m_views.contains(view))
            remove(view);
    });
    connect(m_sessions, &TerminalSessions::renamed, this, [this](TerminalView *view) {
        const int index = m_views.indexOf(view);
        if (index < 0)
            return;
        m_sessionsCombo->setItemText(index, m_sessions->name(view));
        if (index == m_sessionsCombo->currentIndex())
            m_sessionsCombo->lineEdit()->setText(m_sessions->name(view));
    });
    updateButtons();
}

void TerminalPanel::ensureSession()
{
    if (m_views.isEmpty())
        add(m_sessions->open());
}

void TerminalPanel::focusCurrent()
{
    if (TerminalView *view = current())
        view->setFocus();
}

void TerminalPanel::add(TerminalView *view)
{
    m_views.append(view);
    m_stack->addWidget(view);
    m_sessionsCombo->addItem(m_sessions->name(view));
    m_sessionsCombo->setCurrentIndex(m_sessionsCombo->count() - 1);
    updateButtons();
}

bool TerminalPanel::eventFilter(QObject *, QEvent *event)
{
    QLineEdit *name = m_sessionsCombo->lineEdit();
    if (name->isReadOnly()) {
        if (event->type() == QEvent::MouseButtonPress) {
            m_openList->start();
            return true;
        }
        if (event->type() == QEvent::MouseButtonDblClick) {
            m_openList->stop();
            beginRename();
            return true;
        }
        return false;
    }
    if (event->type() == QEvent::FocusOut) {
        endRename(true);
        return false;
    }
    if (event->type() != QEvent::KeyPress)
        return false;
    const int key = static_cast<QKeyEvent *>(event)->key();
    if (key != Qt::Key_Return && key != Qt::Key_Enter && key != Qt::Key_Escape)
        return false;
    endRename(key != Qt::Key_Escape);
    focusCurrent();
    return true;
}

// Null when no shell is docked here.
TerminalView *TerminalPanel::current() const
{
    return m_views.value(m_sessionsCombo->currentIndex());
}

void TerminalPanel::beginRename()
{
    QLineEdit *name = m_sessionsCombo->lineEdit();
    name->setReadOnly(false);
    name->setCursor(Qt::IBeamCursor);
    name->setFocus();
    name->selectAll();
}

void TerminalPanel::endRename(bool commit)
{
    QLineEdit *name = m_sessionsCombo->lineEdit();
    name->setReadOnly(true);
    name->setCursor(Qt::ArrowCursor);
    if (commit)
        m_sessions->rename(current(), name->text().trimmed());
    name->setText(m_sessionsCombo->itemText(m_sessionsCombo->currentIndex()));
}

void TerminalPanel::remove(TerminalView *view)
{
    const int index = m_views.indexOf(view);
    m_views.removeAt(index);
    m_sessionsCombo->blockSignals(true);
    m_sessionsCombo->removeItem(index);
    m_sessionsCombo->blockSignals(false);
    m_stack->removeWidget(view);
    if (m_sessionsCombo->currentIndex() >= 0)
        showSession(m_sessionsCombo->currentIndex());
    updateButtons();
}

void TerminalPanel::moveCurrentToTab()
{
    TerminalView *view = current();
    remove(view);
    emit tabRequested(view);
}

void TerminalPanel::showSession(int index)
{
    if (index < 0)
        return;
    TerminalView *view = m_views.at(index);
    m_stack->setCurrentWidget(view);
    view->syncSize();
    view->setFocus();
}

void TerminalPanel::updateButtons()
{
    const bool any = !m_views.isEmpty();
    m_moveToTab->setEnabled(any);
    m_restart->setEnabled(any);
    m_closeSession->setEnabled(any);
    m_sessionsCombo->setEnabled(any);
}
