// Confirms the parts of the agent protocol that decide what the editor does
// without a process: AgentPolicy, which is the one place an agent's request
// is checked, AgentRoster, which holds what an orchestrating agent may do
// with others, and the reading of JSON-RPC messages and session updates the
// Agent panel draws from. See docs/agent.md.

#include "agent/AcpTypes.h"
#include "agent/AgentPolicy.h"
#include "agent/AgentRoster.h"
#include "agent/JsonRpc.h"

#include <QJsonDocument>
#include <QTest>

namespace {

QJsonObject json(const char *text)
{
    return QJsonDocument::fromJson(text).object();
}

} // namespace

class AgentTests : public QObject
{
    Q_OBJECT

private slots:
    // A model can name any path. Inside the project the .crlf setting
    // applies; a path that climbs out with .. is outside, and a read there
    // asks instead of being allowed.
    void policyKeepsThePathsInsideTheProject()
    {
        const AgentPolicy policy(QStringLiteral("C:/work/app"), AgentPermissions());
        QVERIFY(policy.inside(QStringLiteral("C:/work/app/src/main.cpp")));
        QVERIFY(policy.inside(QStringLiteral("src/main.cpp")));
        QVERIFY(policy.inside(QStringLiteral("C:\\work\\app\\README.md")));
        QVERIFY(!policy.inside(QStringLiteral("C:/work/app/../secrets.txt")));
        QVERIFY(!policy.inside(QStringLiteral("C:/work/application/x.txt")));
        QCOMPARE(policy.resolve(QStringLiteral("src/../lib/a.h")), QStringLiteral("C:/work/app/lib/a.h"));
        QCOMPARE(policy.decide(AgentAction::Read, QStringLiteral("C:/work/app/a.txt")), AgentAccess::Allow);
        QCOMPARE(policy.decide(AgentAction::Read, QStringLiteral("C:/work/app/../b.txt")), AgentAccess::Ask);
#ifdef Q_OS_WIN
        QVERIFY(policy.inside(QStringLiteral("c:/WORK/App/a.txt")));
#endif
    }

    // Writes are reviewed and commands ask unless .crlf says otherwise.
    // "Always allow" lifts the question inside the project only, and a
    // denied action stays denied.
    void policyDefaultsAndGrants()
    {
        AgentPermissions permissions;
        permissions.read = AgentAccess::Deny;
        AgentPolicy policy(QStringLiteral("/home/me/app"), permissions);
        QCOMPARE(policy.decide(AgentAction::Write, QStringLiteral("/home/me/app/a.txt")), AgentAccess::Review);
        QCOMPARE(policy.decide(AgentAction::Terminal, QStringLiteral("/home/me/app")), AgentAccess::Ask);

        policy.grant(AgentAction::Terminal);
        policy.grant(AgentAction::Read);
        QCOMPARE(policy.decide(AgentAction::Terminal, QStringLiteral("/home/me/app/build")), AgentAccess::Allow);
        QCOMPARE(policy.decide(AgentAction::Terminal, QStringLiteral("/tmp")), AgentAccess::Ask);
        QCOMPARE(policy.decide(AgentAction::Read, QStringLiteral("/home/me/app/a.txt")), AgentAccess::Deny);

        QCOMPARE(accessNamed(QStringLiteral("allow"), AgentAccess::Ask), AgentAccess::Allow);
        QCOMPARE(accessNamed(QStringLiteral("sometimes"), AgentAccess::Ask), AgentAccess::Ask);
    }

    // Autopilot lets the agent use the terminal with nobody answering
    // cards, so its edges are the ones that matter. Switching it off is
    // how the user pauses the agent: the very next terminal action must
    // ask again, or the pause does not hold. It must not reach past the
    // terminal, past the project's folder, or past a `deny`, or switching
    // it on would hand over more than the terminal.
    void autopilotAllowsTheTerminalOnlyWhileItIsOn()
    {
        const QString inside = QStringLiteral("/home/me/app/build");
        AgentPolicy policy(QStringLiteral("/home/me/app"), AgentPermissions());
        QCOMPARE(policy.decide(AgentAction::Terminal, inside), AgentAccess::Ask);
        QVERIFY(!policy.unattended(AgentAction::Terminal, inside));

        policy.setAutopilot(true);
        QCOMPARE(policy.decide(AgentAction::Terminal, inside), AgentAccess::Allow);
        QVERIFY(policy.unattended(AgentAction::Terminal, inside));
        QCOMPARE(policy.decide(AgentAction::Terminal, QStringLiteral("/tmp")), AgentAccess::Ask);
        QCOMPARE(policy.decide(AgentAction::Write, QStringLiteral("/home/me/app/a.txt")), AgentAccess::Review);

        policy.setAutopilot(false);
        QCOMPARE(policy.decide(AgentAction::Terminal, inside), AgentAccess::Ask);

        AgentPermissions denied;
        denied.terminal = AgentAccess::Deny;
        AgentPolicy strict(QStringLiteral("/home/me/app"), denied);
        strict.setAutopilot(true);
        QCOMPARE(strict.decide(AgentAction::Terminal, inside), AgentAccess::Deny);

        // What the user already allowed for the session is not autopilot's
        // doing, so it is not reported as run unattended.
        AgentPolicy granted(QStringLiteral("/home/me/app"), AgentPermissions());
        granted.grant(AgentAction::Terminal);
        granted.setAutopilot(true);
        QVERIFY(!granted.unattended(AgentAction::Terminal, inside));
    }

    // A scoped agent is one the user fenced into a folder. A read or a
    // write outside it is refused outright: asking would turn the fence
    // into a question the user answers a dozen times. Its commands are the
    // other way round. A shell is not held to any folder, so every one
    // asks, and nothing that lifts the question elsewhere may lift it here:
    // not `allow` in the file, not Always Allow, not autopilot.
    void aScopedAgentIsRefusedOutsideAndAlwaysAskedForTheTerminal()
    {
        AgentPermissions open;
        open.read = AgentAccess::Allow;
        open.write = AgentAccess::Allow;
        open.terminal = AgentAccess::Allow;
        AgentPolicy policy(QStringLiteral("/home/me/app"), open, QStringLiteral("/home/me/app/src/ui"));
        const QString inside = QStringLiteral("/home/me/app/src/ui/panel.cpp");
        const QString sibling = QStringLiteral("/home/me/app/src/core/engine.cpp");

        QVERIFY(policy.scoped());
        QCOMPARE(policy.decide(AgentAction::Read, inside), AgentAccess::Allow);
        QCOMPARE(policy.decide(AgentAction::Write, inside), AgentAccess::Allow);
        QCOMPARE(policy.decide(AgentAction::Read, sibling), AgentAccess::Deny);
        QCOMPARE(policy.decide(AgentAction::Write, sibling), AgentAccess::Deny);
        QCOMPARE(policy.decide(AgentAction::Read, QStringLiteral("/home/me/app/src/ui/../core/engine.cpp")),
                 AgentAccess::Deny);
        QCOMPARE(policy.decide(AgentAction::Read, QStringLiteral("/home/me/app/src/ui2/x.cpp")), AgentAccess::Deny);

        const QString folder = QStringLiteral("/home/me/app/src/ui");
        QCOMPARE(policy.decide(AgentAction::Terminal, folder), AgentAccess::Ask);
        QVERIFY(!policy.canGrant(AgentAction::Terminal, folder));
        policy.grant(AgentAction::Terminal);
        policy.setAutopilot(true);
        QCOMPARE(policy.decide(AgentAction::Terminal, folder), AgentAccess::Ask);
        QVERIFY(!policy.unattended(AgentAction::Terminal, folder));

        // Without a scope nothing changes: the project's folder is the limit.
        const AgentPolicy whole(QStringLiteral("/home/me/app"), open);
        QCOMPARE(whole.decide(AgentAction::Read, sibling), AgentAccess::Allow);
        QCOMPARE(whole.decide(AgentAction::Terminal, folder), AgentAccess::Allow);
    }

    // An orchestrating agent asks the editor to start and direct others,
    // and what it asks comes from a model. These are the limits it must not
    // be able to talk its way past: an agent it started cannot start more,
    // so the tree is one level deep and ends; the window holds eight; a
    // worker of a scoped agent is scoped inside it, so starting a worker is
    // no way out of a scope; and an agent reaches only its own workers, not
    // the user's other conversations.
    void theRosterHoldsWhatAnOrchestratorMayDo()
    {
        const QString app = QStringLiteral("/home/me/app");
        AgentRoster roster;
        const int lead = roster.add(0, QString());
        const int fenced = roster.add(0, app + QStringLiteral("/src/ui"));
        QCOMPARE(roster.refusal(lead, QString(), app), QString());
        QCOMPARE(roster.refusal(lead, app + QStringLiteral("/docs"), app), QString());
        QVERIFY(!roster.refusal(lead, QStringLiteral("/home/me/other"), app).isEmpty());

        QCOMPARE(roster.refusal(fenced, app + QStringLiteral("/src/ui/widgets"), app), QString());
        QVERIFY(!roster.refusal(fenced, app + QStringLiteral("/src/core"), app).isEmpty());
        QVERIFY(!roster.refusal(fenced, QString(), app).isEmpty());

        const int worker = roster.add(lead, QString());
        QVERIFY(!roster.refusal(worker, QString(), app).isEmpty());
        QVERIFY(roster.owns(lead, worker));
        QVERIFY(!roster.owns(fenced, worker));
        QVERIFY(!roster.owns(lead, fenced));
        QVERIFY(!roster.owns(lead, 99));
        QCOMPARE(roster.workers(lead), QList<int>{worker});

        while (!roster.full())
            roster.add(0, QString());
        QCOMPARE(roster.ids().size(), AgentRoster::kMaxAgents);
        QVERIFY(!roster.refusal(lead, QString(), app).isEmpty());

        // A closed orchestrator leaves its worker standing on its own.
        roster.remove(lead);
        QCOMPARE(roster.parent(worker), 0);
        QCOMPARE(roster.refusal(worker, QString(), app), QString());
    }

    // A response has no method; a notification has no id. Responses are
    // matched to the editor's own requests, so the id must survive.
    void readsJsonRpcKinds()
    {
        QCOMPARE(readRpc(json(R"({"jsonrpc":"2.0","id":4,"result":{"ok":true}})")).kind, RpcMessage::Kind::Response);
        const RpcMessage request = readRpc(json(R"({"jsonrpc":"2.0","id":"r1","method":"fs/read_text_file","params":{"path":"/a"}})"));
        QCOMPARE(request.kind, RpcMessage::Kind::Request);
        QCOMPARE(request.id.toString(), QStringLiteral("r1"));
        QCOMPARE(request.params.value(QLatin1String("path")).toString(), QStringLiteral("/a"));
        QCOMPARE(readRpc(json(R"({"jsonrpc":"2.0","method":"session/update","params":{}})")).kind,
                 RpcMessage::Kind::Notification);
        const QJsonObject error = rpcError(7, RpcCode::Rejected, QStringLiteral("no"));
        QCOMPARE(error.value(QLatin1String("error")).toObject().value(QLatin1String("code")).toInt(), RpcCode::Rejected);
    }

    // The transcript is built from these: message chunks, tool calls with
    // their status, text, and file locations, and the plan.
    void readsSessionUpdates()
    {
        AgentUpdate chunk = readUpdate(json(R"({"sessionUpdate":"agent_message_chunk","content":{"type":"text","text":"Hi"}})"));
        QCOMPARE(chunk.kind, AgentUpdateKind::AgentText);
        QCOMPARE(chunk.text, QStringLiteral("Hi"));

        AgentUpdate tool = readUpdate(json(R"({"sessionUpdate":"tool_call","toolCallId":"c1","title":"Edit a.cpp",
            "kind":"edit","status":"in_progress","locations":[{"path":"/src/a.cpp","line":12}],
            "content":[{"type":"content","content":{"type":"text","text":"done"}},
                       {"type":"diff","path":"/src/a.cpp","oldText":"x","newText":"y"}]})"));
        QCOMPARE(tool.kind, AgentUpdateKind::ToolCall);
        QCOMPARE(tool.toolCallId, QStringLiteral("c1"));
        QCOMPARE(tool.status, QStringLiteral("in_progress"));
        QCOMPARE(tool.text, QStringLiteral("done\nEdited /src/a.cpp"));
        QCOMPARE(tool.locations.size(), 1);
        QCOMPARE(tool.locations.first().line, 12);

        AgentUpdate plan = readUpdate(json(R"({"sessionUpdate":"plan","entries":[{"content":"Read","status":"completed","priority":"high"},
            {"content":"Fix","status":"pending","priority":"high"}]})"));
        QCOMPARE(plan.kind, AgentUpdateKind::Plan);
        QCOMPARE(plan.plan.size(), 2);
        QCOMPARE(plan.plan.at(0).status, QStringLiteral("completed"));

        QCOMPARE(readUpdate(json(R"({"sessionUpdate":"available_commands_update"})")).kind, AgentUpdateKind::Ignored);
    }

    // The usage line is drawn from this update alone. Context use and its
    // size are always there; the cost and the session's token totals are
    // shown only when the agent sent them, so an agent that reports less
    // gets a shorter line and never a made-up figure.
    void readsUsageUpdate()
    {
        const AgentUpdate plain = readUpdate(json(R"({"sessionUpdate":"usage_update","used":84000,"size":200000})"));
        QCOMPARE(plain.kind, AgentUpdateKind::Usage);
        QCOMPARE(plain.usage.used, qint64(84000));
        QCOMPARE(plain.usage.size, qint64(200000));
        QVERIFY(!plain.usage.hasCost);
        QVERIFY(!plain.usage.hasTotals);
        QCOMPARE(usageLine(plain.usage), QStringLiteral("Context 42% (84k of 200k)"));

        const AgentUsage full = readUpdate(json(R"({"sessionUpdate":"usage_update","used":186000,"size":200000,
            "cost":{"amount":0.4235,"currency":"USD"},
            "_meta":{"crlf":{"inputTokens":1300000,"cachedTokens":250000,"outputTokens":18400}}})")).usage;
        QVERIFY(full.hasCost);
        QCOMPARE(full.currency, QStringLiteral("USD"));
        QCOMPARE(full.inputTokens, qint64(1300000));
        QCOMPARE(usageLine(full),
                 QStringLiteral("Context 93% (186k of 200k), nearly full \u00B7 session 1.3M in (250k cached), 18k out"
                                " \u00B7 about $0.42"));

        AgentUsage other = plain.usage;
        other.hasCost = true;
        other.cost = 0.004;
        other.currency = QStringLiteral("EUR");
        QCOMPARE(usageLine(other), QStringLiteral("Context 42% (84k of 200k) \u00B7 less than 0.01 EUR"));
    }

    // An agent that does not know the size of its model's context cannot
    // send a usage_update, which requires one, and sends `_crlf/usage` with
    // the same fields less the size. The line then shows the tokens in the
    // context and no percentage, because a percentage of an unknown size
    // would be made up; the totals and the cost are shown as before.
    void readsUsageWithoutASize()
    {
        const AgentUsage usage = readUsage(json(R"({"used":84000,"cost":{"amount":0.4235,"currency":"USD"},
            "_meta":{"crlf":{"inputTokens":312000,"cachedTokens":0,"outputTokens":18400}}})"));
        QCOMPARE(usage.used, qint64(84000));
        QCOMPARE(usage.size, qint64(0));
        QCOMPARE(usageLine(usage),
                 QStringLiteral("Context 84k tokens \u00B7 session 312k in, 18k out \u00B7 about $0.42"));
    }

    // The panel draws one control per option from this list and knows
    // nothing else about it: a flat select, a grouped select flattened in
    // order, and a boolean. A type the editor cannot draw is left out, and
    // the agent's own update carries the same list.
    void readsConfigOptions()
    {
        const QJsonObject update = json(R"({"sessionUpdate":"config_option_update","configOptions":[
            {"id":"model","name":"Model","category":"model","type":"select","currentValue":"b",
             "options":[{"value":"a","name":"A","description":"fast"},{"value":"b","name":"B"}]},
            {"id":"effort","name":"Effort","type":"select","currentValue":"high",
             "options":[{"group":"g1","name":"Usual","options":[{"value":"low","name":"Low"}]},
                        {"group":"g2","name":"More","options":[{"value":"high","name":"High"}]}]},
            {"id":"brave","name":"Brave","type":"boolean","currentValue":true,
             "_meta":{"crlf":{"remember":false}}},
            {"id":"slider","name":"Slider","type":"range","currentValue":3}]})");
        const AgentUpdate read = readUpdate(update);
        QCOMPARE(read.kind, AgentUpdateKind::ConfigOptions);
        const QList<AgentConfigOption> options = read.configOptions;
        QCOMPARE(options.size(), 3);
        QCOMPARE(options.at(0).id, QStringLiteral("model"));
        QCOMPARE(options.at(0).category, QStringLiteral("model"));
        QCOMPARE(options.at(0).currentValue.toString(), QStringLiteral("b"));
        QCOMPARE(options.at(0).choices.size(), 2);
        QCOMPARE(options.at(0).choices.at(0).description, QStringLiteral("fast"));
        QCOMPARE(options.at(1).choices.size(), 2);
        QCOMPARE(options.at(1).choices.at(1).value, QStringLiteral("high"));
        QCOMPARE(options.at(1).choices.at(1).group, QStringLiteral("More"));
        QCOMPARE(options.at(2).type, QStringLiteral("boolean"));
        // A choice is kept for the agent's next session unless the agent
        // says it belongs to this conversation, as Orchestrate does: kept,
        // it would switch on for every later chat with that agent.
        QVERIFY(options.at(0).remembered);
        QVERIFY(!options.at(2).remembered);
        QCOMPARE(options.at(2).currentValue.typeId(), int(QMetaType::Bool));
        QVERIFY(options.at(2).currentValue.toBool());
    }
};

QTEST_GUILESS_MAIN(AgentTests)

#include "AgentTests.moc"
