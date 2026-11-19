#pragma once

#include <QList>
#include <QString>

#include <functional>

// What Cancel and Reload on the Processes page do for each kind of record.
// The feature that submits a key registers it here, so the window does not
// have to know every key. Used on the UI thread.
class ProcessRouter
{
public:
    struct Route
    {
        // Stops what the record stands for. Empty when dropping the record,
        // which the orchestrator does for every key, is all there is to do.
        std::function<void(const QString &key)> cancel;
        // Starts it again. Empty when the page does not offer Reload.
        std::function<void(const QString &key)> reload;
    };

    // `prefix` is a whole key ("autocomplete"), or the part of a key before
    // its id, ending in a colon ("syntax:").
    void add(const QString &prefix, Route route);

    bool canReload(const QString &key) const;
    void cancel(const QString &key) const;
    void reload(const QString &key) const;

    // The part of `key` after the colon that ends its prefix.
    static QString idOf(const QString &key);

private:
    struct Entry
    {
        QString prefix;
        Route route;
    };

    const Route *routeFor(const QString &key) const;

    QList<Entry> m_entries;
};
