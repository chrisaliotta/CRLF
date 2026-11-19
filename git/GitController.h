#pragma once

#include "git/SourceControl.h"

#include <QHash>
#include <QObject>
#include <QPoint>

class CodeEditor;
class GitClient;
class OutputPanel;
class ProcessRouter;
class QToolButton;
class SourceControlPanel;
class TabWorkspace;

// Source control as the open documents see it: which repository the file in
// front belongs to, the change bars of each editor, the Diff tab, the branch
// button, and the Output log of each repository's operations. SourceControl
// holds the repositories and runs git; this object connects it to the tabs.
// See docs/git.md.
class GitController : public QObject
{
    Q_OBJECT

public:
    GitController(SourceControl *sourceControl, SourceControlPanel *panel, GitClient *client, TabWorkspace *tabs,
                  OutputPanel *output, ProcessRouter *router, QObject *parent = nullptr);

    // The status bar's branch button. Hidden while no repository applies.
    QToolButton *branchButton() const { return m_branchButton; }
    // The repository the Git menu and the branch button act on: the one
    // holding the file in front, otherwise the one picked in Source Control.
    QString root() const;
    // The file in front is an editor on a file inside a repository.
    bool fileTracked() const;

    void pull();
    void push();
    void stash();
    void popStash();
    // Opens Source Control on the repository, ready for a message.
    void commit();
    void showBranches(const QPoint &globalPos);
    // Compares the file in front with its staged copy.
    void openChanges();
    void showFileHistory();
    // Stops every git job. Does not wait.
    void stopAll();

signals:
    // The repository in front, or what is known about it, changed. The Git
    // menu's items follow root() and fileTracked().
    void stateChanged();
    // Source control was turned on or off for the scoped folder.
    void enabledChanged(bool enabled);
    void badgesChanged(const QHash<QString, GitBadge> &badges);
    // The Source Control panel should be shown.
    void panelRequested();
    void message(const QString &text);

private:
    void refreshState();
    // Reads the staged text of the editor's file, which its change bars
    // compare against. A file outside every repository has no bars.
    void refreshDiffBase(CodeEditor *editor);
    void refreshAllDiffBases();
    void openDiff(GitDiffRequest request);
    // The Output log that holds one repository's operations.
    static QString logName(const QString &root);

    SourceControl *m_sourceControl;
    SourceControlPanel *m_panel;
    GitClient *m_client;
    TabWorkspace *m_tabs;
    OutputPanel *m_output;
    QToolButton *m_branchButton;
    // Output log name to its repository, for Stop.
    QHash<QString, QString> m_logs;
};
