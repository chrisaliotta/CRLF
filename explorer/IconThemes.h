#pragma once

#include "explorer/FileIconTheme.h"
#include "project/ProjectCommands.h"

#include <QList>
#include <QString>

// Which file-icon theme the explorer draws with: the one chosen under
// View > File Icons, or the project's own when a .crlf file names a theme or
// adds icon rules to it.
class IconThemes
{
public:
    // `installed` is every theme in the program folder's icons directory,
    // loaded once for the application and outliving this object.
    explicit IconThemes(const QList<FileIconTheme> &installed);

    const QList<FileIconTheme> &installed() const { return m_installed; }
    // The name of the theme chosen under View > File Icons. A choice that is
    // no longer installed reads as the first theme; empty when none is.
    QString chosen() const;
    void choose(const QString &name);
    // The `icons` object of the project in use.
    const ProjectIcons &projectIcons() const { return m_project; }
    void setProjectIcons(const ProjectIcons &icons) { m_project = icons; }

    // The theme to draw with. A project that sets nothing gets the chosen
    // theme; otherwise its theme, or the chosen one, with its rules laid
    // over it. Null when no theme is installed. The pointer stays valid
    // until the next call.
    const FileIconTheme *current();

private:
    const FileIconTheme *named(const QString &name) const;

    const QList<FileIconTheme> &m_installed;
    ProjectIcons m_project;
    // Holds the project's composition so the explorer's pointer stays valid.
    FileIconTheme m_composed;
};
