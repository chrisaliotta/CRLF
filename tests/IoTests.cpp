// Confirms the rules of the io module that the rest of the application
// leans on without checking again. Paths are compared one way everywhere:
// the explorer, the tabs, source control, and the symbol index all ask
// PathCompare whether two paths are the same file or whether one lies inside
// a folder. A save says whether the file was written, because nothing
// else in the editor can tell: a tab that believed a failed save would
// close without asking and lose the text. And the session file brings back
// every window with what it held, including a file written by a version
// that had one window. See docs/architecture.md and
// docs/decisions/0023-several-windows.md.

#include "io/DocumentFile.h"
#include "io/PathCompare.h"
#include "io/SessionStore.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class IoTests : public QObject
{
    Q_OBJECT

private slots:
    // The same file reaches the editor spelled several ways: backslashes
    // from the command line, forward slashes from Qt, a different letter
    // case from a script. Windows opens all of them as one file, so a tab
    // must be found for any of them, or the file opens twice.
    void aPathIsTheSameHoweverItIsSpelled()
    {
        QVERIFY(samePath(QStringLiteral("C:\\Work\\app\\main.cpp"), QStringLiteral("c:/work/app/main.cpp")));
        QVERIFY(samePath(QStringLiteral("C:/work/app/../app/main.cpp"), QStringLiteral("C:/work/app/main.cpp")));
        QVERIFY(!samePath(QStringLiteral("C:/work/app/main.cpp"), QStringLiteral("C:/work/app/main.h")));
    }

    // "Inside" decides which repository a file belongs to, whether a folder
    // is being pasted into itself, and whether a path is in the project. A
    // folder is inside itself. A neighbour whose name merely starts with the
    // folder's name is not, which a plain prefix test gets wrong. A drive
    // root already ends in a slash and still contains its files.
    void aPathIsInsideItsFolderAndNotItsNeighbour()
    {
        QVERIFY(pathInside(QStringLiteral("C:/work/app"), QStringLiteral("C:/work/app")));
        QVERIFY(pathInside(QStringLiteral("C:/work/app/src/main.cpp"), QStringLiteral("c:\\work\\app")));
        QVERIFY(!pathInside(QStringLiteral("C:/work/app2/main.cpp"), QStringLiteral("C:/work/app")));
        QVERIFY(!pathInside(QStringLiteral("C:/work"), QStringLiteral("C:/work/app")));
        QVERIFY(pathInside(QStringLiteral("C:/work/app"), QStringLiteral("C:/")));
    }

    // A save that reaches the disk reads back as the same text. One that
    // cannot, here because its folder does not exist, reports it, so the
    // tab stays modified and the status bar can say so.
    void aSaveSaysWhetherTheFileWasWritten()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString text = QStringLiteral("first\nsecond\n");

        DocumentFile written(QDir(directory.path()).filePath(QStringLiteral("note.txt")));
        QVERIFY(written.save(text));
        QCOMPARE(DocumentFile(written.path()).load(), text);

        const DocumentFile refused(QDir(directory.path()).filePath(QStringLiteral("missing/note.txt")));
        QVERIFY(!refused.save(text));
    }

    // Each window comes back as itself: its folder, where it was on screen,
    // the panels it showed, and its tabs with their unsaved text. Two
    // windows must not blend, and the order they are listed in is the order
    // they are restored in.
    void theSessionKeepsEachWindowApart()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const SessionStore store(QDir(directory.path()).filePath(QStringLiteral("session.json")));

        WindowSession first;
        first.folder = QStringLiteral("C:/work/app");
        first.saveDirectory = QStringLiteral("C:/work/app/src");
        first.geometry = QByteArray("\x01\x00\xff geometry", 12);
        first.explorer = true;
        first.terminal = true;
        first.documents.activeIndex = 1;
        SessionTab clean;
        clean.path = QStringLiteral("C:/work/app/main.cpp");
        clean.title = QStringLiteral("main.cpp");
        clean.pinned = true;
        SessionTab edited;
        edited.title = QStringLiteral("Untitled 1");
        edited.modified = true;
        edited.text = QStringLiteral("not saved\n");
        edited.cursorPosition = 4;
        first.documents.tabs = {clean, edited};

        WindowSession second;
        second.folder = QStringLiteral("C:/work/site");
        second.agent = true;

        store.save({first, second});
        const QList<WindowSession> loaded = store.load();
        QCOMPARE(loaded.size(), 2);

        QCOMPARE(loaded.at(0).folder, first.folder);
        QCOMPARE(loaded.at(0).saveDirectory, first.saveDirectory);
        QCOMPARE(loaded.at(0).geometry, first.geometry);
        QVERIFY(loaded.at(0).explorer && loaded.at(0).terminal);
        QVERIFY(!loaded.at(0).agent && !loaded.at(0).sourceControl);
        QCOMPARE(loaded.at(0).documents.activeIndex, 1);
        QCOMPARE(loaded.at(0).documents.tabs.size(), 2);
        QCOMPARE(loaded.at(0).documents.tabs.at(0).path, clean.path);
        QVERIFY(loaded.at(0).documents.tabs.at(0).pinned);
        QCOMPARE(loaded.at(0).documents.tabs.at(1).text, edited.text);
        QCOMPARE(loaded.at(0).documents.tabs.at(1).cursorPosition, 4);

        QCOMPARE(loaded.at(1).folder, second.folder);
        QVERIFY(loaded.at(1).agent && !loaded.at(1).explorer);
        QVERIFY(loaded.at(1).documents.tabs.isEmpty());
    }

    // The session file of a version with one window holds that window's
    // tabs at the top level. An upgrade must not lose the unsaved text in
    // it, so it is read as one window. No file at all is no windows, which
    // is a first run.
    void anOlderSessionFileIsOneWindow()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = QDir(directory.path()).filePath(QStringLiteral("session.json"));
        const SessionStore store(path);
        QVERIFY(store.load().isEmpty());

        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"activeIndex":0,"tabs":[{"path":"","title":"Untitled 1","language":"Plain Text",)"
                   R"("hex":false,"pinned":false,"modified":true,"cursor":3,"text":"kept\n"}]})");
        file.close();

        const QList<WindowSession> loaded = store.load();
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().documents.tabs.size(), 1);
        QCOMPARE(loaded.first().documents.tabs.first().text, QStringLiteral("kept\n"));
        QVERIFY(loaded.first().folder.isEmpty());
    }
};

QTEST_APPLESS_MAIN(IoTests)

#include "IoTests.moc"
