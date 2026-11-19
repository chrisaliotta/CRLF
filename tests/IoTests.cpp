// Confirms two rules of the io module that the rest of the application
// leans on without checking again. Paths are compared one way everywhere:
// the explorer, the tabs, source control, and the symbol index all ask
// PathCompare whether two paths are the same file or whether one lies inside
// a folder. And a save says whether the file was written, because nothing
// else in the editor can tell: a tab that believed a failed save would
// close without asking and lose the text. See docs/architecture.md.

#include "io/DocumentFile.h"
#include "io/PathCompare.h"

#include <QDir>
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
};

QTEST_APPLESS_MAIN(IoTests)

#include "IoTests.moc"
