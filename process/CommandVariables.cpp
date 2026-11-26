#include "process/CommandVariables.h"

#include "io/WslPath.h"

#include <QDir>
#include <QHash>
#include <QJsonObject>
#include <QRegularExpression>

namespace {

// `name` matches letters only, as in ${file}.
const QRegularExpression &token()
{
    static const QRegularExpression expression(QStringLiteral("\\$\\{([A-Za-z]+)\\}"));
    return expression;
}

QHash<QString, QString> valuesOf(const CommandVariables &vars)
{
    return {
        {QStringLiteral("file"), vars.file},
        {QStringLiteral("fileName"), vars.fileName},
        {QStringLiteral("fileBase"), vars.fileBase},
        {QStringLiteral("fileExt"), vars.fileExt},
        {QStringLiteral("fileDir"), vars.fileDir},
        {QStringLiteral("relativeFile"), vars.relativeFile},
        {QStringLiteral("line"), vars.line},
        {QStringLiteral("column"), vars.column},
        {QStringLiteral("selection"), vars.selection},
        {QStringLiteral("buffer"), vars.buffer},
        {QStringLiteral("terminal"), vars.terminal},
        {QStringLiteral("language"), vars.language},
        {QStringLiteral("project"), vars.project},
        {QStringLiteral("folder"), vars.folder},
        {QStringLiteral("cwd"), vars.cwd},
        {QStringLiteral("programDir"), vars.programDir},
        {QStringLiteral("appDir"), vars.appDir},
    };
}

} // namespace

QString expandCommand(const QString &command, const CommandVariables &vars)
{
    return expandNames(command, valuesOf(vars));
}

QString expandNames(const QString &text, const QHash<QString, QString> &values)
{
    QString result;
    int cursor = 0;
    QRegularExpressionMatchIterator matches = token().globalMatch(text);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        result += QStringView(text).mid(cursor, int(match.capturedStart()) - cursor);
        const auto found = values.constFind(match.captured(1));
        result += found == values.cend() ? match.captured(0) : *found;
        cursor = int(match.capturedEnd());
    }
    result += QStringView(text).mid(cursor);
    return result;
}

QSet<QString> namesIn(const QString &text)
{
    QSet<QString> names;
    QRegularExpressionMatchIterator matches = token().globalMatch(text);
    while (matches.hasNext())
        names.insert(matches.next().captured(1));
    return names;
}

bool isCommandVariable(const QString &name)
{
    static const QHash<QString, QString> names = valuesOf(CommandVariables());
    return names.contains(name);
}

CommandVariables launchVariables(CommandVariables vars, const QString &workingDirectory)
{
    vars.cwd = workingDirectory;
    const WslPath::LinuxPath distro = WslPath::toLinux(workingDirectory);
    if (!distro.valid())
        return vars;
    for (QString *path : {&vars.file, &vars.fileDir, &vars.project, &vars.folder, &vars.buffer, &vars.terminal,
                          &vars.programDir, &vars.appDir})
        *path = WslPath::inDistro(*path);
    vars.cwd = distro.path;
    return vars;
}

QString commandFor(const QJsonValue &command, const QString &workingDirectory)
{
    if (!command.isObject())
        return command.toString();
    const bool distro = WslPath::toLinux(workingDirectory).valid();
    return command.toObject().value(distro ? QLatin1String("wsl") : QLatin1String("windows")).toString();
}
