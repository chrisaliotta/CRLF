#include "io/SessionStore.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

QJsonArray tabsToJson(const QList<SessionTab> &tabs)
{
    QJsonArray array;
    for (const SessionTab &tab : tabs) {
        QJsonObject obj;
        obj.insert(QLatin1String("path"), tab.path);
        obj.insert(QLatin1String("title"), tab.title);
        obj.insert(QLatin1String("language"), tab.language);
        obj.insert(QLatin1String("hex"), tab.hex);
        obj.insert(QLatin1String("pinned"), tab.pinned);
        obj.insert(QLatin1String("modified"), tab.modified);
        obj.insert(QLatin1String("cursor"), tab.cursorPosition);
        if (tab.modified && tab.hex)
            obj.insert(QLatin1String("bytes"), QString::fromLatin1(tab.bytes.toBase64()));
        else if (tab.modified)
            obj.insert(QLatin1String("text"), tab.text);
        array.append(obj);
    }
    return array;
}

// `obj` holds `activeIndex` and `tabs`: a window, or a whole file from
// before there were several.
Session documentsFromJson(const QJsonObject &obj)
{
    Session session;
    session.activeIndex = obj.value(QLatin1String("activeIndex")).toInt();
    for (const QJsonValue &value : obj.value(QLatin1String("tabs")).toArray()) {
        const QJsonObject entry = value.toObject();
        SessionTab tab;
        tab.path = entry.value(QLatin1String("path")).toString();
        tab.title = entry.value(QLatin1String("title")).toString();
        tab.language = entry.value(QLatin1String("language")).toString();
        tab.hex = entry.value(QLatin1String("hex")).toBool();
        tab.pinned = entry.value(QLatin1String("pinned")).toBool();
        tab.modified = entry.value(QLatin1String("modified")).toBool();
        tab.cursorPosition = entry.value(QLatin1String("cursor")).toInt();
        tab.text = entry.value(QLatin1String("text")).toString();
        tab.bytes = QByteArray::fromBase64(entry.value(QLatin1String("bytes")).toString().toLatin1());
        session.tabs.append(tab);
    }
    return session;
}

} // namespace

SessionStore::SessionStore()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    m_filePath = dir + QLatin1String("/session.json");
}

SessionStore::SessionStore(const QString &filePath)
    : m_filePath(filePath)
{
}

void SessionStore::save(const QList<WindowSession> &windows) const
{
    QJsonArray array;
    for (const WindowSession &window : windows) {
        QJsonObject obj;
        obj.insert(QLatin1String("folder"), window.folder);
        obj.insert(QLatin1String("saveDirectory"), window.saveDirectory);
        obj.insert(QLatin1String("geometry"), QString::fromLatin1(window.geometry.toBase64()));
        obj.insert(QLatin1String("explorer"), window.explorer);
        obj.insert(QLatin1String("sourceControl"), window.sourceControl);
        obj.insert(QLatin1String("agent"), window.agent);
        obj.insert(QLatin1String("terminal"), window.terminal);
        obj.insert(QLatin1String("activeIndex"), window.documents.activeIndex);
        obj.insert(QLatin1String("tabs"), tabsToJson(window.documents.tabs));
        array.append(obj);
    }
    QJsonObject root;
    root.insert(QLatin1String("windows"), array);

    // QSaveFile writes to a temp file and renames atomically, so a crash or
    // kill mid-save can never corrupt the previous good session.
    QSaveFile file(m_filePath);
    (void)file.open(QIODevice::WriteOnly);
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    file.commit();
}

QList<WindowSession> SessionStore::load() const
{
    QFile file(m_filePath);
    (void)file.open(QIODevice::ReadOnly);
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();

    QList<WindowSession> windows;
    if (!root.contains(QLatin1String("windows"))) {
        if (root.contains(QLatin1String("tabs"))) {
            WindowSession window;
            window.documents = documentsFromJson(root);
            windows.append(window);
        }
        return windows;
    }
    for (const QJsonValue &value : root.value(QLatin1String("windows")).toArray()) {
        const QJsonObject obj = value.toObject();
        WindowSession window;
        window.folder = obj.value(QLatin1String("folder")).toString();
        window.saveDirectory = obj.value(QLatin1String("saveDirectory")).toString();
        window.geometry = QByteArray::fromBase64(obj.value(QLatin1String("geometry")).toString().toLatin1());
        window.explorer = obj.value(QLatin1String("explorer")).toBool();
        window.sourceControl = obj.value(QLatin1String("sourceControl")).toBool();
        window.agent = obj.value(QLatin1String("agent")).toBool();
        window.terminal = obj.value(QLatin1String("terminal")).toBool();
        window.documents = documentsFromJson(obj);
        windows.append(window);
    }
    return windows;
}
