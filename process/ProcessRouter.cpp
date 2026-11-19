#include "process/ProcessRouter.h"

void ProcessRouter::add(const QString &prefix, Route route)
{
    m_entries.append({prefix, std::move(route)});
}

bool ProcessRouter::canReload(const QString &key) const
{
    const Route *route = routeFor(key);
    return route != nullptr && route->reload;
}

void ProcessRouter::cancel(const QString &key) const
{
    const Route *route = routeFor(key);
    if (route != nullptr && route->cancel)
        route->cancel(key);
}

void ProcessRouter::reload(const QString &key) const
{
    const Route *route = routeFor(key);
    if (route != nullptr && route->reload)
        route->reload(key);
}

QString ProcessRouter::idOf(const QString &key)
{
    return key.mid(key.indexOf(QLatin1Char(':')) + 1);
}

const ProcessRouter::Route *ProcessRouter::routeFor(const QString &key) const
{
    for (const Entry &entry : m_entries) {
        const bool family = entry.prefix.endsWith(QLatin1Char(':'));
        if (family ? key.startsWith(entry.prefix) : key == entry.prefix)
            return &entry.route;
    }
    return nullptr;
}
