#include "io/ProgramPaths.h"

#include <QCoreApplication>
#include <QDir>

QString programDirectory()
{
    QDir dir(QCoreApplication::applicationDirPath());
    if (dir.dirName().compare(QLatin1String("bin"), Qt::CaseInsensitive) == 0)
        dir.cdUp();
    return dir.path();
}
