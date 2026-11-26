#pragma once

#include <QAction>

// Every user-facing action with its shortcut, created once and shared by the
// menu bar and any other invokers.
struct Actions
{
    explicit Actions(QObject *parent);

    // Actions that only make sense on a text tab; disabled while a hex tab
    // is active.
    void setTextEditingEnabled(bool enabled);

    QAction *newFile;
    QAction *newWindow;
    QAction *open;
    QAction *openFolder;
    QAction *openFolderInNewWindow;
    QAction *openWslFolder;
    // Enabled while the explorer is scoped to a folder, which is the target.
    QAction *copyApplicationFiles;
    QAction *workspaceScripts;
    QAction *save;
    QAction *saveAs;
    QAction *persistEdits;
    QAction *closeTab;
    QAction *quit;

    QAction *undo;
    QAction *redo;
    QAction *cut;
    QAction *copy;
    QAction *paste;
    QAction *find;
    QAction *gotoLine;

    QAction *explorer;
    QAction *agent;
    QAction *agentGraph;
    // The keys of the Agent panel's autopilot controls. They are on no
    // menu. The first switches autopilot for the conversation in front; the
    // second is the emergency stop for every agent.
    QAction *autopilot;
    QAction *agentStop;
    QAction *terminal;
    // Opens a shell in a tab beside the documents.
    QAction *newTerminalTab;
    QAction *processes;
    QAction *wordWrap;
    QAction *lineNumbers;
    QAction *hexMode;
    QAction *byteColumns;
    QAction *zoomIn;
    QAction *zoomOut;
    QAction *zoomReset;
    QAction *foldAll;
    QAction *unfoldAll;

    QAction *sourceControl;
    // The Git menu. Pull, Push, Commit, Branches, and the stash act on the
    // repository of the file in front, or the one picked in Source Control.
    QAction *gitRefresh;
    QAction *gitFetchAll;
    QAction *gitPull;
    QAction *gitPush;
    QAction *gitCommit;
    QAction *gitBranches;
    QAction *gitStash;
    QAction *gitPopStash;
    QAction *gitOpenChanges;
    QAction *gitFileHistory;
};
