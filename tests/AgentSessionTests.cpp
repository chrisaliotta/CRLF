// Confirms that AgentSession speaks the Agent Client Protocol with a real
// child process: initialize and session/new reach ready, a link for each
// file attached to a prompt reaches the agent, the agent's fs/read_text_file comes back to the
// editor with an editor path and takes the editor's reply, an approved
// terminal/create runs a command whose exit code and output the agent reads
// back, and the turn ends with the agent's stop reason. The agent's
// `_crlf/usage`, which is how it reports usage for a model whose context
// size it does not know, reaches the panel as a usage update with no size.
// A second case sets
// one of the session's config options. A third runs two agents at once,
// each under its own key and each told its own scope. The agent is
// tests/fake_acp_agent.py, so the test needs python on PATH.

#include "agent/AgentSession.h"
#include "process/ProcessOrchestrator.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class AgentSessionTests : public QObject
{
    Q_OBJECT

private slots:
    void promptRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString root = QDir(directory.path()).absolutePath();
        const QString notes = QDir(root).filePath(QStringLiteral("notes.txt"));
        QFile file(notes);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("on disk");
        file.close();

        ProcessOrchestrator orchestrator;
        AgentSession session(1);
        session.setOrchestrator(&orchestrator);
        QSignalSpy ready(&session, &AgentSession::ready);
        QSignalSpy requested(&session, &AgentSession::requested);
        QSignalSpy updated(&session, &AgentSession::updated);
        QSignalSpy ended(&session, &AgentSession::turnEnded);

        const AgentLaunch launch{QStringLiteral("Fake"), QStringLiteral("python \"%1\"").arg(QStringLiteral(FAKE_AGENT)),
                                 root, CommandVariables()};
        orchestrator.submit(session.key(), launch.name, root, 0, launch.command,
                            [&session, launch] { session.start(launch); }, ProcessLane::Hold);
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 30000);
        QCOMPARE(ready.first().at(0).toString(), QStringLiteral("Fake"));

        // Two files are attached. The agent must be sent a link for each,
        // in order: with only the first, the user would name a file in the
        // message that the agent was never given.
        const QString todo = QDir(root).filePath(QStringLiteral("todo.txt"));
        AgentPrompt prompt;
        prompt.text = QStringLiteral("Read the notes");
        prompt.files = {notes, todo};
        session.prompt(prompt);

        // The editor answers from its buffer, which need not match the disk.
        QTRY_COMPARE_WITH_TIMEOUT(requested.size(), 1, 30000);
        const AgentRequest read = requested.at(0).at(0).value<AgentRequest>();
        QCOMPARE(read.method, QStringLiteral("fs/read_text_file"));
        QCOMPARE(QDir::cleanPath(read.params.value(QLatin1String("path")).toString()).toLower(), notes.toLower());
        session.reply(read.id, QJsonObject{{QStringLiteral("content"), QStringLiteral("in the buffer")}});

        QTRY_COMPARE_WITH_TIMEOUT(requested.size(), 2, 30000);
        const AgentRequest second = requested.at(1).at(0).value<AgentRequest>();
        QCOMPARE(second.method, QStringLiteral("fs/read_text_file"));
        QCOMPARE(QDir::cleanPath(second.params.value(QLatin1String("path")).toString()).toLower(), todo.toLower());
        session.reply(second.id, QJsonObject{{QStringLiteral("content"), QStringLiteral("to do")}});

        QTRY_COMPARE_WITH_TIMEOUT(requested.size(), 3, 30000);
        const AgentRequest create = requested.at(2).at(0).value<AgentRequest>();
        QCOMPARE(create.method, QStringLiteral("terminal/create"));
        session.createTerminal(create);

        QTRY_COMPARE_WITH_TIMEOUT(ended.size(), 1, 30000);
        QCOMPARE(ended.first().at(0).toString(), QStringLiteral("end_turn"));
        QString text;
        QList<AgentUsage> usage;
        for (const QList<QVariant> &arguments : std::as_const(updated)) {
            const AgentUpdate update = arguments.at(0).value<AgentUpdate>();
            if (update.kind == AgentUpdateKind::AgentText)
                text += update.text;
            if (update.kind == AgentUpdateKind::Usage)
                usage.append(update.usage);
        }
        QCOMPARE(text, QStringLiteral("content=in the buffer+to do|output=hello|exit=0"));
        QCOMPARE(usage.size(), 1);
        QCOMPARE(usage.first().used, qint64(84000));
        QCOMPARE(usage.first().size, qint64(0));
        QCOMPARE(usage.first().inputTokens, qint64(90000));
        session.stop();
    }

    // The settings row is drawn from what the agent reports: the list that
    // comes with the new session, the list it returns for a choice, and,
    // for a value it refuses, the list as it still stands.
    void setsAConfigOption()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString root = QDir(directory.path()).absolutePath();

        ProcessOrchestrator orchestrator;
        AgentSession session(1);
        session.setOrchestrator(&orchestrator);
        QSignalSpy ready(&session, &AgentSession::ready);
        QSignalSpy options(&session, &AgentSession::configOptionsChanged);
        QSignalSpy failed(&session, &AgentSession::failed);
        const auto model = [&options](int index) {
            const QList<AgentConfigOption> list = options.at(index).at(0).value<QList<AgentConfigOption>>();
            return list.size() == 1 && list.first().id == QLatin1String("model") ? list.first().currentValue.toString()
                                                                               : QString();
        };

        const AgentLaunch launch{QStringLiteral("Fake"), QStringLiteral("python \"%1\"").arg(QStringLiteral(FAKE_AGENT)),
                                 root, CommandVariables()};
        orchestrator.submit(session.key(), launch.name, root, 0, launch.command,
                            [&session, launch] { session.start(launch); }, ProcessLane::Hold);
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 30000);
        QCOMPARE(options.size(), 1);
        QCOMPARE(model(0), QStringLiteral("small"));

        session.setConfigOption(QStringLiteral("model"), QStringLiteral("large"));
        QTRY_COMPARE_WITH_TIMEOUT(options.size(), 2, 30000);
        QCOMPARE(model(1), QStringLiteral("large"));

        session.setConfigOption(QStringLiteral("model"), QStringLiteral("huge"));
        QTRY_COMPARE_WITH_TIMEOUT(options.size(), 3, 30000);
        QCOMPARE(failed.size(), 1);
        QCOMPARE(model(2), QStringLiteral("large"));
        session.stop();
    }

    // A window runs several agents at once. Each is its own process under
    // its own Processes key, so one agent's turn, and stopping it, leaves
    // the other alone; with one shared key the second start would have
    // replaced the first. Each is also told the folder it is held to with
    // session/new, and an agent with none is told nothing.
    void twoAgentsRunSideBySideEachWithItsScope()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString root = QDir(directory.path()).absolutePath();
        const QString scope = QDir(root).filePath(QStringLiteral("src"));

        ProcessOrchestrator orchestrator;
        AgentSession first(1);
        AgentSession second(2);
        QVERIFY(first.key() != second.key());
        QStringList replies[2];
        QSignalSpy firstEnded(&first, &AgentSession::turnEnded);
        QSignalSpy secondEnded(&second, &AgentSession::turnEnded);
        AgentSession *sessions[2] = {&first, &second};
        for (int i = 0; i < 2; ++i) {
            AgentSession *session = sessions[i];
            session->setOrchestrator(&orchestrator);
            connect(session, &AgentSession::updated, this, [&replies, i](const AgentUpdate &update) {
                if (update.kind == AgentUpdateKind::AgentText)
                    replies[i].append(update.text);
            });
            QSignalSpy ready(session, &AgentSession::ready);
            AgentLaunch launch{QStringLiteral("Fake"),
                               QStringLiteral("python \"%1\"").arg(QStringLiteral(FAKE_AGENT)), root,
                               CommandVariables(), i == 0 ? scope : QString()};
            orchestrator.submit(session->key(), launch.name, root, 0, launch.command,
                                [session, launch] { session->start(launch); }, ProcessLane::Hold);
            QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 30000);
        }

        AgentPrompt prompt;
        prompt.text = QStringLiteral("scope");
        first.prompt(prompt);
        second.prompt(prompt);
        QTRY_COMPARE_WITH_TIMEOUT(firstEnded.size(), 1, 30000);
        QTRY_COMPARE_WITH_TIMEOUT(secondEnded.size(), 1, 30000);
        QCOMPARE(QDir::cleanPath(replies[0].join(QString()).mid(6)).toLower(), scope.toLower());
        QCOMPARE(replies[1].join(QString()), QStringLiteral("scope=None"));

        // Stopping one leaves the other answering.
        first.stop();
        second.prompt(prompt);
        QTRY_COMPARE_WITH_TIMEOUT(secondEnded.size(), 2, 30000);
        second.stop();
    }
};

QTEST_GUILESS_MAIN(AgentSessionTests)

#include "AgentSessionTests.moc"
