// Confirms that CompletionSession carries a definition request to the
// completion script and brings the answer back as something the editor can
// open: the path the editor asked with, a path the script names itself, or
// an empty path when the script has no answer, which is what sends the
// editor to its own lookup. The script is a real child process,
// tests/fake_completion_script.py, so the test needs python on PATH. See
// docs/autocomplete.md and docs/decisions/0021-definitions-come-from-the-completion-script.md.

#include "process/ProcessOrchestrator.h"
#include "services/CompletionSession.h"

#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {

constexpr int kWaitMs = 30000;

} // namespace

class CompletionSessionTests : public QObject
{
    Q_OBJECT

private slots:
    void aDefinitionComesBackAsAPathAndAPosition()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString root = QDir(directory.path()).absolutePath();
        const QString file = QDir(root).filePath(QStringLiteral("main.cpp"));

        ProcessOrchestrator orchestrator;
        CompletionSession session;
        session.setOrchestrator(&orchestrator);
        QSignalSpy states(&session, &CompletionSession::fileStateChanged);
        QSignalSpy definitions(&session, &CompletionSession::definitionReady);

        const QString command = QStringLiteral("python \"%1\"").arg(QStringLiteral(FAKE_COMPLETION_SCRIPT));
        orchestrator.submit(CompletionSession::key(), QStringLiteral("autocomplete"), root, 0, command,
                            [&session, command, root] { session.start(command, root, CommandVariables()); },
                            ProcessLane::Hold);

        // The open is held until the script is running, and its state is
        // how the editor knows the session answers for this file.
        CompletionRequest request;
        request.kind = QStringLiteral("open");
        request.path = file;
        request.text = QStringLiteral("int a;\n");
        QTRY_VERIFY_WITH_TIMEOUT((session.request(request), states.size() > 0), kWaitMs);
        QCOMPARE(states.first().at(0).toString(), file);

        // The fake script answers by the line it is asked about.
        const auto ask = [&](int id, int line) {
            request.kind = QStringLiteral("definition");
            request.id = id;
            request.line = line;
            session.request(request);
        };

        // The editor's own path comes back as it was sent, so the tab that
        // is already open on it is found.
        ask(1, 1);
        QTRY_COMPARE_WITH_TIMEOUT(definitions.size(), 1, kWaitMs);
        const QList<QVariant> same = definitions.at(0);
        QCOMPARE(same.at(0).toInt(), 1);
        QCOMPARE(same.at(1).toString(), file);
        QCOMPARE(same.at(2).toInt(), 3);
        QCOMPARE(same.at(3).toInt(), 5);

        // A file the script names itself is passed on to be opened.
        ask(2, 2);
        QTRY_COMPARE_WITH_TIMEOUT(definitions.size(), 2, kWaitMs);
        const QList<QVariant> other = definitions.at(1);
        QCOMPARE(QDir::cleanPath(other.at(1).toString()), QDir(root).filePath(QStringLiteral("other.h")));
        QCOMPARE(other.at(2).toInt(), 10);
        QCOMPARE(other.at(3).toInt(), 7);

        // No answer is an empty path, not silence.
        ask(3, 3);
        QTRY_COMPARE_WITH_TIMEOUT(definitions.size(), 3, kWaitMs);
        QCOMPARE(definitions.at(2).at(1).toString(), QString());

        session.stop();
    }
};

QTEST_GUILESS_MAIN(CompletionSessionTests)

#include "CompletionSessionTests.moc"
