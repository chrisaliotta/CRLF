#include "io/NamePattern.h"

#include <QRegularExpression>

bool isWildcard(const QString &pattern)
{
    return pattern.contains(QLatin1Char('*')) || pattern.contains(QLatin1Char('?'));
}

bool namePatternMatches(const QString &pattern, const QString &name)
{
    if (!isWildcard(pattern))
        return name.compare(pattern, Qt::CaseInsensitive) == 0;
    const QRegularExpression expression(QRegularExpression::wildcardToRegularExpression(pattern),
                                        QRegularExpression::CaseInsensitiveOption);
    return expression.match(name).hasMatch();
}

bool nameMatchesAny(const QStringList &patterns, const QString &name)
{
    for (const QString &pattern : patterns) {
        if (namePatternMatches(pattern, name))
            return true;
    }
    return false;
}
