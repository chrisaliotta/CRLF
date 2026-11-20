#include "explorer/IconThemes.h"

#include <QSettings>

namespace {

constexpr auto kFileIconThemeSetting = "fileIconTheme";

} // namespace

IconThemes::IconThemes(const QList<FileIconTheme> &installed)
    : m_installed(installed)
{
}

QString IconThemes::chosen() const
{
    const FileIconTheme *theme = named(QSettings().value(kFileIconThemeSetting, QStringLiteral("Seti")).toString());
    return theme == nullptr ? QString() : theme->name;
}

void IconThemes::choose(const QString &name)
{
    QSettings().setValue(kFileIconThemeSetting, name);
}

const FileIconTheme *IconThemes::current()
{
    if (m_project.theme.isEmpty() && m_project.rules.isEmpty())
        return named(chosen());
    const FileIconTheme *base = named(m_project.theme.isEmpty() ? chosen() : m_project.theme);
    if (base == nullptr)
        return nullptr;
    m_composed = FileIconTheme::compose(*base, m_project.rules, m_installed);
    return &m_composed;
}

// A name that is not installed falls back to the first theme, so a setting
// left over from a removed theme still shows icons.
const FileIconTheme *IconThemes::named(const QString &name) const
{
    for (const FileIconTheme &theme : m_installed) {
        if (theme.name == name)
            return &theme;
    }
    return m_installed.isEmpty() ? nullptr : &m_installed.first();
}
