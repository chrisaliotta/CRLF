#include "io/PathCompare.h"

#include <QDir>
#include <QFileInfo>

QString absolutePath(const QString &path)
{
    return path.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool samePath(const QString &left, const QString &right)
{
    return QDir::cleanPath(left).compare(QDir::cleanPath(right), Qt::CaseInsensitive) == 0;
}

bool pathInside(const QString &path, const QString &folder)
{
    const QString clean = QDir::cleanPath(path);
    const QString root = QDir::cleanPath(folder);
    if (clean.compare(root, Qt::CaseInsensitive) == 0)
        return true;
    // A drive root already ends with its slash.
    const QString prefix = root.endsWith(QLatin1Char('/')) ? root : root + QLatin1Char('/');
    return clean.startsWith(prefix, Qt::CaseInsensitive);
}
