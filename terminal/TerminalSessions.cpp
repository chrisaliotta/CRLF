#include "terminal/TerminalSessions.h"

#include "io/WslPath.h"
#include "terminal/ConPtySession.h"
#include "terminal/TerminalView.h"

#include <QDir>
#include <QEvent>
#include <QTimer>

#include <algorithm>

namespace {

const QString kPowerShell = QStringLiteral("C:/Windows/System32/WindowsPowerShell/v1.0/powershell.exe");

constexpr int kTerminalPaddingX = 12;
constexpr int kTerminalPaddingY = 8;

// A path as one word of a command line. PowerShell doubles a single quote
// inside single quotes; a Linux shell has to close them around it.
QString quoted(const QString &path, bool linux)
{
    if (!path.contains(QLatin1Char(' ')) && !path.contains(QLatin1Char('\'')))
        return path;
    QString inner = path;
    inner.replace(QLatin1Char('\''), linux ? QStringLiteral("'\\''") : QStringLiteral("''"));
    return QLatin1Char('\'') + inner + QLatin1Char('\'');
}

} // namespace

TerminalSessions::TerminalSessions(std::function<QString()> directory, QObject *parent)
    : QObject(parent)
    , m_directory(std::move(directory))
{
}

void TerminalSessions::setColors(const QColor &foreground, const QColor &background, const QColor &selection,
                                 const QList<QColor> &palette)
{
    m_foreground = foreground;
    m_background = background;
    m_selection = selection;
    m_palette = palette;
    for (const Session &session : std::as_const(m_sessions))
        session.view->setColors(foreground, background, selection, palette);
}

TerminalView *TerminalSessions::open()
{
    const Launch launch = launchFor(m_directory());
    auto *view = new TerminalView;
    view->setContentsMargins(kTerminalPaddingX, kTerminalPaddingY, kTerminalPaddingX, kTerminalPaddingY);
    view->setColors(m_foreground, m_background, m_selection, m_palette);
    view->installEventFilter(this);
    auto *pty = new ConPtySession(this);
    connect(pty, &ConPtySession::readyRead, view, &TerminalView::pushBytes);
    connect(view, &TerminalView::inputGenerated, pty, &ConPtySession::writeInput);
    connect(view, &TerminalView::resized, pty, &ConPtySession::resize);
    connect(view, &TerminalView::pathsDropped, this,
            [this, view](const QStringList &paths) { pastePaths(view, paths); });

    Session session;
    session.id = ++m_nextId;
    session.pty = pty;
    session.view = view;
    session.label = launch.label;
    session.name = uniqueLabel(launch.label, view);
    session.distro = launch.distro;
    m_sessions.append(session);
    m_current = session.id;

    // The view has its place on screen, and so its size, once the caller
    // has returned.
    QTimer::singleShot(0, view, [pty, view, launch] {
        view->syncSize();
        pty->start(launch.program, launch.arguments, launch.workingDirectory, view->rows(), view->cols());
        view->setFocus();
    });
    return view;
}

void TerminalSessions::restart(TerminalView *view)
{
    Session &entry = session(view);
    entry.pty->stop();
    view->reset();
    const Launch launch = launchFor(m_directory());
    entry.label = launch.label;
    entry.distro = launch.distro;
    if (entry.alias.isEmpty())
        entry.name = uniqueLabel(launch.label, view);
    emit renamed(view);
    view->syncSize();
    entry.pty->start(launch.program, launch.arguments, launch.workingDirectory, view->rows(), view->cols());
    view->setFocus();
}

void TerminalSessions::close(TerminalView *view)
{
    const auto found = std::find_if(m_sessions.begin(), m_sessions.end(),
                                    [view](const Session &session) { return session.view == view; });
    const Session entry = *found;
    m_sessions.erase(found);
    if (m_current == entry.id)
        m_current = m_sessions.isEmpty() ? 0 : m_sessions.last().id;
    entry.pty->stop();
    // The view can still be given the keyboard before it is deleted.
    view->removeEventFilter(this);
    emit closed(view);
    view->deleteLater();
    entry.pty->deleteLater();
}

void TerminalSessions::closeAll()
{
    for (const Session &session : std::as_const(m_sessions))
        session.pty->stop();
}

void TerminalSessions::rename(TerminalView *view, const QString &name)
{
    Session &entry = session(view);
    entry.alias = name;
    entry.name = name.isEmpty() ? uniqueLabel(entry.label, view) : name;
    emit renamed(view);
}

QString TerminalSessions::name(const TerminalView *view) const
{
    return session(view).name;
}

QList<TerminalSessions::Entry> TerminalSessions::list() const
{
    QList<Entry> entries;
    for (const Session &session : m_sessions)
        entries.append({QString::number(session.id), session.name, session.id == m_current});
    return entries;
}

bool TerminalSessions::has(const QString &id) const
{
    return std::any_of(m_sessions.cbegin(), m_sessions.cend(),
                       [&id](const Session &session) { return QString::number(session.id) == id; });
}

QString TerminalSessions::currentId() const
{
    return m_current == 0 ? QString() : QString::number(m_current);
}

QString TerminalSessions::name(const QString &id) const
{
    return session(id).name;
}

QString TerminalSessions::transcript(const QString &id) const
{
    return session(id).view->transcript();
}

void TerminalSessions::sendInput(const QString &id, const QString &text)
{
    session(id).pty->writeInput(text.toUtf8());
}

bool TerminalSessions::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::FocusIn)
        m_current = session(static_cast<TerminalView *>(watched)).id;
    if (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)
        emit focusChanged();
    return false;
}

TerminalSessions::Launch TerminalSessions::launchFor(const QString &directory) const
{
    const WslPath::LinuxPath linux = WslPath::toLinux(directory);
    if (linux.valid()) {
        return {WslPath::executable(),
                {QStringLiteral("-d"), linux.distro, QStringLiteral("--cd"), linux.path},
                QString(),
                linux.distro,
                linux.distro};
    }
    return {kPowerShell,
            {QStringLiteral("-NoLogo"), QStringLiteral("-NoExit")},
            directory,
            QStringLiteral("PowerShell"),
            QString()};
}

QString TerminalSessions::uniqueLabel(const QString &base, const TerminalView *ignore) const
{
    const auto taken = [this, ignore](const QString &label) {
        return std::any_of(m_sessions.cbegin(), m_sessions.cend(), [&label, ignore](const Session &session) {
            return session.view != ignore && session.name == label;
        });
    };
    if (!taken(base))
        return base;
    for (int number = 2;; ++number) {
        const QString candidate = base + QLatin1Char(' ') + QString::number(number);
        if (!taken(candidate))
            return candidate;
    }
}

TerminalSessions::Session &TerminalSessions::session(const TerminalView *view)
{
    return *std::find_if(m_sessions.begin(), m_sessions.end(),
                         [view](const Session &session) { return session.view == view; });
}

const TerminalSessions::Session &TerminalSessions::session(const TerminalView *view) const
{
    return *std::find_if(m_sessions.cbegin(), m_sessions.cend(),
                         [view](const Session &session) { return session.view == view; });
}

const TerminalSessions::Session &TerminalSessions::session(const QString &id) const
{
    return *std::find_if(m_sessions.cbegin(), m_sessions.cend(),
                         [&id](const Session &session) { return QString::number(session.id) == id; });
}

void TerminalSessions::pastePaths(TerminalView *view, const QStringList &paths)
{
    const bool linux = !session(view).distro.isEmpty();
    QStringList words;
    for (const QString &path : paths)
        words.append(quoted(linux ? WslPath::inDistro(path) : QDir::toNativeSeparators(path), linux));
    view->paste(words.join(QLatin1Char(' ')));
}
