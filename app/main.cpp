#include "app/SingleInstance.h"
#include "app/WindowManager.h"
#include "io/ProgramPaths.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QTimer>

namespace {

// The Ubuntu family is installed next to the program so the editor renders
// identically on machines without the fonts installed.
void loadBundledFonts()
{
    const QDir dir(QDir(programDirectory()).filePath(QStringLiteral("fonts")));
    const QStringList files = dir.entryList({QStringLiteral("*.ttf")}, QDir::Files);
    for (const QString &file : files)
        QFontDatabase::addApplicationFont(dir.filePath(file));
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral(APP_NAME));
    app.setApplicationName(QStringLiteral(APP_NAME));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    app.setWindowIcon(QIcon(QStringLiteral(":/images/CRLF_v2.png")));

    loadBundledFonts();
    app.setFont(QFont(QStringLiteral("Ubuntu"), 10));

    // Explorer's Open with passes the selected file. Skip switches and
    // directories; a missing file is still opened so the path is kept.
    QStringList paths;
    for (const QString &arg : app.arguments().mid(1)) {
        if (arg.startsWith(QLatin1Char('-')))
            continue;
        const QFileInfo info(arg);
        if (info.exists() && info.isDir())
            continue;
        paths.append(info.absoluteFilePath());
    }

    SingleInstance instance;
    if (!instance.isPrimary()) {
        instance.forwardToPrimary(paths);
        return 0;
    }

    // Declared after the application, so the windows are deleted first.
    WindowManager windows;
    QObject::connect(&instance, &SingleInstance::pathsReceived, &windows, &WindowManager::openPaths);
    QTimer::singleShot(0, &windows, [paths, &windows] { windows.start(paths); });
    return QApplication::exec();
}
