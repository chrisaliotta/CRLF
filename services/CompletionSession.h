#pragma once

#include "editor/CompletionItem.h"
#include "process/CommandVariables.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>

#include <functional>

class JsonLineProcess;
class ProcessOrchestrator;

// One line to the completion script. See docs/autocomplete.md.
struct CompletionRequest
{
    // "completion", "signature", "definition", "open", or "resolve".
    QString kind;
    int id = 0;
    int revision = 0;
    QString path;
    int line = 1;
    int column = 1;
    // The editor buffer. A resolve does not carry it.
    QString text;
    // completion: the character that asked, when one did.
    QString trigger;
    // resolve: the row's `data`.
    QString data;
};

// One language-server process for the project. It lives on the orchestrator
// thread. The UI thread calls start, request, and stop; those queue here.
// See docs/autocomplete.md.
class CompletionSession : public QObject
{
    Q_OBJECT

public:
    explicit CompletionSession(QObject *parent = nullptr);

    // The Processes key of the session.
    static QString key() { return QStringLiteral("autocomplete"); }

    void setOrchestrator(ProcessOrchestrator *orchestrator);
    void setLaunchAllowed(std::function<bool(const QString &id)> allowed);

    // Replaces a session already running for a different command. `restart`
    // replaces it even when the command is the same, so an edited script is
    // read again.
    void start(const QString &command, const QString &workingDirectory, const CommandVariables &variables,
               bool restart = false);
    // An open that arrives while the process is starting is held and written
    // once it runs. Anything else needs the process running.
    void request(const CompletionRequest &request);
    void stop();

signals:
    // `incomplete` means the list was cut short and has to be asked for again
    // when the typed word changes.
    void completed(int id, int revision, const QList<CompletionItem> &items, bool incomplete);
    void resolved(int id, const QString &data, const QString &detail, const QString &documentation);
    void signatureReady(int id, int revision, const QList<SignatureHint> &signatures, int active);
    // Where the name asked about is defined, 1-based. `path` is an editor
    // path, and is empty when the script has no answer.
    void definitionReady(int id, const QString &path, int line, int column);
    // `path` is the path the request carried, not the one the script saw.
    void fileStateChanged(const QString &path, const CompletionFileState &state);
    void failed(const QString &message);

private:
    void write(const CompletionRequest &request);
    // The editor's path for one the script names. A file inside the distro
    // the session runs in comes back as a Linux path.
    QString editorPath(const QString &scriptPath) const;
    void flushHeldOpens();
    void take(const QJsonObject &obj);

    JsonLineProcess *m_process = nullptr;
    QList<CompletionRequest> m_heldOpens;
    // The path the script was given, to the path the editor asked with. A
    // file inside a WSL distro is sent as its Linux path.
    QHash<QString, QString> m_editorPaths;
};
