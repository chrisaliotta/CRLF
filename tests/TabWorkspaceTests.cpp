// Confirms what the tab strip promises about a document and its file: a
// file opens once, Save puts the editor's text on disk and only then takes
// the modified mark off, Save As moves the document to its new file, and
// closing a tab with unsaved text asks first and does what was answered.
// A save is written off the UI thread, so the suite also confirms what that
// must not cost: a write that fails, or text typed while a write is running,
// leaves the tab modified, and saves of one file land in order. These are
// the paths a user's work can be lost on, so they are pinned with a real
// folder and the real widgets. Closing a path the explorer removed must
// drop the tab without writing, or a save would recreate the file. The last case confirms that a terminal shown
// in a tab stays out of the session the tabs are restored from. The window is not shown; the suite runs on
// Qt's offscreen platform. See docs/decisions/0022-save-runs-off-the-ui-thread.md.

#include "editor/CodeEditor.h"
#include "hex/HexView.h"
#include "io/ProgramPaths.h"
#include "process/ProcessOrchestrator.h"
#include "syntax/LanguageRegistry.h"
#include "syntax/Theme.h"
#include "terminal/TerminalView.h"
#include "workspace/TabWorkspace.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <memory>

namespace {

constexpr int kWaitMs = 10000;

void writeFile(const QString &path, const QByteArray &text)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text);
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

// Presses `button` on the question the next call is about to ask. The
// question runs its own event loop, so the answer has to be queued first.
void answerNextQuestion(QMessageBox::StandardButton button)
{
    QTimer::singleShot(0, qApp, [button] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        QVERIFY(box != nullptr);
        box->button(button)->click();
    });
}

} // namespace

class TabWorkspaceTests : public QObject
{
    Q_OBJECT

private slots:
    // The languages and the theme are files beside the program, which the
    // build copies there, so they are loaded once for the suite.
    void initTestCase()
    {
        m_registry = std::make_unique<LanguageRegistry>();
        m_theme = Theme::fromJsonFile(QDir(programDirectory()).filePath(QStringLiteral("themes/dark.json")));
    }

    // One document, a.txt holding "one\n", open in a fresh tab strip.
    void init()
    {
        m_directory = std::make_unique<QTemporaryDir>();
        QVERIFY(m_directory->isValid());
        m_path = QDir(m_directory->path()).filePath(QStringLiteral("a.txt"));
        writeFile(m_path, "one\n");

        m_tabs = std::make_unique<TabWorkspace>(m_registry.get(), &m_theme, &m_orchestrator);
        m_tabs->openFile(m_path);
        QTRY_VERIFY_WITH_TIMEOUT(m_tabs->currentEditor() != nullptr, kWaitMs);
        QCOMPARE(m_tabs->currentEditor()->toPlainText(), QStringLiteral("one\n"));
    }

    // Pool work still on its way back must find the tabs gone, not half
    // destroyed, so the tabs go first and the events are drained.
    void cleanup()
    {
        m_tabs.reset();
        QCoreApplication::processEvents();
        m_directory.reset();
    }

    // The explorer, a definition link, and the command line can all ask for
    // a file that is already open. It must come to the front, not open a
    // second tab whose edits would then fight the first one's.
    void aFileOpensInOneTab()
    {
        m_tabs->newDocument();
        QCOMPARE(m_tabs->documentCount(), 2);
        m_tabs->openFile(QDir::toNativeSeparators(m_path).toUpper());
        QCOMPARE(m_tabs->documentCount(), 2);
        QCOMPARE(m_tabs->fileFor(m_tabs->currentWidget()).path(), m_path);
    }

    // Save puts the editor's text in the file and announces it. The
    // modified mark is the user's only evidence that the text is safe, so
    // it comes off only once the file holds that text.
    void savingWritesTheFileThenClearsTheMark()
    {
        CodeEditor *editor = m_tabs->currentEditor();
        editor->insertPlainText(QStringLiteral("zero\n"));
        QVERIFY(editor->document()->isModified());

        QSignalSpy saved(m_tabs.get(), &TabWorkspace::fileSaved);
        m_tabs->saveCurrent();
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, kWaitMs);
        QCOMPARE(readFile(m_path), QByteArray("zero\none\n"));
        QVERIFY(!editor->document()->isModified());
        QCOMPARE(saved.first().first().toString(), m_directory->path());
    }

    // Save As is how an untitled buffer becomes a file. The tab takes the
    // new name and path at once, and the text lands in the new file.
    void saveAsGivesTheDocumentItsNewFile()
    {
        m_tabs->newDocument();
        CodeEditor *editor = m_tabs->currentEditor();
        editor->insertPlainText(QStringLiteral("note\n"));
        const QString target = QDir(m_directory->path()).filePath(QStringLiteral("note.md"));

        QSignalSpy saved(m_tabs.get(), &TabWorkspace::fileSaved);
        m_tabs->saveCurrentTo(target);
        QCOMPARE(m_tabs->titleFor(editor), QStringLiteral("note.md"));
        QCOMPARE(editor->filePath(), target);
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, kWaitMs);
        // A document that never had a file is written with CRLF line ends.
        QCOMPARE(readFile(target), QByteArray("note\r\n"));
        QVERIFY(!editor->document()->isModified());
    }

    // A tab with nothing unsaved closes without a question.
    void aCleanTabClosesAtOnce()
    {
        m_tabs->closeTab(m_tabs->currentIndex());
        QCOMPARE(m_tabs->documentCount(), 0);
    }

    // Closing a tab with unsaved text asks. Discard closes it and leaves
    // the file as it was.
    void discardClosesTheTabAndLeavesTheFile()
    {
        m_tabs->currentEditor()->insertPlainText(QStringLiteral("zero\n"));
        answerNextQuestion(QMessageBox::Discard);
        m_tabs->closeTab(m_tabs->currentIndex());
        QCOMPARE(m_tabs->documentCount(), 0);
        QCOMPARE(readFile(m_path), QByteArray("one\n"));
    }

    // Cancel keeps the tab and its text.
    void cancelKeepsTheTab()
    {
        m_tabs->currentEditor()->insertPlainText(QStringLiteral("zero\n"));
        answerNextQuestion(QMessageBox::Cancel);
        m_tabs->closeTab(m_tabs->currentIndex());
        QCOMPARE(m_tabs->documentCount(), 1);
        QVERIFY(m_tabs->currentEditor()->document()->isModified());
    }

    // The explorer deleted or moved the file. Asking to save would write
    // the unsaved text back to the path that no longer has it.
    void aRemovedPathClosesItsTabWithoutWriting()
    {
        m_tabs->currentEditor()->insertPlainText(QStringLiteral("zero\n"));
        const QString nested = QDir(m_directory->path()).filePath(QStringLiteral("sub/b.txt"));
        QDir(m_directory->path()).mkdir(QStringLiteral("sub"));
        writeFile(nested, "bee\n");
        m_tabs->openFile(nested);
        QTRY_VERIFY_WITH_TIMEOUT(m_tabs->editorForPath(nested) != nullptr, kWaitMs);
        m_tabs->editorForPath(nested)->insertPlainText(QStringLiteral("more\n"));

        m_tabs->closeDocumentsAt(m_directory->path());
        QCOMPARE(m_tabs->documentCount(), 1);
        QVERIFY(m_tabs->currentEditor()->filePath().isEmpty());
        QCOMPARE(readFile(m_path), QByteArray("one\n"));
        QCOMPARE(readFile(nested), QByteArray("bee\n"));
    }

    // Save writes the text and then closes the tab. The tab must not go
    // before the file holds the text, or a write that fails would take the
    // only copy with it.
    void saveWritesTheTextAndThenClosesTheTab()
    {
        m_tabs->currentEditor()->insertPlainText(QStringLiteral("zero\n"));
        answerNextQuestion(QMessageBox::Save);
        m_tabs->closeTab(m_tabs->currentIndex());
        QTRY_COMPARE_WITH_TIMEOUT(m_tabs->documentCount(), 0, kWaitMs);
        QCOMPARE(readFile(m_path), QByteArray("zero\none\n"));
    }

    // A file that cannot be written, here because its folder does not
    // exist, is reported, and the tab keeps its mark. Closing it would then
    // still ask, and the session snapshot would still carry the text.
    void aFailedSaveLeavesTheTabModified()
    {
        m_tabs->newDocument();
        CodeEditor *editor = m_tabs->currentEditor();
        editor->insertPlainText(QStringLiteral("note\n"));

        QSignalSpy failed(m_tabs.get(), &TabWorkspace::saveFailed);
        QSignalSpy saved(m_tabs.get(), &TabWorkspace::fileSaved);
        m_tabs->saveCurrentTo(QDir(m_directory->path()).filePath(QStringLiteral("missing/note.md")));
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, kWaitMs);
        QCOMPARE(saved.size(), 0);
        QVERIFY(editor->document()->isModified());
    }

    // Save returns before the file is written, so the user can keep
    // typing. What was typed after Save is not in the file, and the tab
    // must go on saying so. The file changing on disk is the editor's own
    // doing, so it must not be offered as a change to reload either: that
    // question would invite the user to throw the new text away.
    void textTypedDuringASaveIsStillUnsaved()
    {
        CodeEditor *editor = m_tabs->currentEditor();
        editor->insertPlainText(QStringLiteral("zero\n"));
        QSignalSpy saved(m_tabs.get(), &TabWorkspace::fileSaved);
        m_tabs->saveCurrent();
        editor->insertPlainText(QStringLiteral("more\n"));

        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, kWaitMs);
        QCOMPARE(readFile(m_path), QByteArray("zero\none\n"));
        QVERIFY(editor->document()->isModified());

        // Long enough for the file watcher to report the write and for the
        // file to be read back.
        bool asked = false;
        QTimer watch;
        connect(&watch, &QTimer::timeout, this, [&asked] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                asked = true;
                box->reject();
            }
        });
        watch.start(20);
        QTest::qWait(600);
        QVERIFY(!asked);
        QCOMPARE(editor->toPlainText(), QStringLiteral("zero\nmore\none\n"));
    }

    // Two saves in quick succession must leave the newer text in the file.
    // Written side by side they could land in either order.
    void savesOfOneFileLandInOrder()
    {
        CodeEditor *editor = m_tabs->currentEditor();
        QSignalSpy saved(m_tabs.get(), &TabWorkspace::fileSaved);
        editor->insertPlainText(QStringLiteral("zero\n"));
        m_tabs->saveCurrent();
        editor->insertPlainText(QStringLiteral("more\n"));
        m_tabs->saveCurrent();

        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 2, kWaitMs);
        QCOMPARE(readFile(m_path), QByteArray("zero\nmore\none\n"));
        QVERIFY(!editor->document()->isModified());
        QVERIFY(!m_tabs->writing());
    }

    // The hex view of a saved file shows the bytes the file holds, which
    // are read off the UI thread, in the tab the text was in.
    void aCleanFileShowsItsBytesInHex()
    {
        m_tabs->setCurrentHexMode(true);
        QTRY_VERIFY_WITH_TIMEOUT(m_tabs->currentHexView() != nullptr, kWaitMs);
        QCOMPARE(m_tabs->currentHexView()->data(), QByteArray("one\n"));
        QCOMPARE(m_tabs->documentCount(), 1);
        QCOMPARE(m_tabs->fileFor(m_tabs->currentWidget()).path(), m_path);
    }

    // A terminal in a tab is not a document. The session must leave it
    // out: a shell cannot be started again where it left off, so a tab
    // restored for it would come back as an empty document under the
    // terminal's name.
    void aTerminalTabIsNotKeptInTheSession()
    {
        auto *terminal = new TerminalView;
        m_tabs->addTerminalPage(terminal, QStringLiteral("PowerShell"));
        QCOMPARE(m_tabs->currentWidget(), terminal);
        QCOMPARE(m_tabs->documentCount(), 1);

        const Session session = m_tabs->captureSession();
        QCOMPARE(session.tabs.size(), 1);
        QCOMPARE(session.tabs.first().path, m_path);
    }

private:
    ProcessOrchestrator m_orchestrator;
    std::unique_ptr<LanguageRegistry> m_registry;
    Theme m_theme;
    std::unique_ptr<QTemporaryDir> m_directory;
    QString m_path;
    std::unique_ptr<TabWorkspace> m_tabs;
};

QTEST_MAIN(TabWorkspaceTests)

#include "TabWorkspaceTests.moc"
