#pragma once

#include "editor/CompletionItem.h"
#include "editor/SymbolLocation.h"
#include "process/CommandVariables.h"
#include "project/ProjectCommands.h"

#include <QHash>
#include <QObject>
#include <QPointer>

#include <functional>

class CodeEditor;
class CompletionSession;
class ProcessOrchestrator;
class ProcessRouter;
class TabWorkspace;

// The project's autocomplete session for the open editors: starts it, sends
// each editor's requests, and hands the replies to the editor in front. The
// session lives on the orchestrator thread; this object stays on the UI
// thread. See docs/autocomplete.md.
class CompletionController : public QObject
{
    Q_OBJECT

public:
    // The ${...} values of the project, with no document.
    using Variables = std::function<CommandVariables()>;

    CompletionController(CompletionSession *session, ProcessOrchestrator *orchestrator, TabWorkspace *tabs,
                         ProcessRouter *router, Variables variables, QObject *parent = nullptr);

    // The project's `autocomplete` entry. `held` keeps it off while the
    // folder is not trusted to run it. A session whose settings changed
    // starts here, unless `restart` says the caller is about to restart it.
    void setProject(const ServiceSettings &settings, bool held, const QString &projectDirectory, bool restart);
    // Replaces the running session, so an edited script is read again.
    void restart();
    void stop();

    bool enabled() const { return m_enabled; }
    // What the status bar says about the tab in front.
    QString status() const;

signals:
    void statusChanged();
    // The session failed. For the status bar.
    void message(const QString &text);

private:
    void start(bool restart);
    // Opens an editor's file in the session so its language server loads
    // before the first completion is asked for. The session answers with
    // that file's state.
    void warm(CodeEditor *editor);
    // True when the editor's file has, or may still get, a language server.
    // An unsaved buffer, and a file the session has called unsupported or
    // missing, are not asked about.
    bool serves(const CodeEditor *editor) const;
    // Queues one request of `kind` for the editor: its path, caret, revision,
    // and, for every kind but resolve, its buffer. A `line` asks about that
    // position instead of the caret's.
    void send(CodeEditor *editor, const QString &kind, int id, const QString &trigger = QString(),
              const QString &data = QString(), int line = 0, int column = 0);
    void askCompletion(CodeEditor *editor, const QString &trigger);
    void askSignature(CodeEditor *editor);
    void askDocumentation(CodeEditor *editor, const CompletionItem &item);
    // Ctrl+click on a name the editor's own index does not resolve. The
    // script is asked when it serves the file. `fallback` is the external
    // link the editor found there, if any, and is looked up the built-in way
    // when the script has no answer.
    void askDefinition(CodeEditor *editor, int line, int column, const SymbolLocation &fallback);
    void applyDefinition(int id, const QString &path, int line, int column);
    // Runs the built-in lookup for the click still waiting, and forgets it.
    void fallBack();
    void applyCompletion(int id, int revision, const QList<CompletionItem> &items, bool incomplete);
    void applyResolved(int id, const QString &data, const QString &detail, const QString &documentation);
    void applySignature(int id, int revision, const QList<SignatureHint> &signatures, int active);
    void applyFileState(const QString &path, const CompletionFileState &state);
    void tabChanged();

    CompletionSession *m_session;
    ProcessOrchestrator *m_orchestrator;
    TabWorkspace *m_tabs;
    Variables m_variables;
    bool m_enabled = false;
    QString m_command;
    QString m_directory;
    QString m_projectDirectory;
    // The session's row on the Processes page: whether it is there, and the
    // activity its script last reported.
    bool m_running = false;
    QString m_activity;
    // The newest request of each kind. A reply with an older id is dropped.
    int m_completionId = 0;
    int m_signatureId = 0;
    int m_resolveId = 0;
    QString m_resolveData;
    int m_definitionId = 0;
    // The click whose definition the script has been asked for.
    bool m_definitionPending = false;
    QPointer<CodeEditor> m_definitionEditor;
    SymbolLocation m_definitionFallback;
    // What the session last said about each file, by editor path. Emptied
    // when the session starts again.
    QHash<QString, CompletionFileState> m_fileStates;
};
